# openbw-engine
#
# Previously an INTERFACE (header-only) library. Converted to a static library
# so that large implementation translation units are compiled once.
#
# Public headers remain in inc/engine/.
# New .cpp files live directly in engine/.

add_library(openbw-engine STATIC
    korean.cpp
    bwgame.cpp
    actions.cpp
    data_loading.cpp
    sync.cpp
    replay.cpp
    replay_saver.cpp
)

target_include_directories(openbw-engine PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}/inc
)

add_library(openbw::engine ALIAS openbw-engine)
