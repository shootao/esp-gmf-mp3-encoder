/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO., LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "esp_log.h"
#include "esp_gmf_io_file.h"
#include "esp_gmf_pool.h"

#include "pipeline_mp3_example_pool.h"

static const char *TAG = "mp3_pool";

void pipeline_mp3_example_register_file_io(esp_gmf_pool_handle_t pool)
{
    file_io_cfg_t fs_cfg = FILE_IO_CFG_DEFAULT();
    fs_cfg.name = "file";

    fs_cfg.dir = ESP_GMF_IO_DIR_READER;
    esp_gmf_io_handle_t fs_in = NULL;
    esp_gmf_err_t err = esp_gmf_io_file_init(&fs_cfg, &fs_in);
    if (err != ESP_GMF_ERR_OK) {
        ESP_LOGE(TAG, "file reader init failed");
        return;
    }
    esp_gmf_pool_register_io(pool, fs_in, NULL);

    fs_cfg.dir = ESP_GMF_IO_DIR_WRITER;
    esp_gmf_io_handle_t fs_out = NULL;
    err = esp_gmf_io_file_init(&fs_cfg, &fs_out);
    if (err != ESP_GMF_ERR_OK) {
        ESP_LOGE(TAG, "file writer init failed");
        return;
    }
    esp_gmf_pool_register_io(pool, fs_out, NULL);
}
