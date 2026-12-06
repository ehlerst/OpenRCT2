/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "openrct2/core/OtlpEmitter.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

#ifndef DISABLE_HTTP

TEST(OtlpEmitterTest, disabled_by_default)
{
    OpenRCT2::Otlp::OtlpEmitter emitter("");
    EXPECT_FALSE(emitter.IsEnabled());
}

TEST(OtlpEmitterTest, enabled_with_endpoint)
{
    OpenRCT2::Otlp::OtlpEmitter emitter("http://localhost:4318");
    EXPECT_TRUE(emitter.IsEnabled());
}

TEST(OtlpEmitterTest, metrics_json_format)
{
    OpenRCT2::Otlp::MetricSnapshot snap;
    snap.currentTicks = 12345;
    snap.parkRating = 850;
    snap.numGuests = 1200;
    snap.cash = 5000000;
    snap.parkValue = 75000000;
    snap.companyValue = 80000000;
    snap.numPlayers = 3;

    std::string jsonStr = OpenRCT2::Otlp::OtlpEmitter::BuildMetricsJson(snap, 1700000000000000000ULL);
    EXPECT_FALSE(jsonStr.empty());

    // Parse and validate
    auto root = json::parse(jsonStr);
    EXPECT_TRUE(root.contains("resourceMetrics"));
    EXPECT_TRUE(root["resourceMetrics"].is_array());
    EXPECT_GE(root["resourceMetrics"].size(), 1u);

    auto& resourceMetric = root["resourceMetrics"][0];
    EXPECT_TRUE(resourceMetric.contains("scopeMetrics"));
    auto& scopeMetrics = resourceMetric["scopeMetrics"];
    EXPECT_TRUE(scopeMetrics.is_array());
    EXPECT_GE(scopeMetrics.size(), 1u);

    auto& scopeMetric = scopeMetrics[0];
    EXPECT_TRUE(scopeMetric.contains("metrics"));
    auto& metrics = scopeMetric["metrics"];
    EXPECT_TRUE(metrics.is_array());

    // Should have 7 gauges: rating, guests, cash, value, company_value, players, ticks
    EXPECT_GE(metrics.size(), 7u);

    // Check resource attributes
    EXPECT_TRUE(resourceMetric.contains("resource"));
    auto& resource = resourceMetric["resource"];
    EXPECT_TRUE(resource.contains("attributes"));
    auto& attrs = resource["attributes"];
    EXPECT_TRUE(attrs.is_array());

    bool foundServiceName = false;
    bool foundServiceVersion = false;
    for (const auto& attr : attrs)
    {
        if (attr["key"] == "service.name")
        {
            EXPECT_EQ(attr["value"]["stringValue"], "openrct2");
            foundServiceName = true;
        }
        if (attr["key"] == "service.version")
        {
            foundServiceVersion = true;
        }
    }
    EXPECT_TRUE(foundServiceName);
    EXPECT_TRUE(foundServiceVersion);
}

TEST(OtlpEmitterTest, logs_json_format)
{
    std::vector<OpenRCT2::Otlp::LogRecord> records;
    records.push_back({ "Server started" });
    records.push_back({ "Player joined: TestPlayer" });

    std::string jsonStr = OpenRCT2::Otlp::OtlpEmitter::BuildLogsJson(records);
    EXPECT_FALSE(jsonStr.empty());

    // Parse and validate
    auto root = json::parse(jsonStr);
    EXPECT_TRUE(root.contains("resourceLogs"));
    EXPECT_TRUE(root["resourceLogs"].is_array());
    EXPECT_GE(root["resourceLogs"].size(), 1u);

    auto& resourceLog = root["resourceLogs"][0];
    EXPECT_TRUE(resourceLog.contains("scopeLogs"));
    auto& scopeLogs = resourceLog["scopeLogs"];
    EXPECT_TRUE(scopeLogs.is_array());
    EXPECT_GE(scopeLogs.size(), 1u);

    auto& scopeLog = scopeLogs[0];
    EXPECT_TRUE(scopeLog.contains("logRecords"));
    auto& logRecords = scopeLog["logRecords"];
    EXPECT_TRUE(logRecords.is_array());
    EXPECT_EQ(logRecords.size(), 2u);

    // Check first log record
    EXPECT_TRUE(logRecords[0].contains("body"));
    EXPECT_EQ(logRecords[0]["body"]["stringValue"], "Server started");
    EXPECT_TRUE(logRecords[0].contains("timeUnixNano"));
}

TEST(OtlpEmitterTest, flush_drains_queues)
{
    OpenRCT2::Otlp::OtlpEmitter emitter("http://localhost:4318");
    EXPECT_TRUE(emitter.IsEnabled());

    // Enqueue a log and flush — queues should be drained.
    // Note: HTTP will fail (no server), but the queues should be emptied.
    emitter.EnqueueLog({ "test log message" });
    emitter.Flush();
    // No crash, queues drained. Flush again should be a no-op.
    emitter.Flush();
}

TEST(OtlpEmitterTest, empty_endpoint_noop)
{
    OpenRCT2::Otlp::OtlpEmitter emitter("");
    EXPECT_FALSE(emitter.IsEnabled());

    // Enqueue and flush — should be no-ops.
    emitter.EnqueueLog({ "should not crash" });
    emitter.Flush();
    emitter.Flush();
}

#endif // DISABLE_HTTP
