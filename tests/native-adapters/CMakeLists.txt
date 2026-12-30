cmake_minimum_required(VERSION 3.16)
project(tcw_native_adapter_fixtures LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 REQUIRED COMPONENTS Core Network WebSockets)
set(src "${CMAKE_CURRENT_LIST_DIR}/../../src")
add_executable(native_adapter_fixtures
    native-adapter-fixtures.cpp
    "${src}/platform-handler.hpp"
    "${src}/platform-handlers/youtube-handler.hpp"
    "${src}/platform-handlers/youtube-handler.cpp"
    "${src}/platform-handlers/twitch-handler.hpp"
    "${src}/platform-handlers/twitch-handler.cpp"
    "${src}/platform-handlers/rumble-handler.hpp"
    "${src}/platform-handlers/rumble-handler.cpp")
target_link_libraries(native_adapter_fixtures PRIVATE Qt6::Core Qt6::Network Qt6::WebSockets)
enable_testing()
add_test(NAME native_adapter_fixtures COMMAND native_adapter_fixtures)