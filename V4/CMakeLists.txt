cmake_minimum_required(VERSION 3.20)
project(MyChess VERSION 4.0 LANGUAGES CXX)

find_package(Threads REQUIRED)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(my_chess INTERFACE)
target_compile_features(my_chess INTERFACE cxx_std_20)
target_include_directories(my_chess INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(my_chess INTERFACE Threads::Threads)

add_executable(mychess src/main.cpp src/uci/uci.cpp)
target_link_libraries(mychess PRIVATE my_chess)

add_executable(bench bench/bench.cpp)
target_link_libraries(bench PRIVATE my_chess)

include(CTest)
if(BUILD_TESTING)
    add_executable(perft tests/perft.cpp)
    target_link_libraries(perft PRIVATE my_chess)
    add_test(NAME perft COMMAND perft)
endif()
