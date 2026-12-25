cmake_minimum_required(VERSION 3.20)
project(MyChess VERSION 4.0 LANGUAGES CXX)

find_package(Threads REQUIRED)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(position src/position/board.cpp src/position/fen.cpp)
target_compile_features(position PUBLIC cxx_std_20)
target_include_directories(position PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)

# Embed the checkpoint as big-endian float bit patterns. No runtime model path.
function(embed_network name expected_hash)
    set(network "${CMAKE_CURRENT_SOURCE_DIR}/src/eval/${name}.f32")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${network}")
    file(SHA256 "${network}" network_hash)
    if(NOT network_hash STREQUAL expected_hash)
        message(FATAL_ERROR "Unexpected ${name} checkpoint")
    endif()
    file(READ "${network}" weights HEX)
    string(REGEX REPLACE "(........)" "0x\\1u,\n" words "${weights}")
    file(CONFIGURE OUTPUT ${name}.inc CONTENT "${words}")
endfunction()
embed_network(huber100 1a18f6256617e7f8963d17684064ee318aac159e4785b54f62ad3cf5e9a55b21)
embed_network(run044 6c4da44e0c5933cee4b5dbb382acc12b549643284ce7ae3f356e0434ed12f77f)
embed_network(epoch208 f3506ca6f86b1d03a1f2a321d8a24e18d0039718b2b6792a4e1f1154d922e149)

add_library(my_chess src/eval/network.cpp src/eval/network044.cpp src/eval/network208.cpp
    src/parameters.cpp src/engine.cpp src/eval/evaluate.cpp src/search/search.cpp)
target_include_directories(my_chess PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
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
