// K1007-004 Phase B: HishaFramework adapter implementation (sdk_connection.hpp).

#include "catalog/sdk_connection.hpp"

#include <cstring>
#include <variant>

namespace kepler::catalog {
namespace {

using namespace hisha::database;

std::string sqlstate_of(const Error& error) {
    return std::string(error.sqlstate.data(),
                       strnlen(error.sqlstate.data(), error.sqlstate.size()));
}

} // namespace

SdkCatalogConnection::SdkCatalogConnection(IConnection& connection)
    : connection_(&connection) {}

std::string SdkCatalogConnection::error_text(const Error& error) {
    std::string text;
    text += "code=";
    text += std::to_string(static_cast<int>(error.code));
    text += " sqlstate=";
    text += sqlstate_of(error);
    text += " native=";
    text += std::to_string(error.native_code);
    text += " operation=";
    text += error.operation;
    if (!error.safe_message.empty()) {
        text += " message=";
        text += error.safe_message;
    }
    return text;
}

namespace {

std::vector<Parameter> to_parameters(const std::vector<DbParam>& params) {
    std::vector<Parameter> out;
    out.reserve(params.size());
    for (const DbParam& param : params) {
        switch (param.kind) {
        case DbParam::Kind::Null:
            out.push_back(Null{});
            break;
        case DbParam::Kind::Integer:
            out.push_back(param.integer);
            break;
        case DbParam::Kind::UInt64:
            out.push_back(param.uint64);
            break;
        case DbParam::Kind::Double:
            out.push_back(param.number);
            break;
        case DbParam::Kind::Text:
            out.push_back(param.text);
            break;
        }
    }
    return out;
}

// Converts one SDK result cell. Bytes cells are binary-collated TEXT in the
// approved schema (db_cell.hpp), converted losslessly; uint64 above the
// int64 range fails closed rather than silently wrapping.
bool cell_to_db_value(const Cell& cell, DbValue& out, std::string& error_out) {
    if (std::holds_alternative<Null>(cell)) {
        out = DbValue{};
        return true;
    }
    if (const auto* value = std::get_if<std::int64_t>(&cell)) {
        out.kind = DbValue::Kind::Integer;
        out.integer = *value;
        return true;
    }
    if (const auto* value = std::get_if<std::uint64_t>(&cell)) {
        if (*value > static_cast<std::uint64_t>(INT64_MAX)) {
            error_out = "result cell exceeds the int64 range";
            return false;
        }
        out.kind = DbValue::Kind::Integer;
        out.integer = static_cast<std::int64_t>(*value);
        return true;
    }
    if (const auto* value = std::get_if<double>(&cell)) {
        out.kind = DbValue::Kind::Double;
        out.number = *value;
        return true;
    }
    if (const auto* value = std::get_if<std::string>(&cell)) {
        out.kind = DbValue::Kind::Text;
        out.text = *value;
        return true;
    }
    if (const auto* value = std::get_if<Bytes>(&cell)) {
        out.kind = DbValue::Kind::Text;
        out.text.assign(reinterpret_cast<const char*>(value->data()),
                        value->size());
        return true;
    }
    error_out = "result cell has an unexpected type";
    return false;
}

} // namespace

bool SdkCatalogConnection::execute(std::string_view sql,
                                   const std::vector<DbParam>& params,
                                   std::int64_t& last_insert_id_out,
                                   std::string& error_out) {
    last_insert_id_out = 0;
    auto prepared = transaction_.has_value()
                          ? transaction_->prepare(sql)
                          : connection_->prepare(sql);
    if (!prepared) {
        error_out = "prepare failed: " + error_text(prepared.error());
        return false;
    }
    const auto sdk_params = to_parameters(params);
    auto executed = prepared.value()->execute(sdk_params);
    if (!executed) {
        error_out = "execute failed: " + error_text(executed.error());
        return false;
    }
    last_insert_id_out = static_cast<std::int64_t>(executed.value().last_insert_id);
    return true;
}

bool SdkCatalogConnection::query(std::string_view sql,
                                 const std::vector<DbParam>& params,
                                 std::vector<std::vector<DbValue>>& rows_out,
                                 std::string& error_out) {
    rows_out.clear();
    auto prepared = transaction_.has_value()
                          ? transaction_->prepare(sql)
                          : connection_->prepare(sql);
    if (!prepared) {
        error_out = "prepare failed: " + error_text(prepared.error());
        return false;
    }
    const auto sdk_params = to_parameters(params);
    auto result = prepared.value()->query(sdk_params);
    if (!result) {
        error_out = "query failed: " + error_text(result.error());
        return false;
    }
    auto& rows = result.value(); // unique_ptr<IResult>; dies here, before any
                                 // later commit/rollback (SDK recipe).
    const std::size_t column_count = rows->columns().size();
    for (;;) {
        auto next = rows->next();
        if (!next) {
            error_out = "result iteration failed: " +
                        error_text(next.error());
            return false;
        }
        if (!next.value()) {
            break;
        }
        std::vector<DbValue> row;
        row.reserve(column_count);
        for (std::size_t column = 0; column < column_count; ++column) {
            auto cell = rows->cell(column);
            if (!cell) {
                error_out = "result cell read failed: " +
                            error_text(cell.error());
                return false;
            }
            DbValue value;
            if (!cell_to_db_value(cell.value(), value, error_out)) {
                return false;
            }
            row.push_back(std::move(value));
        }
        rows_out.push_back(std::move(row));
    }
    return true;
}

bool SdkCatalogConnection::begin(std::string& error_out) {
    if (transaction_.has_value()) {
        error_out = "a transaction is already open";
        return false;
    }
    auto begun = connection_->begin(TransactionOptions{});
    if (!begun) {
        error_out = "transaction begin failed: " + error_text(begun.error());
        return false;
    }
    transaction_.emplace(std::move(begun).value());
    return true;
}

bool SdkCatalogConnection::commit(std::string& error_out) {
    if (!transaction_.has_value()) {
        error_out = "no open transaction to commit";
        return false;
    }
    auto committed = transaction_->commit();
    // The SDK Transaction resets its backend on success and on terminal
    // failure; release the slot either way so a second commit/rollback can
    // never target a decided transaction.
    transaction_.reset();
    if (!committed) {
        error_out = "transaction commit failed: " + error_text(committed.error());
        return false;
    }
    return true;
}

bool SdkCatalogConnection::rollback(std::string& error_out) {
    if (!transaction_.has_value()) {
        error_out = "no open transaction to roll back";
        return false;
    }
    auto rolled_back = transaction_->rollback();
    transaction_.reset();
    if (!rolled_back) {
        error_out = "transaction rollback failed: " +
                    error_text(rolled_back.error());
        return false;
    }
    return true;
}

} // namespace kepler::catalog
