cmake_minimum_required(VERSION 3.16)
project(chessbrain VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Compiler flags
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    set(CMAKE_CXX_FLAGS_RELEASE "-O3 -march=native -flto -DNDEBUG")
    set(CMAKE_CXX_FLAGS_DEBUG   "-g -O0 -DDEBUG -fsanitize=address,undefined")
elseif(MSVC)
    set(CMAKE_CXX_FLAGS_RELEASE "/O2 /arch:AVX2 /DNDEBUG")
    set(CMAKE_CXX_FLAGS_DEBUG   "/Zi /DDEBUG")
endif()

# Source files
set(SOURCES
    src/main.cpp
    src/board.cpp
    src/movegen.cpp
    src/evaluate.cpp
    src/search.cpp
    src/nnue.cpp
    src/uci.cpp
    src/transposition.cpp
)

# Header-only or paired headers
set(HEADERS
    src/types.h
    src/board.h
    src/movegen.h
    src/evaluate.h
    src/search.h
    src/nnue.h
    src/uci.h
    src/transposition.h
)

add_executable(chessbrain ${SOURCES} ${HEADERS})
target_include_directories(chessbrain PRIVATE src)

# Optional: link pthread on Linux for std::thread in search
if(UNIX AND NOT APPLE)
    find_package(Threads REQUIRED)
    target_link_libraries(chessbrain PRIVATE Threads::Threads)
endif()

# Install
install(TARGETS chessbrain RUNTIME DESTINATION bin)

# Tests
enable_testing()
add_executable(test_evaluate
    tests/test_evaluate.cpp
    src/evaluate.cpp
    src/board.cpp
    src/movegen.cpp
)
target_include_directories(test_evaluate PRIVATE src)
target_compile_definitions(test_evaluate PRIVATE TESTING)
add_test(NAME EvaluateTest COMMAND test_evaluate)

