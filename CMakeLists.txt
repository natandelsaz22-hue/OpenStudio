cmake_minimum_required(VERSION 3.24)
project(OpenStudio VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Runtime de C++ enlazado dentro del .exe: el usuario no instala "Visual C++ Redistributable".
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(OPENSTUDIO_BUILD_TESTS "Compilar las pruebas automaticas" ON)

include(cmake/Dependencies.cmake)

add_subdirectory(src/engine)
add_subdirectory(src/app)

if(OPENSTUDIO_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
