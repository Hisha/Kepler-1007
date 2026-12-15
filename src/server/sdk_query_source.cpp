// K1007-005 Phase 2: SdkQuerySource implementation. See header for the
// ownership/lifetime contract. Mirrors catalog/sdk_connection.cpp:
// get_if-based cell conversion, safe error text, fail-closed uint64 handling.

#include "server/sdk_query_source.hpp"

#include <cstring>
#include <variant>

namespace kepler::server {
namespace {

using namespace hisha::database;

std::string sqlstate_of(const Error& error) {
    return std::string(error.sqlstate.data(),
                       strnlen(error.sqlstate.data(), error.sqlstate.size()));
}

// Converts one SDK result cell. Bytes cells are binary-collated TEXT in the
// approved schema (db_cell.hpp), converted losslessly; uint64 above the
// int64 range fails closed rather than silently wrapping.
bool cell_to_query_value(const Cell& cell, QueryValue& out) {
    if (std::holds_alternative<Null>(cell)) {
        out = QueryValue{};
        return true;
    }
    if (const auto* value = std::get_if<std::int64_t>(&cell)) {
        out.kind = QueryValue::Kind::Integer;
        out.integer = *value;
        return true;
    }
    if (const auto* value = std::get_if<std::uint64_t>(&cell)) {
        if (*value > static_cast<std::uint64_t>(INT64_MAX)) {
            return false;
        }
        out.kind = QueryValue::Kind::Integer;
        out.integer = static_cast<std::int64_t>(*value);
        return true;
    }
    if (const auto* value = std::get_if<double>(&cell)) {
        out.kind = QueryValue::Kind::Double;
        out.number = *value;
        return true;
    }
    if (const auto* value = std::get_if<std::string>(&cell)) {
        out.kind = QueryValue::Kind::Text;
        out.text = *value;
        return true;
    }
    if (const auto* value = std::get_if<Bytes>(&cell)) {
        out.kind = QueryValue::Kind::Text;
        out.text.assign(reinterpret_cast<const char*>(value->data()), value->size());
        return true;
    }
    return false;
}

} // namespace

bool SdkQuerySource::query(std::string_view sql, std::vector<QueryRow>& rows_out,
                           std::string& error_out) noexcept {
    rows_out.clear();
    if (connection_ == nullptr || !connection_->is_usable()) {
        error_out = "query: connection is not usable";
        return false;
    }

    auto prepared = connection_->prepare(sql);
    if (!prepared) {
        error_out = "prepare failed: " + error_text(prepared.error());
        return false;
    }
    IStatement* statement = prepared.value().get();
    if (statement == nullptr) {
        error_out = "prepare failed: statement is unavailable";
        return false;
    }

    auto queried = statement->query({});
    if (!queried) {
        error_out = "query failed: " + error_text(queried.error());
        return false;
    }
    IResult* result = queried.value().get();
    if (result == nullptr) {
        error_out = "query failed: result is unavailable";
        return false;
    }

    const std::size_t column_count = result->columns().size();
    for (;;) {
        auto next = result->next();
        if (!next) {
            error_out = "row iteration failed: " + error_text(next.error());
            return false;
        }
        if (!next.value()) {
            break;
        }
        QueryRow row;
        row.reserve(column_count);
        for (std::size_t column = 0; column < column_count; ++column) {
            auto cell = result->cell(column);
            if (!cell) {
                error_out = "cell read failed: " + error_text(cell.error());
                return false;
            }
            QueryValue value;
            if (!cell_to_query_value(cell.value(), value)) {
                error_out = "cell read failed: unsupported column value";
                return false;
            }
            row.push_back(std::move(value));
        }
        rows_out.push_back(std::move(row));
    }
    return true;
}

std::string SdkQuerySource::error_text(const hisha::database::Error& error) {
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

} // namespace kepler::server
