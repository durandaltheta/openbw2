add_executable(openbw-native ${CMAKE_CURRENT_LIST_DIR}/native.cpp)
target_include_directories(openbw-native PUBLIC ${CMAKE_CURRENT_LIST_DIR})
target_link_libraries(openbw-native PUBLIC openbw-sandbox)
