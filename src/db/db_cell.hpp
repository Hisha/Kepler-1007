#pragma once

// K1007-003 Phase B: text extraction from HishaFramework result cells.
//
// The installed MariaDB provider classifies result cells by the column
// collation reported by the server: columns with a binary collation (for
// example the schema's `CHARACTER SET ascii COLLATE ascii_bin` identifier
// columns, and schema_migrations.name / checksum_hex / tool_id) arrive as
// `Bytes` cells, while ordinary text columns and expressions (such as
// DATABASE()) arrive as `std::string`. Readers of schema text must accept
// both; treating every non-`std::string` cell as "not a string" silently
// produced empty values and confusing downstream errors (observed on the
// first idempotent re-run of kepler1007-schema-migrate, 2026-12-14:
// "checksum mismatch: history , file ..." with correct rows in the table).

#include <hisha/database/Database.hpp>

#include <string>

namespace kepler::db {

using hisha::database::Cell;

// Extracts text from a result cell. Accepts `std::string` (text columns) and
// `Bytes` (binary-collated text columns); `Null`, numeric, and other variants
// are rejected so callers can fail closed instead of seeing empty strings.
// The approved schema contains no true binary columns; every `Bytes` cell is
// binary-collated text, so the byte-level conversion is lossless.
inline bool cell_to_text(const Cell& cell, std::string& out) {
    if (const auto* text = std::get_if<std::string>(&cell)) {
        out = *text;
        return true;
    }
    if (const auto* bytes = std::get_if<hisha::database::Bytes>(&cell)) {
        out.assign(reinterpret_cast<const char*>(bytes->data()), bytes->size());
        return true;
    }
    return false;
}

// Normalizes a captured cell in place: `Bytes` cells (binary-collated text)
// become `std::string`; every other variant passes through unchanged. One
// ingestion point (e.g. a row-capture loop) keeps all downstream cell
// helpers simple and correct.
inline void normalize_binary_text_cell(Cell& cell) {
    if (const auto* bytes = std::get_if<hisha::database::Bytes>(&cell)) {
        cell = std::string(reinterpret_cast<const char*>(bytes->data()),
                           bytes->size());
    }
}

} // namespace kepler::db
