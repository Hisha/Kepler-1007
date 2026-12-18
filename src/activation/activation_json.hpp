#pragma once

// K1007-012 Phase 2: minimal strict JSON reader for the fixed-schema
// activation artifacts (the approved decisions file and the Phase 1 review
// manifest). Deliberately tiny and fail-closed:
//
//   - no dependencies beyond the standard library (the installed SDK ships
//     no JSON support and no JSON library exists in the repository);
//   - strict JSON: whitespace-limited, no comments, no trailing content, no
//     NaN/Infinity, no raw control characters in strings, no duplicate
//     object keys, bounded nesting depth;
//   - \u escapes decode BMP code points to UTF-8; lone/surrogate escapes
//     that do not form a valid pair are refused (the repo's own writers
//     never emit them — their presence signals a foreign/tampered file);
//   - every parse failure returns false with a bounded, position-carrying
//     diagnostic (no exceptions, no unbounded output).
//
// Schema extraction (exact key sets, required fields, type checks) lives in
// activation_engine.hpp so both the CLI vehicle and the offline tests share
// one fail-closed path.

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace kepler::activation {

enum class JsonKind { Null, Bool, Number, String, Array, Object };

struct JsonValue {
    JsonKind kind{JsonKind::Null};
    bool boolean{false};
    double number{0.0};
    std::int64_t integer{0}; // valid when kind == Number && is_integer
    bool is_integer{false};
    std::string string; // valid when kind == String
    std::vector<JsonValue> array;   // valid when kind == Array
    std::vector<std::pair<std::string, JsonValue>> object; // insertion order

    // Linear lookup (documents are small; candidate objects have <= 9 keys).
    const JsonValue* find(std::string_view key) const;
};

std::string_view to_string(JsonKind kind);

// Parses exactly one JSON document. On failure returns false and fills
// `error_out` with a bounded diagnostic including the byte offset.
bool parse_json(std::string_view text, JsonValue& out, std::string& error_out);

// ── Schema helpers (fail-closed; all return false + error on violation) ────

// The object must carry EXACTLY the listed keys (no more, no fewer).
bool check_exact_keys(const JsonValue& object,
                      const std::vector<std::string>& expected,
                      std::string_view context, std::string& error_out);

bool require_string(const JsonValue& object, std::string_view key,
                    std::string& out, std::string_view context,
                    std::string& error_out);

bool require_nonempty_string(const JsonValue& object, std::string_view key,
                             std::string& out, std::string_view context,
                             std::string& error_out);

bool require_bool(const JsonValue& object, std::string_view key, bool& out,
                  std::string_view context, std::string& error_out);

// Requires a JSON number that is integral and fits int64.
bool require_int(const JsonValue& object, std::string_view key,
                 std::int64_t& out, std::string_view context,
                 std::string& error_out);

const JsonValue* require_member(const JsonValue& object, std::string_view key,
                                std::string_view context,
                                std::string& error_out);

bool require_string_array(const JsonValue& object, std::string_view key,
                          std::vector<std::string>& out,
                          std::string_view context, std::string& error_out);

// Lowercase-hex validator for the 64-char sha256 identities.
bool is_sha256_hex(std::string_view text);

} // namespace kepler::activation
