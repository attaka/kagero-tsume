// Phase 2 trial implementation (DS-01): minimal strict JSON reader/writer.
// Design goals: deterministic parsing, duplicate-key rejection, exact integer
// extraction, depth/size limits.  No external dependency.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace kagero::proof::json {

struct Value {
    enum class Type { Null, Bool, Number, String, Array, Object };

    Type type = Type::Null;
    bool boolean = false;
    std::string text; // string contents, or raw number token
    std::vector<Value> array;
    std::vector<std::pair<std::string, Value>> object;

    bool is(Type t) const { return type == t; }
    const Value* find(const std::string& key) const;
    // Exact non-negative integer extraction (no sign, no fraction/exponent).
    bool as_u64(uint64_t& out) const;
};

struct ParseError {
    std::size_t offset = 0;
    std::string message;
};

bool parse(const std::string& input, Value& out, ParseError& err);
void write(const Value& value, std::string& out);

} // namespace kagero::proof::json
