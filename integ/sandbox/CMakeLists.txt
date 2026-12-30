add_library(openbw-sandbox ${CMAKE_CURRENT_LIST_DIR}/sandbox.cpp)
target_include_directories(openbw-sandbox PUBLIC ${CMAKE_CURRENT_LIST_DIR}/inc)
target_link_libraries(openbw-sandbox PUBLIC 
    hce::core 
    openbw-engine
    openbw-ui 
)
add_library(openbw::sandbox ALIAS openbw-sandbox)
