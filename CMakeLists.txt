cmake_minimum_required(VERSION 3.5)
project(openbw)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(SDL2MIXER_OPUS OFF)
set(SDL2MIXER_MOD_XMP OFF)
set(SDL2MIXER_MOD OFF)
set(SDL2MIXER_MIDI_FLUIDSYNTH OFF)
set(SDL2MIXER_WAVPACK OFF)
add_subdirectory(thirdparty/SDL)
add_subdirectory(thirdparty/SDL_image)
add_subdirectory(thirdparty/SDL_mixer)
add_subdirectory(thirdparty/hermesconcurrencyengine)

set(SOURCES
    ${CMAKE_CURRENT_LIST_DIR}/root/sandbox.cpp
    ${CMAKE_CURRENT_LIST_DIR}/root/play.cpp
    ${CMAKE_CURRENT_LIST_DIR}/ui/sdl2.cpp 
)

set(INCLUDE 
    ${CMAKE_CURRENT_LIST_DIR}
    ${CMAKE_CURRENT_LIST_DIR}/ui
    ${CMAKE_CURRENT_LIST_DIR}/root 
)

set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fcoroutines")
add_executable(openbw-sandbox ${SOURCES})
target_include_directories(openbw-sandbox PUBLIC ${INCLUDE})
target_link_libraries(openbw-sandbox PUBLIC 
    SDL2::SDL2 
    SDL2_image::SDL2_image 
    SDL2_mixer::SDL2_mixer 
    hce::core)
