// K1007-004 Phase B: durable snapshot cache implementation (see
// snapshot.hpp).

#include "catalog/snapshot.hpp"

#include "catalog/sha256.hpp"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_map>

namespace kepler::catalog {
namespace {

constexpr const char* kMetaKeys[] = {
    "endpoint", "url", "query", "retrieved_utc", "sha256", "byte_count",
    "row_count", "precount"};

bool write_text_file_atomic(const std::filesystem::path& path,
                            const std::string& content,
                            std::string& error_out) {
    auto part = path;
    part += ".part";
    {
        std::ofstream out(part, std::ios::binary | std::ios::trunc);
        if (!out) {
            error_out = "cannot open '" + part.string() + "' for writing";
            return false;
        }
        out.write(content.data(), static_cast<std::streamsize>(content.size()));
        if (!out) {
            error_out = "short write to '" + part.string() + "'";
            return false;
        }
        out.flush();
        if (!out) {
            error_out = "flush failed for '" + part.string() + "'";
            return false;
        }
    }
    std::error_code ec;
    std::filesystem::rename(part, path, ec);
    if (ec) {
        error_out = "rename failed for '" + path.string() + "': " +
                    ec.message();
        std::filesystem::remove(part);
        return false;
    }
    return true;
}

bool read_whole_file(const std::filesystem::path& path, std::string& out,
                     std::string& error_out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error_out = "cannot open '" + path.string() + "'";
        return false;
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    if (in.bad()) {
        error_out = "read error on '" + path.string() + "'";
        return false;
    }
    out = buffer.str();
    return true;
}

// Strict non-negative decimal parser (no partial acceptance).
bool parse_size_t(const std::string& text, std::size_t& out) {
    if (text.empty() || text.size() > 18) {
        return false;
    }
    std::size_t value = 0;
    for (const char c : text) {
        if (c < '0' || c > '9') {
            return false;
        }
        value = value * 10U + static_cast<std::size_t>(c - '0');
    }
    out = value;
    return true;
}

} // namespace

std::string serialize_cache_metadata(const CacheMetadata& meta) {
    std::ostringstream out;
    out << "endpoint=" << meta.endpoint << '\n';
    out << "url=" << meta.url << '\n';
    out << "query=" << meta.query << '\n';
    out << "retrieved_utc=" << meta.retrieved_utc << '\n';
    out << "sha256=" << meta.sha256 << '\n';
    out << "byte_count=" << meta.byte_count << '\n';
    out << "row_count=" << meta.row_count << '\n';
    out << "precount=" << meta.precount << '\n';
    return out.str();
}

bool parse_cache_metadata(const std::string& text, CacheMetadata& out,
                          std::string& error_out) {
    std::unordered_map<std::string, std::string> values;
    std::istringstream stream(text);
    std::string line;
    std::size_t line_number = 0;
    while (std::getline(stream, line)) {
        ++line_number;
        if (line.empty()) {
            continue;
        }
        const auto sep = line.find('=');
        if (sep == std::string::npos) {
            error_out = "metadata line " + std::to_string(line_number) +
                        " has no '=' separator";
            return false;
        }
        const auto key = line.substr(0, sep);
        bool known = false;
        for (const char* known_key : kMetaKeys) {
            if (key == known_key) {
                known = true;
                break;
            }
        }
        if (!known) {
            error_out = "metadata line " + std::to_string(line_number) +
                        " has unknown key '" + key + "'";
            return false;
        }
        // A repeated key is a metadata-injection attempt (a value containing
        // a newline would otherwise silently overwrite a real field); the
        // serializer always writes every key exactly once.
        if (values.find(key) != values.end()) {
            error_out = "metadata line " + std::to_string(line_number) +
                        " repeats key '" + key + "'";
            return false;
        }
        values[key] = line.substr(sep + 1);
    }
    for (const char* required : kMetaKeys) {
        if (values.find(required) == values.end()) {
            error_out = std::string("metadata is missing key '") + required +
                        "'";
            return false;
        }
    }
    out.endpoint = values["endpoint"];
    out.url = values["url"];
    out.query = values["query"];
    out.retrieved_utc = values["retrieved_utc"];
    out.sha256 = values["sha256"];
    if (!parse_size_t(values["byte_count"], out.byte_count) ||
        !parse_size_t(values["row_count"], out.row_count) ||
        !parse_size_t(values["precount"], out.precount)) {
        error_out = "metadata contains a non-decimal numeric value";
        return false;
    }
    return true;
}

std::string utc_timestamp_now() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm utc{};
    gmtime_r(&t, &utc);
    char buffer[24];
    const std::size_t n = std::strftime(buffer, sizeof(buffer),
                                        "%Y%m%dT%H%M%SZ", &utc);
    if (n == 0) {
        return std::string();
    }
    return std::string(buffer, n);
}

bool valid_snapshot_name(const std::string& name) {
    if (name.empty()) {
        return false;
    }
    for (const char c : name) {
        const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                        (c >= '0' && c <= '9') || c == '.' || c == '_' ||
                        c == '-';
        if (!ok) {
            return false;
        }
    }
    return true;
}

bool save_snapshot(const std::string& directory, const std::string& name,
                   const std::string& body, const CacheMetadata& meta,
                   std::string& error_out) {
    if (!valid_snapshot_name(name)) {
        error_out = "invalid snapshot name '" + name + "'";
        return false;
    }
    if (body.empty()) {
        error_out = "refusing to save an empty snapshot body";
        return false;
    }
    // Metadata values must be single-line (the header contract): a newline
    // inside a value would forge extra key=value lines on reload. Reject
    // before writing; never dump the offending value into the error.
    for (const std::string* field : {&meta.endpoint, &meta.url, &meta.query,
                                     &meta.retrieved_utc, &meta.sha256}) {
        if (field->find('\n') != std::string::npos ||
            field->find('\r') != std::string::npos) {
            error_out = "metadata value contains a newline; refusing to save";
            return false;
        }
    }
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directories(directory, ec);
    if (ec) {
        error_out = "cannot create cache directory '" + directory + "': " +
                    ec.message();
        return false;
    }
    const fs::path csv_path = fs::path(directory) / (name + ".csv");
    const fs::path meta_path = fs::path(directory) / (name + ".meta");
    if (!write_text_file_atomic(csv_path, body, error_out)) {
        return false;
    }
    if (!write_text_file_atomic(meta_path, serialize_cache_metadata(meta),
                                error_out)) {
        return false;
    }
    return true;
}

bool has_snapshot(const std::string& directory, const std::string& name) {
    if (!valid_snapshot_name(name)) {
        return false;
    }
    namespace fs = std::filesystem;
    std::error_code ec;
    return fs::exists(fs::path(directory) / (name + ".csv"), ec) &&
           fs::exists(fs::path(directory) / (name + ".meta"), ec);
}

bool load_snapshot(const std::string& directory, const std::string& name,
                   std::string& body_out, CacheMetadata& meta_out,
                   std::string& error_out) {
    if (!valid_snapshot_name(name)) {
        error_out = "invalid snapshot name '" + name + "'";
        return false;
    }
    namespace fs = std::filesystem;
    const fs::path csv_path = fs::path(directory) / (name + ".csv");
    const fs::path meta_path = fs::path(directory) / (name + ".meta");

    std::string meta_text;
    if (!read_whole_file(meta_path, meta_text, error_out)) {
        return false;
    }
    if (!parse_cache_metadata(meta_text, meta_out, error_out)) {
        return false;
    }
    if (!read_whole_file(csv_path, body_out, error_out)) {
        return false;
    }
    if (body_out.size() != meta_out.byte_count) {
        error_out = "snapshot body size " + std::to_string(body_out.size()) +
                    " != recorded byte_count " +
                    std::to_string(meta_out.byte_count);
        return false;
    }
    const std::string actual = Sha256::hex_of(body_out);
    if (actual != meta_out.sha256) {
        error_out = "snapshot checksum mismatch: recorded " +
                    meta_out.sha256 + ", computed " + actual;
        return false;
    }
    return true;
}

bool remove_partial_snapshot(const std::string& directory,
                             const std::string& name,
                             std::string& error_out) {
    if (!valid_snapshot_name(name)) {
        error_out = "invalid snapshot name '" + name + "'";
        return false;
    }
    namespace fs = std::filesystem;
    const fs::path part = fs::path(directory) / (name + ".csv.part");
    std::error_code ec;
    if (fs::exists(part, ec)) {
        fs::remove(part, ec);
        if (ec) {
            error_out = "cannot remove partial file '" + part.string() +
                        "': " + ec.message();
            return false;
        }
    }
    const fs::path meta_part = fs::path(directory) / (name + ".meta.part");
    if (fs::exists(meta_part, ec)) {
        fs::remove(meta_part, ec);
        if (ec) {
            error_out = "cannot remove partial file '" +
                        meta_part.string() + "': " + ec.message();
            return false;
        }
    }
    return true;
}

} // namespace kepler::catalog
