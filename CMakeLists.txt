cmake_minimum_required(VERSION 3.12)
project(ThreadPool VERSION 1.0.0 LANGUAGES CXX)

# Set C++ standard
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Compiler flags
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra -pthread")
set(CMAKE_CXX_FLAGS_DEBUG "-g -DDEBUG")
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -DNDEBUG")

# Find required packages
find_package(Threads REQUIRED)

# Include directories
include_directories(${CMAKE_SOURCE_DIR}/include)

# Source files
set(SOURCES
    src/task_queue.cpp
    src/worker_thread.cpp
    src/thread_pool.cpp
)

# Create static library
add_library(threadpool STATIC ${SOURCES})
target_link_libraries(threadpool Threads::Threads)

# Set library properties
set_target_properties(threadpool PROPERTIES
    VERSION ${PROJECT_VERSION}
    SOVERSION ${PROJECT_VERSION_MAJOR}
    PUBLIC_HEADER include/task_queue.hpp include/worker_thread.hpp include/thread_pool.hpp
)

# Example executables
file(GLOB EXAMPLES "examples/*.cpp")
foreach(EXAMPLE ${EXAMPLES})
    get_filename_component(EXAMPLE_NAME ${EXAMPLE} NAME_WE)
    add_executable(${EXAMPLE_NAME} ${EXAMPLE})
    target_link_libraries(${EXAMPLE_NAME} threadpool)
endforeach()

# Test executables
file(GLOB TESTS "tests/*.cpp")
foreach(TEST ${TESTS})
    get_filename_component(TEST_NAME ${TEST} NAME_WE)
    add_executable(${TEST_NAME} ${TEST})
    target_link_libraries(${TEST_NAME} threadpool)
endforeach()

# Installation
install(TARGETS threadpool
    ARCHIVE DESTINATION lib
    LIBRARY DESTINATION lib
    RUNTIME DESTINATION bin
    PUBLIC_HEADER DESTINATION include
)

# Install headers
install(FILES 
    include/task_queue.hpp
    include/worker_thread.hpp
    include/thread_pool.hpp
    DESTINATION include
)

# Testing (if enabled)
option(BUILD_TESTS "Build tests" ON)
if(BUILD_TESTS)
    enable_testing()
    foreach(TEST ${TESTS})
        get_filename_component(TEST_NAME ${TEST} NAME_WE)
        add_test(NAME ${TEST_NAME} COMMAND ${TEST_NAME})
    endforeach()
endif()

# Print configuration info
message(STATUS "ThreadPool ${PROJECT_VERSION}")
message(STATUS "C++ Standard: ${CMAKE_CXX_STANDARD}")
message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "Examples: ${EXAMPLES}")
message(STATUS "Tests: ${TESTS}")

