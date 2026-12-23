cmake_minimum_required(VERSION 3.16)

project(MGRR-Online VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(MGRR_BUILD_TESTS "Build the MGRR-Online test suite" ON)
option(MGRR_BUILD_ASI_PLUGIN "Build the Windows ASI plugin scaffold" ON)
option(MGRR_SANITIZE "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

add_library(mgrro_core STATIC
    src/wire.cpp
    src/protocol.cpp
    src/transport.cpp
    src/reliability.cpp
    src/session.cpp
    src/game_state.cpp
    src/mock_game.cpp
    src/simulation.cpp
)
target_include_directories(mgrro_core PUBLIC include)

if(WIN32)
    target_compile_definitions(mgrro_core PUBLIC
        NOMINMAX
        WIN32_LEAN_AND_MEAN
        _WIN32_WINNT=0x0601
        _CRT_SECURE_NO_WARNINGS
    )
    target_link_libraries(mgrro_core PUBLIC ws2_32 bcrypt)
else()
    target_compile_options(mgrro_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(MGRR_SANITIZE AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(mgrro_core PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(mgrro_core PUBLIC -fsanitize=address,undefined)
endif()

add_executable(mgro_cli src/cli.cpp)
target_link_libraries(mgro_cli PRIVATE mgrro_core)
target_compile_definitions(mgro_cli PRIVATE MGRR_ONLINE_VERSION="${PROJECT_VERSION}")
if(NOT WIN32)
    target_compile_options(mgro_cli PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(MGRR_BUILD_ASI_PLUGIN AND WIN32)
    add_library(mgro_asi SHARED src/windows/asi_entry.cpp)
    target_link_libraries(mgro_asi PRIVATE mgrro_core)
    target_compile_definitions(mgro_asi PRIVATE MGRR_ASI_PLUGIN=1)
    set_target_properties(mgro_asi PROPERTIES
        PREFIX ""
        OUTPUT_NAME "MGRROnline"
        SUFFIX ".asi"
    )
endif()

if(MGRR_BUILD_TESTS)
    enable_testing()
    add_executable(mgro_tests
        tests/test_main.cpp
        tests/test_protocol.cpp
        tests/test_crypto.cpp
        tests/test_reliability.cpp
        tests/test_session.cpp
        tests/test_game_state.cpp
        tests/test_simulation.cpp
        tests/test_security.cpp
    )
    target_link_libraries(mgro_tests PRIVATE mgrro_core)
    target_include_directories(mgro_tests PRIVATE include tests)
    if(NOT WIN32)
        target_compile_options(mgro_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME mgro_tests COMMAND mgro_tests)
    set_tests_properties(mgro_tests PROPERTIES TIMEOUT 240)
endif()
