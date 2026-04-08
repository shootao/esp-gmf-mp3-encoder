# SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO., LTD
# SPDX-License-Identifier: Apache-2.0

idf_component_register(
    SRCS "main.c" "pipeline_mp3_example_pool.c"
    INCLUDE_DIRS "."
    REQUIRES esp-gmf-mp3-encoder espressif__gmf_core espressif__gmf_io fatfs vfs sdmmc esp_driver_spi
)
