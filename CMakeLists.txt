cmake_minimum_required(VERSION 3.10)
project(OpenGLProject)

set(CMAKE_CXX_STANDARD 17)

# Include directories
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include)
include_directories(/usr/local/include)
link_directories(/usr/local/lib)

# Find GLFW and Frameworks
find_library(COCOA_FRAMEWORK Cocoa)
find_library(IOKIT_FRAMEWORK IOKit)
find_library(COREVIDEO_FRAMEWORK CoreVideo)
find_library(OPENGL_FRAMEWORK OpenGL)

find_package(assimp REQUIRED)

# Executable
add_executable(main main.cpp glad.c stbImg.cpp )

# Link Libraries (Aquí agregamos assimp::assimp para resolver los símbolos no encontrados)
target_link_libraries(main 
    glfw 
    assimp::assimp
    ${COCOA_FRAMEWORK} 
    ${IOKIT_FRAMEWORK} 
    ${COREVIDEO_FRAMEWORK} 
    ${OPENGL_FRAMEWORK}
)

# Copiar automáticamente la carpeta Modelos y los Shaders a la carpeta build al compilar
file(GLOB SHADERS "*.vs" "*.fs")
foreach(SHADER ${SHADERS})
    file(COPY ${SHADER} DESTINATION ${CMAKE_CURRENT_BINARY_DIR})
endforeach()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Modelos")
    file(COPY "${CMAKE_CURRENT_SOURCE_DIR}/Modelos" DESTINATION ${CMAKE_CURRENT_BINARY_DIR})
endif()