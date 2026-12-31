cmake_minimum_required(VERSION 3.22.1)
project(neondrift LANGUAGES C CXX)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(game-activity REQUIRED CONFIG)
find_package(oboe REQUIRED CONFIG)

# Keep the exact GameActivity JNI bridge symbol available to Java at runtime.
# The explicit export also makes the symbol visible in the shared object's
# dynamic symbol table, which is checked in CI for both supported ABIs.
set(CMAKE_SHARED_LINKER_FLAGS
    "${CMAKE_SHARED_LINKER_FLAGS} -Wl,-u,Java_com_google_androidgamesdk_GameActivity_initializeNativeCode -Wl,--export-dynamic-symbol=Java_com_google_androidgamesdk_GameActivity_initializeNativeCode"
)

add_library(neondrift SHARED
    main.cpp
    AssetLoader.cpp
    AudioEngine.cpp
    StreamingMp3.cpp
    cgltf_impl.c
    StbVorbisBridge.c
    DrMp3Bridge.c
)

target_include_directories(neondrift PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
)

target_compile_options(neondrift PRIVATE
    -Wall
    -Wextra
)

find_library(android-lib android)
find_library(log-lib log)
find_library(egl-lib EGL)
find_library(gles-lib GLESv3)

target_link_libraries(neondrift
    PRIVATE
    game-activity::game-activity_static
    oboe::oboe
    ${android-lib}
    ${log-lib}
    ${egl-lib}
    ${gles-lib}
)
