#pragma once

// Strict, budgeted JSON reader shared by the certificate (cert_json.cpp) and bundle
// (nominal.cpp) parsers.

#include "types.hpp"

#include <cctype>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace kagero::proof::json_detail {

struct JsonValue;
using JsonArray = std::vector<JsonValue>;
// std::pair<std::string, JsonValue> would instantiate std::pair with an incomplete type
// (ill-formed; rejected by libstdc++). std::vector of an incomplete type is allowed (C++17).
struct JsonMember;
using JsonObject = std::vector<JsonMember>;

struct JsonValue {
    using Storage = std::variant<std::nullptr_t, bool, int64_t, uint64_t, double, std::string, JsonArray, JsonObject>;
    Storage data;

    bool is_null() const { return std::holds_alternative<std::nullptr_t>(data); }
    bool is_bool() const { return std::holds_alternative<bool>(data); }
    bool is_str() const { return std::holds_alternative<std::string>(data); }
    bool is_arr() const { return std::holds_alternative<JsonArray>(data); }
    bool is_obj() const { return std::holds_alternative<JsonObject>(data); }

    std::optional<uint64_t> as_u64() const {
        if (auto p = std::get_if<uint64_t>(&data)) return *p;
        if (auto p = std::get_if<int64_t>(&data)) {
            if (*p >= 0) return static_cast<uint64_t>(*p);
        }
        return std::nullopt;
    }

    std::optional<uint32_t> as_u32() const {
        auto u = as_u64();
        if (!u.has_value() || *u > std::numeric_limits<uint32_t>::max()) return std::nullopt;
        return static_cast<uint32_t>(*u);
    }
};

struct JsonMember {
    std::string first;
    JsonValue second;
    JsonMember(std::string k, JsonValue v) : first(std::move(k)), second(std::move(v)) {}
};

class JsonParser {
public:
    JsonParser(const std::string& src, const VerifyBudget& budget)
        : s_(src),
          budget_(budget),
          start_tp_(std::chrono::steady_clock::now()),
          est_bytes_(src.size()) {}

    VerificationFailureKind failure_kind() const { return fail_kind_; }

    bool parse(JsonValue& out, std::string& err) {
        if (!check_budget(0, err)) return false;
        skip_ws();
        if (!parse_value(out, 0, err)) return false;
        skip_ws();
        if (pos_ != s_.size()) {
            err = "trailing characters after JSON root";
            return false;
        }
        return true;
    }

private:
    static constexpr int MAX_DEPTH = 64;
    const std::string& s_;
    const VerifyBudget& budget_;
    std::chrono::steady_clock::time_point start_tp_;
    uint64_t est_bytes_ = 0;
    uint64_t value_count_ = 0;
    VerificationFailureKind fail_kind_ = VerificationFailureKind::MALFORMED_HEADER_OR_SFEN;
    size_t pos_ = 0;

    bool check_budget(uint64_t add_bytes, std::string& err) {
        est_bytes_ += add_bytes;
        if (est_bytes_ > budget_.max_verify_bytes) {
            fail_kind_ = VerificationFailureKind::VERIFY_MEMORY_LIMIT;
            err = "JSON input/AST exceeds max_verify_bytes";
            return false;
        }
        if (budget_.external_stop && budget_.external_stop->load(std::memory_order_relaxed)) {
            fail_kind_ = VerificationFailureKind::VERIFY_EXTERNAL_STOP;
            err = "external_stop triggered during JSON parsing";
            return false;
        }
        if (budget_.force_deadline_expired) {
            fail_kind_ = VerificationFailureKind::VERIFY_TIME_LIMIT;
            err = "verification deadline expired during JSON parsing";
            return false;
        }
        if (budget_.max_time_ms > 0.0 && (value_count_ & 1023u) == 0u) {
            auto now = std::chrono::steady_clock::now();
            double elapsed_ms = std::chrono::duration<double, std::milli>(now - start_tp_).count();
            if (elapsed_ms > budget_.max_time_ms) {
                fail_kind_ = VerificationFailureKind::VERIFY_TIME_LIMIT;
                err = "max_time_ms exceeded during JSON parsing";
                return false;
            }
        }
        return true;
    }

    void skip_ws() {
        while (pos_ < s_.size()) {
            unsigned char c = static_cast<unsigned char>(s_[pos_]);
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') ++pos_;
            else break;
        }
    }

    bool parse_value(JsonValue& out, int depth, std::string& err) {
        ++value_count_;
        if (!check_budget(sizeof(JsonValue), err)) return false;
        if (depth > MAX_DEPTH) {
            err = "JSON nesting depth exceeded";
            return false;
        }
        skip_ws();
        if (pos_ >= s_.size()) {
            err = "unexpected end of JSON";
            return false;
        }
        char c = s_[pos_];
        if (c == '{') return parse_object(out, depth, err);
        if (c == '[') return parse_array(out, depth, err);
        if (c == '"') {
            std::string str;
            if (!parse_string(str, err)) return false;
            out.data = std::move(str);
            return true;
        }
        if (c == 't') return parse_literal("true", true, out, err);
        if (c == 'f') return parse_literal("false", false, out, err);
        if (c == 'n') {
            if (s_.compare(pos_, 4, "null") == 0) {
                pos_ += 4;
                out.data = nullptr;
                return true;
            }
            err = "invalid literal";
            return false;
        }
        if (c == '-' || (c >= '0' && c <= '9')) return parse_number(out, err);
        err = "unexpected character in JSON";
        return false;
    }

    bool parse_literal(const char* lit, bool val, JsonValue& out, std::string& err) {
        size_t len = (val ? 4u : 5u);
        if (s_.compare(pos_, len, lit) == 0) {
            pos_ += len;
            out.data = val;
            return true;
        }
        err = "invalid boolean literal";
        return false;
    }

    bool parse_string(std::string& out, std::string& err) {
        if (pos_ >= s_.size() || s_[pos_] != '"') {
            err = "expected '\"'";
            return false;
        }
        ++pos_;
        out.clear();
        while (pos_ < s_.size()) {
            char c = s_[pos_++];
            if (c == '"') return true;
            if (static_cast<unsigned char>(c) < 0x20) {
                err = "unescaped control character in JSON string";
                return false;
            }
            if (c == '\\') {
                if (pos_ >= s_.size()) {
                    err = "unterminated escape in JSON string";
                    return false;
                }
                char e = s_[pos_++];
                switch (e) {
                    case '"':  out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/':  out.push_back('/'); break;
                    case 'b':  out.push_back('\b'); break;
                    case 'f':  out.push_back('\f'); break;
                    case 'n':  out.push_back('\n'); break;
                    case 'r':  out.push_back('\r'); break;
                    case 't':  out.push_back('\t'); break;
                    case 'u': {
                        if (pos_ + 4 > s_.size()) {
                            err = "incomplete \\u escape";
                            return false;
                        }
                        uint32_t cp = 0;
                        for (int i = 0; i < 4; ++i) {
                            char h = s_[pos_++];
                            cp <<= 4;
                            if (h >= '0' && h <= '9') cp |= static_cast<uint32_t>(h - '0');
                            else if (h >= 'a' && h <= 'f') cp |= static_cast<uint32_t>(10 + h - 'a');
                            else if (h >= 'A' && h <= 'F') cp |= static_cast<uint32_t>(10 + h - 'A');
                            else {
                                err = "invalid hex in \\u escape";
                                return false;
                            }
                        }
                        if (cp <= 0x7F) {
                            out.push_back(static_cast<char>(cp));
                        } else if (cp <= 0x7FF) {
                            out.push_back(static_cast<char>(0xC0 | ((cp >> 6) & 0x1F)));
                            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                        } else {
                            out.push_back(static_cast<char>(0xE0 | ((cp >> 12) & 0x0F)));
                            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                        }
                        break;
                    }
                    default:
                        err = "invalid escape in JSON string";
                        return false;
                }
            } else {
                out.push_back(c);
            }
        }
        err = "unterminated JSON string";
        return false;
    }

    bool parse_number(JsonValue& out, std::string& err) {
        size_t start = pos_;
        bool neg = false;
        if (s_[pos_] == '-') {
            neg = true;
            ++pos_;
            if (pos_ >= s_.size()) {
                err = "invalid number";
                return false;
            }
        }
        if (s_[pos_] == '0') {
            ++pos_;
            if (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') {
                err = "leading zero in JSON number";
                return false;
            }
        } else if (s_[pos_] >= '1' && s_[pos_] <= '9') {
            while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
        } else {
            err = "invalid number";
            return false;
        }
        bool is_float = false;
        if (pos_ < s_.size() && s_[pos_] == '.') {
            is_float = true;
            ++pos_;
            if (pos_ >= s_.size() || s_[pos_] < '0' || s_[pos_] > '9') {
                err = "invalid fraction in JSON number";
                return false;
            }
            while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
        }
        if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
            is_float = true;
            ++pos_;
            if (pos_ < s_.size() && (s_[pos_] == '+' || s_[pos_] == '-')) ++pos_;
            if (pos_ >= s_.size() || s_[pos_] < '0' || s_[pos_] > '9') {
                err = "invalid exponent in JSON number";
                return false;
            }
            while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
        }
        if (is_float) {
            out.data = 0.0; // floats are rejected by integer field checks anyway
            return true;
        }
        if (neg) {
            int64_t v = 0;
            auto [ptr, ec] = std::from_chars(s_.data() + start, s_.data() + pos_, v);
            if (ec != std::errc() || ptr != s_.data() + pos_) {
                err = "int64 overflow in JSON number";
                return false;
            }
            out.data = v;
            return true;
        }
        uint64_t v = 0;
        auto [ptr, ec] = std::from_chars(s_.data() + start, s_.data() + pos_, v);
        if (ec != std::errc() || ptr != s_.data() + pos_) {
            err = "uint64 overflow in JSON number";
            return false;
        }
        out.data = v;
        return true;
    }

    bool parse_array(JsonValue& out, int depth, std::string& err) {
        ++pos_; // '['
        JsonArray arr;
        skip_ws();
        if (pos_ < s_.size() && s_[pos_] == ']') {
            ++pos_;
            out.data = std::move(arr);
            return true;
        }
        while (true) {
            JsonValue elem;
            if (!parse_value(elem, depth + 1, err)) return false;
            arr.push_back(std::move(elem));
            skip_ws();
            if (pos_ >= s_.size()) {
                err = "unterminated JSON array";
                return false;
            }
            if (s_[pos_] == ']') {
                ++pos_;
                out.data = std::move(arr);
                return true;
            }
            if (s_[pos_] != ',') {
                err = "expected ',' or ']' in JSON array";
                return false;
            }
            ++pos_;
        }
    }

    bool parse_object(JsonValue& out, int depth, std::string& err) {
        ++pos_; // '{'
        JsonObject obj;
        skip_ws();
        if (pos_ < s_.size() && s_[pos_] == '}') {
            ++pos_;
            out.data = std::move(obj);
            return true;
        }
        while (true) {
            skip_ws();
            std::string key;
            if (!parse_string(key, err)) return false;
            for (const auto& kv : obj) {
                if (kv.first == key) {
                    err = "duplicate key in JSON object";
                    return false;
                }
            }
            skip_ws();
            if (pos_ >= s_.size() || s_[pos_] != ':') {
                err = "expected ':' in JSON object";
                return false;
            }
            ++pos_;
            JsonValue val;
            if (!parse_value(val, depth + 1, err)) return false;
            obj.emplace_back(std::move(key), std::move(val));
            skip_ws();
            if (pos_ >= s_.size()) {
                err = "unterminated JSON object";
                return false;
            }
            if (s_[pos_] == '}') {
                ++pos_;
                out.data = std::move(obj);
                return true;
            }
            if (s_[pos_] != ',') {
                err = "expected ',' or '}' in JSON object";
                return false;
            }
            ++pos_;
        }
    }
};

inline const JsonValue* find_field(const JsonObject& obj, const char* key) {
    for (const auto& kv : obj) {
        if (kv.first == key) return &kv.second;
    }
    return nullptr;
}

} // namespace kagero::proof::json_detail
