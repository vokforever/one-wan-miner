#pragma once
#include <string>
#include <unordered_map>
#include <optional>

class Config {
public:
    bool load_from_env();
    bool load_from_file(const std::string& path);

    std::optional<std::string> get_str(const std::string& key) const;
    std::optional<int> get_int(const std::string& key) const;
    void set(const std::string& key, const std::string& value);

private:
    std::unordered_map<std::string, std::string> kv_;
};