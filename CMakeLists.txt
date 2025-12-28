cmake_minimum_required(VERSION 3.28.3)

# Project name
project(crow_api)

# Use C++17
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Include Crow headers (assume you put Crow headers in include/crow/)
include_directories(include)

# Add executable
add_executable(${PROJECT_NAME} src/main.cpp)

# Link pthread on Linux/macOS
if(UNIX)
    target_link_libraries(${PROJECT_NAME} pthread)
endif()