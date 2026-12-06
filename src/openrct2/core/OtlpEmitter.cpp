/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#ifndef DISABLE_HTTP

#    include "OtlpEmitter.h"

#    include "../Version.h"
#    include "Http.h"
#    include "Json.hpp"

#    include <chrono>

namespace OpenRCT2::Otlp
{
    static uint64_t UnixNanoNow()
    {
        auto now = std::chrono::system_clock::now();
        auto dur = now.time_since_epoch();
        return static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(dur).count());
    }

    static json_t BuildResourceAttributes()
    {
        auto attrs = json_t::array();
        auto addAttr = [&](const char* key, const char* val) {
            auto attr = json_t::object();
            attr["key"] = key;
            attr["value"] = json_t::object({ { "stringValue", val } });
            attrs.push_back(attr);
        };
        addAttr("service.name", "openrct2");
        addAttr("service.version", kOpenRCT2Version);
        return attrs;
    }

    OtlpEmitter::OtlpEmitter(std::string endpoint)
        : _endpoint(std::move(endpoint))
    {
    }

    void OtlpEmitter::EnqueueMetrics(const MetricSnapshot& snapshot)
    {
        std::lock_guard<std::mutex> lock(_metricsMutex);
        _pendingMetrics.push_back(snapshot);
    }

    void OtlpEmitter::EnqueueLog(LogRecord record)
    {
        std::lock_guard<std::mutex> lock(_logsMutex);
        _pendingLogs.push_back(std::move(record));
    }

    void OtlpEmitter::Flush()
    {
        auto now = std::chrono::steady_clock::now();

        // Drain metrics queue (every kMetricsInterval)
        if (now - _lastMetricsFlush >= kMetricsInterval)
        {
            _lastMetricsFlush = now;

            std::vector<MetricSnapshot> metricsBatch;
            {
                std::lock_guard<std::mutex> lock(_metricsMutex);
                if (!_pendingMetrics.empty())
                {
                    metricsBatch.assign(
                        std::make_move_iterator(_pendingMetrics.begin()),
                        std::make_move_iterator(_pendingMetrics.end()));
                    _pendingMetrics.clear();
                }
            }
            if (!metricsBatch.empty())
            {
                SendMetrics(metricsBatch);
            }
        }

        // Drain logs queue (every flush)
        std::vector<LogRecord> logsBatch;
        {
            std::lock_guard<std::mutex> lock(_logsMutex);
            if (!_pendingLogs.empty())
            {
                logsBatch.assign(
                    std::make_move_iterator(_pendingLogs.begin()),
                    std::make_move_iterator(_pendingLogs.end()));
                _pendingLogs.clear();
            }
        }
        if (!logsBatch.empty())
        {
            SendLogs(logsBatch);
        }
    }

    std::string OtlpEmitter::BuildMetricsJson(const MetricSnapshot& s, uint64_t timeUnixNano)
    {
        auto addGauge = [&](json_t& metricsArr, const char* name, const char* desc, const char* unit,
                            int64_t val) {
            auto m = json_t::object();
            m["name"] = name;
            m["description"] = desc;
            m["unit"] = unit;

            auto dp = json_t::object();
            dp["asInt"] = val;
            dp["timeUnixNano"] = timeUnixNano;

            auto gauge = json_t::object();
            gauge["dataPoints"] = json_t::array({ dp });
            m["gauge"] = gauge;

            metricsArr.push_back(m);
        };

        auto metricsArr = json_t::array();
        addGauge(metricsArr, "park.rating", "Park rating", "", s.parkRating);
        addGauge(metricsArr, "park.guests", "Number of guests in park", "", s.numGuests);
        addGauge(metricsArr, "park.cash", "Park cash", "cents", static_cast<int64_t>(s.cash));
        addGauge(metricsArr, "park.value", "Park value", "cents", static_cast<int64_t>(s.parkValue));
        addGauge(metricsArr, "park.company_value", "Company value", "cents", static_cast<int64_t>(s.companyValue));
        addGauge(metricsArr, "server.players", "Number of connected players", "", s.numPlayers);
        addGauge(metricsArr, "simulation.ticks", "Simulation tick count", "", s.currentTicks);

        auto scopeMetric = json_t::object();
        scopeMetric["scope"] = json_t::object({ { "name", "openrct2" } });
        scopeMetric["metrics"] = metricsArr;

        auto resourceMetric = json_t::object();
        resourceMetric["resource"] = json_t::object({ { "attributes", BuildResourceAttributes() } });
        resourceMetric["scopeMetrics"] = json_t::array({ scopeMetric });

        auto root = json_t::object();
        root["resourceMetrics"] = json_t::array({ resourceMetric });

        return root.dump();
    }

    std::string OtlpEmitter::BuildLogsJson(const std::vector<LogRecord>& records)
    {
        auto logRecordsArr = json_t::array();
        for (const auto& rec : records)
        {
            auto lr = json_t::object();
            lr["timeUnixNano"] = UnixNanoNow();
            lr["body"] = json_t::object({ { "stringValue", rec.body } });
            logRecordsArr.push_back(lr);
        }

        auto scopeLog = json_t::object();
        scopeLog["scope"] = json_t::object({ { "name", "openrct2" } });
        scopeLog["logRecords"] = logRecordsArr;

        auto resourceLog = json_t::object();
        resourceLog["resource"] = json_t::object({ { "attributes", BuildResourceAttributes() } });
        resourceLog["scopeLogs"] = json_t::array({ scopeLog });

        auto root = json_t::object();
        root["resourceLogs"] = json_t::array({ resourceLog });

        return root.dump();
    }

    void OtlpEmitter::SendMetrics(const std::vector<MetricSnapshot>& batch)
    {
        for (const auto& snap : batch)
        {
            uint64_t timeNs = UnixNanoNow();
            std::string json = BuildMetricsJson(snap, timeNs);

            Http::Request req;
            req.url = _endpoint + "/v1/metrics";
            req.method = Http::Method::post;
            req.body = std::move(json);
            req.header["Content-Type"] = "application/json";

            // Fire-and-forget async HTTP POST.
            static_cast<void>(Http::DoAsync(req, [](Http::Response& /*res*/) {}));
        }
    }

    void OtlpEmitter::SendLogs(const std::vector<LogRecord>& batch)
    {
        std::string json = BuildLogsJson(batch);

        Http::Request req;
        req.url = _endpoint + "/v1/logs";
        req.method = Http::Method::post;
        req.body = std::move(json);
        req.header["Content-Type"] = "application/json";

        // Fire-and-forget async HTTP POST.
        static_cast<void>(Http::DoAsync(req, [](Http::Response& /*res*/) {}));
    }

} // namespace OpenRCT2::Otlp

#endif // DISABLE_HTTP
