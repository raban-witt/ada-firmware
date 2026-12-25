cmake_minimum_required(VERSION 3.22)

set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../components")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

idf_build_set_property(MINIMAL_BUILD ON)

set(ADA_RECEIVER_BOARD "breadboard" CACHE STRING "Receiver board")
if(ADA_RECEIVER_BOARD STREQUAL "athom")
    if(NOT IDF_TARGET STREQUAL "esp32c3")
        message(FATAL_ERROR "Athom LB10-12W requires IDF_TARGET=esp32c3")
    endif()
    project(ada_athom_rx)
elseif(ADA_RECEIVER_BOARD STREQUAL "breadboard")
    project(receiver)
else()
    message(FATAL_ERROR "Unknown receiver board: ${ADA_RECEIVER_BOARD}")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/../cmake/clangd.cmake")
