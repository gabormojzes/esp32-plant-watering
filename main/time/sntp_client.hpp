#pragma once

#include <optional>

#include "time/time_provider.hpp"
#include "time/time_source.hpp"

// The time from an NTP server, through ESP-IDF's SNTP client, which syncs again
// on its own in lwIP's task. A program holds one, because ESP-IDF hands every
// sync to a single function.
class SntpClient : public TimeProvider {
public:
    struct Config {
        // A domain name or a dotted IPv4 address. ESP-IDF's SNTP client keeps the
        // pointer for as long as it runs.
        const char* server;
    };

    explicit SntpClient(const Config& config);
    void start() override;
    void resync() override;
    [[nodiscard]] std::optional<TimeSample> poll() override;
    TimeSource source() const override;

private:
    [[nodiscard]] bool bring_up();

    Config config_{};
    bool started_{false};
};
