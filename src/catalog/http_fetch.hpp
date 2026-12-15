#pragma once

// K1007-004 Phase B: provider-compliant HTTP fetch layer (assignment §4,
// provider-access-and-scaling.md §4).
//
// Compliance properties implemented here:
//   - one in-flight request per provider (serial calls only; no concurrency
//     anywhere in this module);
//   - bounded retries: at most policy.max_attempts total attempts, no
//     unbounded loops;
//   - bounded exponential backoff with equal jitter: delay for attempt k is
//     d/2 + u*d/2 where d = min(base * 2^(k-1), max_delay) and u ~ U[0,1),
//     so every delay lies in [d/2, d] (bounds pinned by tests);
//   - Retry-After respected (integer seconds or IMF-fixdate HTTP-date);
//     a Retry-After longer than policy.max_retry_after aborts the run
//     instead of sleeping unboundedly (repeated-throttling stop rule);
//   - HTTP 403 aborts immediately with AbortedBlocked: the provider blocked
//     the client, so the run stops for manual review. No endpoint/identity/
//     IP rotation or any other evasion exists in this module;
//   - response size cap enforced (transport aborts mid-download; the retry
//     wrapper re-checks as defense in depth);
//   - deterministic testability: transport, sleeper/clock and jitter source
//     are injected interfaces; SeededJitter gives reproducible delays.
//
// No secrets: URLs here are key-free TAP URLs; error texts never contain
// request bodies or credentials.

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <string>

namespace kepler::catalog {

struct HttpResponse {
    long status_code{0};
    std::string body;
    std::string retry_after; // raw header value (may be empty)
};

// Result of one transport-level attempt. `ok` is false only for
// transport-level failures (network, timeout); HTTP status codes live in
// the response. `size_cap_exceeded` marks a mid-download abort because the
// response exceeded the configured cap — never retryable.
struct TransportOutcome {
    bool ok{false};
    bool size_cap_exceeded{false};
    HttpResponse response;
    std::string error; // safe diagnostic (no body dumps, no secrets)
};

// Single-request transport. Implementations perform exactly one HTTP GET.
class ITransport {
public:
    virtual ~ITransport() = default;
    virtual TransportOutcome fetch(const std::string& url) = 0;
};

// Sleep + wall clock, injectable for deterministic tests.
class ISleeper {
public:
    virtual ~ISleeper() = default;
    virtual void sleep_milliseconds(long long milliseconds) = 0;
    virtual std::time_t now() const = 0;
};

// Uniform [0,1) jitter source.
class JitterSource {
public:
    virtual ~JitterSource() = default;
    virtual double uniform() = 0;
};

// Deterministic splitmix64 jitter source (tests, reproducible runs).
class SeededJitter final : public JitterSource {
public:
    explicit SeededJitter(std::uint64_t seed);
    double uniform() override;

private:
    std::uint64_t state_;
};

struct FetchPolicy {
    int max_attempts{3};                          // >= 1; hard cap
    std::chrono::milliseconds base_delay{2000};   // first backoff step
    std::chrono::milliseconds max_delay{30000};   // backoff ceiling
    std::size_t max_response_bytes{64U * 1024U * 1024U};
    long long max_retry_after_seconds{300};       // Retry-After ceiling
};

enum class FetchStatus {
    Success,
    AbortedBlocked,        // HTTP 403 — stop, no evasion, manual review
    AbortedHttp,           // non-retryable non-200 status
    AbortedRetryExhausted, // retryable failures used up max_attempts
    AbortedRetryAfterTooLong,
    AbortedSizeCap,
};

struct FetchResult {
    FetchStatus status{FetchStatus::AbortedHttp};
    std::string body; // valid only when status == Success
    int attempts{0};
    std::string error; // safe diagnostic (no body dumps, no secrets)
};

const char* fetch_status_text(FetchStatus status);

// Parses an HTTP-date per RFC 7231 (IMF-fixdate, e.g.
// "Sun, 06 Nov 1994 08:49:37 GMT"; the optional "Wkd, " prefix is
// accepted) into Unix epoch seconds. Returns false for anything else,
// including asctime.
bool parse_http_date(const std::string& text, std::time_t& epoch_out);

// Parses a Retry-After header value (integer seconds or HTTP-date) into a
// non-negative wait in milliseconds relative to `now`. Returns false when
// the value is absent/unparseable (callers then fall back to backoff).
bool parse_retry_after(const std::string& header_value, std::time_t now,
                       long long& wait_milliseconds_out);

// Performs the bounded fetch loop. Retryable conditions: transport
// failure, HTTP 429/500/502/503/504. Never retries 403 or other statuses.
// Deterministic given (transport script, sleeper script, jitter seed).
FetchResult fetch_with_retries(ITransport& transport, const FetchPolicy& policy,
                               const std::string& url, ISleeper& sleeper,
                               JitterSource& jitter);

// libcurl-backed transport (production). Enforces the response size cap
// mid-download and captures the Retry-After header. TLS certificate
// verification stays on (system CA store); redirects are NOT followed.
class CurlTransport final : public ITransport {
public:
    CurlTransport(std::size_t max_response_bytes,
                  std::chrono::seconds request_timeout,
                  std::chrono::seconds connect_timeout = std::chrono::seconds(15));
    TransportOutcome fetch(const std::string& url) override;

private:
    std::size_t max_response_bytes_;
    std::chrono::seconds request_timeout_;
    std::chrono::seconds connect_timeout_;
};

} // namespace kepler::catalog
