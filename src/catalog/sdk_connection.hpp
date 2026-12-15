#pragma once

// K1007-004 Phase B: HishaFramework adapter for ICatalogConnection
// (importer.hpp). This is the ONLY database path in production; the import
// engine itself stays testable against a fake connection (TST5/TST6/TST7).
//
// SDK contract notes (installed HishaFramework 0.2.x):
//   - statements are prepared through the open Transaction when one exists,
//     through the IConnection otherwise;
//   - every statement/result created here is owned locally and destroyed
//     before the method returns, so nothing is alive at commit/rollback
//     time (SDK recipe requirement, universe_store.cpp pattern);
//   - query() fully consumes the result set inside the call and copies
//     every cell into DbValue; callers never hold SDK result references;
//   - binary-collated text cells (Bytes) are converted losslessly (the
//     approved schema's ascii_bin columns) via the db_cell.hpp pattern;
//   - errors are reported as safe text (code/sqlstate/native/operation/
//     message); credentials never appear in any diagnostic.

#include <hisha/database/Database.hpp>

#include <optional>
#include <string>

#include "catalog/importer.hpp"

namespace kepler::catalog {

class SdkCatalogConnection final : public ICatalogConnection {
public:
    explicit SdkCatalogConnection(hisha::database::IConnection& connection);

    bool execute(std::string_view sql, const std::vector<DbParam>& params,
                 std::int64_t& last_insert_id_out,
                 std::string& error_out) override;
    bool query(std::string_view sql, const std::vector<DbParam>& params,
               std::vector<std::vector<DbValue>>& rows_out,
               std::string& error_out) override;
    bool begin(std::string& error_out) override;
    bool commit(std::string& error_out) override;
    bool rollback(std::string& error_out) override;

    // True while a transaction is open (begun and not yet committed/
    // rolled back). Diagnostics only; behavior never branches on it.
    bool transaction_open() const noexcept { return transaction_.has_value(); }

private:
    // Safe SDK error text (no credentials, no request bodies).
    static std::string error_text(const hisha::database::Error& error);

    hisha::database::IConnection* connection_;
    // Move-only SDK transaction; engaged by begin(), released by
    // commit()/rollback() (the SDK Transaction resets its backend in both).
    std::optional<hisha::database::Transaction> transaction_;
};

} // namespace kepler::catalog
