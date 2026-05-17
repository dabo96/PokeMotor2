cmake_minimum_required(VERSION 3.25)
project(PokeMotor VERSION 1.0 LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Point CMake to vcpkg-installed packages
set(VCPKG_INSTALLED "${CMAKE_CURRENT_SOURCE_DIR}/vcpkg_installed/x64-windows")
list(APPEND CMAKE_PREFIX_PATH "${VCPKG_INSTALLED}/share")
# For FindZLIB and other built-in find modules that need include/lib paths directly
list(APPEND CMAKE_INCLUDE_PATH "${VCPKG_INSTALLED}/include")
list(APPEND CMAKE_LIBRARY_PATH "${VCPKG_INSTALLED}/lib")

# ------------------------------------------------------------------------------
# Dependencies (Libraries folder)
# ------------------------------------------------------------------------------

# GLM
add_subdirectory(Libraries/glm)

# SDL3 — found via vcpkg (same as WinUI3 expects)
find_package(SDL3 CONFIG REQUIRED)

# Lua — manual import (vcpkg doesn't ship a CMake config for lua)
add_library(lua SHARED IMPORTED)
set_target_properties(lua PROPERTIES
    IMPORTED_IMPLIB "${VCPKG_INSTALLED}/lib/lua.lib"
    IMPORTED_LOCATION "${VCPKG_INSTALLED}/bin/lua.dll"
    INTERFACE_INCLUDE_DIRECTORIES "${VCPKG_INSTALLED}/include"
)

# sol2 (header-only, depends on lua)
find_package(sol2 CONFIG REQUIRED)

# glad — guard to avoid conflict with WinUI3's own glad target
if(NOT TARGET glad)
    add_library(glad STATIC Libraries/glad/src/glad.c)
    target_include_directories(glad PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/Libraries/glad/include")
endif()

# json (nlohmann_json)
add_library(nlohmann_json INTERFACE)
target_include_directories(nlohmann_json INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/Libraries/json")

# stb_image
add_library(stb_library INTERFACE)
target_include_directories(stb_library INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/Libraries/stb_image")

# stb_vorbis (OGG Vorbis decoder)
add_library(stb_vorbis STATIC Libraries/stb_vorbis/stb_vorbis_impl.c)
target_include_directories(stb_vorbis PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/Libraries/stb_vorbis")

# Assimp
add_library(assimp::assimp SHARED IMPORTED)
set_target_properties(assimp::assimp PROPERTIES
    IMPORTED_IMPLIB "${CMAKE_CURRENT_SOURCE_DIR}/Libraries/assimp/lib/x64/assimp-vc143-mt.lib"
    IMPORTED_LOCATION "${CMAKE_CURRENT_SOURCE_DIR}/Libraries/assimp/lib/x64/assimp-vc143-mt.dll"
    INTERFACE_INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/Libraries/assimp/include"
)

# FluentUI (WinUI3) — don't build examples when used as subdirectory
set(FLUENTUI_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory(Libraries/WinUI3)

# ------------------------------------------------------------------------------
# Project Sources
# ------------------------------------------------------------------------------

file(GLOB_RECURSE SOURCES
    "*.cpp"
    "src/*.cpp"
    "Core/*.cpp"
    "Rendering/*.cpp"
    "Game/*.cpp"
)
# Exclude build directory and Libraries from GLOB_RECURSE
list(FILTER SOURCES EXCLUDE REGEX ".*/build/.*")
list(FILTER SOURCES EXCLUDE REGEX ".*/Libraries/.*")
list(FILTER SOURCES EXCLUDE REGEX ".*/vcpkg_installed/.*")
list(FILTER SOURCES EXCLUDE REGEX ".*/WinUI3/.*")

# ------------------------------------------------------------------------------
# Executable
# ------------------------------------------------------------------------------

add_executable(PokeMotor ${SOURCES})

target_link_libraries(PokeMotor PRIVATE
    SDL3::SDL3
    glad
    glm::glm
    nlohmann_json
    stb_library
    stb_vorbis
    assimp::assimp
    FluentUI::FluentUI
    sol2::sol2
    lua
)

target_include_directories(PokeMotor PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/Rendering"
    "${CMAKE_CURRENT_SOURCE_DIR}/Core"
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/Core/ECS"
    "${CMAKE_CURRENT_SOURCE_DIR}/Core/Events"
    "${CMAKE_CURRENT_SOURCE_DIR}/Core/Input"
    "${CMAKE_CURRENT_SOURCE_DIR}/Core/Physics"
    "${CMAKE_CURRENT_SOURCE_DIR}/Core/Scene"
    "${CMAKE_CURRENT_SOURCE_DIR}/Game"
    "${CMAKE_CURRENT_SOURCE_DIR}/Core/Scripting"
    "${CMAKE_CURRENT_SOURCE_DIR}/Core/Audio"
    "${CMAKE_CURRENT_SOURCE_DIR}/Core/Debug"
    "${CMAKE_CURRENT_SOURCE_DIR}/Core/Pokemon"
    "${CMAKE_CURRENT_SOURCE_DIR}/Core/GameUI"
    "${CMAKE_CURRENT_SOURCE_DIR}/Core/Persistence"
)

# Enable sol2 safety checks in Debug builds
target_compile_definitions(PokeMotor PRIVATE
    $<$<CONFIG:Debug>:SOL_ALL_SAFETIES_ON=1>
)

# ------------------------------------------------------------------------------
# Post-build commands
# ------------------------------------------------------------------------------

# Copy SDL3.dll and assimp-vc143-mt.dll to the output directory
add_custom_command(TARGET PokeMotor POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/Libraries/SDL3-3.2.28/lib/x64/SDL3.dll"
    "${CMAKE_CURRENT_SOURCE_DIR}/Libraries/assimp/lib/x64/assimp-vc143-mt.dll"
    "${VCPKG_INSTALLED}/bin/lua.dll"
    $<TARGET_FILE_DIR:PokeMotor>
    COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${CMAKE_CURRENT_SOURCE_DIR}/Shaders"
    "$<TARGET_FILE_DIR:PokeMotor>/Shaders"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${CMAKE_CURRENT_SOURCE_DIR}/Assets/Scripts"
    "$<TARGET_FILE_DIR:PokeMotor>/Assets/Scripts"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${CMAKE_CURRENT_SOURCE_DIR}/Assets/Data"
    "$<TARGET_FILE_DIR:PokeMotor>/Assets/Data"
    COMMAND ${CMAKE_COMMAND} -E make_directory
    "$<TARGET_FILE_DIR:PokeMotor>/Assets/Textures/UI"
)
