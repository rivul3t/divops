/// @brief
///
/// @file tsu_vps_service — tsu_vps_service/core/core_app/src

#include <cstdlib>
#include <string>

#include <drogon/drogon.h>
#include <tsu_vps_service/core/helpers/logger.h>
#include <tsu_vps_service/core/service_logic/entities/metrics.h>
#include <core/helpers/exception.h>

using namespace drogon;

namespace
{
std::string Env( const char* key, const char* fallback )
{
    const char* value = std::getenv( key );
    return ( value && *value ) ? value : fallback;
}
}

int main( int argc, char* argv[] )
{
    try
    {
        drogon::app().createDbClient(
            "postgresql",
            Env( "DB_HOST", "127.0.0.1" ),
            static_cast< unsigned short >( std::stoi( Env( "DB_PORT", "5432" ) ) ),
            Env( "DB_NAME", "service_db" ),
            Env( "DB_USER", "postgres" ),
            Env( "DB_PASSWORD", "11111111" ),
            1
        );

        // --- эндпоинт для Prometheus ---
        app().registerHandler("/metrics",
            [](const HttpRequestPtr&, std::function<void(const HttpResponsePtr&)>&& cb) {
                prometheus::TextSerializer s;
                auto resp = HttpResponse::newHttpResponse();
                resp->setContentTypeString("text/plain; version=0.0.4; charset=utf-8");
                resp->setBody(s.Serialize(service_logic::registry()->Collect()));
                cb(resp);
            }, {Get});

        // --- старт запроса: запоминаем время ---
        app().registerPreHandlingAdvice(
            [](const HttpRequestPtr& req, AdviceCallback&&, AdviceChainCallback&& next) {
                req->attributes()->insert("t0", std::chrono::steady_clock::now());
                next();
            });

        // --- счётчик и время отклика ---
        app().registerPostHandlingAdvice(
            [](const HttpRequestPtr& req, const HttpResponsePtr& resp) {
                // сам /metrics не метрим, чтобы не раздувать кардинальность скрейпом
                if (req->path() == "/metrics") return;

                std::string path = req->path();
                if (path.empty()) path = "unknown";

                service_logic::requestsFamily().Add({{"method", req->getMethodString()},
                                      {"path", path},
                                      {"status", std::to_string(resp->statusCode())}}).Increment();

                auto t0 = req->attributes()->get<std::chrono::steady_clock::time_point>("t0");
                double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                service_logic::latencyFamily().Add({{"method", req->getMethodString()}, {"path", path}},
                    prometheus::Histogram::BucketBoundaries{0.005,0.01,0.025,0.05,0.1,0.25,0.5,1,2.5,5})
                    .Observe(sec);
            });

        drogon::app().addListener( "0.0.0.0", 8080 );

        utils::Logger::Init( "tsu_vps_service", utils::LogLevel::Debug );

        APP_LOG_INFO( "tsu_service_app has started..." );
        drogon::app().run();
    }
    catch ( ... )
    {
        APP_LOG_ERROR( "tsu_service_app crashed..." );
        return -1;
    }

    APP_LOG_INFO( "tsu_service_app has successfully stopped..." );
    return 0;
}
