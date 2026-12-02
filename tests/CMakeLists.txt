# The SysEx codec's and the engine's tests, without JUCE:
#   cmake -S tests -B build-tests -DCMAKE_BUILD_TYPE=Release && cmake --build build-tests
#   build-tests/sysex_test presets/Alan-M_Moog_Phatty_Rev1.syx
#   build-tests/engine_tests presets/Alan-M_Moog_Phatty_Rev1.syx
cmake_minimum_required(VERSION 3.22)
project(OpenAMSPTests LANGUAGES C CXX)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(-Wall -Wextra)

add_executable(sysex_test sysex_test.c ../dsp/sysex.c)

add_executable(engine_tests engine_tests.cpp ../dsp/Engine.cpp ../dsp/Params.cpp ../dsp/sysex.c)
target_include_directories(engine_tests PRIVATE ../dsp)
