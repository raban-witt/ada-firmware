set(ADA_COMPONENTS_DIR "${CMAKE_CURRENT_LIST_DIR}/../../components")
set(ADA_TEST_INCLUDE_DIR "${CMAKE_CURRENT_LIST_DIR}")

set(ADA_TEST_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/tests.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../controller/test/test_serial.cpp"
    "${ADA_COMPONENTS_DIR}/timing/test/test_time.cpp"
    "${ADA_COMPONENTS_DIR}/animation/test/test_easing.cpp"
    "${ADA_COMPONENTS_DIR}/animation/test/test_interpolation.cpp"
    "${ADA_COMPONENTS_DIR}/animation/test/test_fade.cpp"
    "${ADA_COMPONENTS_DIR}/light/test/test_parameter.cpp"
    "${ADA_COMPONENTS_DIR}/light/test/test_engine.cpp"
    "${ADA_COMPONENTS_DIR}/protocol/test/test_serialization.cpp"
    "${ADA_COMPONENTS_DIR}/protocol/test/test_header.cpp"
    "${ADA_COMPONENTS_DIR}/protocol/test/test_packet.cpp"
    "${ADA_COMPONENTS_DIR}/protocol/test/test_ping.cpp"
    "${ADA_COMPONENTS_DIR}/protocol/test/test_response.cpp"
    "${ADA_COMPONENTS_DIR}/protocol/test/test_light_state.cpp"
    "${ADA_COMPONENTS_DIR}/protocol/test/test_set.cpp"
    "${ADA_COMPONENTS_DIR}/protocol/test/test_fade_to.cpp"
    "${ADA_COMPONENTS_DIR}/protocol/test/test_fade_from_to.cpp"
    "${ADA_COMPONENTS_DIR}/groups/test/test_membership.cpp"
    "${ADA_COMPONENTS_DIR}/light_pwm/test/test_duty.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../athom/test/test_probe.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../athom/test/test_output.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../athom/test/test_sequence.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../athom/test/test_session.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../athom/test/test_commands.cpp"
)
