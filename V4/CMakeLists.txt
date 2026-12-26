cmake_minimum_required(VERSION 3.20)
project(MyChess VERSION 4.0 LANGUAGES CXX)

find_package(Threads REQUIRED)
set(CMAKE_CXX_EXTENSIONS OFF)

option(MYCHESS_LTO "Enable link-time optimization in Release builds" ON)
if(MYCHESS_LTO)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang" AND NOT MSVC)
        # CMake's Clang IPO mode can select ThinLTO. Request full LTO explicitly.
        include(CheckCXXCompilerFlag)
        check_cxx_compiler_flag("-flto=full" MYCHESS_HAS_FULL_LTO)
        if(MYCHESS_HAS_FULL_LTO)
            add_compile_options($<$<CONFIG:Release>:-flto=full>)
            add_link_options($<$<CONFIG:Release>:-flto=full>)

            # Full LTO runs LLVM's inliner again at link time. Probe both stages
            # because the linker may not accept Clang's LLVM options.
            include(CMakePushCheckState)
            cmake_push_check_state(RESET)
            set(CMAKE_REQUIRED_LINK_OPTIONS -flto=full -Wl,-mllvm,-inline-threshold=500)
            check_cxx_compiler_flag("-flto=full;-mllvm;-inline-threshold=500" MYCHESS_HAS_INLINE_THRESHOLD)
            cmake_pop_check_state()
            if(MYCHESS_HAS_INLINE_THRESHOLD)
                add_compile_options("$<$<CONFIG:Release>:SHELL:-mllvm -inline-threshold=500>")
                add_link_options($<$<CONFIG:Release>:-Wl,-mllvm,-inline-threshold=500>)
            endif()
        endif()
    else()
        include(CheckIPOSupported)
        check_ipo_supported(RESULT CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE LANGUAGES CXX)
    endif()
endif()

add_library(position src/position/board.cpp src/position/fen.cpp)
target_compile_features(position PUBLIC cxx_std_20)
target_include_directories(position PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)

include(cmake/EmbedNetworks.cmake)
add_library(my_chess
    src/engine.cpp
    src/parameters.cpp
    src/search/search.cpp
    src/eval/evaluate.cpp
    src/eval/neural/cache.cpp
    src/eval/neural/run041.cpp
    src/eval/neural/run044.cpp
    src/eval/neural/epoch208.cpp
)
target_include_directories(my_chess PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(my_chess PUBLIC position Threads::Threads)

add_executable(mychess src/main.cpp src/uci/uci.cpp)
target_link_libraries(mychess PRIVATE my_chess)

add_executable(bench bench/bench.cpp)
target_link_libraries(bench PRIVATE my_chess)

add_executable(tune_probe bench/tune_probe.cpp)
target_link_libraries(tune_probe PRIVATE my_chess)

include(CTest)
if(BUILD_TESTING)
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        add_test(NAME uci COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tests/uci.py $<TARGET_FILE:mychess>)
        set_tests_properties(uci PROPERTIES TIMEOUT 20)
        add_test(NAME tuning COMMAND Python3::Interpreter -B
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/tuning.py $<TARGET_FILE:tune_probe>)
        set_tests_properties(tuning PROPERTIES TIMEOUT 90)
    endif()

    add_executable(perft tests/perft.cpp)
    target_link_libraries(perft PRIVATE position)
    add_test(NAME perft COMMAND perft)

    add_executable(engine_test tests/engine.cpp)
    target_link_libraries(engine_test PRIVATE my_chess)
    add_test(NAME engine_isolation COMMAND engine_test)

    add_executable(draws_test tests/draws.cpp)
    target_link_libraries(draws_test PRIVATE my_chess)
    add_test(NAME draws COMMAND draws_test)

    add_executable(parameters_test tests/parameters.cpp)
    target_link_libraries(parameters_test PRIVATE my_chess)
    add_test(NAME parameters COMMAND parameters_test)

    add_executable(evaluation_test tests/evaluation.cpp)
    target_link_libraries(evaluation_test PRIVATE my_chess)
    add_test(NAME evaluation COMMAND evaluation_test)

    add_executable(tactics_test tests/tactics.cpp)
    target_link_libraries(tactics_test PRIVATE my_chess)
    add_test(NAME tactics COMMAND tactics_test)
    set_tests_properties(tactics PROPERTIES TIMEOUT 15)

    add_executable(position_hash_test tests/position_hash.cpp)
    target_link_libraries(position_hash_test PRIVATE my_chess)
    add_test(NAME position_hash COMMAND position_hash_test)

    add_executable(transposition_test tests/transposition.cpp)
    target_link_libraries(transposition_test PRIVATE my_chess)
    add_test(NAME transposition COMMAND transposition_test)
endif()
