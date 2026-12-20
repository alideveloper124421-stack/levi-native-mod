cmake_minimum_required(VERSION 3.22)
project(key_observer_mod LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Configurable mod metadata
set(MOD_NAME "Volume Key Observer" CACHE STRING "Display name")
set(MOD_AUTHOR "developer" CACHE STRING "Mod author")
set(MOD_VERSION "0.2.0" CACHE STRING "Semantic version")
set(MOD_LIBRARY_NAME "key_observer_mod" CACHE STRING "Shared library base name")
set(MOD_MINECRAFT_VERSIONS "["1.21.*","1.26.*","1.26.71.1"]" CACHE STRING "JSON array of supported MC versions")

# Fetch Preloader Android SDK (tag 0.2.2 verified against pl/ModMenu.hpp)
include(FetchContent)
FetchContent_Declare(
    preloader_android
    GIT_REPOSITORY https://github.com/LiteLDev/preloader-android.git
    GIT_TAG 0.2.2
)
FetchContent_MakeAvailable(preloader_android)

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/manifest.json.in"
    "${CMAKE_CURRENT_BINARY_DIR}/package/manifest.json"
    @ONLY
)

add_library(${MOD_LIBRARY_NAME} SHARED
    src/main.cpp
    src/mod/KeyObserverMod.cpp
    src/mod/AutoClickRecon.cpp
)

target_include_directories(${MOD_LIBRARY_NAME}
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_compile_options(${MOD_LIBRARY_NAME}
    PRIVATE
        $<$<COMPILE_LANG_AND_ID:CXX,Clang,GNU>:-Wall -Wextra -Wpedantic -fvisibility=hidden -fvisibility-inlines-hidden>
)

if(TARGET preloader)
    target_link_libraries(${MOD_LIBRARY_NAME} PRIVATE preloader android log)
elseif(TARGET preloader-android)
    target_link_libraries(${MOD_LIBRARY_NAME} PRIVATE preloader-android android log)
else()
    message(FATAL_ERROR "Could not locate Preloader Android CMake target.")
endif()

# Enforce 16 KB ELF segment alignment for Android 15/16 compatibility
target_link_options(${MOD_LIBRARY_NAME}
    PRIVATE
        "-Wl,-z,max-page-size=16384"
)

add_custom_target(levi_package
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/package"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "$<TARGET_FILE:${MOD_LIBRARY_NAME}>"
        "${CMAKE_CURRENT_BINARY_DIR}/package/lib${MOD_LIBRARY_NAME}.so"
    COMMAND ${CMAKE_COMMAND} -E tar "cfv"
        "${CMAKE_CURRENT_BINARY_DIR}/LeviLauncher_Native_Mod.levipack"
        --format=zip
        "manifest.json"
        "lib${MOD_LIBRARY_NAME}.so"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/package"
    DEPENDS ${MOD_LIBRARY_NAME}
    COMMENT "Packaging LeviLauncher_Native_Mod.levipack"
)
