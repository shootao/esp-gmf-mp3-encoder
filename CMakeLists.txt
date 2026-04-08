set(SHINE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/shine")

set(SHINE_SRCS
    "${SHINE_ROOT}/src/lib/bitstream.c"
    "${SHINE_ROOT}/src/lib/huffman.c"
    "${SHINE_ROOT}/src/lib/l3bitstream.c"
    "${SHINE_ROOT}/src/lib/l3loop.c"
    "${SHINE_ROOT}/src/lib/l3mdct.c"
    "${SHINE_ROOT}/src/lib/l3subband.c"
    "${SHINE_ROOT}/src/lib/layer3.c"
    "${SHINE_ROOT}/src/lib/reservoir.c"
    "${SHINE_ROOT}/src/lib/tables.c"
)

idf_component_register(
    SRCS
        "src/esp_gmf_mp3_enc.c"
        ${SHINE_SRCS}
    INCLUDE_DIRS
        "include"
        "${SHINE_ROOT}/src/lib"
    REQUIRES
        espressif__gmf_core
)
