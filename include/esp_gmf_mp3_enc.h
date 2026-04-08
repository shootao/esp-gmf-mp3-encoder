/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO., LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <stdint.h>
#include "esp_gmf_err.h"
#include "esp_gmf_element.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief MPEG stereo mode for stereo PCM input (mono input always uses mono mode).
 */
typedef enum {
    ESP_GMF_MP3_STEREO_MODE_STEREO = 0,        /*!< Stereo */
    ESP_GMF_MP3_STEREO_MODE_JOINT_STEREO = 1, /*!< Joint stereo */
    ESP_GMF_MP3_STEREO_MODE_DUAL_CHANNEL = 2, /*!< Dual channel */
    ESP_GMF_MP3_STEREO_MODE_MONO = 3,         /*!< Mono (for stereo input) */
} esp_gmf_mp3_stereo_mode_t;

/**
 * @brief  Configuration for the GMF MP3 encoder element (Shine fixed-point MP3 encoder).
 */
typedef struct {
    int32_t                    sample_rate;      /*!< Sample rate in Hz; Shine only supports MPEG set: 8000,11025,12000,16000,22050,24000,32000,44100,48000 */
    int32_t                    channels;         /*!< Channel count: 1 (mono) or 2 (stereo) */
    int32_t                    bitrate_kbps;     /*!< Target bitrate in kb/s (8–320; must match Shine tables) */
    esp_gmf_mp3_stereo_mode_t  stereo_mode;      /*!< Used when channels == 2 */
    int32_t                    pcm_frame_bytes;  /*!< Filled in open: PCM bytes per encode pass (read-only after open) */
} esp_gmf_mp3_enc_config_t;

#define ESP_GMF_MP3_ENC_CONFIG_DEFAULT() {              \
    .sample_rate     = 44100,                           \
    .channels        = 2,                               \
    .bitrate_kbps    = 128,                             \
    .stereo_mode     = ESP_GMF_MP3_STEREO_MODE_STEREO,  \
    .pcm_frame_bytes = 0,                               \
}

/**
 * @brief  Initializes the GMF MP3 encoder element.
 *
 * @param[in]   config  Encoder configuration (copied when non-NULL).
 * @param[out]  handle  Element handle.
 *
 * @return
 *       - ESP_GMF_ERR_OK           Success
 *       - ESP_GMF_ERR_INVALID_ARG  Invalid argument
 *       - ESP_GMF_ERR_MEMORY_LACK  Memory allocation failed
 */
esp_gmf_err_t esp_gmf_mp3_enc_init(esp_gmf_mp3_enc_config_t *config, esp_gmf_element_handle_t *handle);

/**
 * @brief  Get input and output frame size hints for the MP3 encoder.
 *
 * @note  @a in_size is valid only after the element has been opened (pcm_frame_bytes set).
 *
 * @param[in]   handle    Encoder element handle
 * @param[out]  in_size   PCM bytes per process pass (interleaved int16)
 * @param[out]  out_size  Suggested MP3 output buffer size (port attribute)
 *
 * @return
 *       - ESP_GMF_ERR_OK             Success
 *       - ESP_GMF_ERR_INVALID_ARG    Invalid handle or pointers
 *       - ESP_GMF_ERR_INVALID_STATE  Encoder not opened yet
 */
esp_gmf_err_t esp_gmf_mp3_enc_get_frame_size(esp_gmf_element_handle_t handle, uint32_t *in_size, uint32_t *out_size);

/**
 * @brief  Set the target bitrate (kb/s) in the stored configuration.
 *
 * @note  Applies after the next open if the encoder is not running. If already opened,
 *        returns ESP_GMF_ERR_INVALID_STATE (Shine does not support mid-stream reconfig).
 */
esp_gmf_err_t esp_gmf_mp3_enc_set_bitrate(esp_gmf_element_handle_t handle, uint32_t bitrate_kbps);

/**
 * @brief  Get the configured target bitrate in bits per second.
 */
esp_gmf_err_t esp_gmf_mp3_enc_get_bitrate(esp_gmf_element_handle_t handle, uint32_t *bitrate_bps);

/**
 * @brief  Replace the stored encoder configuration.
 *
 * @note  Only safe when the encoder is not opened (shine handle is NULL). Otherwise returns
 *        ESP_GMF_ERR_INVALID_STATE.
 */
esp_gmf_err_t esp_gmf_mp3_enc_reconfig(esp_gmf_element_handle_t handle, esp_gmf_mp3_enc_config_t *config);

#ifdef __cplusplus
}
#endif
