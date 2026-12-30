include("${CMAKE_CURRENT_LIST_DIR}/../../common/sources.cmake")

idf_component_register(
    SRCS "main.cpp" ${ADA_TEST_SOURCES}
    PRIV_INCLUDE_DIRS "${ADA_TEST_INCLUDE_DIR}" "../../../athom/main"
        "../../../controller/main/include"
        "../../../receiver/main/include"
    PRIV_REQUIRES animation control light protocol groups light_pwm athom_board timing
        espnow unity log
)

target_compile_features(${COMPONENT_LIB} PRIVATE cxx_std_23)
