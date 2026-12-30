#add_definitions(-DOPENBW_NO_SDL_IMAGE)
#add_definitions(-DOPENBW_NO_SDL_MIXER)
add_definitions(-DOPENBW_ENABLE_UI)

add_library(openbw-ui ${CMAKE_CURRENT_LIST_DIR}/sdl2.cpp)

target_include_directories(openbw-ui PUBLIC ${CMAKE_CURRENT_LIST_DIR}/inc)

target_link_libraries(openbw-ui PUBLIC 
    SDL2::SDL2 
    SDL2_image::SDL2_image 
    SDL2_mixer::SDL2_mixer 
    openbw::engine
)

set_property(TARGET openbw-ui PROPERTY POSITION_INDEPENDENT_CODE ON)
add_library(openbw::ui ALIAS openbw-ui)
