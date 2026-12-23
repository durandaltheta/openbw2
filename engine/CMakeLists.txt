add_library(openbw-engine INTERFACE)
target_include_directories(openbw-engine INTERFACE ${CMAKE_CURRENT_LIST_DIR}/inc)
add_library(openbw::engine ALIAS openbw-engine)
