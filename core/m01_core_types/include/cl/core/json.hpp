#pragma once

#include "cl/core/types.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace cl::core {

// Minimal dependency-free RFC 8259 JSON value model (Win64 / Android ARM64 / Linux).
class JsonValue {
public:
    using Array  = std::vector<JsonValue>;
    using Object = std::map<std::string, JsonValue, std::less<>>;
    using Storage = std::variant<std::nullptr_t, bool, double, std::int64_t, std::string, Array, Object>;

    JsonValue() noexcept : data_(nullptr) {}
    JsonValue(std::nullptr_t) noexcept : data_(nullptr) {}
    JsonValue(bool v) noexcept : data_(v) {}
    JsonValue(std::int64_t v) noexcept : data_(v) {}
    JsonValue(std::int32_t v) noexcept : data_(static_cast<std::int64_t>(v)) {}
    JsonValue(double v) noexcept : data_(v) {}
    JsonValue(std::string v) noexcept : data_(std::move(v)) {}
    JsonValue(const char* v) : data_(std::string(v)) {}
    JsonValue(Array v) noexcept : data_(std::move(v)) {}
    JsonValue(Object v) noexcept : data_(std::move(v)) {}

    bool is_null()   const noexcept { return std::holds_alternative<std::nullptr_t>(data_); }
    bool is_bool()   const noexcept { return std::holds_alternative<bool>(data_); }
    bool is_int()    const noexcept { return std::holds_alternative<std::int64_t>(data_); }
    bool is_double() const noexcept { return std::holds_alternative<double>(data_); }
    bool is_number() const noexcept { return is_int() || is_double(); }
    bool is_string() const noexcept { return std::holds_alternative<std::string>(data_); }
    bool is_array()  const noexcept { return std::holds_alternative<Array>(data_); }
    bool is_object() const noexcept { return std::holds_alternative<Object>(data_); }

    bool as_bool() const { return std::get<bool>(data_); }
    std::int64_t as_int() const {
        return is_int() ? std::get<std::int64_t>(data_) : static_cast<std::int64_t>(std::get<double>(data_));
    }
    double as_double() const {
        return is_double() ? std::get<double>(data_) : static_cast<double>(std::get<std::int64_t>(data_));
    }
    const std::string& as_string() const { return std::get<std::string>(data_); }
    const Array& as_array() const { return std::get<Array>(data_); }
    const Object& as_object() const { return std::get<Object>(data_); }
    Array& as_array() { return std::get<Array>(data_); }
    Object& as_object() { return std::get<Object>(data_); }

    bool contains(std::string_view key) const noexcept {
        if (!is_object()) return false;
        const auto& obj = std::get<Object>(data_);
        return obj.find(key) != obj.end();
    }

    const JsonValue* find(std::string_view key) const noexcept {
        if (!is_object()) return nullptr;
        const auto& obj = std::get<Object>(data_);
        auto it = obj.find(key);
        return (it == obj.end()) ? nullptr : &it->second;
    }

private:
    Storage data_;
};

Result<JsonValue> parse_json(std::string_view input);
Result<JsonValue> parse_json_file(const std::string& utf8_path);
std::string dump_json(const JsonValue& value, bool pretty = false, std::int32_t indent = 2);

} // namespace cl::core
