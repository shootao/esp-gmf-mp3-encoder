/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO., LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "esp_gmf_pool.h"

/**
 * @brief Register GMF file reader and writer I/O instances tagged "file" (see esp_gmf_pool_new_pipeline).
 */
void pipeline_mp3_example_register_file_io(esp_gmf_pool_handle_t pool);
