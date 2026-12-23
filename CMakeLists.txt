cmake_minimum_required(VERSION 3.5)
project(openbw-hce)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fcoroutines")

# dependencies
add_subdirectory(deps)

# core
add_subdirectory(engine)
add_subdirectory(ui)

# integration
add_subdirectory(int)

# program root 
add_subdirectory(root)
