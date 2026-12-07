cmake_minimum_required(VERSION 3.18)
project(PvPEsp CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT ANDROID)
    message(FATAL_ERROR "请用 Android NDK 工具链配置，例如：\n"
        "cmake -B build -DCMAKE_TOOLCHAIN_FILE=$ANDROID_NDK/build/cmake/android.toolchain.cmake "
        "-DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-26")
endif()

add_library(PvPEsp SHARED
    src/main.cpp
    src/cfg.cpp
    src/ue4.cpp
    src/esp.cpp
    src/render.cpp
    src/hook.cpp
    src/stealth.cpp
    src/input.cpp
    src/combat.cpp
)

target_compile_options(PvPEsp PRIVATE
    -O2
    -fno-omit-frame-pointer
    -Wall
)

target_link_libraries(PvPEsp PRIVATE
    log android EGL GLESv2 dl
)

# ---- Dobby（inline hook 框架，可选但强烈建议） ----
# git clone --depth 1 https://github.com/jmpews/Dobby.git third_party/Dobby
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/third_party/Dobby/CMakeLists.txt)
    set(DOBBY_GENERATE_SHARED OFF CACHE BOOL "" FORCE)
    add_subdirectory(third_party/Dobby)
    target_include_directories(PvPEsp PRIVATE third_party/Dobby/include)
    target_link_libraries(PvPEsp PRIVATE dobby)
    message(STATUS "Dobby: enabled (recommended)")
else()
    message(WARNING "Dobby 未找到，将使用内置的最小 arm64 inline hook（够用但鲁棒性差）")
endif()

set_target_properties(PvPEsp PROPERTIES PREFIX "lib")
