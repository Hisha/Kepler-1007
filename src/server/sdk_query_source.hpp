#pragma once

// K1007-005 Phase 2: HishaFramework adapter for IQuerySource
// (sdk_query_source pattern, mirrors catalog/sdk_connection.cpp).
//
// This is the ONLY database path in the server's production code:
//   - statements are prepared on the open IConnection (no transactions:
//     the server never writes);
//   - every result is fully consumed inside query() and every cell is copied
//     into a QueryValue; callers never hold SDK result references;
//   - binary-collated text cells (Bytes) are converted losslessly via the
//     db_cell.hpp normalization pattern;
//   - errors are reported as safe text (code/sqlstate/native/operation/
//     message); credentials never appear in any diagnostic.

#include <hisha/database/Database.hpp>

#include <string>

#include "server/query_source.hpp"

namespace kepler::server {

class SdkQuerySource final : public IQuerySource {
public:
    explicit SdkQuerySource(hisha::database::IConnection& connection) noexcept
        : connection_(&connection) {}

    bool query(std::string_view sql, std::vector<QueryRow>& rows_out,
               std::string& error_out) noexcept override;

private:
    static std::string error_text(const hisha::database::Error& error);

    hisha::database::IConnection* connection_;
};

} // namespace kepler::server
