add_definitions(-DOPENBW_NO_SDL_IMAGE)
add_definitions(-DOPENBW_NO_SDL_MIXER)
add_definitions(-DOPENBW_ENABLE_UI)

add_library(openbw-ui ${CMAKE_CURRENT_LIST_DIR}/sdl2.cpp)

target_link_libraries(openbw-ui PUBLIC 
    SDL2::SDL2 
    SDL2_image::SDL2_image 
    SDL2_mixer::SDL2_mixer 
)

set_property(TARGET openbw-ui PROPERTY POSITION_INDEPENDENT_CODE ON)
