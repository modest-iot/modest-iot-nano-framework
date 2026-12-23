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

# ESP-IDF 5.3 creates location-less imported targets for component metadata.
# Newer ESP-IDF versions assign a dummy location for CMake IDE codemodel queries.
idf_build_get_property(IDF_COMPONENT_TARGETS __COMPONENT_TARGETS)
foreach(IDF_COMPONENT_TARGET IN LISTS IDF_COMPONENT_TARGETS)
    set_property(TARGET ${IDF_COMPONENT_TARGET} PROPERTY IMPORTED_LOCATION "${CMAKE_CURRENT_BINARY_DIR}/dummy.a")
endforeach()

if(TARGET __idf_build_target)
    set_property(TARGET __idf_build_target PROPERTY IMPORTED_LOCATION "${CMAKE_CURRENT_BINARY_DIR}/dummy.a")
endif()