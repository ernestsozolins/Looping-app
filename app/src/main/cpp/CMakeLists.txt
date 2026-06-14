cmake_minimum_required(VERSION 3.22.1)
project(looping LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Oboe is consumed as a prefab package shipped inside the com.google.oboe:oboe AAR.
find_package(oboe REQUIRED CONFIG)

add_library(looping SHARED
        native-lib.cpp
        AudioEngine.cpp
        Track.cpp
        Metronome.cpp
        WavIo.cpp
        LatencyCalibrator.cpp)

target_compile_options(looping PRIVATE
        -Wall -Wextra -Ofast -ffast-math)

# liboboe + the Android log library.
find_library(log-lib log)
target_link_libraries(looping
        oboe::oboe
        ${log-lib})
