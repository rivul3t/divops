cmake_minimum_required(VERSION 3.6)

project(tsu_vps_service)

if(DEFINED ENV{DROGON_ROOT})
    list(APPEND CMAKE_PREFIX_PATH "$ENV{DROGON_ROOT}")
    message(STATUS "DROGON_ROOT задан: $ENV{DROGON_ROOT} (добавлен в CMAKE_PREFIX_PATH)")
endif()

if(DEFINED ENV{PROMETHEUS_CPP_ROOT})
    list(APPEND CMAKE_PREFIX_PATH "$ENV{PROMETHEUS_CPP_ROOT}")
    message(STATUS "PROMETHEUS_CPP_ROOT задан: $ENV{PROMETHEUS_CPP_ROOT}")
endif()

find_package(Drogon CONFIG REQUIRED)
find_package(prometheus-cpp CONFIG REQUIRED)

add_subdirectory( core )