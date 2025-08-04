// Minimal vendored nlohmann/json subset for building stubs
// Source: https://github.com/nlohmann/json (MIT License)
// NOTE: This is a tiny compatibility shim that supports only the API used by ApiServer.cpp.
// Replace with the official single-header for production.

#ifndef NLOHMANN_JSON_MIN_STUB_HPP
#define NLOHMANN_JSON_MIN_STUB_HPP

#include <string>
#include <map>
#include <vector>
#include <variant>
#include <initializer_list>
#include <sstream>

namespace nlohmann {

class json {
public:
    using object_t = std::map<std::string, json>;
    using array_t  = std::vector<json>;
    using string_t = std::string;
    using boolean_t = bool;
    using number_integer_t = long long;
    using number_unsigned_t = unsigned long long;
    using number_float_t = double;
    using value_t = std::variant<std::nullptr_t, boolean_t, number_integer_t, number_unsigned_t, number_float_t, string_t, array_t, object_t>;

    json() : data_(nullptr) {}
    json(std::nullptr_t) : data_(nullptr) {}
    json(boolean_t b) : data_(b) {}
    json(int v) : data_(static_cast<number_integer_t>(v)) {}
    json(long long v) : data_(static_cast<number_integer_t>(v)) {}
    json(unsigned long long v) : data_(static_cast<number_unsigned_t>(v)) {}
    json(double v) : data_(v) {}
    json(const char* s) : data_(string_t(s)) {}
    json(const string_t& s) : data_(s) {}
    json(const array_t& a) : data_(a) {}
    json(const object_t& o) : data_(o) {}

    static json array() { return json(array_t{}); }
    static json object() { return json(object_t{}); }

    // object access
    json& operator[](const std::string& key) {
        if (!std::holds_alternative<object_t>(data_)) data_ = object_t{};
        return std::get<object_t>(data_)[key];
    }
    const json& operator[](const std::string& key) const {
        static json nulljson;
        if (!std::holds_alternative<object_t>(data_)) return nulljson;
        auto& o = std::get<object_t>(data_);
        auto it = o.find(key);
        if (it == o.end()) return nulljson;
        return it->second;
    }

    // array ops
    void push_back(const json& v) {
        if (!std::holds_alternative<array_t>(data_)) data_ = array_t{};
        std::get<array_t>(data_).push_back(v);
    }

    std::string dump(int indent = -1) const {
        std::ostringstream oss;
        dump_impl(oss, *this, indent, 0);
        return oss.str();
    }

private:
    static void indent(std::ostringstream& oss, int n) {
        for (int i = 0; i < n; ++i) oss << ' ';
    }

    static void dump_impl(std::ostringstream& oss, const json& j, int indent_step, int current_indent) {
        if (std::holds_alternative<std::nullptr_t>(j.data_)) {
            oss << "null";
        } else if (std::holds_alternative<boolean_t>(j.data_)) {
            oss << (std::get<boolean_t>(j.data_) ? "true" : "false");
        } else if (std::holds_alternative<number_integer_t>(j.data_)) {
            oss << std::get<number_integer_t>(j.data_);
        } else if (std::holds_alternative<number_unsigned_t>(j.data_)) {
            oss << std::get<number_unsigned_t>(j.data_);
        } else if (std::holds_alternative<number_float_t>(j.data_)) {
            oss << std::get<number_float_t>(j.data_);
        } else if (std::holds_alternative<string_t>(j.data_)) {
            oss << '"' << escape(std::get<string_t>(j.data_)) << '"';
        } else if (std::holds_alternative<array_t>(j.data_)) {
            const auto& a = std::get<array_t>(j.data_);
            oss << '[';
            if (!a.empty()) {
                if (indent_step > 0) oss << '\n';
                for (size_t i = 0; i < a.size(); ++i) {
                    if (indent_step > 0) indent(oss, current_indent + indent_step);
                    dump_impl(oss, a[i], indent_step, current_indent + indent_step);
                    if (i + 1 < a.size()) oss << ',';
                    if (indent_step > 0) oss << '\n';
                }
                if (indent_step > 0) indent(oss, current_indent);
            }
            oss << ']';
        } else if (std::holds_alternative<object_t>(j.data_)) {
            const auto& o = std::get<object_t>(j.data_);
            oss << '{';
            if (!o.empty()) {
                if (indent_step > 0) oss << '\n';
                size_t i = 0;
                for (const auto& kv : o) {
                    if (indent_step > 0) indent(oss, current_indent + indent_step);
                    oss << '"' << escape(kv.first) << '"';
                    oss << ':';
                    if (indent_step > 0) oss << ' ';
                    dump_impl(oss, kv.second, indent_step, current_indent + indent_step);
                    if (++i < o.size()) oss << ',';
                    if (indent_step > 0) oss << '\n';
                }
                if (indent_step > 0) indent(oss, current_indent);
            }
            oss << '}';
        }
    }

    static std::string escape(const std::string& s) {
        std::string out;
        out.reserve(s.size() + 2);
        for (char c : s) {
            switch (c) {
                case '"': out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\n': out += "\\n"; break;
                case '\r': out += "\\r"; break;
                case '\t': out += "\\t"; break;
                default: out += c; break;
            }
        }
        return out;
    }

    value_t data_;
};

} // namespace nlohmann

#endif // NLOHMANN_JSON_MIN_STUB_HPP