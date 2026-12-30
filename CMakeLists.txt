cmake_minimum_required(VERSION 3.28)
project(multi-platform-chat VERSION 1.1.0 LANGUAGES CXX)

# The Windows module ABI matches OBS 33.0.3's Qt 6.11.1 / MSVC build.
# The core-only test build is independent of OBS.
option(CHAT_BUILD_PLUGIN "Build the OBS 33.0.3 Windows x64 module" ON)
if(CHAT_BUILD_PLUGIN)
    set(_tests_default OFF)
else()
    set(_tests_default ON)
endif()
option(CHAT_BUILD_TESTS "Build QtTest core tests (no OBS or platform credentials)" ${_tests_default})
if(NOT CHAT_BUILD_PLUGIN AND NOT CHAT_BUILD_TESTS)
    message(FATAL_ERROR "Enable CHAT_BUILD_PLUGIN and/or CHAT_BUILD_TESTS.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Do not compile placeholder native handlers or the unfinished custom source.
set(CHAT_CORE_SOURCES
    src/platform-handler.hpp
    src/chat-aggregator.cpp
    src/chat-aggregator.hpp
    src/websocket-server.cpp
    src/websocket-server.hpp
    src/platform-handlers/youtube-handler.cpp
    src/platform-handlers/youtube-handler.hpp
    src/platform-handlers/twitch-handler.cpp
    src/platform-handlers/twitch-handler.hpp
    src/platform-handlers/rumble-handler.cpp
    src/platform-handlers/rumble-handler.hpp
)

set(_qt_components Core Network WebSockets)
if(CHAT_BUILD_PLUGIN)
    if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR "The OBS package pipeline targets Windows x64 using MSVC. For core tests use -DCHAT_BUILD_PLUGIN=OFF.")
    endif()
    list(APPEND _qt_components Widgets)
endif()
if(CHAT_BUILD_TESTS)
    list(APPEND _qt_components Test)
endif()
if(CHAT_BUILD_PLUGIN)
    find_package(Qt6 6.11.1 EXACT CONFIG REQUIRED COMPONENTS ${_qt_components})
else()
    find_package(Qt6 6.5 CONFIG REQUIRED COMPONENTS ${_qt_components})
endif()

add_library(chat-core STATIC ${CHAT_CORE_SOURCES})
target_include_directories(chat-core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(chat-core PUBLIC Qt6::Core Qt6::Network Qt6::WebSockets)
target_compile_features(chat-core PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(chat-core PRIVATE /utf-8)
endif()

if(CHAT_BUILD_PLUGIN)
    find_package(libobs 33.0.3 EXACT CONFIG REQUIRED)
    find_package(obs-frontend-api 33.0.3 EXACT CONFIG REQUIRED)
    # Official SDK package exports OBS::obs-frontend-api; the in-source
    # OBS 33 build uses alias OBS::frontend-api.
    if(TARGET OBS::obs-frontend-api)
        set(_frontend_target OBS::obs-frontend-api)
    elseif(TARGET OBS::frontend-api)
        set(_frontend_target OBS::frontend-api)
    else()
        message(FATAL_ERROR "Official OBS frontend SDK target was not found.")
    endif()
    add_library(multi-platform-chat MODULE
        src/plugin-main.cpp
        src/chat-dock.cpp
        src/chat-dock.hpp
    )
    target_link_libraries(multi-platform-chat PRIVATE
        chat-core OBS::libobs ${_frontend_target} Qt6::Widgets)
    target_compile_options(multi-platform-chat PRIVATE /utf-8)
    set_target_properties(multi-platform-chat PROPERTIES
        PREFIX "" OUTPUT_NAME "multi-platform-chat")

    # Staging layout, not a global/live OBS install.
    if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
        set(CMAKE_INSTALL_PREFIX "${CMAKE_BINARY_DIR}/stage" CACHE PATH "Local package staging root" FORCE)
    endif()
    set(_module_dir "multi-platform-chat")
    install(TARGETS multi-platform-chat
        RUNTIME DESTINATION "${_module_dir}"
        LIBRARY DESTINATION "${_module_dir}"
        COMPONENT Runtime)
    # Only the matching supplemental WebSockets DLL; never replace host Qt DLLs.
    install(FILES "$<TARGET_FILE:Qt6::WebSockets>"
        DESTINATION "${_module_dir}" COMPONENT Runtime)
    install(DIRECTORY data/ DESTINATION "${_module_dir}/data" COMPONENT Runtime)
    install(DIRECTORY ui/ DESTINATION "${_module_dir}/data/ui" COMPONENT Runtime)
    install(FILES LICENSE DESTINATION "${_module_dir}/data" COMPONENT Runtime)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/browser-collector/manifest.json")
        install(DIRECTORY browser-collector/
            DESTINATION "browser-collector" COMPONENT Runtime
            PATTERN "node_modules" EXCLUDE PATTERN "test" EXCLUDE PATTERN "tests" EXCLUDE)
    endif()
endif()

if(CHAT_BUILD_TESTS)
    include(CTest)
    enable_testing()
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/core-tests.cpp")
        message(FATAL_ERROR "The requested core test source tests/core-tests.cpp is missing.")
    endif()
    add_executable(chat-core-tests tests/core-tests.cpp)
    target_link_libraries(chat-core-tests PRIVATE chat-core Qt6::Test)
    if(MSVC)
        target_compile_options(chat-core-tests PRIVATE /utf-8)
    endif()
    add_test(NAME chat-core COMMAND chat-core-tests)
    set_tests_properties(chat-core PROPERTIES TIMEOUT 60)
    add_executable(native-adapter-tests tests/native-adapters/native-adapter-fixtures.cpp)
    target_link_libraries(native-adapter-tests PRIVATE chat-core)
    if(MSVC)
        target_compile_options(native-adapter-tests PRIVATE /utf-8)
    endif()
    add_test(NAME native-adapters COMMAND native-adapter-tests)
    set_tests_properties(native-adapters PROPERTIES TIMEOUT 60)
endif()


