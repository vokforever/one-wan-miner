#include "utils/Config.h"
#include <fstream>
#include <sstream>
#include <cstdlib>
#include <algorithm>   // std::find_if
#include <cctype>      // std::isspace

bool Config::load_from_env() {
    // Minimal: no-op for now, can map specific envs later
    return true;
}

static inline void ltrim_inplace(std::string& s) {
    s.erase(s.begin(), std::find_if(s.begin(), s.end(),
        [](unsigned char c){ return !std::isspace(c); }));
}
static inline void rtrim_inplace(std::string& s) {
    s.erase(std::find_if(s.rbegin(), s.rend(),
        [](unsigned char c){ return !std::isspace(c); }).base(), s.end());
}
static inline void trim_inplace(std::string& s) {
    ltrim_inplace(s);
    rtrim_inplace(s);
}

bool Config::load_from_file(const std::string& path) {
    std::ifstream ifs(path);
    if (!ifs.is_open()) return false;
    std::string line;
    while (std::getline(ifs, line)) {
        trim_inplace(line);
        if (line.empty()) continue;
        if (line[0] == '#') continue;
        auto pos = line.find('=');
        if (pos == std::string::npos) continue;
        std::string k = line.substr(0, pos);
        std::string v = line.substr(pos + 1);
        trim_inplace(k);
        trim_inplace(v);
        if (!k.empty()) kv_[k] = v;
    }
    return true;
}

std::optional<std::string> Config::get_str(const std::string& key) const {
    auto it = kv_.find(key);
    if (it == kv_.end()) return std::nullopt;
    return it->second;
}

std::optional<int> Config::get_int(const std::string& key) const {
    auto s = get_str(key);
    if (!s) return std::nullopt;
    try {
        return std::stoi(*s);
    } catch (...) {
        return std::nullopt;
    }
}

void Config::set(const std::string& key, const std::string& value) {
    kv_[key] = value;
}