cmake_minimum_required(VERSION 3.22.1)
project(flappy_bird)

add_library(flappy_bird SHARED app/src/main/cpp/game.cpp)

target_link_libraries(flappy_bird
    android
    EGL
    GLESv2
    log
)
