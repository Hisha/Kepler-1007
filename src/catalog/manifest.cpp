// K1007-004 Phase B: manifest/rejection writer implementation (manifest.hpp).

#include "catalog/manifest.hpp"

#include <cstdio>
#include <filesystem>
#include <sstream>

namespace kepler::catalog {
namespace {

// RFC 4180 quoting: quote when the field contains a comma, double quote,
// CR or LF; embedded quotes are doubled.
std::string csv_field(std::string_view field) {
    const bool needs_quotes =
        field.find_first_of(",\"\r\n") != std::string_view::npos;
    if (!needs_quotes) {
        return std::string(field);
    }
    std::string out;
    out.reserve(field.size() + 2);
    out.push_back('"');
    for (const char c : field) {
        if (c == '"') {
            out.push_back('"');
        }
        out.push_back(c);
    }
    out.push_back('"');
    return out;
}

std::string join_semicolon(const std::vector<std::string>& parts) {
    std::string out;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (i > 0) {
            out.push_back(';');
        }
        out += parts[i];
    }
    return out;
}

} // namespace

std::string build_selection_manifest(const SelectionResult& selection,
                                     const CacheMetadata& meta,
                                     std::string_view selection_utc,
                                     std::string_view algorithm_version) {
    std::ostringstream out;
    // Metadata lines (§4.4). Key=value, one per line, deterministic order.
    out << "# selection_utc=" << selection_utc << '\n';
    out << "# endpoint=" << meta.endpoint << '\n';
    out << "# query=" << meta.query << '\n';
    out << "# snapshot_retrieved_utc=" << meta.retrieved_utc << '\n';
    out << "# sha256=" << meta.sha256 << '\n';
    out << "# row_count=" << meta.row_count << '\n';
    out << "# precount=" << meta.precount << '\n';
    out << "# algorithm_version=" << algorithm_version << '\n';
    // Header + exactly one row per selected system.
    out << "slot,hostname,tier,sy_snum,sy_pnum,planet_count,planets,notes\n";
    for (std::size_t slot = 0; slot < selection.systems.size(); ++slot) {
        const SelectedSystem& system = selection.systems[slot];
        std::vector<std::string> planet_names;
        planet_names.reserve(system.planets.size());
        for (const SelectedPlanet& planet : system.planets) {
            planet_names.push_back(planet.pl_name);
        }
        out << slot << ',' << csv_field(system.hostname) << ','
            << csv_field(system.tier) << ','
            << (system.sy_snum_valid ? std::to_string(system.sy_snum)
                                     : std::string())
            << ','
            << (system.sy_pnum_valid ? std::to_string(system.sy_pnum)
                                     : std::string())
            << ',' << system.planets.size() << ','
            << csv_field(join_semicolon(planet_names)) << ','
            << csv_field(join_semicolon(system.notes)) << '\n';
    }
    return out.str();
}

std::string build_selection_rejections(const SelectionResult& selection) {
    std::ostringstream out;
    out << "reason,hostname,pl_name,detail\n";
    for (const Rejection& rejection : selection.rejections) {
        out << csv_field(rejection.reason) << ','
            << csv_field(rejection.hostname) << ','
            << csv_field(rejection.pl_name) << ','
            << csv_field(rejection.detail) << '\n';
    }
    return out.str();
}

bool write_text_file_atomic(const std::string& path,
                            const std::string& text, std::string& error_out) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path target(path);
    const fs::path partial = target.string() + ".part";
    fs::create_directories(target.parent_path(), ec);
    if (ec) {
        error_out = "cannot create directory for " + path + ": " +
                    ec.message();
        return false;
    }
    {
        // Write the .part file; any failure leaves the target untouched.
        std::FILE* file = std::fopen(partial.c_str(), "wb");
        if (file == nullptr) {
            error_out = "cannot open " + partial.string() + " for writing";
            return false;
        }
        const bool wrote =
            text.empty() ||
            std::fwrite(text.data(), 1, text.size(), file) == text.size();
        const bool flushed = std::fflush(file) == 0;
        const bool closed = std::fclose(file) == 0;
        if (!wrote || !flushed || !closed) {
            error_out = "write failed for " + partial.string();
            std::error_code remove_ec;
            std::filesystem::remove(partial, remove_ec);
            return false;
        }
    }
    std::error_code rename_ec;
    std::filesystem::rename(partial, target, rename_ec);
    if (rename_ec) {
        error_out = "rename failed for " + partial.string() + ": " +
                    rename_ec.message();
        return false;
    }
    return true;
}

} // namespace kepler::catalog
