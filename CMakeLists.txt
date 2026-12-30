cmake_minimum_required(VERSION 3.5)
project(openbw-hce)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fcoroutines")

add_subdirectory(deps)
add_subdirectory(engine)
add_subdirectory(ui)
add_subdirectory(integ) # integration
add_subdirectory(root) # program root 
