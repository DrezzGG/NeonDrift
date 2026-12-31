cmake_minimum_required(VERSION 3.22.1)
project(neondrift LANGUAGES CXX)

add_library(neondrift SHARED main.cpp)

target_compile_features(neondrift PRIVATE cxx_std_17)
target_compile_options(neondrift PRIVATE -Wall -Wextra -Wpedantic)

find_library(android-lib android)
find_library(log-lib log)
find_library(egl-lib EGL)
find_library(gles-lib GLESv3)

target_link_libraries(neondrift
    PRIVATE
    ${android-lib}
    ${log-lib}
    ${egl-lib}
    ${gles-lib}
)
