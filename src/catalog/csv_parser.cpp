// K1007-004 Phase B: strict CSV parsing and snapshot validation (see
// csv_parser.hpp).

#include "catalog/csv_parser.hpp"

#include <unordered_set>

namespace kepler::catalog {
namespace {

struct Cursor {
    std::string_view text;
    std::size_t pos{0};

    bool eof() const { return pos >= text.size(); }
    char peek() const { return text[pos]; }
    char take() { return text[pos++]; }
};

// Parses one record (row) starting at the cursor. On return the cursor is
// positioned after the record separator (if any). `out` receives fields.
bool parse_record(Cursor& cursor, std::vector<std::string>& out,
                  std::string& error) {
    out.clear();
    for (;;) {
        // One field: quoted or unquoted.
        std::string field;
        if (!cursor.eof() && cursor.peek() == '"') {
            cursor.take(); // opening quote
            bool closed = false;
            while (!cursor.eof()) {
                const char c = cursor.take();
                if (c == '"') {
                    if (!cursor.eof() && cursor.peek() == '"') {
                        field.push_back('"'); // escaped quote
                        cursor.take();
                        continue;
                    }
                    closed = true;
                    break;
                }
                field.push_back(c);
            }
            if (!closed) {
                error = "unterminated quoted field";
                return false;
            }
            // After the closing quote only a separator or record end may
            // follow (strict RFC 4180).
            if (!cursor.eof()) {
                const char c = cursor.peek();
                if (c != ',' && c != '\r' && c != '\n') {
                    error = "garbage after closing quote";
                    return false;
                }
            }
        } else {
            while (!cursor.eof()) {
                const char c = cursor.peek();
                if (c == ',') {
                    // Leave the separator for the outer loop, which
                    // decides field-vs-record-terminator.
                    break;
                }
                if (c == '\r' || c == '\n') {
                    break;
                }
                if (c == '"') {
                    error = "quote inside unquoted field";
                    return false;
                }
                field.push_back(cursor.take());
            }
        }
        out.push_back(std::move(field));

        if (cursor.eof()) {
            return true;
        }
        const char c = cursor.take();
        if (c == ',') {
            continue; // another field follows
        }
        // Record terminator: CRLF or LF.
        if (c == '\r' && !cursor.eof() && cursor.peek() == '\n') {
            cursor.take();
        }
        return true;
    }
}

} // namespace

CsvParseResult parse_csv_rfc4180(std::string_view text) {
    CsvParseResult result;
    if (text.empty()) {
        result.error = "empty response body";
        return result;
    }
    Cursor cursor{text};
    std::vector<std::string> record;
    std::size_t record_index = 0;
    while (!cursor.eof()) {
        if (!parse_record(cursor, record, result.error)) {
            result.error = "record " + std::to_string(record_index + 1) +
                           ": " + result.error;
            return result;
        }
        // Strict RFC 4180: blank lines are not valid records.
        if (record.size() == 1 && record[0].empty()) {
            result.error = "record " + std::to_string(record_index + 1) +
                           ": empty record (blank line)";
            return result;
        }
        result.records.push_back(record);
        ++record_index;
    }
    if (result.records.empty()) {
        result.error = "no records in response body";
        return result;
    }
    result.ok = true;
    return result;
}

bool parse_snapshot_csv(std::string_view text,
                        const std::vector<std::string_view>& expected_columns,
                        long long expected_row_count, Snapshot& snapshot,
                        std::string& error_out) {
    auto parsed = parse_csv_rfc4180(text);
    if (!parsed.ok) {
        error_out = "CSV parse failed: " + parsed.error;
        return false;
    }
    const auto& records = parsed.records;

    // Header must match the pinned column list exactly (same order).
    const auto& header = records.front();
    if (header.size() != expected_columns.size()) {
        error_out = "header column count " + std::to_string(header.size()) +
                    " != expected " + std::to_string(expected_columns.size());
        return false;
    }
    for (std::size_t i = 0; i < header.size(); ++i) {
        if (header[i] != expected_columns[i]) {
            error_out = "header column " + std::to_string(i + 1) + " is '" +
                        header[i] + "', expected '" +
                        std::string(expected_columns[i]) + "'";
            return false;
        }
    }

    const long long data_rows =
        static_cast<long long>(records.size()) - 1LL;
    if (expected_row_count >= 0 && data_rows != expected_row_count) {
        error_out = "row count " + std::to_string(data_rows) +
                    " != pre-count " + std::to_string(expected_row_count);
        return false;
    }

    const int hostname_idx = 0; // pinned layout: first column is hostname
    const int pl_name_idx = 1;  // second column is pl_name
    std::unordered_set<std::string> seen_pl_names;
    for (std::size_t r = 1; r < records.size(); ++r) {
        const auto& row = records[r];
        if (row.size() != expected_columns.size()) {
            error_out = "row " + std::to_string(r) + " has " +
                        std::to_string(row.size()) + " fields, expected " +
                        std::to_string(expected_columns.size());
            return false;
        }
        if (row[hostname_idx].empty()) {
            error_out = "row " + std::to_string(r) +
                        " has empty hostname (missing mandatory identity)";
            return false;
        }
        if (row[pl_name_idx].empty()) {
            error_out = "row " + std::to_string(r) +
                        " has empty pl_name (missing mandatory identity)";
            return false;
        }
        if (!seen_pl_names.insert(row[pl_name_idx]).second) {
            error_out = "row " + std::to_string(r) +
                        " duplicates pl_name '" + row[pl_name_idx] + "'";
            return false;
        }
    }

    snapshot.columns.assign(header.begin(), header.end());
    snapshot.rows.assign(records.begin() + 1, records.end());
    return true;
}

int column_index(const Snapshot& snapshot, std::string_view name) {
    for (std::size_t i = 0; i < snapshot.columns.size(); ++i) {
        if (snapshot.columns[i] == name) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

std::string column_value(const Snapshot& snapshot,
                         const std::vector<std::string>& row,
                         std::string_view name) {
    const int idx = column_index(snapshot, name);
    if (idx < 0 || static_cast<std::size_t>(idx) >= row.size()) {
        return std::string();
    }
    return row[static_cast<std::size_t>(idx)];
}

} // namespace kepler::catalog
