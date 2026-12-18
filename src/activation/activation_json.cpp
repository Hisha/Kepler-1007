// K1007-012 Phase 2: strict JSON reader implementation (activation_json.hpp).

#include "activation/activation_json.hpp"

#include <cerrno>
#include <cstdlib>
#include <cstring>

namespace kepler::activation {
namespace {

constexpr std::size_t kMaxDepth = 64;

bool is_ws(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

bool is_digit(char c) { return c >= '0' && c <= '9'; }

bool hex_value(char c, unsigned& out) {
    if (c >= '0' && c <= '9') {
        out = static_cast<unsigned>(c - '0');
        return true;
    }
    if (c >= 'a' && c <= 'f') {
        out = static_cast<unsigned>(c - 'a' + 10);
        return true;
    }
    if (c >= 'A' && c <= 'F') {
        out = static_cast<unsigned>(c - 'A' + 10);
        return true;
    }
    return false;
}

void append_utf8(unsigned code_point, std::string& out) {
    if (code_point < 0x80U) {
        out += static_cast<char>(code_point);
    } else if (code_point < 0x800U) {
        out += static_cast<char>(0xC0U | (code_point >> 6));
        out += static_cast<char>(0x80U | (code_point & 0x3FU));
    } else if (code_point < 0x10000U) {
        out += static_cast<char>(0xE0U | (code_point >> 12));
        out += static_cast<char>(0x80U | ((code_point >> 6) & 0x3FU));
        out += static_cast<char>(0x80U | (code_point & 0x3FU));
    } else {
        out += static_cast<char>(0xF0U | (code_point >> 18));
        out += static_cast<char>(0x80U | ((code_point >> 12) & 0x3FU));
        out += static_cast<char>(0x80U | ((code_point >> 6) & 0x3FU));
        out += static_cast<char>(0x80U | (code_point & 0x3FU));
    }
}

class Parser {
public:
    Parser(std::string_view text, std::string& error_out)
        : text_(text), error_out_(error_out) {}

    bool run(JsonValue& out) {
        skip_ws();
        if (!parse_value(out, 0)) {
            return false;
        }
        skip_ws();
        if (pos_ != text_.size()) {
            return error("trailing content after the JSON document");
        }
        return true;
    }

private:
    bool error(std::string_view message) {
        error_out_ = "parse error at offset " + std::to_string(pos_) + ": ";
        error_out_ += message;
        return false;
    }

    void skip_ws() {
        while (pos_ < text_.size() && is_ws(text_[pos_])) {
            ++pos_;
        }
    }

    bool at_end() const { return pos_ >= text_.size(); }

    char peek() const { return text_[pos_]; }

    bool parse_value(JsonValue& out, std::size_t depth) {
        if (depth > kMaxDepth) {
            return error("nesting depth limit exceeded");
        }
        if (at_end()) {
            return error("unexpected end of document");
        }
        const char c = peek();
        if (c == '{') {
            return parse_object(out, depth);
        }
        if (c == '[') {
            return parse_array(out, depth);
        }
        if (c == '"') {
            out.kind = JsonKind::String;
            return parse_string(out.string);
        }
        if (c == 't') {
            return parse_literal(out, "true", [](JsonValue& v) {
                v.kind = JsonKind::Bool;
                v.boolean = true;
            });
        }
        if (c == 'f') {
            return parse_literal(out, "false", [](JsonValue& v) {
                v.kind = JsonKind::Bool;
                v.boolean = false;
            });
        }
        if (c == 'n') {
            return parse_literal(out, "null", [](JsonValue& v) {
                v.kind = JsonKind::Null;
            });
        }
        if (c == '-' || is_digit(c)) {
            return parse_number(out);
        }
        return error("unexpected character");
    }

    template <typename Fn>
    bool parse_literal(JsonValue& out, std::string_view literal, Fn finish) {
        if (text_.compare(pos_, literal.size(), literal) != 0) {
            return error("invalid literal");
        }
        pos_ += literal.size();
        finish(out);
        return true;
    }

    bool parse_string(std::string& out) {
        // pos_ points at the opening quote.
        ++pos_;
        out.clear();
        while (true) {
            if (at_end()) {
                return error("unterminated string");
            }
            const char c = text_[pos_];
            if (c == '"') {
                ++pos_;
                return true;
            }
            if (c == '\\') {
                ++pos_;
                if (at_end()) {
                    return error("unterminated escape");
                }
                const char esc = text_[pos_++];
                switch (esc) {
                case '"':
                    out += '"';
                    break;
                case '\\':
                    out += '\\';
                    break;
                case '/':
                    out += '/';
                    break;
                case 'b':
                    out += '\b';
                    break;
                case 'f':
                    out += '\f';
                    break;
                case 'n':
                    out += '\n';
                    break;
                case 'r':
                    out += '\r';
                    break;
                case 't':
                    out += '\t';
                    break;
                case 'u': {
                    unsigned code = 0;
                    for (int i = 0; i < 4; ++i) {
                        if (at_end()) {
                            return error("truncated \\u escape");
                        }
                        unsigned digit = 0;
                        if (!hex_value(text_[pos_], digit)) {
                            return error("invalid \\u escape");
                        }
                        code = code * 16U + digit;
                        ++pos_;
                    }
                    if (code >= 0xD800U && code <= 0xDBFFU) {
                        // High surrogate: a matching low escape must follow.
                        if (text_.compare(pos_, 2, "\\u") != 0) {
                            return error("lone high surrogate escape");
                        }
                        pos_ += 2;
                        unsigned low = 0;
                        for (int i = 0; i < 4; ++i) {
                            if (at_end()) {
                                return error("truncated surrogate escape");
                            }
                            unsigned digit = 0;
                            if (!hex_value(text_[pos_], digit)) {
                                return error("invalid surrogate escape");
                            }
                            low = low * 16U + digit;
                            ++pos_;
                        }
                        if (low < 0xDC00U || low > 0xDFFFU) {
                            return error("invalid low surrogate escape");
                        }
                        const unsigned combined =
                            0x10000U + ((code - 0xD800U) << 10) +
                            (low - 0xDC00U);
                        append_utf8(combined, out);
                    } else if (code >= 0xDC00U && code <= 0xDFFFU) {
                        return error("lone low surrogate escape");
                    } else {
                        append_utf8(code, out);
                    }
                    break;
                }
                default:
                    return error("invalid escape character");
                }
                continue;
            }
            if (static_cast<unsigned char>(c) < 0x20U) {
                return error("raw control character in string");
            }
            out += c;
            ++pos_;
        }
    }

    bool parse_number(JsonValue& out) {
        const std::size_t start = pos_;
        if (!at_end() && peek() == '-') {
            ++pos_;
        }
        // Integer part: zero or [1-9][0-9]*
        if (at_end()) {
            return error("truncated number");
        }
        if (peek() == '0') {
            ++pos_;
        } else if (is_digit(peek())) {
            while (!at_end() && is_digit(peek())) {
                ++pos_;
            }
        } else {
            return error("invalid number");
        }
        bool fractional = false;
        bool exponential = false;
        if (!at_end() && peek() == '.') {
            fractional = true;
            ++pos_;
            if (at_end() || !is_digit(peek())) {
                return error("invalid fraction");
            }
            while (!at_end() && is_digit(peek())) {
                ++pos_;
            }
        }
        if (!at_end() && (peek() == 'e' || peek() == 'E')) {
            exponential = true;
            ++pos_;
            if (!at_end() && (peek() == '+' || peek() == '-')) {
                ++pos_;
            }
            if (at_end() || !is_digit(peek())) {
                return error("invalid exponent");
            }
            while (!at_end() && is_digit(peek())) {
                ++pos_;
            }
        }
        const std::string_view token = text_.substr(start, pos_ - start);
        errno = 0;
        char* end = nullptr;
        const double value = std::strtod(token.data(), &end);
        if (end != token.data() + token.size() || errno == ERANGE) {
            return error("number out of range");
        }
        out.kind = JsonKind::Number;
        out.number = value;
        out.is_integer = false;
        out.integer = 0;
        if (!fractional && !exponential) {
            errno = 0;
            const long long integral = std::strtoll(token.data(), &end, 10);
            if (end == token.data() + token.size() && errno != ERANGE &&
                integral >= -9223372036854775803LL &&
                integral <= 9223372036854775807LL) {
                out.is_integer = true;
                out.integer = static_cast<std::int64_t>(integral);
            }
        }
        return true;
    }

    bool parse_array(JsonValue& out, std::size_t depth) {
        ++pos_; // '['
        out.kind = JsonKind::Array;
        out.array.clear();
        skip_ws();
        if (!at_end() && peek() == ']') {
            ++pos_;
            return true;
        }
        while (true) {
            skip_ws();
            JsonValue element;
            if (!parse_value(element, depth + 1)) {
                return false;
            }
            out.array.push_back(std::move(element));
            skip_ws();
            if (at_end()) {
                return error("unterminated array");
            }
            if (peek() == ',') {
                ++pos_;
                continue;
            }
            if (peek() == ']') {
                ++pos_;
                return true;
            }
            return error("expected ',' or ']' in array");
        }
    }

    bool parse_object(JsonValue& out, std::size_t depth) {
        ++pos_; // '{'
        out.kind = JsonKind::Object;
        out.object.clear();
        skip_ws();
        if (!at_end() && peek() == '}') {
            ++pos_;
            return true;
        }
        while (true) {
            skip_ws();
            if (at_end() || peek() != '"') {
                return error("expected string key in object");
            }
            std::string key;
            if (!parse_string(key)) {
                return false;
            }
            for (const auto& existing : out.object) {
                if (existing.first == key) {
                    return error("duplicate object key '" + key + "'");
                }
            }
            skip_ws();
            if (at_end() || peek() != ':') {
                return error("expected ':' after object key");
            }
            ++pos_;
            skip_ws();
            JsonValue value;
            if (!parse_value(value, depth + 1)) {
                return false;
            }
            out.object.emplace_back(std::move(key), std::move(value));
            skip_ws();
            if (at_end()) {
                return error("unterminated object");
            }
            if (peek() == ',') {
                ++pos_;
                continue;
            }
            if (peek() == '}') {
                ++pos_;
                return true;
            }
            return error("expected ',' or '}' in object");
        }
    }

    std::string_view text_;
    std::string& error_out_;
    std::size_t pos_{0};
};

} // namespace

const JsonValue* JsonValue::find(std::string_view key) const {
    for (const auto& member : object) {
        if (member.first == key) {
            return &member.second;
        }
    }
    return nullptr;
}

std::string_view to_string(JsonKind kind) {
    switch (kind) {
    case JsonKind::Null:
        return "null";
    case JsonKind::Bool:
        return "bool";
    case JsonKind::Number:
        return "number";
    case JsonKind::String:
        return "string";
    case JsonKind::Array:
        return "array";
    case JsonKind::Object:
        return "object";
    }
    return "unknown";
}

bool parse_json(std::string_view text, JsonValue& out, std::string& error_out) {
    out = JsonValue{};
    error_out.clear();
    Parser parser(text, error_out);
    return parser.run(out);
}

bool check_exact_keys(const JsonValue& object,
                      const std::vector<std::string>& expected,
                      std::string_view context, std::string& error_out) {
    if (object.kind != JsonKind::Object) {
        error_out = std::string(context) + ": expected an object, got " +
                    std::string(to_string(object.kind));
        return false;
    }
    if (object.object.size() != expected.size()) {
        error_out = std::string(context) + ": expected exactly " +
                    std::to_string(expected.size()) + " keys, got " +
                    std::to_string(object.object.size());
        return false;
    }
    for (const std::string& key : expected) {
        if (object.find(key) == nullptr) {
            error_out = std::string(context) + ": missing required key '" +
                        key + "'";
            return false;
        }
    }
    for (const auto& member : object.object) {
        bool known = false;
        for (const std::string& key : expected) {
            if (member.first == key) {
                known = true;
                break;
            }
        }
        if (!known) {
            error_out = std::string(context) + ": unexpected key '" +
                        member.first + "'";
            return false;
        }
    }
    return true;
}

const JsonValue* require_member(const JsonValue& object, std::string_view key,
                                std::string_view context,
                                std::string& error_out) {
    const JsonValue* member = object.find(key);
    if (member == nullptr) {
        error_out = std::string(context) + ": missing required key '" +
                    std::string(key) + "'";
        return nullptr;
    }
    return member;
}

bool require_string(const JsonValue& object, std::string_view key,
                    std::string& out, std::string_view context,
                    std::string& error_out) {
    const JsonValue* member = require_member(object, key, context, error_out);
    if (member == nullptr) {
        return false;
    }
    if (member->kind != JsonKind::String) {
        error_out = std::string(context) + ": key '" + std::string(key) +
                    "' must be a string, got " +
                    std::string(to_string(member->kind));
        return false;
    }
    out = member->string;
    return true;
}

bool require_nonempty_string(const JsonValue& object, std::string_view key,
                             std::string& out, std::string_view context,
                             std::string& error_out) {
    if (!require_string(object, key, out, context, error_out)) {
        return false;
    }
    if (out.empty()) {
        error_out = std::string(context) + ": key '" + std::string(key) +
                    "' must not be empty";
        return false;
    }
    return true;
}

bool require_bool(const JsonValue& object, std::string_view key, bool& out,
                  std::string_view context, std::string& error_out) {
    const JsonValue* member = require_member(object, key, context, error_out);
    if (member == nullptr) {
        return false;
    }
    if (member->kind != JsonKind::Bool) {
        error_out = std::string(context) + ": key '" + std::string(key) +
                    "' must be a bool, got " +
                    std::string(to_string(member->kind));
        return false;
    }
    out = member->boolean;
    return true;
}

bool require_int(const JsonValue& object, std::string_view key,
                 std::int64_t& out, std::string_view context,
                 std::string& error_out) {
    const JsonValue* member = require_member(object, key, context, error_out);
    if (member == nullptr) {
        return false;
    }
    if (member->kind != JsonKind::Number || !member->is_integer) {
        error_out = std::string(context) + ": key '" + std::string(key) +
                    "' must be an integral number, got " +
                    std::string(to_string(member->kind));
        return false;
    }
    out = member->integer;
    return true;
}

bool require_string_array(const JsonValue& object, std::string_view key,
                          std::vector<std::string>& out,
                          std::string_view context, std::string& error_out) {
    const JsonValue* member = require_member(object, key, context, error_out);
    if (member == nullptr) {
        return false;
    }
    if (member->kind != JsonKind::Array) {
        error_out = std::string(context) + ": key '" + std::string(key) +
                    "' must be an array, got " +
                    std::string(to_string(member->kind));
        return false;
    }
    out.clear();
    out.reserve(member->array.size());
    for (std::size_t i = 0; i < member->array.size(); ++i) {
        const std::string context_item =
            std::string(context) + ": " + std::string(key) + "[" +
            std::to_string(i) + "]";
        if (member->array[i].kind != JsonKind::String) {
            error_out = context_item + ": must be a string, got " +
                        std::string(to_string(member->array[i].kind));
            return false;
        }
        out.push_back(member->array[i].string);
    }
    return true;
}

bool is_sha256_hex(std::string_view text) {
    if (text.size() != 64) {
        return false;
    }
    for (const char c : text) {
        const bool digit = c >= '0' && c <= '9';
        const bool lower = c >= 'a' && c <= 'f';
        if (!digit && !lower) {
            return false;
        }
    }
    return true;
}

} // namespace kepler::activation
