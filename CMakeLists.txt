cmake_minimum_required(VERSION 3.18)
project(pvp_esp CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(pvp_esp SHARED
    rmem.cpp
    ue4.cpp
    cfg.cpp
    esp.cpp
    render.cpp
    egl_ctx.cpp
    engine.cpp
    input.cpp
    combat.cpp
    jni_bridge.cpp
)

target_compile_options(pvp_esp PRIVATE -O2 -Wall -fno-omit-frame-pointer)
target_link_libraries(pvp_esp PRIVATE log android EGL GLESv2)
