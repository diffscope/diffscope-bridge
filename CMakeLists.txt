cmake_minimum_required(VERSION 3.22)

project(DiffScopeBridge VERSION 0.1.0 LANGUAGES C CXX)

if(NOT DEFINED APPLICATION_SEMVER)
    set(APPLICATION_SEMVER "${PROJECT_VERSION}")
endif()

if(APPLE)
    enable_language(OBJCXX)
endif()

option(APPLICATION_CONFIGURE_INSTALLER "Configure the installer" OFF)

find_package(JUCE 7.0.12 EXACT CONFIG REQUIRED)
find_package(Boost CONFIG REQUIRED COMPONENTS asio)
find_package(iceoryx2-cxx 0.10.0 EXACT CONFIG REQUIRED)

add_subdirectory(src/libs/3rdparty/diffscope-bridge-protocol EXCLUDE_FROM_ALL)
add_subdirectory(src)
add_subdirectory(dist)
