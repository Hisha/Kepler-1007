#pragma once

// K1007-005 Phase 2/3: narrow read-only database query interface
// (approved plan §5, repository IMigrationConnection/ICatalogConnection
// pattern).
//
// The universe loader and startup checks are pure logic over IQuerySource so
// they are testable with a fake and no database (R-005-17). The ONLY
// production implementation is SdkQuerySource (sdk_query_source.hpp), which
// adapts the installed HishaFramework IConnection. The server issues SELECT
// statements exclusively; this interface exposes no write, transaction, or
// DDL operations at all (R-005-05/R-005-10).

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace kepler::server {

// One result-cell value. Mirrors the subset of SQL types the loader reads:
// SQL NULL, integers, doubles, and text (binary-collated text is normalized
// to UTF-8 bytes by the SDK adapter, db_cell.hpp pattern).
struct QueryValue final {
    enum class Kind { Null, Integer, Double, Text };
    Kind kind{Kind::Null};
    std::int64_t integer{0};
    double number{0.0};
    std::string text;

    [[nodiscard]] bool is_null() const noexcept { return kind == Kind::Null; }
};

using QueryRow = std::vector<QueryValue>;

class IQuerySource {
public:
    virtual ~IQuerySource() = default;

    // Executes one read-only statement and fully consumes the result set.
    // On failure returns false and sets error_out to a safe diagnostic (no
    // credentials). Never throws.
    virtual bool query(std::string_view sql, std::vector<QueryRow>& rows_out,
                       std::string& error_out) noexcept = 0;
};

// Value accessors used by the loader/startup checks. All reject type
// mismatches (fail closed; no implicit conversions).
inline bool query_value_as_int64(const QueryValue& value, std::int64_t& out) {
    if (value.kind == QueryValue::Kind::Integer) {
        out = value.integer;
        return true;
    }
    return false;
}

inline bool query_value_as_double(const QueryValue& value, double& out) {
    if (value.kind == QueryValue::Kind::Double) {
        out = value.number;
        return true;
    }
    // MariaDB DOUBLE columns may arrive as integers for integral values;
    // accept an exact integer widening, nothing else.
    if (value.kind == QueryValue::Kind::Integer) {
        out = static_cast<double>(value.integer);
        return true;
    }
    return false;
}

inline bool query_value_as_text(const QueryValue& value, std::string& out) {
    if (value.kind == QueryValue::Kind::Text) {
        out = value.text;
        return true;
    }
    return false;
}

} // namespace kepler::server
