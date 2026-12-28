cmake_minimum_required(VERSION 3.28)
if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    execute_process(COMMAND sysctl -n hw.optional.arm64 OUTPUT_VARIABLE is_apple_silicon
                    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if(is_apple_silicon STREQUAL "1")
        set(CMAKE_OSX_ARCHITECTURES arm64 CACHE STRING "Build for the processor, not for CMake's own architecture" FORCE)
    endif()
endif()

project(portfolio LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(PORTFOLIO_SANITIZE "" CACHE STRING "Sanitizers to build with, such as address,undefined or thread")
if(PORTFOLIO_SANITIZE)
    add_compile_options(-fsanitize=${PORTFOLIO_SANITIZE} -fno-sanitize-recover=all -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=${PORTFOLIO_SANITIZE})
endif()

add_library(portfolio_core
    src/app/audit.cpp
    src/app/backup.cpp
    src/app/benchmark.cpp
    src/app/benefits.cpp
    src/app/comparison.cpp
    src/app/contributions.cpp
    src/app/distributions.cpp
    src/app/earnings.cpp
    src/app/estimate.cpp
    src/app/gains.cpp
    src/app/history.cpp
    src/app/history_check.cpp
    src/app/import_file.cpp
    src/app/labels.cpp
    src/app/ledger.cpp
    src/app/life/actions.cpp
    src/app/life/amounts.cpp
    src/app/life/bets.cpp
    src/app/life/changes.cpp
    src/app/life/checks.cpp
    src/app/life/defaults.cpp
    src/app/life/edit.cpp
    src/app/life/file.cpp
    src/app/life/home.cpp
    src/app/life/items.cpp
    src/app/life/kids.cpp
    src/app/life/outcome.cpp
    src/app/life/path.cpp
    src/app/life/plans.cpp
    src/app/life/recheck.cpp
    src/app/life/replay.cpp
    src/app/life/retire.cpp
    src/app/life/social_security.cpp
    src/app/life/stages.cpp
    src/app/life/standing.cpp
    src/app/life/teaching.cpp
    src/app/life/templates.cpp
    src/app/life/timing.cpp
    src/app/life/today.cpp
    src/app/life/track.cpp
    src/app/life/walk.cpp
    src/app/life/work_out.cpp
    src/app/performance.cpp
    src/app/profile.cpp
    src/app/rebuild.cpp
    src/app/reviews.cpp
    src/app/sources.cpp
    src/app/swings.cpp
    src/app/tax.cpp
    src/app/transactions.cpp
    src/app/verify.cpp
    src/app/year_facts.cpp
    src/app/years.cpp
    src/capi/history_json.cpp
    src/capi/json.cpp
    src/capi/life_json.cpp
    src/capi/portfolio_c.cpp
    src/capi/portfolio_json.cpp
    src/core/csv.cpp
    src/core/date.cpp
    src/core/log.cpp
    src/core/money.cpp
    src/core/tax_type.cpp
    src/dod/convert.cpp
    src/dod/ops.cpp
    src/dod/universe.cpp
    src/import/fidelity.cpp
    src/import/generic.cpp
    src/import/parse_export.cpp
    src/import/schwab.cpp
    src/oop/account.cpp
    src/oop/allocation.cpp
    src/oop/category_scheme.cpp
    src/oop/diff.cpp
    src/oop/holding.cpp
    src/oop/import.cpp
    src/oop/loader.cpp
    src/oop/portfolio.cpp
    src/oop/reconcile.cpp
    src/synthetic/generate.cpp
)
target_include_directories(portfolio_core PUBLIC src src/capi/include)
target_compile_options(portfolio_core PUBLIC -Wall -Wextra PRIVATE -Wpedantic -Wshadow -Wconversion -Wsign-conversion -Wold-style-cast -Woverloaded-virtual)

add_executable(portfolio src/cli/main.cpp)
target_link_libraries(portfolio PRIVATE portfolio_core)

add_executable(portfolio_bench src/bench/main.cpp)
target_link_libraries(portfolio_bench PRIVATE portfolio_core)

include(FetchContent)
FetchContent_Declare(
    Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.8.1
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(Catch2)

enable_testing()
add_executable(portfolio_tests
    tests/test_audit.cpp
    tests/test_capi.cpp
    tests/test_core.cpp
    tests/test_dod.cpp
    tests/test_history.cpp
    tests/test_import.cpp
    tests/test_oop.cpp
    tests/test_life.cpp
    tests/test_life_parts.cpp
    tests/test_log.cpp
    tests/test_recheck.cpp
    tests/test_benefits.cpp
    tests/test_tax.cpp
    tests/test_risk.cpp
)
target_link_libraries(portfolio_tests PRIVATE portfolio_core Catch2::Catch2WithMain)
add_test(NAME portfolio_tests COMMAND portfolio_tests)
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
    add_test(NAME components COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/components.py check)
endif()
target_compile_definitions(portfolio_tests PRIVATE PORTFOLIO_SAMPLES_DIR="${CMAKE_SOURCE_DIR}/samples")
