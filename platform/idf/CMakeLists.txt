cmake_minimum_required(VERSION 3.16)

# Keep older third-party components compatible with current CMake policy rules.
if(CMAKE_VERSION VERSION_GREATER_EQUAL "4.0")
    set(CMAKE_POLICY_VERSION_MINIMUM 3.10)
endif()

if(POLICY CMP0225)
    set(CMAKE_POLICY_DEFAULT_CMP0225 NEW)
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(modest_iot_idf)