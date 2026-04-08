/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO., LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Pipeline: SD card (PCM) -> MP3 encoder (Shine) -> SD card (MP3).
 *
 * Put a raw 16-bit little-endian PCM file on the SD card as <BSP_SD_MOUNT_POINT>/feeder.pcm
 * (see CONFIG_BSP_SD_MOUNT_POINT). Sample rate and channels must match esp_gmf_mp3_enc_config_t
 * (default 44100 Hz, stereo). Output is <BSP_SD_MOUNT_POINT>/out.mp3.
 */

#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"

#include "esp_log.h"
#include "esp_gmf_err.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "driver/sdmmc_host.h"
#include "driver/spi_common.h"

#include "esp_gmf_pipeline.h"
#include "esp_gmf_pool.h"
#include "esp_gmf_task.h"

#include "bsp/esp-bsp.h"

#include "esp_gmf_mp3_enc.h"

#include "pipeline_mp3_example_pool.h"

static const char *TAG = "mp3_pipeline";

/* Paths use BSP_SD_MOUNT_POINT (see esp32_s3_korvo_2.h); adjacent string literals concatenate in C. */
#define IN_PCM  "/sdcard/feeder.pcm"
#define OUT_MP3 "/sdcard/out.mp3"

#define PIPELINE_DONE_BIT BIT(0)

static esp_gmf_err_t pipeline_event_cb(esp_gmf_event_pkt_t *event, void *ctx)
{
    if (event->type == ESP_GMF_EVT_TYPE_CHANGE_STATE) {
        if ((event->sub == ESP_GMF_EVENT_STATE_STOPPED) ||
            (event->sub == ESP_GMF_EVENT_STATE_FINISHED) ||
            (event->sub == ESP_GMF_EVENT_STATE_ERROR)) {
            if (ctx) {
                xEventGroupSetBits((EventGroupHandle_t)ctx, PIPELINE_DONE_BIT);
            }
        }
    }
    return ESP_GMF_ERR_OK;
}


void app_main(void)
{
    esp_err_t er;
    er = bsp_sdcard_mount();
    if (er != ESP_OK) {
        ESP_LOGE(TAG, "bsp_sdcard_mount failed");
        return;
    }

    esp_gmf_pool_handle_t pool = NULL;
    esp_gmf_err_t ret = esp_gmf_pool_init(&pool);
    if (ret != ESP_GMF_ERR_OK) {
        ESP_LOGE(TAG, "esp_gmf_pool_init failed");
        goto fail_unmount;
    }

    pipeline_mp3_example_register_file_io(pool);

    esp_gmf_mp3_enc_config_t enc_cfg = ESP_GMF_MP3_ENC_CONFIG_DEFAULT();
    enc_cfg.sample_rate = 16000;
    enc_cfg.channels = 1;
    esp_gmf_element_handle_t mp3_enc = NULL;
    ret = esp_gmf_mp3_enc_init(&enc_cfg, &mp3_enc);
    if (ret != ESP_GMF_ERR_OK) {
        ESP_LOGE(TAG, "esp_gmf_mp3_enc_init failed");
        goto fail_pool;
    }
    esp_gmf_pool_register_element(pool, mp3_enc, NULL);

    const char *el_names[] = {"mp3_enc"};
    esp_gmf_pipeline_handle_t pipe = NULL;
    ret = esp_gmf_pool_new_pipeline(pool, "file", el_names, 1, "file", &pipe);
    if (ret != ESP_GMF_ERR_OK) {
        ESP_LOGE(TAG, "esp_gmf_pool_new_pipeline failed");
        goto fail_pool;
    }

    ret = esp_gmf_pipeline_set_in_uri(pipe, "file://" IN_PCM);
    if (ret != ESP_GMF_ERR_OK) {
        ESP_LOGE(TAG, "set_in_uri failed");
        goto fail_pipe;
    }
    ret = esp_gmf_pipeline_set_out_uri(pipe, "file://" OUT_MP3);
    if (ret != ESP_GMF_ERR_OK) {
        ESP_LOGE(TAG, "set_out_uri failed");
        goto fail_pipe;
    }

    EventGroupHandle_t sync = xEventGroupCreate();
    if (!sync) {
        ESP_LOGE(TAG, "EventGroupCreate failed");
        goto fail_pipe;
    }
    esp_gmf_pipeline_set_event(pipe, pipeline_event_cb, sync);

    esp_gmf_task_cfg_t task_cfg = DEFAULT_ESP_GMF_TASK_CONFIG();
    task_cfg.thread.stack = 64 * 1024;
    esp_gmf_task_handle_t task = NULL;
    ret = esp_gmf_task_init(&task_cfg, &task);
    if (ret != ESP_GMF_ERR_OK) {
        ESP_LOGE(TAG, "esp_gmf_task_init failed");
        vEventGroupDelete(sync);
        goto fail_pipe;
    }
    esp_gmf_pipeline_bind_task(pipe, task);

    ret = esp_gmf_pipeline_loading_jobs(pipe);
    if (ret != ESP_GMF_ERR_OK) {
        ESP_LOGE(TAG, "esp_gmf_pipeline_loading_jobs failed");
        goto fail_after_task;
    }

    ESP_LOGI(TAG, "Run pipeline: %s -> %s", IN_PCM, OUT_MP3);
    ret = esp_gmf_pipeline_run(pipe);
    if (ret != ESP_GMF_ERR_OK) {
        ESP_LOGE(TAG, "esp_gmf_pipeline_run failed");
        goto fail_after_task;
    }

    xEventGroupWaitBits(sync, PIPELINE_DONE_BIT, pdTRUE, pdTRUE, portMAX_DELAY);

    esp_gmf_pipeline_stop(pipe);

fail_after_task:
    if (task) {
        esp_gmf_task_deinit(task);
    }
    vEventGroupDelete(sync);

fail_pipe:
    if (pipe) {
        esp_gmf_pipeline_destroy(pipe);
    }
fail_pool:
    esp_gmf_pool_deinit(pool);
fail_unmount:
    (void)bsp_sdcard_unmount();
    ESP_LOGI(TAG, "Done");
}
