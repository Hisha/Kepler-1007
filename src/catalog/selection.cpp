// K1007-004 Phase B: deterministic 101-system selection implementation
// (see selection.hpp).

#include "catalog/selection.hpp"

#include <algorithm>
#include <functional>
#include <map>
#include <set>

namespace kepler::catalog {
namespace {

constexpr std::size_t kTierACap = 10;
constexpr std::size_t kTierBCap = 20;
constexpr std::size_t kTierCCap = 10;

bool is_ascii_whitespace(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' ||
           c == '\v';
}

std::string trim_ascii(std::string_view text) {
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && is_ascii_whitespace(text[begin])) {
        ++begin;
    }
    while (end > begin && is_ascii_whitespace(text[end - 1])) {
        --end;
    }
    return std::string(text.substr(begin, end - begin));
}

// ASCII-only lowercase (non-ASCII bytes pass through unchanged; such
// classes are already rejected by R2 before R3 runs).
std::string ascii_lowercase(std::string_view text) {
    std::string out(text);
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    return out;
}

bool is_ascii_only(std::string_view text) {
    for (const char c : text) {
        if (static_cast<unsigned char>(c) >= 0x80U) {
            return false;
        }
    }
    return true;
}

// Strict signed integer parse: optional '-', digits only, full consumption.
bool parse_signed_integer(std::string_view text, long long& out) {
    if (text.empty()) {
        return false;
    }
    std::size_t pos = 0;
    bool negative = false;
    if (text[pos] == '-' || text[pos] == '+') {
        negative = text[pos] == '-';
        ++pos;
    }
    if (pos >= text.size()) {
        return false;
    }
    long long value = 0;
    for (; pos < text.size(); ++pos) {
        const char c = text[pos];
        if (c < '0' || c > '9') {
            return false;
        }
        value = value * 10LL + (c - '0');
    }
    out = negative ? -value : value;
    return true;
}

// Shape of the last whitespace-separated token of a hostname (R4 input).
// kLowerLetter/kUpperLetter require the token to be the single letter
// b–z (case-insensitive), the planet/suffix shape; 'a'/'A' and any other
// token length are kOther (no planet-suffix shape at all).
enum class FinalTokenShape { kOther, kLowerLetter, kUpperLetter };

FinalTokenShape final_token_shape(std::string_view hostname) {
    std::size_t end = hostname.size();
    while (end > 0 && is_ascii_whitespace(hostname[end - 1])) {
        --end;
    }
    std::size_t begin = end;
    while (begin > 0 && !is_ascii_whitespace(hostname[begin - 1])) {
        --begin;
    }
    if (begin == end || end - begin != 1) {
        return FinalTokenShape::kOther;
    }
    const char c = hostname[begin];
    if (c >= 'b' && c <= 'z') {
        return FinalTokenShape::kLowerLetter;
    }
    if (c >= 'B' && c <= 'Z') {
        return FinalTokenShape::kUpperLetter;
    }
    return FinalTokenShape::kOther;
}

} // namespace

SelectionResult select_systems(const Snapshot& snapshot,
                               std::size_t target_system_count) {
    SelectionResult result;
    if (target_system_count < 1) {
        result.error = "target_system_count must be >= 1";
        return result;
    }

    const int hostname_col = 0; // pinned layout (csv_parser.hpp)
    const int pl_name_col = 1;
    const int sy_snum_col = column_index(snapshot, "sy_snum");
    const int sy_pnum_col = column_index(snapshot, "sy_pnum");
    const int pl_rade_col = column_index(snapshot, "pl_rade");
    const int pl_bmasse_col = column_index(snapshot, "pl_bmasse");
    static constexpr const char* kHostParamCols[] = {
        "st_teff", "st_mass", "st_rad", "st_lum", "st_spectype"};
    int host_param_cols[5];
    for (int i = 0; i < 5; ++i) {
        host_param_cols[i] = column_index(snapshot, kHostParamCols[i]);
    }

    // ── R1: row-level identity (defensive; the snapshot parser already
    // rejects empty identity, so this list is normally empty).
    std::vector<bool> row_rejected(snapshot.rows.size(), false);
    std::map<std::string, std::vector<std::size_t>> classes;
    for (std::size_t r = 0; r < snapshot.rows.size(); ++r) {
        const auto& row = snapshot.rows[r];
        const std::string& hostname =
            static_cast<std::size_t>(hostname_col) < row.size()
                ? row[static_cast<std::size_t>(hostname_col)]
                : std::string();
        const std::string& pl_name =
            static_cast<std::size_t>(pl_name_col) < row.size()
                ? row[static_cast<std::size_t>(pl_name_col)]
                : std::string();
        if (hostname.empty() || pl_name.empty()) {
            row_rejected[r] = true;
            result.rejections.push_back(
                {"missing_identity", hostname, pl_name,
                 "snapshot row " + std::to_string(r + 1)});
            continue;
        }
        classes[hostname].push_back(r);
    }

    std::vector<std::string> class_names;
    class_names.reserve(classes.size());
    for (const auto& [name, rows] : classes) {
        class_names.push_back(name);
    }
    // class_names is now byte-ascending (std::map order).

    std::set<std::string> rejected_classes; // rule-rejected host classes

    auto reject_class = [&](const std::string& hostname,
                            const std::string& reason,
                            const std::string& pl_name,
                            const std::string& detail) {
        result.rejections.push_back(
            {reason, hostname, pl_name, detail});
        rejected_classes.insert(hostname);
    };

    // ── R2: non-ASCII designation.
    for (const std::string& hostname : class_names) {
        if (!is_ascii_only(hostname)) {
            reject_class(hostname, "non_ascii_designation", "",
                         "target column is ascii");
        }
    }

    // ── R3: identity collision (distinct raw hostnames equal after
    // lowercase+trim).
    {
        std::map<std::string, std::vector<std::string>> by_normalized;
        for (const std::string& hostname : class_names) {
            if (rejected_classes.count(hostname) != 0) {
                continue; // already rejected by R2
            }
            by_normalized[ascii_lowercase(trim_ascii(hostname))]
                .push_back(hostname);
        }
        for (const auto& [normalized, members] : by_normalized) {
            if (members.size() > 1) {
                for (const std::string& hostname : members) {
                    reject_class(hostname, "identity_collision", "",
                                 "normalizes (lowercase+trim) to '" +
                                     normalized + "' shared by " +
                                     std::to_string(members.size()) +
                                     " distinct hostnames");
                }
            }
        }
    }

    // ── R4: planet suffix misused as hostname.
    // Corrective review (K1007-004): the shape check alone — last token a
    // single letter b–z, case-insensitive — wrongly rejected 23 genuine
    // stellar-component designations (`16 Cyg B`, `55 Cnc B`, `GJ 667 C`,
    // `XO-2 N`/`XO-2 S`, ...). Stellar components are conventionally
    // designated with a single UPPER-CASE letter; planet designations use
    // a single lower-case letter (`<host> b`, `<host> c`, ...). The shape
    // check is therefore necessary but not sufficient: reject only with
    // evidence of a planetary designation —
    //   (a) the hostname itself appears somewhere as a planet name
    //       (pl_name) in the snapshot (direct identity evidence), or
    //   (b) the final token is lower-case (planet naming convention).
    // An upper-case final token without a pl_name collision is accepted
    // as a stellar component. A misclassified planet designation written
    // with an upper-case letter cannot be detected from the snapshot
    // data (documented fail-open; capitalization alone is NOT sufficient,
    // hence check (a) as independent evidence).
    std::set<std::string> planet_names; // direct identity evidence for (a)
    for (std::size_t r = 0; r < snapshot.rows.size(); ++r) {
        const auto& row = snapshot.rows[r];
        if (static_cast<std::size_t>(pl_name_col) < row.size()) {
            planet_names.insert(row[static_cast<std::size_t>(pl_name_col)]);
        }
    }
    for (const std::string& hostname : class_names) {
        if (rejected_classes.count(hostname) != 0) {
            continue;
        }
        const FinalTokenShape shape = final_token_shape(hostname);
        if (shape == FinalTokenShape::kOther) {
            continue;
        }
        if (planet_names.count(hostname) != 0) {
            reject_class(hostname, "planet_suffix_as_hostname", "",
                         "hostname also appears as a planet designation "
                         "(pl_name) in the snapshot");
        } else if (shape == FinalTokenShape::kLowerLetter) {
            reject_class(hostname, "planet_suffix_as_hostname", "",
                         "final token is a lower-case single letter b-z "
                         "(planet designation convention)");
        }
        // kUpperLetter without a pl_name collision: accepted as a stellar
        // component (e.g. `16 Cyg B`, `GJ 667 C`).
    }

    // ── R5: alias collision (pl_name base is a distinct hostname).
    // Both the row's class and the base class are rejected.
    {
        std::set<std::pair<std::string, std::string>> recorded_pairs;
        for (const std::string& hostname : class_names) {
            if (rejected_classes.count(hostname) != 0) {
                continue;
            }
            for (std::size_t r : classes[hostname]) {
                if (row_rejected[r]) {
                    continue;
                }
                const std::string& pl_name =
                    snapshot.rows[r][static_cast<std::size_t>(pl_name_col)];
                const auto dot = pl_name.find('.');
                if (dot == std::string::npos) {
                    continue;
                }
                const std::string base = pl_name.substr(0, dot);
                if (base == hostname) {
                    continue;
                }
                if (classes.find(base) == classes.end()) {
                    continue; // not a distinct hostname → cross-ID note
                                  // (annotated below, not a rejection)
                }
                auto pair = std::make_pair(hostname, base);
                if (recorded_pairs.insert(pair).second) {
                    reject_class(hostname, "alias_collision", pl_name,
                                 "pl_name base '" + base +
                                     "' is a distinct hostname");
                    reject_class(base, "alias_collision", pl_name,
                                 "pl_name base of '" + hostname +
                                     "' (distinct hostname collision)");
                }
            }
        }
    }

    // ── R6/R7: intra-class consistency (byte comparison of reported
    // strings; R7 counts all-empty as consistent because one distinct
    // value — the empty string — is consistent).
    for (const std::string& hostname : class_names) {
        if (rejected_classes.count(hostname) != 0) {
            continue;
        }
        const auto& rows = classes[hostname];
        if (sy_snum_col >= 0) {
            std::set<std::string> values;
            for (std::size_t r : rows) {
                values.insert(snapshot.rows[r]
                                      [static_cast<std::size_t>(sy_snum_col)]);
            }
            if (values.size() > 1) {
                reject_class(hostname, "inconsistent_system_composition", "",
                             "sy_snum differs across " +
                                 std::to_string(rows.size()) + " rows");
                continue;
            }
        }
        for (int i = 0; i < 5; ++i) {
            const int col = host_param_cols[i];
            if (col < 0) {
                continue;
            }
            std::set<std::string> values;
            for (std::size_t r : rows) {
                values.insert(snapshot.rows[r][static_cast<std::size_t>(col)]);
            }
            if (values.size() > 1) {
                reject_class(hostname, "inconsistent_host_parameters", "",
                             std::string(kHostParamCols[i]) +
                                 " differs across " +
                                 std::to_string(rows.size()) + " rows");
                break;
            }
        }
    }

    // ── Reserved slot 0: Kepler-1007 must exist and be eligible.
    if (classes.find(kReservedHostname) == classes.end()) {
        result.error = std::string("kepler_1007_missing: '") +
                       kReservedHostname +
                       "' is not a host class in the snapshot";
        return result;
    }
    if (rejected_classes.count(kReservedHostname) != 0) {
        result.error = std::string("kepler_1007_rejected: '") +
                       kReservedHostname +
                       "' was rejected by a selection rule; the reserved "
                       "slot cannot be filled";
        return result;
    }

    // ── Eligible hosts = surviving classes minus the reserved one.
    std::vector<std::string> eligible;
    eligible.reserve(class_names.size());
    for (const std::string& hostname : class_names) {
        if (hostname == kReservedHostname) {
            continue;
        }
        if (rejected_classes.count(hostname) == 0) {
            eligible.push_back(hostname); // already byte-ascending
        }
    }
    if (eligible.size() < target_system_count - 1) {
        result.error = "insufficient_eligible_hosts: " +
                       std::to_string(eligible.size()) + " eligible, need " +
                       std::to_string(target_system_count - 1);
        return result;
    }

    // ── Tier qualification helpers.
    auto class_value = [&](const std::string& hostname, int col) {
        if (col < 0 || classes[hostname].empty()) {
            return std::string();
        }
        return snapshot.rows[classes[hostname].front()]
                            [static_cast<std::size_t>(col)];
    };
    auto qualifies_tier_a = [&](const std::string& hostname) {
        long long value = 0;
        return parse_signed_integer(class_value(hostname, sy_snum_col),
                                    value) &&
               value >= 2;
    };
    auto qualifies_tier_b = [&](const std::string& hostname) {
        long long value = 0;
        return parse_signed_integer(class_value(hostname, sy_pnum_col),
                                    value) &&
               value >= 5;
    };
    auto qualifies_tier_c = [&](const std::string& hostname) {
        for (std::size_t r : classes[hostname]) {
            const auto& row = snapshot.rows[r];
            const bool rade_empty =
                pl_rade_col < 0 ||
                row[static_cast<std::size_t>(pl_rade_col)].empty();
            const bool masse_empty =
                pl_bmasse_col < 0 ||
                row[static_cast<std::size_t>(pl_bmasse_col)].empty();
            if (rade_empty || masse_empty) {
                return true;
            }
        }
        return false;
    };

    // ── Tier assignment (A→B→C caps). A host that qualifies for a tier
    // but is not taken because the cap is full falls into the D pool: it
    // is excluded from the later tiers (recorded Phase B decision).
    // The eligible budget (target-1 slots, §4.3 "fill to exactly 100")
    // is enforced here: assignment stops once the budget is full so the
    // result is exactly `target_system_count` systems (reserved slot +
    // eligible), regardless of tier caps.
    const std::size_t eligible_budget = target_system_count - 1;
    std::map<std::string, std::string> tier_of;
    std::set<std::string> assigned;
    std::set<std::string> overflowed;
    auto assign_tier = [&](const std::string& tier_name,
                           std::size_t cap,
                           const std::function<bool(const std::string&)>&
                               qualifies) {
        std::size_t taken = 0;
        for (const std::string& hostname : eligible) {
            if (assigned.size() >= eligible_budget) {
                break; // budget exhausted; the rest are not selected
            }
            if (assigned.count(hostname) != 0 ||
                overflowed.count(hostname) != 0) {
                continue;
            }
            if (!qualifies(hostname)) {
                continue;
            }
            if (taken >= cap) {
                overflowed.insert(hostname);
                continue;
            }
            tier_of[hostname] = tier_name;
            assigned.insert(hostname);
            ++taken;
        }
    };
    assign_tier("A", kTierACap, qualifies_tier_a);
    assign_tier("B", kTierBCap, qualifies_tier_b);
    assign_tier("C", kTierCCap, qualifies_tier_c);

    // ── Tier D: all remaining eligible hosts fill the remaining slots
    // (byte-ascending remainder). The budget guard above makes
    // assigned.size() <= eligible_budget invariant, so the subtraction
    // cannot underflow.
    const std::size_t remaining_slots =
        assigned.size() >= eligible_budget
            ? 0
            : eligible_budget - assigned.size();
    std::size_t d_taken = 0;
    for (const std::string& hostname : eligible) {
        if (d_taken >= remaining_slots) {
            break;
        }
        if (assigned.count(hostname) != 0) {
            continue;
        }
        tier_of[hostname] = "D";
        assigned.insert(hostname);
        ++d_taken;
    }
    if (d_taken < remaining_slots) {
        result.error = "insufficient_eligible_hosts: tier D pool exhausted";
        return result;
    }

    // ── Build the selected systems. Slot 0 = reserved Kepler-1007.
    auto build_system = [&](const std::string& hostname,
                            const std::string& tier_name) {
        SelectedSystem system;
        system.hostname = hostname;
        system.tier = tier_name;
        const auto& rows = classes[hostname];
        system.row_indices = rows;

        long long snum = 0;
        if (sy_snum_col >= 0 &&
            parse_signed_integer(class_value(hostname, sy_snum_col), snum)) {
            system.sy_snum = snum;
            system.sy_snum_valid = true;
        }
        long long pnum = 0;
        if (sy_pnum_col >= 0 &&
            parse_signed_integer(class_value(hostname, sy_pnum_col), pnum)) {
            system.sy_pnum = pnum;
            system.sy_pnum_valid = true;
        }

        for (std::size_t r : rows) {
            system.planets.push_back(
                {snapshot.rows[r][static_cast<std::size_t>(pl_name_col)], r});
            // Cross-identification annotation: pl_name base differs from
            // hostname and the base is NOT a distinct hostname (§4.2).
            const std::string& pl_name =
                snapshot.rows[r][static_cast<std::size_t>(pl_name_col)];
            const auto dot = pl_name.find('.');
            if (dot != std::string::npos) {
                const std::string base = pl_name.substr(0, dot);
                if (base != hostname && classes.find(base) == classes.end()) {
                    system.notes.push_back("cross_identification:" + pl_name);
                }
            }
        }
        std::sort(system.planets.begin(), system.planets.end(),
                  [](const SelectedPlanet& a, const SelectedPlanet& b) {
                      return a.pl_name < b.pl_name;
                  });
        if (system.sy_snum_valid && system.sy_snum >= 2) {
            system.notes.push_back(
                "multi_star(sy_snum=" + std::to_string(system.sy_snum) + ")");
        }
        return system;
    };

    result.systems.push_back(build_system(kReservedHostname, "reserved"));
    for (const std::string& hostname : eligible) {
        const auto it = tier_of.find(hostname);
        if (it == tier_of.end()) {
            continue; // overflow beyond the 100 slots is not selected
        }
        result.systems.push_back(build_system(hostname, it->second));
    }

    result.ok = true;
    return result;
}

} // namespace kepler::catalog
