// K1007-004 Phase B: provider-compliant fetch layer implementation (see
// http_fetch.hpp).

#include "catalog/http_fetch.hpp"

#include <curl/curl.h>

#include <algorithm>
#include <cctype>
#include <mutex>

namespace kepler::catalog {
namespace {

// ── HTTP date / Retry-After helpers ──────────────────────────────────────

int month_index(std::string_view name) {
    static constexpr const char* kMonths[] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    for (int i = 0; i < 12; ++i) {
        if (name == kMonths[i]) {
            return i;
        }
    }
    return -1;
}

// Howard Hinnant's days_from_civil: days between 1970-01-01 and y-m-d
// (negative before the epoch).
std::time_t days_from_civil(int y, unsigned m, unsigned d) {
    y -= (m <= 2) ? 1 : 0;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153U * (m + (m > 2 ? -3U : 9U)) + 2U) / 5U + d - 1U;
    const unsigned doe = yoe * 365U + yoe / 4U - yoe / 100U + doy;
    return static_cast<std::time_t>(era) * 146097LL +
           static_cast<std::time_t>(doe) - 719468LL;
}

bool parse_two_digits(const std::string& text, std::size_t& pos, int& out) {
    if (pos + 2 > text.size()) {
        return false;
    }
    const char a = text[pos];
    const char b = text[pos + 1];
    if (a < '0' || a > '9' || b < '0' || b > '9') {
        return false;
    }
    out = (a - '0') * 10 + (b - '0');
    pos += 2;
    return true;
}

bool parse_four_digits(const std::string& text, std::size_t& pos, int& out) {
    if (pos + 4 > text.size()) {
        return false;
    }
    int value = 0;
    for (int i = 0; i < 4; ++i) {
        const char c = text[pos + static_cast<std::size_t>(i)];
        if (c < '0' || c > '9') {
            return false;
        }
        value = value * 10 + (c - '0');
    }
    out = value;
    pos += 4;
    return true;
}

bool skip_spaces(const std::string& text, std::size_t& pos) {
    if (pos < text.size() && text[pos] == ' ') {
        ++pos;
        return true;
    }
    return false;
}

bool finish_time(const std::string& text, std::size_t& pos, int& hour,
                 int& minute, int& second) {
    // IMF-fixdate time is HH:MM:SS with no internal whitespace.
    if (!parse_two_digits(text, pos, hour) ||
        text.compare(pos, 1, ":") != 0) {
        return false;
    }
    ++pos;
    if (!parse_two_digits(text, pos, minute) ||
        text.compare(pos, 1, ":") != 0) {
        return false;
    }
    ++pos;
    if (!parse_two_digits(text, pos, second)) {
        return false;
    }
    return hour >= 0 && hour <= 23 && minute >= 0 && minute <= 59 &&
           second >= 0 && second <= 59;
}

bool valid_ymd(int year, unsigned month, unsigned day) {
    if (year < 1970 || year > 9999) {
        return false;
    }
    if (month < 1 || month > 12) {
        return false;
    }
    static constexpr unsigned kDaysInMonth[] = {31, 28, 31, 30, 31, 30,
                                                31, 31, 30, 31, 30, 31};
    unsigned limit = kDaysInMonth[month - 1];
    if (month == 2 && (year % 4 == 0 && (year % 100 != 0 || year % 400 == 0))) {
        limit = 29;
    }
    return day >= 1 && day <= limit;
}

} // namespace

SeededJitter::SeededJitter(std::uint64_t seed) : state_(seed) {}

double SeededJitter::uniform() {
    state_ += 0x9e3779b97f4a7c15ULL;
    std::uint64_t z = state_;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    z = z ^ (z >> 31);
    return static_cast<double>(z) / 18446744073709551616.0; // [0,1)
}

bool parse_http_date(const std::string& text, std::time_t& epoch_out) {
    // IMF-fixdate: "Sun, 06 Nov 1994 08:49:37 GMT" (weekday optional
    // prefix is not accepted; servers emit the full form).
    std::size_t pos = 0;
    // Optional "Wkd, " prefix.
    if (text.size() >= 5 && text[3] == ',' && text[4] == ' ') {
        pos = 5;
    }
    int day = 0;
    if (!parse_two_digits(text, pos, day) || !skip_spaces(text, pos)) {
        return false;
    }
    if (pos + 3 > text.size()) {
        return false;
    }
    const int month_idx = month_index(text.substr(pos, 3));
    if (month_idx < 0) {
        return false;
    }
    pos += 3;
    if (!skip_spaces(text, pos)) {
        return false;
    }
    int year = 0;
    if (!parse_four_digits(text, pos, year) || !skip_spaces(text, pos)) {
        return false;
    }
    int hour = 0, minute = 0, second = 0;
    if (!finish_time(text, pos, hour, minute, second)) {
        return false;
    }
    if (!skip_spaces(text, pos) || text.compare(pos, 3, "GMT") != 0) {
        return false;
    }
    pos += 3;
    if (pos != text.size()) {
        return false;
    }
    if (!valid_ymd(year, static_cast<unsigned>(month_idx + 1),
                   static_cast<unsigned>(day))) {
        return false;
    }
    epoch_out = days_from_civil(year, static_cast<unsigned>(month_idx + 1),
                                static_cast<unsigned>(day)) * 86400LL +
                hour * 3600LL + minute * 60LL + second;
    return true;
}

bool parse_retry_after(const std::string& header_value, std::time_t now,
                       long long& wait_milliseconds_out) {
    // Trim surrounding whitespace.
    std::size_t begin = 0;
    std::size_t end = header_value.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(header_value[begin]))) {
        ++begin;
    }
    while (end > begin &&
           std::isspace(static_cast<unsigned char>(header_value[end - 1]))) {
        --end;
    }
    const std::string value = header_value.substr(begin, end - begin);
    if (value.empty()) {
        return false;
    }
    // Integer seconds form.
    bool all_digits = true;
    for (const char c : value) {
        if (c < '0' || c > '9') {
            all_digits = false;
            break;
        }
    }
    if (all_digits && value.size() <= 15) {
        long long seconds = 0;
        for (const char c : value) {
            seconds = seconds * 10LL + (c - '0');
        }
        wait_milliseconds_out = seconds * 1000LL;
        return true;
    }
    // HTTP-date form.
    std::time_t epoch = 0;
    if (parse_http_date(value, epoch)) {
        const long long delta =
            static_cast<long long>(epoch - now) * 1000LL;
        wait_milliseconds_out = delta > 0 ? delta : 0LL;
        return true;
    }
    return false;
}

const char* fetch_status_text(FetchStatus status) {
    switch (status) {
    case FetchStatus::Success:
        return "success";
    case FetchStatus::AbortedBlocked:
        return "aborted:provider-blocked";
    case FetchStatus::AbortedHttp:
        return "aborted:http-error";
    case FetchStatus::AbortedRetryExhausted:
        return "aborted:retries-exhausted";
    case FetchStatus::AbortedRetryAfterTooLong:
        return "aborted:retry-after-too-long";
    case FetchStatus::AbortedSizeCap:
        return "aborted:response-size-cap";
    }
    return "aborted:unknown";
}

namespace {

bool retryable_status(long status) {
    return status == 429 || status == 500 || status == 502 || status == 503 ||
           status == 504;
}

long long backoff_milliseconds(const FetchPolicy& policy, int attempt) {
    long long delay = policy.base_delay.count();
    for (int k = 1; k < attempt; ++k) {
        if (delay >= policy.max_delay.count()) {
            break;
        }
        delay *= 2;
    }
    return std::min<long long>(
        delay, static_cast<long long>(policy.max_delay.count()));
}

} // namespace

FetchResult fetch_with_retries(ITransport& transport, const FetchPolicy& policy,
                               const std::string& url, ISleeper& sleeper,
                               JitterSource& jitter) {
    FetchResult result;
    if (policy.max_attempts < 1) {
        result.error = "fetch policy requires max_attempts >= 1";
        return result;
    }
    for (int attempt = 1; attempt <= policy.max_attempts; ++attempt) {
        result.attempts = attempt;
        const TransportOutcome outcome = transport.fetch(url);

        if (outcome.size_cap_exceeded) {
            result.status = FetchStatus::AbortedSizeCap;
            result.error =
                "response exceeded the configured max_response_bytes cap";
            return result;
        }
        if (!outcome.ok) {
            // Transport-level failure: retryable until attempts are used.
            if (attempt < policy.max_attempts) {
                const long long d = backoff_milliseconds(policy, attempt);
                const double u = jitter.uniform();
                sleeper.sleep_milliseconds(d / 2 +
                                           static_cast<long long>(u * (d / 2)));
                continue;
            }
            result.status = FetchStatus::AbortedRetryExhausted;
            result.error = "transport failure after " +
                           std::to_string(attempt) + " attempt(s): " +
                           outcome.error;
            return result;
        }

        const long status = outcome.response.status_code;
        if (status == 200) {
            if (outcome.response.body.size() > policy.max_response_bytes) {
                result.status = FetchStatus::AbortedSizeCap;
                result.error = "response body exceeds the configured cap "
                               "(defense-in-depth check)";
                return result;
            }
            result.status = FetchStatus::Success;
            result.body = std::move(outcome.response.body);
            return result;
        }
        if (status == 403) {
            // Provider-side block: stop immediately. No retry, no evasion.
            result.status = FetchStatus::AbortedBlocked;
            result.error = "HTTP 403: the provider blocked the request; "
                           "stopping without evasion (manual review required)";
            return result;
        }
        if (!retryable_status(status)) {
            result.status = FetchStatus::AbortedHttp;
            result.error = "HTTP " + std::to_string(status) +
                           " (non-retryable)";
            return result;
        }

        // Retryable status: bounded backoff, honoring Retry-After when
        // parseable and within the ceiling.
        if (attempt >= policy.max_attempts) {
            result.status = FetchStatus::AbortedRetryExhausted;
            result.error = "HTTP " + std::to_string(status) +
                           " persisted after " + std::to_string(attempt) +
                           " attempt(s)";
            return result;
        }
        long long wait_ms = 0;
        const bool have_retry_after =
            parse_retry_after(outcome.response.retry_after, sleeper.now(),
                              wait_ms);
        if (have_retry_after &&
            wait_ms > policy.max_retry_after_seconds * 1000LL) {
            result.status = FetchStatus::AbortedRetryAfterTooLong;
            result.error = "Retry-After wait " + std::to_string(wait_ms / 1000) +
                           "s exceeds the configured ceiling " +
                           std::to_string(policy.max_retry_after_seconds) +
                           "s; treating repeated throttling as a stop signal";
            return result;
        }
        const long long d = backoff_milliseconds(policy, attempt);
        const double u = jitter.uniform();
        long long delay = d / 2 + static_cast<long long>(u * (d / 2));
        if (have_retry_after) {
            delay = std::max(delay, wait_ms);
        }
        sleeper.sleep_milliseconds(delay);
    }
    // Unreachable: the loop always returns on the last attempt.
    result.status = FetchStatus::AbortedRetryExhausted;
    result.error = "internal: retry loop exited without a result";
    return result;
}

// ── libcurl transport ────────────────────────────────────────────────────

namespace {

struct CurlGlobalInit {
    CurlGlobalInit() { curl_global_init(CURL_GLOBAL_DEFAULT); }
    ~CurlGlobalInit() { curl_global_cleanup(); }
};

CurlGlobalInit& curl_global() {
    static CurlGlobalInit instance; // constructed once, thread-safe (C++11)
    return instance;
}

struct WriteState {
    std::string* body;
    std::size_t cap;
    bool exceeded{false};
};

std::size_t write_callback(char* ptr, std::size_t size, std::size_t nmemb,
                           void* userdata) {
    auto* state = static_cast<WriteState*>(userdata);
    const std::size_t total = size * nmemb;
    if (state->body->size() + total > state->cap) {
        state->exceeded = true;
        return 0; // abort the transfer
    }
    state->body->append(ptr, total);
    return total;
}

std::size_t header_callback(char* buffer, std::size_t size, std::size_t nmemb,
                            void* userdata) {
    auto* out = static_cast<std::string*>(userdata);
    const std::size_t total = size * nmemb;
    static constexpr std::string_view kKey = "retry-after:";
    if (total >= kKey.size()) {
        bool match = true;
        for (std::size_t i = 0; i < kKey.size(); ++i) {
            char c = buffer[i];
            if (c >= 'A' && c <= 'Z') {
                c = static_cast<char>(c - 'A' + 'a');
            }
            if (c != kKey[i]) {
                match = false;
                break;
            }
        }
        if (match) {
            out->assign(buffer + kKey.size(), total - kKey.size());
            while (!out->empty() &&
                   (out->back() == '\r' || out->back() == '\n' ||
                    out->back() == ' ' || out->back() == '\t')) {
                out->pop_back();
            }
        }
    }
    return total;
}

struct EasyHandleGuard {
    CURL* handle;
    ~EasyHandleGuard() {
        if (handle != nullptr) {
            curl_easy_cleanup(handle);
        }
    }
};

} // namespace

CurlTransport::CurlTransport(std::size_t max_response_bytes,
                             std::chrono::seconds request_timeout,
                             std::chrono::seconds connect_timeout)
    : max_response_bytes_(max_response_bytes),
      request_timeout_(request_timeout),
      connect_timeout_(connect_timeout) {}

TransportOutcome CurlTransport::fetch(const std::string& url) {
    curl_global();
    TransportOutcome outcome;
    CURL* easy = curl_easy_init();
    if (easy == nullptr) {
        outcome.error = "curl_easy_init failed";
        return outcome;
    }
    EasyHandleGuard guard{easy};

    HttpResponse response;
    WriteState write_state{&response.body, max_response_bytes_};

    curl_easy_setopt(easy, CURLOPT_URL, url.c_str());
    curl_easy_setopt(easy, CURLOPT_HTTPGET, 1L);
    curl_easy_setopt(easy, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(easy, CURLOPT_WRITEFUNCTION, write_callback);
    curl_easy_setopt(easy, CURLOPT_WRITEDATA, &write_state);
    curl_easy_setopt(easy, CURLOPT_HEADERFUNCTION, header_callback);
    curl_easy_setopt(easy, CURLOPT_HEADERDATA, &response.retry_after);
    curl_easy_setopt(easy, CURLOPT_TIMEOUT,
                     static_cast<long>(request_timeout_.count()));
    curl_easy_setopt(easy, CURLOPT_CONNECTTIMEOUT,
                     static_cast<long>(connect_timeout_.count()));
    curl_easy_setopt(easy, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(easy, CURLOPT_USERAGENT,
                     "kepler1007-catalog/K1007-004 "
                     "(NASA Exoplanet Archive consumer; development use)");
    // TLS certificate verification remains enabled (system CA store);
    // no redirect following, no identity rotation.

    const CURLcode rc = curl_easy_perform(easy);
    if (rc != CURLE_OK) {
        outcome.error = std::string("curl: ") + curl_easy_strerror(rc);
        if (write_state.exceeded) {
            outcome.size_cap_exceeded = true;
        }
        return outcome;
    }
    long status = 0;
    curl_easy_getinfo(easy, CURLINFO_RESPONSE_CODE, &status);
    outcome.ok = true;
    outcome.response.status_code = status;
    outcome.response.body = std::move(response.body);
    outcome.response.retry_after = std::move(response.retry_after);
    return outcome;
}

} // namespace kepler::catalog
