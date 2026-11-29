/// @brief Файл содержит функции для сбора метрик для prometheus
///
/// @file tsu_vps_service — tsu_vps_service/core/service_logic/entities

#pragma once

#include <prometheus/registry.h>
#include <prometheus/counter.h>
#include <prometheus/histogram.h>
#include <prometheus/text_serializer.h>
#include <memory>

namespace service_logic
{

inline std::shared_ptr<prometheus::Registry> registry() {
    static auto r = std::make_shared<prometheus::Registry>();
    return r;
}
inline prometheus::Family<prometheus::Counter>& requestsFamily() {
    static auto& f = prometheus::BuildCounter()
        .Name("http_requests_total").Help("Total HTTP requests")
        .Register(*registry());
    return f;
}
inline prometheus::Family<prometheus::Histogram>& latencyFamily() {
    static auto& f = prometheus::BuildHistogram()
        .Name("http_request_duration_seconds")
        .Help("HTTP latency")
        .Register(*registry());
    return f;
}
}