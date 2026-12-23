cmake_minimum_required(VERSION 3.28)
project(openbw)

add_subdirectory(SDL)
add_subdirectory(hermesconcurrencyengine)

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

add_executable(openbw-sandbox ${SOURCES})
target_include_directories(openbw-sandbox PUBLIC ${INCLUDE})
target_link_libraries(openbw-sandbox PUBLIC SDL2::SDL2 hce::core)
