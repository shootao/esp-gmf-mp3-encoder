/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO., LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <inttypes.h>
#include <string.h>

#include "esp_log.h"
#include "layer3.h"

#include "esp_gmf_audio_element.h"
#include "esp_gmf_err.h"
#include "esp_gmf_oal_mem.h"
#include "esp_gmf_obj.h"
#include "esp_gmf_port.h"

#include "esp_gmf_mp3_enc.h"

static const char *TAG = "ESP_GMF_MP3_ENC";

#define MP3_ENC_OUT_BUF_HINT (2048)

typedef struct {
    esp_gmf_audio_element_t  parent;
    shine_t                  shine;
} esp_gmf_mp3_enc_t;

/** First n packets: log len + first 4 bytes (enable DEBUG for tag ESP_GMF_MP3_ENC). */
static uint32_t s_mp3_push_log_left;

/** Push encoded MP3 frame(s) to out port. Raw MP3 is streamable; Shine delivers full frames per encode. */
static esp_gmf_job_err_t mp3_enc_push_out(esp_gmf_mp3_enc_t *hd, esp_gmf_port_t *out_port,
                                          const unsigned char *mp3, int written, bool is_done)
{
    esp_gmf_payload_t *out_load = NULL;
    esp_gmf_err_t port_err = ESP_GMF_ERR_OK;

    if (written <= 0 || mp3 == NULL) {
        return ESP_GMF_JOB_ERR_OK;
    }

    if (s_mp3_push_log_left > 0) {
        ESP_LOGD(TAG, "MP3 out len=%d first4=%02x%02x%02x%02x is_done=%d", written, mp3[0], mp3[1], mp3[2], mp3[3],
                 (int)is_done);
        s_mp3_push_log_left--;
    }

    esp_gmf_err_io_t ret = esp_gmf_port_acquire_out(out_port, &out_load,
                                                    ESP_GMF_ELEMENT_GET(hd)->out_attr.data_size, ESP_GMF_MAX_DELAY);
    ESP_GMF_PORT_ACQUIRE_OUT_CHECK(TAG, ret, port_err, {return ESP_GMF_JOB_ERR_FAIL;});

    if ((int)out_load->buf_length < written) {
        ESP_LOGE(TAG, "Output buffer too small: need %d, have %u", written, (unsigned)out_load->buf_length);
        esp_gmf_port_release_out(out_port, out_load, ESP_GMF_MAX_DELAY);
        return ESP_GMF_JOB_ERR_FAIL;
    }
    memcpy(out_load->buf, mp3, (size_t)written);
    out_load->valid_size = (uint32_t)written;
    out_load->is_done = is_done;

    ret = esp_gmf_port_release_out(out_port, out_load, ESP_GMF_MAX_DELAY);
    ESP_GMF_PORT_RELEASE_OUT_CHECK(TAG, ret, port_err, {return ESP_GMF_JOB_ERR_FAIL;});
    return ESP_GMF_JOB_ERR_OK;
}

static esp_gmf_err_t esp_gmf_mp3_enc_new(void *cfg, esp_gmf_obj_handle_t *handle)
{
    return esp_gmf_mp3_enc_init(cfg, (esp_gmf_element_handle_t *)handle);
}

static esp_gmf_err_t esp_gmf_mp3_enc_destroy(esp_gmf_element_handle_t self)
{
    esp_gmf_mp3_enc_t *enc = (esp_gmf_mp3_enc_t *)self;

    if (enc->shine) {
        shine_close(enc->shine);
        enc->shine = NULL;
    }

    void *cfg = OBJ_GET_CFG(self);
    if (cfg) {
        esp_gmf_oal_free(cfg);
    }
    esp_gmf_audio_el_deinit(enc);
    esp_gmf_oal_free(enc);
    ESP_LOGD(TAG, "MP3 encoder destroyed");
    return ESP_GMF_ERR_OK;
}

static void fill_shine_config(const esp_gmf_mp3_enc_config_t *cfg, shine_config_t *out)
{
    shine_set_config_mpeg_defaults(&out->mpeg);
    out->wave.samplerate = cfg->sample_rate;
    out->wave.channels = (cfg->channels == 2) ? PCM_STEREO : PCM_MONO;
    out->mpeg.bitr = cfg->bitrate_kbps;
    if (cfg->channels == 1) {
        out->mpeg.mode = MONO;
    } else {
        out->mpeg.mode = (enum modes)cfg->stereo_mode;
    }
}

static esp_gmf_job_err_t esp_gmf_mp3_enc_open(esp_gmf_element_handle_t self, void *para)
{
    (void)para;
    esp_gmf_mp3_enc_t *enc = (esp_gmf_mp3_enc_t *)self;
    esp_gmf_mp3_enc_config_t *cfg = (esp_gmf_mp3_enc_config_t *)OBJ_GET_CFG(self);

    ESP_GMF_NULL_CHECK(TAG, enc, {return ESP_GMF_JOB_ERR_FAIL;});
    ESP_GMF_NULL_CHECK(TAG, cfg, {return ESP_GMF_JOB_ERR_FAIL;});

    if (shine_check_config(cfg->sample_rate, cfg->bitrate_kbps) < 0) {
        ESP_LOGE(TAG, "Unsupported sample_rate=%" PRId32 " Hz, bitrate=%" PRId32 " kb/s (Shine requires MPEG rates "
                      "8000/11025/12000/16000/22050/24000/32000/44100/48000 and a matching kb/s index)",
                 cfg->sample_rate, cfg->bitrate_kbps);
        return ESP_GMF_JOB_ERR_FAIL;
    }

    shine_config_t sc = {0};
    fill_shine_config(cfg, &sc);

    enc->shine = shine_initialise(&sc);
    ESP_GMF_NULL_CHECK(TAG, enc->shine, {return ESP_GMF_JOB_ERR_FAIL;});

    s_mp3_push_log_left = 8;

    int spp = shine_samples_per_pass(enc->shine);
    int ch = (int)cfg->channels;
    cfg->pcm_frame_bytes = spp * ch * (int)sizeof(int16_t);

    ESP_LOGI(TAG, "MP3 encoder opened: sample_rate=%" PRId32 " ch=%" PRId32 " bitrate=%" PRId32 " kbps, pcm_frame_bytes=%" PRId32,
             cfg->sample_rate, cfg->channels, cfg->bitrate_kbps, cfg->pcm_frame_bytes);

    return ESP_GMF_JOB_ERR_OK;
}

static esp_gmf_job_err_t esp_gmf_mp3_enc_process(esp_gmf_element_handle_t self, void *para)
{
    (void)para;
    esp_gmf_mp3_enc_t *hd = (esp_gmf_mp3_enc_t *)self;
    esp_gmf_port_t *in_port = ESP_GMF_ELEMENT_GET(hd)->in;
    esp_gmf_port_t *out_port = ESP_GMF_ELEMENT_GET(hd)->out;
    esp_gmf_payload_t *in_load = NULL;
    esp_gmf_payload_t *out_load = NULL;

    ESP_GMF_NULL_CHECK(TAG, hd, {return ESP_GMF_JOB_ERR_FAIL;});
    esp_gmf_mp3_enc_config_t *cfg = (esp_gmf_mp3_enc_config_t *)OBJ_GET_CFG(hd);
    ESP_GMF_NULL_CHECK(TAG, cfg, {return ESP_GMF_JOB_ERR_FAIL;});

    if (cfg->pcm_frame_bytes <= 0) {
        ESP_LOGE(TAG, "Encoder not configured (pcm_frame_bytes)");
        return ESP_GMF_JOB_ERR_FAIL;
    }

    esp_gmf_err_t port_err = ESP_GMF_ERR_OK;
    uint32_t in_len = (uint32_t)cfg->pcm_frame_bytes;
    esp_gmf_err_io_t ret = esp_gmf_port_acquire_in(in_port, &in_load, in_len, ESP_GMF_MAX_DELAY);
    ESP_GMF_PORT_ACQUIRE_IN_CHECK(TAG, ret, port_err, {return ESP_GMF_JOB_ERR_FAIL;});

    int16_t pcm_frame[SHINE_MAX_SAMPLES * 2];
    if (in_load->valid_size >= in_len) {
        memcpy(pcm_frame, in_load->buf, in_len);
    } else {
        memcpy(pcm_frame, in_load->buf, in_load->valid_size);
        memset((uint8_t *)pcm_frame + in_load->valid_size, 0, in_len - in_load->valid_size);
    }

    int enc_written = 0;
    unsigned char *enc_mp3 = shine_encode_buffer_interleaved(hd->shine, pcm_frame, &enc_written);

    const bool eof = in_load->is_done;
    bool out_sent_with_eof = false;

    if (enc_written > 0 && enc_mp3 != NULL) {
        esp_gmf_job_err_t jerr = mp3_enc_push_out(hd, out_port, enc_mp3, enc_written, eof);
        if (jerr != ESP_GMF_JOB_ERR_OK) {
            esp_gmf_port_release_in(in_port, in_load, ESP_GMF_MAX_DELAY);
            return jerr;
        }
        if (eof) {
            out_sent_with_eof = true;
        }
    }

    if (eof && !out_sent_with_eof) {
        ret = esp_gmf_port_acquire_out(out_port, &out_load, ESP_GMF_ELEMENT_GET(self)->out_attr.data_size, ESP_GMF_MAX_DELAY);
        ESP_GMF_PORT_ACQUIRE_OUT_CHECK(TAG, ret, port_err, {
            esp_gmf_port_release_in(in_port, in_load, ESP_GMF_MAX_DELAY);
            return ESP_GMF_JOB_ERR_FAIL;
        });
        out_load->valid_size = 0;
        out_load->is_done = true;
        ret = esp_gmf_port_release_out(out_port, out_load, ESP_GMF_MAX_DELAY);
        ESP_GMF_PORT_RELEASE_OUT_CHECK(TAG, ret, port_err, {
            esp_gmf_port_release_in(in_port, in_load, ESP_GMF_MAX_DELAY);
            return ESP_GMF_JOB_ERR_FAIL;
        });
    }

    ret = esp_gmf_port_release_in(in_port, in_load, ESP_GMF_MAX_DELAY);
    if (ret < ESP_GMF_IO_OK) {
        ESP_LOGE(TAG, "In port release error, ret=%d", ret);
        return ret == ESP_GMF_IO_ABORT ? ESP_GMF_JOB_ERR_OK : ESP_GMF_JOB_ERR_FAIL;
    }
    if (in_load->valid_size > 0) {
        esp_gmf_audio_el_update_file_pos(hd, in_load->valid_size);
    }
    if (in_load->is_done) {
        return ESP_GMF_JOB_ERR_DONE;
    }
    return ESP_GMF_JOB_ERR_OK;
}

static esp_gmf_job_err_t esp_gmf_mp3_enc_close(esp_gmf_element_handle_t self, void *para)
{
    (void)para;
    esp_gmf_mp3_enc_t *hd = (esp_gmf_mp3_enc_t *)self;
    ESP_GMF_NULL_CHECK(TAG, hd, {return ESP_GMF_JOB_ERR_FAIL;});

    if (hd->shine) {
        shine_close(hd->shine);
        hd->shine = NULL;
    }
    ESP_LOGI(TAG, "MP3 encoder closed");
    return ESP_GMF_JOB_ERR_OK;
}

static esp_gmf_err_t mp3_enc_received_event_handler(esp_gmf_event_pkt_t *evt, void *ctx)
{
    ESP_GMF_NULL_CHECK(TAG, ctx, {return ESP_GMF_ERR_INVALID_ARG;});
    ESP_GMF_NULL_CHECK(TAG, evt, {return ESP_GMF_ERR_INVALID_ARG;});
    esp_gmf_element_handle_t self = (esp_gmf_element_handle_t)ctx;
    esp_gmf_element_handle_t el = evt->from;
    esp_gmf_event_state_t state = ESP_GMF_EVENT_STATE_NONE;
    esp_gmf_element_get_state(self, &state);
    esp_gmf_element_handle_t prev = NULL;
    esp_gmf_element_get_prev_el(self, &prev);
    if ((state == ESP_GMF_EVENT_STATE_NONE) || (prev == el)) {
        if (state == ESP_GMF_EVENT_STATE_NONE) {
            esp_gmf_element_set_state(self, ESP_GMF_EVENT_STATE_INITIALIZED);
        }
    }
    return ESP_GMF_ERR_OK;
}

esp_gmf_err_t esp_gmf_mp3_enc_init(esp_gmf_mp3_enc_config_t *config, esp_gmf_element_handle_t *handle)
{
    if (!handle) {
        return ESP_GMF_ERR_INVALID_ARG;
    }

    esp_gmf_mp3_enc_t *enc = (esp_gmf_mp3_enc_t *)esp_gmf_oal_malloc(sizeof(esp_gmf_mp3_enc_t));
    ESP_GMF_MEM_VERIFY(TAG, enc, {return ESP_GMF_ERR_MEMORY_LACK;}, "mp3 encoder", sizeof(esp_gmf_mp3_enc_t));

    memset(enc, 0, sizeof(esp_gmf_mp3_enc_t));

    esp_gmf_obj_t *obj = (esp_gmf_obj_t *)enc;
    obj->new_obj = esp_gmf_mp3_enc_new;
    obj->del_obj = esp_gmf_mp3_enc_destroy;

    esp_gmf_err_t ret = ESP_GMF_ERR_OK;

    if (config) {
        esp_gmf_mp3_enc_config_t *new_cfg = esp_gmf_oal_malloc(sizeof(esp_gmf_mp3_enc_config_t));
        ESP_GMF_MEM_VERIFY(TAG, new_cfg, {
            esp_gmf_oal_free(enc);
            return ESP_GMF_ERR_MEMORY_LACK;}, "mp3 encoder config", sizeof(esp_gmf_mp3_enc_config_t));
        memcpy(new_cfg, config, sizeof(esp_gmf_mp3_enc_config_t));
        ret = esp_gmf_obj_set_config(obj, new_cfg, sizeof(esp_gmf_mp3_enc_config_t));
        ESP_GMF_RET_ON_NOT_OK(TAG, ret, {
            esp_gmf_oal_free(new_cfg);
            esp_gmf_oal_free(enc);
            return ret;}, "Failed to set object config");
    }

    ret = esp_gmf_obj_set_tag(obj, "mp3_enc");
    ESP_GMF_RET_ON_NOT_OK(TAG, ret, goto MP3_ENC_FAIL, "Failed to set obj tag");

    esp_gmf_element_cfg_t el_cfg = {0};
    ESP_GMF_ELEMENT_IN_PORT_ATTR_SET(el_cfg.in_attr, ESP_GMF_EL_PORT_CAP_SINGLE, 0, 0,
                                     ESP_GMF_PORT_TYPE_BLOCK | ESP_GMF_PORT_TYPE_BYTE, ESP_GMF_ELEMENT_PORT_DATA_SIZE_DEFAULT);
    ESP_GMF_ELEMENT_OUT_PORT_ATTR_SET(el_cfg.out_attr, ESP_GMF_EL_PORT_CAP_SINGLE, 0, 0,
                                      ESP_GMF_PORT_TYPE_BLOCK | ESP_GMF_PORT_TYPE_BYTE, MP3_ENC_OUT_BUF_HINT);

    ret = esp_gmf_audio_el_init(enc, &el_cfg);
    ESP_GMF_RET_ON_NOT_OK(TAG, ret, goto MP3_ENC_FAIL, "Failed to init mp3 encoder");

    enc->parent.base.ops.open = esp_gmf_mp3_enc_open;
    enc->parent.base.ops.process = esp_gmf_mp3_enc_process;
    enc->parent.base.ops.close = esp_gmf_mp3_enc_close;
    enc->parent.base.ops.event_receiver = mp3_enc_received_event_handler;
    enc->parent.base.ops.load_caps = NULL;
    enc->parent.base.ops.load_methods = NULL;

    *handle = (esp_gmf_element_handle_t)obj;
    ESP_LOGD(TAG, "Initialization, %s-%p", OBJ_GET_TAG(obj), obj);
    return ESP_GMF_ERR_OK;

MP3_ENC_FAIL:
    esp_gmf_mp3_enc_destroy(obj);
    return ret;
}

esp_gmf_err_t esp_gmf_mp3_enc_get_frame_size(esp_gmf_element_handle_t handle, uint32_t *in_size, uint32_t *out_size)
{
    if (!handle || !in_size || !out_size) {
        return ESP_GMF_ERR_INVALID_ARG;
    }
    esp_gmf_mp3_enc_config_t *cfg = (esp_gmf_mp3_enc_config_t *)OBJ_GET_CFG(handle);
    if (!cfg || cfg->pcm_frame_bytes <= 0) {
        return ESP_GMF_ERR_INVALID_STATE;
    }
    *in_size = (uint32_t)cfg->pcm_frame_bytes;
    *out_size = (uint32_t)ESP_GMF_ELEMENT_GET(handle)->out_attr.data_size;
    return ESP_GMF_ERR_OK;
}

esp_gmf_err_t esp_gmf_mp3_enc_set_bitrate(esp_gmf_element_handle_t handle, uint32_t bitrate_kbps)
{
    esp_gmf_mp3_enc_t *enc = (esp_gmf_mp3_enc_t *)handle;
    esp_gmf_mp3_enc_config_t *cfg = (esp_gmf_mp3_enc_config_t *)OBJ_GET_CFG(handle);
    if (!enc || !cfg) {
        return ESP_GMF_ERR_INVALID_ARG;
    }
    if (enc->shine) {
        return ESP_GMF_ERR_INVALID_STATE;
    }
    cfg->bitrate_kbps = (int32_t)bitrate_kbps;
    return ESP_GMF_ERR_OK;
}

esp_gmf_err_t esp_gmf_mp3_enc_get_bitrate(esp_gmf_element_handle_t handle, uint32_t *bitrate_bps)
{
    esp_gmf_mp3_enc_config_t *cfg = (esp_gmf_mp3_enc_config_t *)OBJ_GET_CFG(handle);
    if (!cfg || !bitrate_bps) {
        return ESP_GMF_ERR_INVALID_ARG;
    }
    *bitrate_bps = (uint32_t)cfg->bitrate_kbps * 1000U;
    return ESP_GMF_ERR_OK;
}

esp_gmf_err_t esp_gmf_mp3_enc_reconfig(esp_gmf_element_handle_t handle, esp_gmf_mp3_enc_config_t *config)
{
    esp_gmf_mp3_enc_t *enc = (esp_gmf_mp3_enc_t *)handle;
    esp_gmf_mp3_enc_config_t *cfg = (esp_gmf_mp3_enc_config_t *)OBJ_GET_CFG(handle);
    if (!enc || !config) {
        return ESP_GMF_ERR_INVALID_ARG;
    }
    if (enc->shine) {
        return ESP_GMF_ERR_INVALID_STATE;
    }
    if (!cfg) {
        esp_gmf_mp3_enc_config_t *new_cfg = esp_gmf_oal_malloc(sizeof(esp_gmf_mp3_enc_config_t));
        ESP_GMF_MEM_VERIFY(TAG, new_cfg, {return ESP_GMF_ERR_MEMORY_LACK;}, "mp3 encoder config", sizeof(esp_gmf_mp3_enc_config_t));
        memcpy(new_cfg, config, sizeof(esp_gmf_mp3_enc_config_t));
        esp_gmf_err_t err = esp_gmf_obj_set_config((esp_gmf_obj_handle_t)handle, new_cfg, sizeof(esp_gmf_mp3_enc_config_t));
        if (err != ESP_GMF_ERR_OK) {
            esp_gmf_oal_free(new_cfg);
        }
        return err;
    }
    memcpy(cfg, config, sizeof(esp_gmf_mp3_enc_config_t));
    cfg->pcm_frame_bytes = 0;
    return ESP_GMF_ERR_OK;
}
