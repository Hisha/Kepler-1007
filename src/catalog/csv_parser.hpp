#pragma once

// K1007-004 Phase B: strict RFC 4180 CSV parsing and snapshot validation
// (assignment §5.1: fail closed on malformed responses; mapping §3).
//
// The parser implements RFC 4180 exactly: comma-separated fields, optional
// double-quoted fields with "" escapes, CRLF or LF record separators. Any
// deviation (stray quotes, trailing garbage after a closing quote, empty
// input) is a hard error — the archive response is either well-formed or
// the run fails closed.
//
// parse_snapshot_csv additionally enforces the snapshot contract:
//   - header matches the expected column list exactly (same order);
//   - row count equals the pre-count when one is supplied;
//   - every row has exactly one field per column;
//   - hostname and pl_name are non-empty (mandatory identity fields);
//   - pl_name is unique (the query's total order makes duplicates a
//     snapshot-consistency failure).

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace kepler::catalog {

struct CsvParseResult {
    bool ok{false};
    std::vector<std::vector<std::string>> records;
    std::string error;
};

// Parses RFC 4180 CSV text. Fails closed on any malformed construct.
CsvParseResult parse_csv_rfc4180(std::string_view text);

// Snapshot after validation. `columns` is the validated header; `rows` are
// the data rows aligned to `columns`.
struct Snapshot {
    std::vector<std::string> columns;
    std::vector<std::vector<std::string>> rows;
};

// Parses and validates a pscomppars snapshot CSV.
//   expected_columns: the pinned column list (tap_query.hpp);
//   expected_row_count: >= 0 to enforce exact equality with the pre-count,
//                       < 0 to skip the row-count check;
//   snapshot: receives the validated header + rows.
// Returns false with `error_out` (row/column context, no raw response dump)
// on any contract violation.
bool parse_snapshot_csv(std::string_view text,
                        const std::vector<std::string_view>& expected_columns,
                        long long expected_row_count, Snapshot& snapshot,
                        std::string& error_out);

// Index of `name` in a validated snapshot column list; -1 when absent.
// Used by the selection/normalization layers instead of positional magic.
int column_index(const Snapshot& snapshot, std::string_view name);

// Value of column `name` in `row`, or empty string when the column is
// absent (callers must have validated the header first).
std::string column_value(const Snapshot& snapshot, const std::vector<std::string>& row,
                         std::string_view name);

} // namespace kepler::catalog
