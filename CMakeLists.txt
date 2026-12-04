cmake_minimum_required(VERSION 3.20)
project(PigCountryKill VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(PIG_ENABLE_ASAN "Enable AddressSanitizer (MSVC /fsanitize=address)" OFF)
option(PIG_ENABLE_CRT_LEAK_CHECK "Enable MSVC Debug CRT memory leak checkpoint assertions" OFF)

function(pig_apply_warnings target_name)
    if(MSVC)
        target_compile_options(${target_name} PRIVATE /W4 /utf-8 /permissive- /EHsc)
        target_compile_definitions(${target_name} PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
        if(PIG_ENABLE_ASAN)
            target_compile_options(${target_name} PRIVATE /fsanitize=address /Zi)
            target_link_options(${target_name} PRIVATE /DEBUG)
        endif()
        if(PIG_ENABLE_CRT_LEAK_CHECK)
            target_compile_definitions(${target_name} PRIVATE PIG_CRT_LEAK_CHECK=1)
        endif()
    else()
        target_compile_options(${target_name} PRIVATE
            -Wall -Wextra -Wshadow -Werror=overflow
            -finput-charset=UTF-8 -fexec-charset=UTF-8)
        if(CMAKE_BUILD_TYPE STREQUAL "Debug")
            target_compile_definitions(${target_name} PRIVATE _GLIBCXX_ASSERTIONS)
        endif()
    endif()
endfunction()

# ==================== 核心库：零 UI / 零 Win32 依赖 ====================
add_library(pig_core STATIC
    src/core/logger.cpp
    src/core/cards.cpp
    src/core/characters.cpp
    src/core/card_zones.cpp
    src/core/state_hash.cpp
    src/core/replay.cpp
    src/core/game_engine.cpp
    src/core/game_cards.cpp
    src/core/game_skills.cpp
)
target_include_directories(pig_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
pig_apply_warnings(pig_core)

# ==================== AI 策略库 ====================
add_library(pig_ai STATIC
    src/ai/prob_model.cpp
    src/ai/ai_engine.cpp
)
target_link_libraries(pig_ai PUBLIC pig_core)
pig_apply_warnings(pig_ai)

# ==================== 5v5 团战与经济账本库 ====================
add_library(pig_team STATIC
    src/team/betting_system.cpp
    src/team/wallet_journal.cpp
    src/team/betting_round.cpp
    src/team/commentary.cpp
    src/team/settlement.cpp
    src/team/team_battle.cpp
)
target_link_libraries(pig_team PUBLIC pig_ai pig_core)
pig_apply_warnings(pig_team)

# ==================== 测试目标 ====================
enable_testing()

add_executable(pig_tests_core
    tests/test_core_rules.cpp
    tests/test_skills.cpp
)
target_include_directories(pig_tests_core PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pig_tests_core PRIVATE pig_core)
pig_apply_warnings(pig_tests_core)
add_test(NAME core_and_skills COMMAND pig_tests_core)

add_executable(pig_tests_ai
    tests/test_ai.cpp
)
target_include_directories(pig_tests_ai PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pig_tests_ai PRIVATE pig_ai pig_core)
pig_apply_warnings(pig_tests_ai)
add_test(NAME ai_unit_diff_and_isolation COMMAND pig_tests_ai)

add_executable(pig_tests_economy
    tests/test_economy.cpp
)
target_include_directories(pig_tests_economy PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pig_tests_economy PRIVATE pig_team pig_ai pig_core)
pig_apply_warnings(pig_tests_economy)
add_test(NAME economy_and_wal_contract COMMAND pig_tests_economy)

add_executable(pig_tests_crash_recovery
    tests/test_crash_recovery.cpp
)
target_include_directories(pig_tests_crash_recovery PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pig_tests_crash_recovery PRIVATE pig_team pig_ai pig_core)
pig_apply_warnings(pig_tests_crash_recovery)
add_test(NAME wal_terminate_process_recovery COMMAND pig_tests_crash_recovery)

add_executable(pig_tests_odds_calibration
    tests/test_odds_calibration.cpp
)
target_include_directories(pig_tests_odds_calibration PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pig_tests_odds_calibration PRIVATE pig_team pig_ai pig_core)
pig_apply_warnings(pig_tests_odds_calibration)
add_test(NAME odds_calibration COMMAND pig_tests_odds_calibration)

add_executable(pig_tests_stress
    tests/test_stress.cpp
)
target_include_directories(pig_tests_stress PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pig_tests_stress PRIVATE pig_team pig_ai pig_core)
if(WIN32)
    target_link_libraries(pig_tests_stress PRIVATE psapi)
endif()
pig_apply_warnings(pig_tests_stress)
add_test(NAME stress_dual_mode COMMAND pig_tests_stress)
