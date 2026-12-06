cmake_minimum_required(VERSION 3.20)
project(PigCountryKill VERSION 2.0.0 LANGUAGES CXX)
if(WIN32)
    enable_language(RC)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(CheckCXXCompilerFlag)
find_package(Threads REQUIRED)

if(NOT MSVC)
    check_cxx_compiler_flag("-finput-charset=UTF-8" PIG_HAS_FINPUT_CHARSET_UTF8)
    check_cxx_compiler_flag("-fexec-charset=UTF-8" PIG_HAS_FEXEC_CHARSET_UTF8)
endif()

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
            -Wall -Wextra -Wshadow -Werror=overflow)
        if(PIG_HAS_FINPUT_CHARSET_UTF8)
            target_compile_options(${target_name} PRIVATE -finput-charset=UTF-8)
        endif()
        if(PIG_HAS_FEXEC_CHARSET_UTF8)
            target_compile_options(${target_name} PRIVATE -fexec-charset=UTF-8)
        endif()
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
target_link_libraries(pig_core PUBLIC Threads::Threads)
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

# ==================== UI 纯布局与调度库（零 Direct2D 运行时依赖，供全预设单测） ====================
add_library(pig_ui_logic STATIC
    src/ui/ui_layout.cpp
    src/ui/sim_scheduler.cpp
)
target_link_libraries(pig_ui_logic PUBLIC pig_core)
pig_apply_warnings(pig_ui_logic)

# ==================== Direct2D 主程序 (Windows GUI) ====================
if(WIN32)
    add_executable(PigCountryKill_v2.0 WIN32
        src/main.cpp
        src/ui/asset_manager.cpp
        src/ui/d2d_renderer.cpp
        src/ui/ui_panels.cpp
        src/ui/ui_window.cpp
        resources/assets.rc
    )
    target_include_directories(PigCountryKill_v2.0 PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/resources
    )
    target_link_libraries(PigCountryKill_v2.0 PRIVATE
        pig_ui_logic
        pig_team
        pig_ai
        pig_core
        d2d1
        dwrite
        windowscodecs
        ole32
        uuid
        dwmapi
        shell32
        user32
        gdi32
    )
    target_compile_definitions(PigCountryKill_v2.0 PRIVATE UNICODE _UNICODE)
    pig_apply_warnings(PigCountryKill_v2.0)
    if(MSVC)
        # MSVC 禁用内置自动清单，改用 resources/assets.rc 中嵌入的 PerMonitorV2 app.manifest
        target_link_options(PigCountryKill_v2.0 PRIVATE /MANIFEST:NO)
    else()
        # 静态链接 libstdc++ / libgcc / winpthread，确保单 .exe 脱机零外部 DLL 依赖双击即运行
        target_link_options(PigCountryKill_v2.0 PRIVATE -municode -static -static-libgcc -static-libstdc++)
    endif()
endif()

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

add_executable(pig_tests_ui_layout
    tests/test_ui_layout.cpp
)
target_include_directories(pig_tests_ui_layout PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pig_tests_ui_layout PRIVATE pig_ui_logic pig_core)
pig_apply_warnings(pig_tests_ui_layout)
add_test(NAME ui_layout_and_dpi_quantization COMMAND pig_tests_ui_layout)

add_executable(pig_tests_smoke
    tests/smoke_simulation.cpp
)
target_include_directories(pig_tests_smoke PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pig_tests_smoke PRIVATE pig_team pig_ai pig_core)
pig_apply_warnings(pig_tests_smoke)
add_test(NAME smoke_simulation_40games COMMAND pig_tests_smoke)

add_executable(pig_tests_scheduler
    tests/test_scheduler.cpp
)
target_include_directories(pig_tests_scheduler PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pig_tests_scheduler PRIVATE pig_ui_logic pig_core)
pig_apply_warnings(pig_tests_scheduler)
add_test(NAME scheduler_and_pacing COMMAND pig_tests_scheduler)
