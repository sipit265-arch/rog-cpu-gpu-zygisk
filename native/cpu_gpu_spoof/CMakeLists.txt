cmake_minimum_required(VERSION 3.22)
project(rog_cpu_gpu_spoof LANGUAGES C CXX ASM)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(ROG_WITH_DOBBY "Enable Dobby inline hook engine for GPU and system property spoofing" OFF)
set(ZYGISK_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party" CACHE PATH "Directory containing zygisk.hpp")
set(DOBBY_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/Dobby" CACHE PATH "Path to Dobby source tree")

add_library(rog_cpu_gpu_spoof SHARED
    src/config.cpp
    src/cpu_mount.cpp
    src/gpu_hook.cpp
    src/main.cpp
)

target_include_directories(rog_cpu_gpu_spoof PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${ZYGISK_INCLUDE_DIR}
)

target_compile_options(rog_cpu_gpu_spoof PRIVATE
    -Wall
    -Wextra
    -O2
    -fvisibility=hidden
    -fno-exceptions
    -fno-rtti
)

target_link_options(rog_cpu_gpu_spoof PRIVATE
    -Wl,--exclude-libs,ALL
    -Wl,--gc-sections
)

find_library(LOG_LIB log)
find_library(DL_LIB dl)

target_link_libraries(rog_cpu_gpu_spoof PRIVATE
    ${LOG_LIB}
    ${DL_LIB}
)

if(ROG_WITH_DOBBY AND EXISTS "${DOBBY_SOURCE_DIR}/CMakeLists.txt")
    set(DOBBY_GENERATE_SHARED OFF CACHE BOOL "" FORCE)
    set(DOBBY_DEBUG OFF CACHE BOOL "" FORCE)
    set(NearBranch ON CACHE BOOL "" FORCE)
    set(Plugin.SymbolResolver OFF CACHE BOOL "" FORCE)
    set(Plugin.ImportTableReplace OFF CACHE BOOL "" FORCE)
    set(Plugin.Android.BionicLinkerUtil OFF CACHE BOOL "" FORCE)
    add_subdirectory(${DOBBY_SOURCE_DIR} ${CMAKE_BINARY_DIR}/dobby_build)
    target_compile_definitions(rog_cpu_gpu_spoof PRIVATE ROG_WITH_DOBBY=1)
    target_include_directories(rog_cpu_gpu_spoof PRIVATE ${DOBBY_SOURCE_DIR}/include)
    if(TARGET dobby_static)
        target_link_libraries(rog_cpu_gpu_spoof PRIVATE dobby_static)
    elseif(TARGET dobby)
        target_link_libraries(rog_cpu_gpu_spoof PRIVATE dobby)
    else()
        message(FATAL_ERROR "No dobby target found in ${DOBBY_SOURCE_DIR}")
    endif()
endif()
