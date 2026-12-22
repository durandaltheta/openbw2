project(openbw)

add_subdirectory(SDL)
add_subdirectory(hermesconcurrencyengine)

set(SOURCES
    ${CMAKE_CURRENT_LIST_DIR}/web/play.cpp
    ${CMAKE_CURRENT_LIST_DIR}/web/sdl2.cpp 
)

set(INCLUDE 
    ${CMAKE_CURRENT_LIST_DIR}
    ${CMAKE_CURRENT_LIST_DIR}/web 
)

add_executable(openbw PRIVATE ${SOURCES})
target_include_directories(openbw PUBLIC ${INCLUDE})
target_link_libraries(openbw PUBLIC SDL::SDL2 hce)
