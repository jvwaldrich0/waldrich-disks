# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.24)
project(vitro-disks VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(APP_ID io.github.jvwaldrich0.VitroDisks)
option(BUILD_INTERFACE "The window" ON)
option(BUILD_ENGINE "The part that runs as root" ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core)
include(GNUInstallDirs)
set(ENGINE_DIR ${CMAKE_INSTALL_FULL_LIBEXECDIR}/vitro-disks CACHE PATH "Where the engine is installed. Only root may write there")
add_compile_definitions(APP_ID="${APP_ID}" APP_VERSION="${PROJECT_VERSION}")
enable_testing()

if(BUILD_ENGINE)
    add_subdirectory(engine)
endif()
if(BUILD_INTERFACE AND EXISTS ${CMAKE_SOURCE_DIR}/src/main.cpp)
    include(interface.cmake)
endif()
