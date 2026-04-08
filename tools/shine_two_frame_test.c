/* Host test: two Shine frames @ 16k mono 128k — check byte 576 boundary. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "layer3.h"

int main(void)
{
    shine_config_t sc = {0};
    sc.wave.samplerate = 16000;
    sc.wave.channels   = PCM_MONO;
    shine_set_config_mpeg_defaults(&sc.mpeg);
    sc.mpeg.bitr  = 128;
    sc.mpeg.mode  = MONO;

    shine_t s = shine_initialise(&sc);
    if (!s) {
        printf("shine_initialise failed\n");
        return 1;
    }
    int spp = shine_samples_per_pass(s);
    int16_t pcm[SHINE_MAX_SAMPLES * 2];
    memset(pcm, 0, (size_t)(spp * (int)sizeof(int16_t)));

    int w1 = 0, w2 = 0;
    unsigned char *p1 = shine_encode_buffer_interleaved(s, pcm, &w1);
    unsigned char *p2 = shine_encode_buffer_interleaved(s, pcm, &w2);

    printf("samples_per_pass=%d w1=%d w2=%d\n", spp, w1, w2);
    if (p1 && w1 >= 4) {
        printf("frame1 hdr: %02x %02x %02x %02x\n", p1[0], p1[1], p1[2], p1[3]);
    }
    if (p2 && w2 >= 4) {
        printf("frame2 hdr: %02x %02x %02x %02x\n", p2[0], p2[1], p2[2], p2[3]);
    }

    unsigned char buf[4096];
    memset(buf, 0x5a, sizeof(buf));
    if (w1 > 0 && p1) {
        memcpy(buf, p1, (size_t)w1);
    }
    if (w2 > 0 && p2) {
        memcpy(buf + w1, p2, (size_t)w2);
    }
    int total = w1 + w2;
    printf("concat total=%d, at off 576: %02x %02x %02x %02x\n", total,
           buf[576], buf[577], buf[578], buf[579]);

    shine_close(s);
    return 0;
}
