// K1007-004 Phase B: TAP query construction (see tap_query.hpp).

#include "catalog/tap_query.hpp"

namespace kepler::catalog {

std::string build_precount_query() {
    return "select count(*) from pscomppars";
}

std::string build_snapshot_query() {
    std::string query = "select ";
    const auto columns = kSnapshotColumns();
    for (std::size_t i = 0; i < columns.size(); ++i) {
        if (i != 0) {
            query += ',';
        }
        query += columns[i];
    }
    query += " from pscomppars order by pl_name asc";
    return query;
}

std::string url_encode(std::string_view text) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(text.size());
    for (const char raw : text) {
        const auto c = static_cast<unsigned char>(raw);
        const bool unreserved =
            (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' ||
            c == '~';
        if (unreserved) {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(kHex[(c >> 4) & 0xFU]);
            out.push_back(kHex[c & 0xFU]);
        }
    }
    return out;
}

std::string build_tap_url(std::string_view endpoint, std::string_view query) {
    std::string url;
    url.reserve(endpoint.size() + query.size() + 32);
    url.append(endpoint);
    url += "?query=";
    url += url_encode(query);
    url += "&format=csv";
    return url;
}

} // namespace kepler::catalog
