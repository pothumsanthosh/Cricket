#include "cl/save/save_serializer.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>

namespace cl::save {

namespace fs = std::filesystem;

namespace {

bool is_reserved_windows_name(const std::string& name) noexcept {
    std::string up;
    up.reserve(name.size());
    for (unsigned char c : name) {
        if (c >= 'a' && c <= 'z') up.push_back(static_cast<char>(c - 'a' + 'A'));
        else up.push_back(static_cast<char>(c));
    }
    static constexpr const char* kReserved[] = {
        "CON", "PRN", "AUX", "NUL",
        "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7", "COM8", "COM9",
        "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9"
    };
    for (const char* r : kReserved) {
        if (up == r) return true;
    }
    return false;
}

bool remove_if_exists_quiet(const fs::path& p) noexcept {
    std::error_code ec;
    if (!fs::exists(p, ec)) return true;
    fs::remove(p, ec);
    return !ec;
}

} // namespace

bool SaveSerializer::is_valid_slot_name(const std::string& slot_name) noexcept {
    if (slot_name.empty() || slot_name.size() > 48) return false;
    for (char c : slot_name) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!ok) return false;
    }
    if (is_reserved_windows_name(slot_name)) return false;
    return true;
}

cl::core::Result<std::string> SaveSerializer::resolve_slot_path(
    const std::string& save_dir,
    const std::string& slot_name) {
    if (save_dir.empty()) {
        return cl::core::Result<std::string>::fail(
            cl::core::ErrorCode::InvalidValue, "save_dir must be non-empty", "SAVE_BAD_DIR");
    }
    if (!is_valid_slot_name(slot_name)) {
        return cl::core::Result<std::string>::fail(
            cl::core::ErrorCode::InvalidValue,
            "Invalid save slot name (must match [a-zA-Z0-9_-]{1,48} and not be reserved): " + slot_name,
            "SAVE_INVALID_SLOT_NAME");
    }
    const fs::path full = fs::path(save_dir) / (slot_name + ".json");
    return cl::core::Result<std::string>::ok(full.generic_string());
}

cl::core::Result<std::string> SaveSerializer::read_bounded_regular_file(
    const std::string& utf8_path,
    std::size_t max_bytes) {
    std::error_code ec;
    const fs::path p(utf8_path);
    const auto st = fs::symlink_status(p, ec);
    if (ec || !fs::exists(st)) {
        return cl::core::Result<std::string>::fail(
            cl::core::ErrorCode::FileNotFound, "Save file not found: " + utf8_path, "SAVE_NOT_FOUND");
    }
    if (fs::is_symlink(st)) {
        return cl::core::Result<std::string>::fail(
            cl::core::ErrorCode::InvalidValue, "Refusing to read symlink save file", "SAVE_SYMLINK_BLOCKED");
    }
    if (!fs::is_regular_file(st)) {
        return cl::core::Result<std::string>::fail(
            cl::core::ErrorCode::InvalidValue, "Save path is not a regular file", "SAVE_NOT_REGULAR_FILE");
    }
    const auto sz = fs::file_size(p, ec);
    if (ec) {
        return cl::core::Result<std::string>::fail(
            cl::core::ErrorCode::FileReadError, "Cannot stat save file size", "SAVE_STAT_FAILED");
    }
    if (sz == 0) {
        return cl::core::Result<std::string>::fail(
            cl::core::ErrorCode::JsonParseError, "Save file is empty", "SAVE_EMPTY_FILE");
    }
    if (sz > max_bytes) {
        return cl::core::Result<std::string>::fail(
            cl::core::ErrorCode::OutOfRange,
            "Save file exceeds max_file_bytes (" + std::to_string(max_bytes) + ")",
            "SAVE_FILE_TOO_LARGE");
    }

    std::ifstream ifs(p, std::ios::binary);
    if (!ifs.is_open()) {
        return cl::core::Result<std::string>::fail(
            cl::core::ErrorCode::FileReadError, "Failed to open save file", "SAVE_OPEN_FAILED");
    }
    std::string buf;
    buf.resize(static_cast<std::size_t>(sz));
    ifs.read(buf.data(), static_cast<std::streamsize>(sz));
    if (ifs.gcount() != static_cast<std::streamsize>(sz) || ifs.bad()) {
        return cl::core::Result<std::string>::fail(
            cl::core::ErrorCode::FileReadError, "Short read from save file", "SAVE_READ_FAILED");
    }
    return cl::core::Result<std::string>::ok(std::move(buf));
}

cl::core::Result<SaveWriteResult> SaveSerializer::save_atomic_file(
    const std::string& save_dir,
    const std::string& slot_name,
    const std::string& serialized_json,
    const SaveOptions& options,
    const StorageFaultInjection& faults) {
    if (serialized_json.empty()) {
        return cl::core::Result<SaveWriteResult>::fail(
            cl::core::ErrorCode::InvalidValue, "Cannot save empty payload", "SAVE_EMPTY_PAYLOAD");
    }
    if (serialized_json.size() > options.max_file_bytes) {
        return cl::core::Result<SaveWriteResult>::fail(
            cl::core::ErrorCode::OutOfRange, "Serialized save exceeds max_file_bytes", "SAVE_FILE_TOO_LARGE");
    }

    const auto primary_res = resolve_slot_path(save_dir, slot_name);
    if (!primary_res) {
        return cl::core::Result<SaveWriteResult>::fail(
            primary_res.error().code, primary_res.error().message, primary_res.error().key);
    }

    std::error_code ec;
    const fs::path dir_path(save_dir);
    fs::create_directories(dir_path, ec);
    if (ec) {
        return cl::core::Result<SaveWriteResult>::fail(
            cl::core::ErrorCode::FileReadError, "Unable to create save directory", "SAVE_DIR_FAILED");
    }

    const fs::path primary(primary_res.value());
    const fs::path tmp = fs::path(primary_res.value() + ".tmp");
    const std::uint32_t max_bak = std::min<std::uint32_t>(options.backup_count, 5U);

    // Step 1: Write temporary file safely. Any failure leaves primary & backups completely untouched!
    if (faults.fail_temp_write) {
        remove_if_exists_quiet(tmp);
        return cl::core::Result<SaveWriteResult>::fail(
            cl::core::ErrorCode::FileReadError, "Injected temp-file write failure", "SAVE_TMP_WRITE_FAILED");
    }

    {
        std::ofstream ofs(tmp, std::ios::binary | std::ios::trunc);
        if (!ofs.is_open()) {
            return cl::core::Result<SaveWriteResult>::fail(
                cl::core::ErrorCode::FileReadError, "Failed to open temporary save file", "SAVE_TMP_OPEN_FAILED");
        }
        ofs.write(serialized_json.data(), static_cast<std::streamsize>(serialized_json.size()));
        ofs.flush();
        if (!ofs.good()) {
            ofs.close();
            remove_if_exists_quiet(tmp);
            return cl::core::Result<SaveWriteResult>::fail(
                cl::core::ErrorCode::FileReadError, "Failed writing temporary save file", "SAVE_TMP_WRITE_FAILED");
        }
    }

    const auto written_sz = fs::file_size(tmp, ec);
    if (ec || written_sz != serialized_json.size()) {
        remove_if_exists_quiet(tmp);
        return cl::core::Result<SaveWriteResult>::fail(
            cl::core::ErrorCode::FileReadError, "Temporary save size verification failed", "SAVE_TMP_VERIFY_FAILED");
    }

    if (options.durability_flush) {
        if (!options.durability_flush(tmp.generic_string())) {
            remove_if_exists_quiet(tmp);
            return cl::core::Result<SaveWriteResult>::fail(
                cl::core::ErrorCode::FileReadError, "OS durability flush hook failed", "SAVE_FLUSH_FAILED");
        }
    }

    // Step 2: Windows-safe backup ring rotation (NEVER drop existing backups before primary replacement succeeds).
    // Save oldest backup to .bak_old if rotating an already full ring so rollback preserves EVERY prior version.
    std::uint32_t rotated = 0;
    const bool had_primary = fs::exists(primary, ec) && !ec;
    fs::path oldest_saved;
    bool had_oldest_backup = false;

    if (had_primary && max_bak > 0) {
        const fs::path bak_max(primary_res.value() + ".bak" + std::to_string(max_bak));
        oldest_saved = fs::path(primary_res.value() + ".bak_keep");
        if (fs::exists(bak_max, ec) && !ec) {
            remove_if_exists_quiet(oldest_saved);
            fs::rename(bak_max, oldest_saved, ec);
            if (!ec) had_oldest_backup = true;
            ec.clear();
        }
        for (std::uint32_t b = max_bak; b >= 2; --b) {
            const fs::path src(primary_res.value() + ".bak" + std::to_string(b - 1));
            const fs::path dst(primary_res.value() + ".bak" + std::to_string(b));
            if (fs::exists(src, ec) && !ec) {
                remove_if_exists_quiet(dst);
                fs::rename(src, dst, ec);
                if (!ec) ++rotated;
                ec.clear();
            }
        }
        const fs::path bak1(primary_res.value() + ".bak1");
        remove_if_exists_quiet(bak1);
        fs::rename(primary, bak1, ec);
        if (ec) {
            // Undo any shift & restore oldest if needed; leave primary intact!
            for (std::uint32_t b = 2; b <= max_bak; ++b) {
                const fs::path src(primary_res.value() + ".bak" + std::to_string(b));
                const fs::path dst(primary_res.value() + ".bak" + std::to_string(b - 1));
                if (fs::exists(src, ec) && !ec) {
                    remove_if_exists_quiet(dst);
                    fs::rename(src, dst, ec);
                }
            }
            if (had_oldest_backup) {
                fs::rename(oldest_saved, bak_max, ec);
            }
            remove_if_exists_quiet(tmp);
            return cl::core::Result<SaveWriteResult>::fail(
                cl::core::ErrorCode::FileReadError, "Failed to rotate primary save to .bak1", "SAVE_ROTATE_FAILED");
        }
        ++rotated;
    }

    // Step 3: Final replacement (.tmp -> primary) with full rollback on Windows error/fault injection.
    bool replace_ok = false;
    if (!faults.fail_final_replace) {
        if (max_bak == 0 && fs::exists(primary, ec) && !ec) {
            const fs::path guard(primary_res.value() + ".guard");
            remove_if_exists_quiet(guard);
            fs::rename(primary, guard, ec);
            if (!ec) {
                fs::rename(tmp, primary, ec);
                if (!ec) {
                    replace_ok = true;
                    remove_if_exists_quiet(guard);
                } else {
                    fs::rename(guard, primary, ec);
                }
            }
        } else {
            fs::rename(tmp, primary, ec);
            replace_ok = !ec;
        }
    }

    if (!replace_ok) {
        remove_if_exists_quiet(tmp);
        if (had_primary && max_bak > 0) {
            const fs::path bak1(primary_res.value() + ".bak1");
            std::error_code rb_ec;
            fs::rename(bak1, primary, rb_ec);
            for (std::uint32_t b = 2; b <= max_bak; ++b) {
                const fs::path src(primary_res.value() + ".bak" + std::to_string(b));
                const fs::path dst(primary_res.value() + ".bak" + std::to_string(b - 1));
                if (fs::exists(src, rb_ec) && !rb_ec) {
                    remove_if_exists_quiet(dst);
                    fs::rename(src, dst, rb_ec);
                }
            }
            if (had_oldest_backup) {
                const fs::path bak_max(primary_res.value() + ".bak" + std::to_string(max_bak));
                fs::rename(oldest_saved, bak_max, rb_ec);
            }
        }
        return cl::core::Result<SaveWriteResult>::fail(
            cl::core::ErrorCode::FileReadError,
            "Failed final atomic save replacement; prior save and backups restored",
            "SAVE_REPLACE_FAILED");
    }

    if (had_oldest_backup) {
        remove_if_exists_quiet(oldest_saved);
    }

    SaveWriteResult out;
    out.primary_path = primary.generic_string();
    out.bytes_written = serialized_json.size();
    out.backups_rotated = rotated;
    return cl::core::Result<SaveWriteResult>::ok(std::move(out));
}

cl::core::Result<SaveMetadata> SaveSerializer::inspect_slot_metadata(
    const std::string& save_dir,
    const std::string& slot_name,
    const SaveOptions& options) const {
    const auto p = resolve_slot_path(save_dir, slot_name);
    if (!p) return cl::core::Result<SaveMetadata>::fail(p.error().code, p.error().message, p.error().key);
    const auto txt = read_bounded_regular_file(p.value(), options.max_file_bytes);
    if (!txt) return cl::core::Result<SaveMetadata>::fail(txt.error().code, txt.error().message, txt.error().key);
    return inspect_metadata(txt.value(), options);
}

cl::core::Result<std::vector<SaveMetadata>> SaveSerializer::list_save_slots(
    const std::string& save_dir,
    const SaveOptions& options) const {
    std::error_code ec;
    const fs::path dir(save_dir);
    if (!fs::exists(dir, ec) || !fs::is_directory(dir, ec)) {
        return cl::core::Result<std::vector<SaveMetadata>>::ok({});
    }
    std::vector<SaveMetadata> list;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        if (ec) break;
        if (!entry.is_regular_file(ec)) continue;
        if (entry.path().extension() != ".json") continue;
        const auto txt = read_bounded_regular_file(entry.path().generic_string(), options.max_file_bytes);
        if (!txt) continue;
        const auto meta = inspect_metadata(txt.value(), options);
        if (meta.is_ok()) list.push_back(meta.value());
    }
    return cl::core::Result<std::vector<SaveMetadata>>::ok(std::move(list));
}

} // namespace cl::save
