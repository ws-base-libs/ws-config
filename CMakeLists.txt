cmake_minimum_required(VERSION 3.28)

project(ws-config
    VERSION 0.1.0
    DESCRIPTION "JSON config loading, schema validation and tree merging for C++23"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Compose, never vendor. Uses the consumer's copy when it already has one, and a
# PRIVATE FetchContent name so it can never collide with a consumer's declaration.
foreach(dep ws-error nlohmann_json)
    if(NOT TARGET ${dep} AND NOT TARGET nlohmann_json::nlohmann_json)
        include(FetchContent)
        if(dep STREQUAL "ws-error")
            FetchContent_Declare(ws_config_dep_ws_error
                GIT_REPOSITORY https://github.com/ws-base-libs/ws-error
                GIT_TAG        v0.2.0)
            FetchContent_MakeAvailable(ws_config_dep_ws_error)
        else()
            FetchContent_Declare(ws_config_dep_nlohmann
                GIT_REPOSITORY https://github.com/nlohmann/json
                GIT_TAG        v3.11.3)
            FetchContent_MakeAvailable(ws_config_dep_nlohmann)
        endif()
    endif()
endforeach()

add_library(ws-config STATIC src/config.cpp)
add_library(ws-config::ws-config ALIAS ws-config)

target_include_directories(ws-config PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)

target_link_libraries(ws-config PUBLIC ws-error nlohmann_json::nlohmann_json)
target_compile_features(ws-config PUBLIC cxx_std_23)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(WS_CONFIG_STANDALONE ON)
else()
    set(WS_CONFIG_STANDALONE OFF)
endif()
option(WS_CONFIG_BUILD_TESTS "Build ws-config's standalone test suite" ${WS_CONFIG_STANDALONE})

if(WS_CONFIG_BUILD_TESTS)
    enable_testing()
    include(FetchContent)
    FetchContent_Declare(ws_config_gtest
        GIT_REPOSITORY https://github.com/google/googletest
        GIT_TAG        v1.14.0)
    FetchContent_MakeAvailable(ws_config_gtest)

    add_executable(config_test tests/test_config.cpp)
    target_link_libraries(config_test PRIVATE ws-config GTest::gtest_main)
    target_compile_options(config_test PRIVATE -Wall -Wextra -Werror)
    add_test(NAME ws-config.all COMMAND config_test)
endif()
