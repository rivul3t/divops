/// @brief
///
/// @file tsu_vps_service — tsu_vps_service/core/core_app/src

#include <chrono>
#include <cstdlib>
#include <functional>
#include <string>

#include <drogon/drogon.h>
#include <tsu_vps_service/core/helpers/logger.h>
#include <tsu_vps_service/core/service_logic/entities/metrics.h>
#include <core/helpers/exception.h>

// using namespace drogon;  <-- УБРАНО: конфликт drogon::utils и ::utils

namespace
{
std::string Env( const char* key, const char* fallback )
{
    const char* value = std::getenv( key );
    return ( value && *value ) ? value : fallback;
}

// /logic/user/42 -> /logic/user/{id}, чтобы не раздувать число серий
std::string NormalizePath( const std::string& path )
{
    if ( path.empty() ) return "unknown";

    std::string out;
    size_t i = 0;
    while ( i < path.size() )
    {
        if ( path[i] != '/' )
        {
            out += path[i++];
            continue;
        }
        out += '/';
        ++i;
        size_t j = path.find( '/', i );
        if ( j == std::string::npos ) j = path.size();
        std::string seg = path.substr( i, j - i );
        bool numeric = !seg.empty() &&
            seg.find_first_not_of( "0123456789" ) == std::string::npos;
        out += numeric ? "{id}" : seg;
        i = j;
    }
    return out;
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
        drogon::app().registerHandler( "/metrics",
            []( const drogon::HttpRequestPtr&,
                std::function<void( const drogon::HttpResponsePtr& )>&& cb )
            {
                prometheus::TextSerializer s;
                auto resp = drogon::HttpResponse::newHttpResponse();
                resp->setContentTypeString( "text/plain; version=0.0.4; charset=utf-8" );
                resp->setBody( s.Serialize( service_logic::registry()->Collect() ) );
                cb( resp );
            }, { drogon::Get } );

        // --- старт запроса: запоминаем время ---
        drogon::app().registerPreHandlingAdvice(
            []( const drogon::HttpRequestPtr& req,
                drogon::AdviceCallback&&,
                drogon::AdviceChainCallback&& next )
            {
                req->attributes()->insert( "t0", std::chrono::steady_clock::now() );
                next();
            } );

        // --- счётчик и время отклика ---
        drogon::app().registerPostHandlingAdvice(
            []( const drogon::HttpRequestPtr& req, const drogon::HttpResponsePtr& resp )
            {
                if ( req->path() == "/metrics" ) return;

                const std::string path = NormalizePath( req->path() );

                service_logic::requestsFamily().Add( {
                    { "method", req->getMethodString() },
                    { "path", path },
                    { "status", std::to_string( resp->statusCode() ) } } ).Increment();

                auto now = std::chrono::steady_clock::now();
                auto t0 = now;
                if ( req->attributes()->find( "t0" ) )
                    t0 = req->attributes()->get<std::chrono::steady_clock::time_point>( "t0" );
                double sec = std::chrono::duration<double>( now - t0 ).count();

                service_logic::latencyFamily().Add(
                    { { "method", req->getMethodString() }, { "path", path } },
                    prometheus::Histogram::BucketBoundaries{
                        0.005, 0.01, 0.025, 0.05, 0.1, 0.25, 0.5, 1, 2.5, 5 } )
                    .Observe( sec );
            } );

        drogon::app().addListener( "0.0.0.0", 8080 );

        ::utils::Logger::Init( "tsu_vps_service", ::utils::LogLevel::Debug );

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