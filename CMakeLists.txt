cmake_minimum_required(VERSION 3.10)
project(OpenGLProject)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Include directories
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include)

if(APPLE)
    include_directories(/usr/local/include /opt/homebrew/include)
    link_directories(/usr/local/lib /opt/homebrew/lib)
endif()

# Executable
add_executable(main main.cpp glad.c stbImg.cpp miniaudioImpl.cpp)

# Optional Assimp (native GLB loader in Model.h works even without Assimp)
find_package(assimp QUIET)
if(assimp_FOUND)
    message(STATUS "Assimp found - enabling USE_ASSIMP fallback for non-GLB formats")
    target_compile_definitions(main PRIVATE USE_ASSIMP)
    target_link_libraries(main assimp::assimp)
else()
    message(STATUS "Assimp not found - using native glTF 2.0 (.glb) loader")
endif()

if(APPLE)
    find_library(COCOA_FRAMEWORK Cocoa)
    find_library(IOKIT_FRAMEWORK IOKit)
    find_library(COREVIDEO_FRAMEWORK CoreVideo)
    find_library(OPENGL_FRAMEWORK OpenGL)
    find_library(COREAUDIO_FRAMEWORK CoreAudio)
    find_library(AUDIOTOOLBOX_FRAMEWORK AudioToolbox)
    find_library(COREFOUNDATION_FRAMEWORK CoreFoundation)

    target_link_libraries(main
        glfw
        ${COCOA_FRAMEWORK}
        ${IOKIT_FRAMEWORK}
        ${COREVIDEO_FRAMEWORK}
        ${OPENGL_FRAMEWORK}
        ${COREAUDIO_FRAMEWORK}
        ${AUDIOTOOLBOX_FRAMEWORK}
        ${COREFOUNDATION_FRAMEWORK}
    )
elseif(WIN32)
    find_package(glfw3 QUIET)
    if(TARGET glfw)
        target_link_libraries(main glfw opengl32 ole32)
    else()
        set(_GLFW_SEARCH_ROOTS
            "${GLFW_ROOT}"
            "$ENV{USERPROFILE}/.nuget/packages/glfw/3.4.0/build/native"
            "$ENV{USERPROFILE}/.nuget/packages/glfw/3.3.8/build/native"
            "C:/glfw"
        )
        find_path(GLFW_INCLUDE_DIR NAMES GLFW/glfw3.h PATHS ${_GLFW_SEARCH_ROOTS} PATH_SUFFIXES include)
        find_library(GLFW_STATIC_LIB NAMES glfw3
            PATHS ${_GLFW_SEARCH_ROOTS}
            PATH_SUFFIXES
                lib/static/v143/x64
                lib/static/v142/x64
                lib/static/v141/x64
                lib/static/v140/x64
                lib-vc2022
                lib
        )
        if(GLFW_INCLUDE_DIR AND GLFW_STATIC_LIB)
            message(STATUS "Found GLFW include: ${GLFW_INCLUDE_DIR}")
            message(STATUS "Found GLFW lib: ${GLFW_STATIC_LIB}")
            target_include_directories(main PRIVATE ${GLFW_INCLUDE_DIR})
            target_link_libraries(main ${GLFW_STATIC_LIB} opengl32 ole32)
        else()
            message(FATAL_ERROR "GLFW not found. Install glfw3 or pass -DGLFW_ROOT=<path>")
        endif()
    endif()
else()
    find_package(glfw3 REQUIRED)
    find_package(OpenGL REQUIRED)
    target_link_libraries(main glfw OpenGL::GL dl pthread m)
endif()

# Copy Shaders, Modelos, audio, and spawns_config.json to build directory
file(GLOB SHADERS "${CMAKE_CURRENT_SOURCE_DIR}/*.vs" "${CMAKE_CURRENT_SOURCE_DIR}/*.fs")
foreach(SHADER ${SHADERS})
    file(COPY ${SHADER} DESTINATION ${CMAKE_CURRENT_BINARY_DIR})
endforeach()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Modelos")
    file(COPY "${CMAKE_CURRENT_SOURCE_DIR}/Modelos" DESTINATION ${CMAKE_CURRENT_BINARY_DIR})
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/audio")
    file(COPY "${CMAKE_CURRENT_SOURCE_DIR}/audio" DESTINATION ${CMAKE_CURRENT_BINARY_DIR})
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/spawns_config.json")
    file(COPY "${CMAKE_CURRENT_SOURCE_DIR}/spawns_config.json" DESTINATION ${CMAKE_CURRENT_BINARY_DIR})
endif()

# Also copy runtime assets next to the executable (handles multi-config MSVC Debug/Release)
add_custom_command(TARGET main POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/VertexShader.vs"
        "$<TARGET_FILE_DIR:main>/VertexShader.vs"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/FragmentShader.fs"
        "$<TARGET_FILE_DIR:main>/FragmentShader.fs"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/Modelos"
        "$<TARGET_FILE_DIR:main>/Modelos"
)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/audio")
    add_custom_command(TARGET main POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/audio"
            "$<TARGET_FILE_DIR:main>/audio"
    )
endif()
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/spawns_config.json")
    add_custom_command(TARGET main POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/spawns_config.json"
            "$<TARGET_FILE_DIR:main>/spawns_config.json"
    )
endif()
