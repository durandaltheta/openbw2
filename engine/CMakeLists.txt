# openbw-engine
#
# Static library. Implementation translation units are compiled once.
# Public headers remain in inc/engine/. Sources live directly in engine/.

add_library(openbw-engine STATIC
    actions.cpp
    bwgame.cpp
    circular_vector.cpp
    data_loading.cpp
    data_types.cpp
    game_types.cpp
    intrusive_list.cpp
    korean.cpp
    replay.cpp
    replay_saver.cpp
    static_vector.cpp
    strf.cpp
    sync.cpp
    sync_server_asio_socket.cpp
    util.cpp
)

target_include_directories(openbw-engine PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}/inc
    # ASIO headers are included as "deps/asio/asio.hpp" from the project root
    ${CMAKE_CURRENT_LIST_DIR}/..
)

add_library(openbw::engine ALIAS openbw-engine)
