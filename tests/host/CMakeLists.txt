cmake_minimum_required(VERSION 3.22)

project(ada_host_tests LANGUAGES C CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

enable_testing()

include("${CMAKE_CURRENT_LIST_DIR}/../common/sources.cmake")

set(UNITY_DIR "$ENV{IDF_PATH}/components/unity/unity/src")

if(NOT EXISTS "${UNITY_DIR}/unity.c")
    message(FATAL_ERROR "Unity not found in ${UNITY_DIR}. Check IDF_PATH and ESP-IDF submodules.")
endif()

add_library(unity STATIC "${UNITY_DIR}/unity.c")
target_include_directories(unity PUBLIC "${UNITY_DIR}")

add_executable(ada_tests main.cpp ${ADA_TEST_SOURCES})
target_compile_features(ada_tests PRIVATE cxx_std_23)
target_include_directories(ada_tests PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/include"
    "${ADA_TEST_INCLUDE_DIR}"
    "${ADA_COMPONENTS_DIR}/timing/include"
    "${ADA_COMPONENTS_DIR}/animation/include"
    "${ADA_COMPONENTS_DIR}/light/include"
    "${ADA_COMPONENTS_DIR}/protocol/include"
    "${ADA_COMPONENTS_DIR}/groups/include"
    "${ADA_COMPONENTS_DIR}/light_pwm/include"
    "${ADA_COMPONENTS_DIR}/athom_board/include"
    "${CMAKE_CURRENT_LIST_DIR}/../../athom/main"
    "${CMAKE_CURRENT_LIST_DIR}/../../controller/main/include"
    "${CMAKE_CURRENT_LIST_DIR}/../../receiver/main/include"
)
target_link_libraries(ada_tests PRIVATE unity)

add_test(NAME ada_tests COMMAND ada_tests)

# A new process gives the one-shot factory a fresh boot for its error path.
add_test(NAME radio_init_failure COMMAND ada_tests --radio-init-failure)
