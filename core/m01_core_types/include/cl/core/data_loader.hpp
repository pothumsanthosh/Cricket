#pragma once

#include "cl/core/json.hpp"
#include "cl/core/models.hpp"
#include "cl/core/types.hpp"

#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace cl::core {

class LocalizationTable {
public:
    void set(std::string key, std::string text);
    bool has(std::string_view key) const noexcept;
    std::string get(std::string_view key) const;
    std::string format(std::string_view key,
                       const std::map<std::string, std::string>& tokens) const;
    const std::string& locale() const noexcept { return locale_; }
    void set_locale(std::string locale) { locale_ = std::move(locale); }
    std::size_t size() const noexcept { return entries_.size(); }

private:
    std::string locale_ = "en";
    std::map<std::string, std::string, std::less<>> entries_;
};

// Validation helpers (single-source rules matching data/schemas/*.json)
ValidationReport validate_teams(const std::vector<Team>& teams);
ValidationReport validate_players(const std::vector<Player>& players,
                                  const std::vector<Team>* known_teams = nullptr);
ValidationReport validate_ruleset(const Ruleset& ruleset);

// Loaders from already-parsed JSON or UTF-8 file paths
Result<std::vector<Team>> load_teams_from_json(const JsonValue& root);
Result<std::vector<Team>> load_teams_from_file(const std::string& utf8_path);

Result<std::vector<Player>> load_players_from_json(const JsonValue& root,
                                                   const std::vector<Team>* known_teams = nullptr);
Result<std::vector<Player>> load_players_from_file(const std::string& utf8_path,
                                                   const std::vector<Team>* known_teams = nullptr);

Result<Ruleset> load_ruleset_from_json(const JsonValue& root);
Result<Ruleset> load_ruleset_from_file(const std::string& utf8_path);

Result<LocalizationTable> load_localization_from_json(const JsonValue& root);
Result<LocalizationTable> load_localization_from_file(const std::string& utf8_path);

} // namespace cl::core
