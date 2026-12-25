#pragma once

#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct HostWav {
    FILE *file;
    long frames;
} HostWav;

static void hostwav_header(FILE *f, long frames) {
    uint32_t data = (uint32_t)(frames * 4);
    uint8_t h[44] = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 2, 0,
                     0x44, 0xac, 0, 0, 0x10, 0xb1, 2, 0, 4, 0, 16, 0, 'd', 'a', 't', 'a'};
    uint32_t riff = data + 36;
    memcpy(h + 4, &riff, 4);
    memcpy(h + 40, &data, 4);
    fseek(f, 0, SEEK_SET);
    fwrite(h, 1, 44, f);
}

static int hostwav_open(HostWav *w, const char *path) {
    w->file = fopen(path, "wb");
    w->frames = 0;
    if (!w->file) return 0;
    hostwav_header(w->file, 0);
    return 1;
}

static void hostwav_write(HostWav *w, const float *samples, int frames) {
    if (!w->file || frames <= 0) return;
    int16_t buf[2048];
    int total = frames * 2;
    for (int pos = 0; pos < total;) {
        int chunk = total - pos;
        if (chunk > 2048) chunk = 2048;
        for (int i = 0; i < chunk; i++) {
            float v = samples[pos + i] * 32767.0f;
            buf[i] = (int16_t)(v > 32767.0f ? 32767 : v < -32768.0f ? -32768 : v);
        }
        fwrite(buf, sizeof(int16_t), (size_t)chunk, w->file);
        pos += chunk;
    }
    w->frames += frames;
}

static void hostwav_close(HostWav *w) {
    if (!w->file) return;
    hostwav_header(w->file, w->frames);
    fclose(w->file);
    w->file = NULL;
}
