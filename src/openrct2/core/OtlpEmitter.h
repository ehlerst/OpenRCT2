/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#ifndef DISABLE_HTTP

#    include "Money.hpp"

#    include <chrono>
#    include <cstdint>
#    include <deque>
#    include <mutex>
#    include <string>
#    include <vector>

namespace OpenRCT2::Otlp
{
    struct MetricSnapshot
    {
        uint32_t currentTicks;
        uint16_t parkRating;
        uint32_t numGuests;
        money64 cash;
        money64 parkValue;
        money64 companyValue;
        int32_t numPlayers;
    };

    struct LogRecord
    {
        std::string body;
    };

    class OtlpEmitter
    {
    public:
        explicit OtlpEmitter(std::string endpoint);
        ~OtlpEmitter() = default;

        void EnqueueMetrics(const MetricSnapshot& snapshot);
        void EnqueueLog(LogRecord record);

        // Drains queues and fires async HTTP requests. Non-blocking.
        void Flush();

        bool IsEnabled() const
        {
            return !_endpoint.empty();
        }

        // Exposed for testing.
        static std::string BuildMetricsJson(const MetricSnapshot& s, uint64_t timeUnixNano);
        static std::string BuildLogsJson(const std::vector<LogRecord>& records);

    private:
        std::string _endpoint;

        std::mutex _metricsMutex;
        std::deque<MetricSnapshot> _pendingMetrics;

        std::mutex _logsMutex;
        std::deque<LogRecord> _pendingLogs;

        std::chrono::steady_clock::time_point _lastMetricsFlush{};
        static constexpr auto kMetricsInterval = std::chrono::seconds(10);

        void SendMetrics(const std::vector<MetricSnapshot>& batch);
        void SendLogs(const std::vector<LogRecord>& batch);
    };

} // namespace OpenRCT2::Otlp

#endif // DISABLE_HTTP
