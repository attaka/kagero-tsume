#include "json.hpp"

#include "checked_arith.hpp"

#include <cstdio>

namespace kagero::proof::json {

namespace {

constexpr int kMaxDepth = 128;

struct Parser {
    const std::string& in;
    std::size_t pos = 0;
    ParseError* err;

    explicit Parser(const std::string& input, ParseError* e) : in(input), err(e) {}

    bool fail(const std::string& message) {
        err->offset = pos;
        err->message = message;
        return false;
    }

    void skip_ws() {
        while (pos < in.size()) {
            const char c = in[pos];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                ++pos;
            } else {
                break;
            }
        }
    }

    bool consume(char expected) {
        if (pos < in.size() && in[pos] == expected) {
            ++pos;
            return true;
        }
        return false;
    }

    bool parse_value(Value& out, int depth) {
        if (depth > kMaxDepth) return fail("max nesting depth exceeded");
        skip_ws();
        if (pos >= in.size()) return fail("unexpected end of input");
        const char c = in[pos];
        if (c == '{') return parse_object(out, depth + 1);
        if (c == '[') return parse_array(out, depth + 1);
        if (c == '"') {
            out.type = Value::Type::String;
            return parse_string(out.text);
        }
        if (c == 't') return parse_literal("true", out, Value::Type::Bool, true);
        if (c == 'f') return parse_literal("false", out, Value::Type::Bool, false);
        if (c == 'n') {
            if (in.compare(pos, 4, "null") != 0) return fail("invalid literal");
            pos += 4;
            out = Value{};
            out.type = Value::Type::Null;
            return true;
        }
        if (c == '-' || (c >= '0' && c <= '9')) return parse_number(out);
        return fail("unexpected character");
    }

    bool parse_literal(const char* lit, Value& out, Value::Type t, bool b) {
        const std::size_t n = std::char_traits<char>::length(lit);
        if (in.compare(pos, n, lit) != 0) return fail("invalid literal");
        pos += n;
        out = Value{};
        out.type = t;
        out.boolean = b;
        return true;
    }

    bool parse_number(Value& out) {
        const std::size_t start = pos;
        if (pos < in.size() && in[pos] == '-') ++pos;
        if (pos >= in.size()) return fail("truncated number");
        if (in[pos] == '0') {
            ++pos;
            if (pos < in.size() && in[pos] >= '0' && in[pos] <= '9') {
                return fail("leading zero in number");
            }
        } else if (in[pos] >= '1' && in[pos] <= '9') {
            while (pos < in.size() && in[pos] >= '0' && in[pos] <= '9') ++pos;
        } else {
            return fail("invalid number");
        }
        if (pos < in.size() && in[pos] == '.') {
            ++pos;
            if (pos >= in.size() || in[pos] < '0' || in[pos] > '9') {
                return fail("invalid fraction");
            }
            while (pos < in.size() && in[pos] >= '0' && in[pos] <= '9') ++pos;
        }
        if (pos < in.size() && (in[pos] == 'e' || in[pos] == 'E')) {
            ++pos;
            if (pos < in.size() && (in[pos] == '+' || in[pos] == '-')) ++pos;
            if (pos >= in.size() || in[pos] < '0' || in[pos] > '9') {
                return fail("invalid exponent");
            }
            while (pos < in.size() && in[pos] >= '0' && in[pos] <= '9') ++pos;
        }
        out = Value{};
        out.type = Value::Type::Number;
        out.text = in.substr(start, pos - start);
        return true;
    }

    static int hex_digit(char c) {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    }

    bool parse_hex4(uint32_t& out) {
        if (pos + 4 > in.size()) return fail("truncated \\u escape");
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) {
            const int d = hex_digit(in[pos + static_cast<std::size_t>(i)]);
            if (d < 0) return fail("invalid \\u escape");
            v = (v << 4) | static_cast<uint32_t>(d);
        }
        pos += 4;
        out = v;
        return true;
    }

    static void append_utf8(std::string& s, uint32_t cp) {
        if (cp <= 0x7F) {
            s.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            s.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            s.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            s.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            s.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            s.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            s.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    bool parse_string(std::string& out) {
        if (!consume('"')) return fail("expected string");
        out.clear();
        while (true) {
            if (pos >= in.size()) return fail("unterminated string");
            const unsigned char c = static_cast<unsigned char>(in[pos]);
            if (c == '"') {
                ++pos;
                return true;
            }
            if (c == '\\') {
                ++pos;
                if (pos >= in.size()) return fail("truncated escape");
                const char e = in[pos++];
                switch (e) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        uint32_t cp = 0;
                        if (!parse_hex4(cp)) return false;
                        if (cp >= 0xD800 && cp <= 0xDBFF) {
                            if (pos + 2 > in.size() || in[pos] != '\\' || in[pos + 1] != 'u') {
                                return fail("missing low surrogate");
                            }
                            pos += 2;
                            uint32_t low = 0;
                            if (!parse_hex4(low)) return false;
                            if (low < 0xDC00 || low > 0xDFFF) return fail("invalid low surrogate");
                            cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                        } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                            return fail("unexpected low surrogate");
                        }
                        append_utf8(out, cp);
                        break;
                    }
                    default:
                        return fail("invalid escape");
                }
                continue;
            }
            if (c < 0x20) return fail("control character in string");
            out.push_back(static_cast<char>(c));
            ++pos;
        }
    }

    bool parse_array(Value& out, int depth) {
        if (!consume('[')) return fail("expected array");
        out = Value{};
        out.type = Value::Type::Array;
        skip_ws();
        if (consume(']')) return true;
        while (true) {
            Value element;
            if (!parse_value(element, depth)) return false;
            out.array.push_back(std::move(element));
            skip_ws();
            if (consume(',')) continue;
            if (consume(']')) return true;
            return fail("expected ',' or ']'");
        }
    }

    bool parse_object(Value& out, int depth) {
        if (!consume('{')) return fail("expected object");
        out = Value{};
        out.type = Value::Type::Object;
        skip_ws();
        if (consume('}')) return true;
        while (true) {
            skip_ws();
            std::string key;
            if (!parse_string(key)) return false;
            for (const auto& kv : out.object) {
                if (kv.first == key) return fail("duplicate object key");
            }
            skip_ws();
            if (!consume(':')) return fail("expected ':'");
            Value element;
            if (!parse_value(element, depth)) return false;
            out.object.emplace_back(std::move(key), std::move(element));
            skip_ws();
            if (consume(',')) continue;
            if (consume('}')) return true;
            return fail("expected ',' or '}'");
        }
    }
};

void write_string(const std::string& s, std::string& out) {
    out.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(c));
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    out.push_back('"');
}

void write_value(const Value& v, std::string& out, int indent) {
    const std::string pad(static_cast<std::size_t>(indent * 2), ' ');
    const std::string pad_inner(static_cast<std::size_t>((indent + 1) * 2), ' ');
    switch (v.type) {
        case Value::Type::Null: out += "null"; break;
        case Value::Type::Bool: out += v.boolean ? "true" : "false"; break;
        case Value::Type::Number: out += v.text; break;
        case Value::Type::String: write_string(v.text, out); break;
        case Value::Type::Array: {
            if (v.array.empty()) {
                out += "[]";
                break;
            }
            out += "[\n";
            for (std::size_t i = 0; i < v.array.size(); ++i) {
                out += pad_inner;
                write_value(v.array[i], out, indent + 1);
                if (i + 1 != v.array.size()) out += ',';
                out += '\n';
            }
            out += pad;
            out += ']';
            break;
        }
        case Value::Type::Object: {
            if (v.object.empty()) {
                out += "{}";
                break;
            }
            out += "{\n";
            for (std::size_t i = 0; i < v.object.size(); ++i) {
                out += pad_inner;
                write_string(v.object[i].first, out);
                out += ": ";
                write_value(v.object[i].second, out, indent + 1);
                if (i + 1 != v.object.size()) out += ',';
                out += '\n';
            }
            out += pad;
            out += '}';
            break;
        }
    }
}

} // namespace

const Value* Value::find(const std::string& key) const {
    if (type != Type::Object) return nullptr;
    for (const auto& kv : object) {
        if (kv.first == key) return &kv.second;
    }
    return nullptr;
}

bool Value::as_u64(uint64_t& out) const {
    if (type != Type::Number || text.empty()) return false;
    const auto v = parse_u64_exact(text.data(), text.data() + text.size());
    if (!v.has_value()) return false;
    out = *v;
    return true;
}

bool parse(const std::string& input, Value& out, ParseError& err) {
    Parser p(input, &err);
    if (!p.parse_value(out, 0)) return false;
    p.skip_ws();
    if (p.pos != input.size()) {
        err.offset = p.pos;
        err.message = "trailing characters";
        return false;
    }
    return true;
}

void write(const Value& value, std::string& out) {
    write_value(value, out, 0);
}

} // namespace kagero::proof::json
