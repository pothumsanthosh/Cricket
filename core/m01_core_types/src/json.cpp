#include "cl/core/json.hpp"

#include <charconv>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace cl::core {

namespace {

constexpr int kMaxJsonDepth = 64;

void append_utf8(std::string& out, std::uint32_t cp) {
    if (cp <= 0x7FU) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFU) {
        out.push_back(static_cast<char>(0xC0U | (cp >> 6U)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    } else if (cp <= 0xFFFFU) {
        out.push_back(static_cast<char>(0xE0U | (cp >> 12U)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    } else {
        out.push_back(static_cast<char>(0xF0U | (cp >> 18U)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 12U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    }
}

class JsonParser {
public:
    explicit JsonParser(std::string_view input) noexcept : src_(input) {}

    Result<JsonValue> parse_root() {
        // Strip optional UTF-8 BOM
        if (src_.size() >= 3 &&
            static_cast<unsigned char>(src_[0]) == 0xEF &&
            static_cast<unsigned char>(src_[1]) == 0xBB &&
            static_cast<unsigned char>(src_[2]) == 0xBF) {
            pos_ = 3;
            col_ = 4;
        }
        skip_ws();
        auto val = parse_value(0);
        if (!val) return val;
        skip_ws();
        if (pos_ != src_.size()) {
            return err("Unexpected trailing characters after JSON root value");
        }
        return val;
    }

private:
    Result<JsonValue> err(const std::string& msg) const {
        std::ostringstream oss;
        oss << "Line " << line_ << ", col " << col_ << ": " << msg;
        return Result<JsonValue>::fail(ErrorCode::JsonParseError, oss.str(), "JSON_PARSE_ERROR");
    }

    char peek() const noexcept {
        return (pos_ < src_.size()) ? src_[pos_] : '\0';
    }

    char advance() noexcept {
        const char ch = src_[pos_++];
        if (ch == '\n') {
            ++line_;
            col_ = 1;
        } else {
            ++col_;
        }
        return ch;
    }

    void skip_ws() noexcept {
        while (pos_ < src_.size()) {
            const char ch = src_[pos_];
            if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
                advance();
            } else {
                break;
            }
        }
    }

    Result<JsonValue> parse_value(int depth) {
        if (depth > kMaxJsonDepth) {
            return err("Maximum JSON nesting depth exceeded");
        }
        skip_ws();
        if (pos_ >= src_.size()) {
            return err("Unexpected end of JSON input");
        }
        const char ch = peek();
        if (ch == '{') return parse_object(depth + 1);
        if (ch == '[') return parse_array(depth + 1);
        if (ch == '"') {
            auto s = parse_string();
            if (!s) return Result<JsonValue>::fail(s.error().code, s.error().message, s.error().key);
            return Result<JsonValue>::ok(JsonValue(s.take_value()));
        }
        if (ch == 't') return parse_literal("true", JsonValue(true));
        if (ch == 'f') return parse_literal("false", JsonValue(false));
        if (ch == 'n') return parse_literal("null", JsonValue(nullptr));
        if (ch == '-' || (ch >= '0' && ch <= '9')) return parse_number();
        return err(std::string("Unexpected character '") + ch + "'");
    }

    Result<JsonValue> parse_literal(std::string_view lit, JsonValue val) {
        if (src_.substr(pos_, lit.size()) != lit) {
            return err(std::string("Expected literal '") + std::string(lit) + "'");
        }
        for (std::size_t i = 0; i < lit.size(); ++i) advance();
        return Result<JsonValue>::ok(std::move(val));
    }

    bool parse_hex4(std::uint32_t& out) noexcept {
        if (pos_ + 4 > src_.size()) return false;
        out = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = advance();
            out <<= 4U;
            if (c >= '0' && c <= '9') out |= static_cast<std::uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') out |= static_cast<std::uint32_t>(10 + c - 'a');
            else if (c >= 'A' && c <= 'F') out |= static_cast<std::uint32_t>(10 + c - 'A');
            else return false;
        }
        return true;
    }

    Result<std::string> parse_string() {
        if (peek() != '"') {
            return Result<std::string>::fail(ErrorCode::JsonParseError, "Expected '\"'");
        }
        advance();
        std::string out;
        while (pos_ < src_.size()) {
            const char ch = advance();
            if (ch == '"') {
                return Result<std::string>::ok(std::move(out));
            }
            if (static_cast<unsigned char>(ch) < 0x20U) {
                return Result<std::string>::fail(ErrorCode::JsonParseError, "Unescaped control char in string");
            }
            if (ch == '\\') {
                if (pos_ >= src_.size()) {
                    return Result<std::string>::fail(ErrorCode::JsonParseError, "Unterminated escape sequence");
                }
                const char esc = advance();
                switch (esc) {
                    case '"':  out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/':  out.push_back('/'); break;
                    case 'b':  out.push_back('\b'); break;
                    case 'f':  out.push_back('\f'); break;
                    case 'n':  out.push_back('\n'); break;
                    case 'r':  out.push_back('\r'); break;
                    case 't':  out.push_back('\t'); break;
                    case 'u': {
                        std::uint32_t cp = 0;
                        if (!parse_hex4(cp)) {
                            return Result<std::string>::fail(ErrorCode::JsonParseError, "Invalid \\uXXXX escape");
                        }
                        if (cp >= 0xD800U && cp <= 0xDBFFU) {
                            if (pos_ + 2 > src_.size() || src_[pos_] != '\\' || src_[pos_ + 1] != 'u') {
                                return Result<std::string>::fail(ErrorCode::JsonParseError, "Missing low surrogate");
                            }
                            advance();
                            advance();
                            std::uint32_t low = 0;
                            if (!parse_hex4(low) || low < 0xDC00U || low > 0xDFFFU) {
                                return Result<std::string>::fail(ErrorCode::JsonParseError, "Invalid low surrogate");
                            }
                            cp = 0x10000U + (((cp - 0xD800U) << 10U) | (low - 0xDC00U));
                        }
                        append_utf8(out, cp);
                        break;
                    }
                    default:
                        return Result<std::string>::fail(ErrorCode::JsonParseError, "Invalid escape character");
                }
            } else {
                out.push_back(ch);
            }
        }
        return Result<std::string>::fail(ErrorCode::JsonParseError, "Unterminated JSON string");
    }

    Result<JsonValue> parse_number() {
        const std::size_t start = pos_;
        bool is_float = false;

        if (peek() == '-') advance();
        if (pos_ >= src_.size()) return err("Invalid number");

        if (peek() == '0') {
            advance();
        } else if (peek() >= '1' && peek() <= '9') {
            while (pos_ < src_.size() && peek() >= '0' && peek() <= '9') advance();
        } else {
            return err("Invalid number format");
        }

        if (pos_ < src_.size() && peek() == '.') {
            is_float = true;
            advance();
            if (pos_ >= src_.size() || peek() < '0' || peek() > '9') {
                return err("Expected digit after decimal point");
            }
            while (pos_ < src_.size() && peek() >= '0' && peek() <= '9') advance();
        }

        if (pos_ < src_.size() && (peek() == 'e' || peek() == 'E')) {
            is_float = true;
            advance();
            if (pos_ < src_.size() && (peek() == '+' || peek() == '-')) advance();
            if (pos_ >= src_.size() || peek() < '0' || peek() > '9') {
                return err("Expected digit in exponent");
            }
            while (pos_ < src_.size() && peek() >= '0' && peek() <= '9') advance();
        }

        const std::string_view token = src_.substr(start, pos_ - start);
        if (!is_float) {
            std::int64_t v = 0;
            const auto [ptr, ec] = std::from_chars(token.data(), token.data() + token.size(), v);
            if (ec == std::errc{} && ptr == token.data() + token.size()) {
                return Result<JsonValue>::ok(JsonValue(v));
            }
        }
        // Fallback for floats or integers overflowing int64
        std::string tmp(token);
        char* end_ptr = nullptr;
        const double dv = std::strtod(tmp.c_str(), &end_ptr);
        if (end_ptr != tmp.c_str() + tmp.size() || !std::isfinite(dv)) {
            return err("Number out of range or invalid");
        }
        return Result<JsonValue>::ok(JsonValue(dv));
    }

    Result<JsonValue> parse_array(int depth) {
        advance(); // '['
        JsonValue::Array arr;
        skip_ws();
        if (pos_ < src_.size() && peek() == ']') {
            advance();
            return Result<JsonValue>::ok(JsonValue(std::move(arr)));
        }
        while (pos_ < src_.size()) {
            auto elem = parse_value(depth);
            if (!elem) return elem;
            arr.push_back(elem.take_value());
            skip_ws();
            if (pos_ >= src_.size()) return err("Unterminated JSON array");
            const char sep = advance();
            if (sep == ']') return Result<JsonValue>::ok(JsonValue(std::move(arr)));
            if (sep != ',') return err("Expected ',' or ']' in JSON array");
        }
        return err("Unterminated JSON array");
    }

    Result<JsonValue> parse_object(int depth) {
        advance(); // '{'
        JsonValue::Object obj;
        skip_ws();
        if (pos_ < src_.size() && peek() == '}') {
            advance();
            return Result<JsonValue>::ok(JsonValue(std::move(obj)));
        }
        while (pos_ < src_.size()) {
            skip_ws();
            if (peek() != '"') return err("Expected string key in JSON object");
            auto key = parse_string();
            if (!key) return err(key.error().message);
            skip_ws();
            if (pos_ >= src_.size() || advance() != ':') {
                return err("Expected ':' after object key");
            }
            auto val = parse_value(depth);
            if (!val) return val;
            obj.insert_or_assign(key.take_value(), val.take_value());
            skip_ws();
            if (pos_ >= src_.size()) return err("Unterminated JSON object");
            const char sep = advance();
            if (sep == '}') return Result<JsonValue>::ok(JsonValue(std::move(obj)));
            if (sep != ',') return err("Expected ',' or '}' in JSON object");
        }
        return err("Unterminated JSON object");
    }

    std::string_view src_;
    std::size_t pos_ = 0;
    std::int32_t line_ = 1;
    std::int32_t col_ = 1;
};

void write_escaped_string(std::ostringstream& oss, const std::string& s) {
    oss << '"';
    for (unsigned char c : s) {
        switch (c) {
            case '"':  oss << "\\\""; break;
            case '\\': oss << "\\\\"; break;
            case '\b': oss << "\\b"; break;
            case '\f': oss << "\\f"; break;
            case '\n': oss << "\\n"; break;
            case '\r': oss << "\\r"; break;
            case '\t': oss << "\\t"; break;
            default:
                if (c < 0x20U) {
                    oss << "\\u" << std::hex << std::setw(4) << std::setfill('0')
                        << static_cast<unsigned int>(c) << std::dec;
                } else {
                    oss << static_cast<char>(c);
                }
                break;
        }
    }
    oss << '"';
}

void write_indent(std::ostringstream& oss, std::int32_t level, std::int32_t step) {
    for (std::int32_t i = 0; i < level * step; ++i) oss << ' ';
}

void dump_impl(std::ostringstream& oss, const JsonValue& v, bool pretty,
               std::int32_t step, std::int32_t level) {
    if (v.is_null()) {
        oss << "null";
    } else if (v.is_bool()) {
        oss << (v.as_bool() ? "true" : "false");
    } else if (v.is_int()) {
        oss << v.as_int();
    } else if (v.is_double()) {
        const double d = v.as_double();
        if (std::isfinite(d)) {
            oss << std::setprecision(15) << d;
        } else {
            oss << "null";
        }
    } else if (v.is_string()) {
        write_escaped_string(oss, v.as_string());
    } else if (v.is_array()) {
        const auto& arr = v.as_array();
        if (arr.empty()) {
            oss << "[]";
            return;
        }
        oss << '[';
        for (std::size_t i = 0; i < arr.size(); ++i) {
            if (i > 0) oss << ',';
            if (pretty) {
                oss << '\n';
                write_indent(oss, level + 1, step);
            }
            dump_impl(oss, arr[i], pretty, step, level + 1);
        }
        if (pretty) {
            oss << '\n';
            write_indent(oss, level, step);
        }
        oss << ']';
    } else if (v.is_object()) {
        const auto& obj = v.as_object();
        if (obj.empty()) {
            oss << "{}";
            return;
        }
        oss << '{';
        std::size_t idx = 0;
        for (const auto& [k, val] : obj) {
            if (idx++ > 0) oss << ',';
            if (pretty) {
                oss << '\n';
                write_indent(oss, level + 1, step);
            }
            write_escaped_string(oss, k);
            oss << (pretty ? ": " : ":");
            dump_impl(oss, val, pretty, step, level + 1);
        }
        if (pretty) {
            oss << '\n';
            write_indent(oss, level, step);
        }
        oss << '}';
    }
}

} // namespace

Result<JsonValue> parse_json(std::string_view input) {
    JsonParser parser(input);
    return parser.parse_root();
}

Result<JsonValue> parse_json_file(const std::string& utf8_path) {
    std::ifstream ifs(utf8_path, std::ios::binary);
    if (!ifs.is_open()) {
        return Result<JsonValue>::fail(
            ErrorCode::FileNotFound,
            "Unable to open JSON file: " + utf8_path,
            "FILE_NOT_FOUND"
        );
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    if (ifs.bad()) {
        return Result<JsonValue>::fail(
            ErrorCode::FileReadError,
            "Error reading JSON file: " + utf8_path,
            "FILE_READ_ERROR"
        );
    }
    return parse_json(oss.str());
}

std::string dump_json(const JsonValue& value, bool pretty, std::int32_t indent) {
    std::ostringstream oss;
    dump_impl(oss, value, pretty, indent, 0);
    return oss.str();
}

} // namespace cl::core
