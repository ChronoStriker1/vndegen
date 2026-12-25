#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Voice Voice;

struct Voice {
    uint8_t *data;
#ifdef VNVOICE_HAS_FILE
    FILE *file;
#endif
#ifdef VNVOICE_HAS_DRWAV
    drwav wav;
    bool isWav;
#endif
#ifdef VNVOICE_HAS_OGG
    stb_vorbis *ogg;
#endif
#ifdef VNVOICE_HAS_PCM
    const uint8_t *pcm;
    uint32_t pcmFrames, pcmPos;
    int pcmChannels, pcmBits;
#endif
    int channels, rate;
    double step, pos;
    int16_t cur[2], next[2];
    bool primed, loop, done;
    float gain, target, delta;
    bool stopAtZero;
#ifdef VNVOICE_HAS_LEVEL
    float level;
#endif
    int16_t buf[4096];
    int bufLen, bufPos;
#if defined(VNVOICE_HAS_PLAYED) || defined(VNVOICE_HAS_LOOP_POINTS)
    uint32_t played;
#endif
#ifdef VNVOICE_HAS_LOOP_POINTS
    uint32_t loopStart, loopEnd;
#endif
#ifdef VNVOICE_EXTRA_FIELDS
    VNVOICE_EXTRA_FIELDS
#endif
};

static void vnvoice_free_one(Voice *v) {
    if (!v) return;
#ifdef VNVOICE_HAS_DRWAV
    if (v->isWav) drwav_uninit(&v->wav);
#endif
#ifdef VNVOICE_HAS_OGG
    if (v->ogg) stb_vorbis_close(v->ogg);
#endif
#ifdef VNVOICE_HAS_FILE
    if (v->file) fclose(v->file);
#endif
    free(v->data);
    free(v);
}

static bool vnvoice_refill(Voice *v) {
    v->bufPos = 0;
    v->bufLen = 0;
    for (int attempt = 0; attempt < 2; attempt++) {
#ifdef VNVOICE_HAS_DRWAV
        if (v->isWav) {
            int16_t tmp[4096];
            int ch = v->channels > 0 ? v->channels : 1;
            drwav_uint64 want = (drwav_uint64)(4096 / ch);
            if (want > 2048) want = 2048;
            drwav_uint64 got = drwav_read_pcm_frames_s16(&v->wav, want, tmp);
            for (drwav_uint64 i = 0; i < got; i++) {
                v->buf[i * 2] = tmp[i * (drwav_uint64)ch];
                v->buf[i * 2 + 1] = ch > 1 ? tmp[i * (drwav_uint64)ch + 1] : tmp[i * (drwav_uint64)ch];
            }
            v->bufLen = (int)got;
        } else
#endif
#ifdef VNVOICE_HAS_OGG
        if (v->ogg) {
            v->bufLen = stb_vorbis_get_samples_short_interleaved(v->ogg, 2, v->buf, 4096);
        } else
#endif
#ifdef VNVOICE_HAS_PCM
        if (v->pcm) {
            int n = 0;
            while (n < 2048 && v->pcmPos < v->pcmFrames) {
                const uint8_t *s = v->pcm + (size_t)v->pcmPos * (size_t)(v->pcmChannels * v->pcmBits / 8);
                int16_t l, r;
                if (v->pcmBits == 16) {
                    l = (int16_t)((uint16_t)s[0] | (uint16_t)s[1] << 8);
                    r = v->pcmChannels > 1 ? (int16_t)((uint16_t)s[2] | (uint16_t)s[3] << 8) : l;
                } else {
                    l = (int16_t)((s[0] - 128) << 8);
                    r = v->pcmChannels > 1 ? (int16_t)((s[1] - 128) << 8) : l;
                }
                v->buf[n * 2] = l;
                v->buf[n * 2 + 1] = r;
                n++;
                v->pcmPos++;
            }
            v->bufLen = n;
        } else
#endif
        {
        }
        if (v->bufLen > 0) return true;
        if (!v->loop) return false;
#ifdef VNVOICE_HAS_DRWAV
        if (v->isWav) drwav_seek_to_pcm_frame(&v->wav, 0);
        else
#endif
#ifdef VNVOICE_HAS_OGG
        if (v->ogg) {
#ifdef VNVOICE_HAS_LOOP_POINTS
            if (v->loopStart) stb_vorbis_seek(v->ogg, v->loopStart);
            else stb_vorbis_seek_start(v->ogg);
            v->played = v->loopStart;
#else
            stb_vorbis_seek_start(v->ogg);
#endif
        } else
#endif
#ifdef VNVOICE_HAS_PCM
        if (v->pcm) {
#ifdef VNVOICE_HAS_LOOP_POINTS
            v->pcmPos = v->loopStart;
            v->played = v->loopStart;
#else
            v->pcmPos = 0;
#endif
        } else
#endif
        {
        }
    }
    return false;
}

static bool vnvoice_read_frame(Voice *v, int16_t out[2]) {
#ifdef VNVOICE_HAS_LOOP_POINTS
    if (v->loop && v->loopEnd && v->played >= v->loopEnd) {
#ifdef VNVOICE_HAS_OGG
        if (v->ogg) stb_vorbis_seek(v->ogg, v->loopStart);
        else
#endif
#ifdef VNVOICE_HAS_PCM
        if (v->pcm) v->pcmPos = v->loopStart;
        else
#endif
        {
        }
        v->bufLen = v->bufPos = 0;
        v->played = v->loopStart;
    }
#endif
    if (v->bufPos >= v->bufLen && !vnvoice_refill(v)) return false;
#if defined(VNVOICE_HAS_PLAYED) || defined(VNVOICE_HAS_LOOP_POINTS)
    v->played++;
#endif
    out[0] = v->buf[v->bufPos * 2];
    out[1] = v->buf[v->bufPos * 2 + 1];
    v->bufPos++;
    return true;
}

static int vnvoice_mix(Voice *v, float vol, float *out, int frames) {
    if (!v || v->done) return 0;
    if (!v->primed) {
        if (!vnvoice_read_frame(v, v->cur) || !vnvoice_read_frame(v, v->next)) {
            v->done = true;
            return 0;
        }
        v->primed = true;
    }
    int i = 0;
    for (; i < frames; i++) {
        if (v->gain != v->target) {
            v->gain += v->delta;
            if ((v->delta > 0 && v->gain >= v->target) || (v->delta < 0 && v->gain <= v->target) || v->delta == 0)
                v->gain = v->target;
            if (v->gain <= 0 && v->stopAtZero) {
                v->done = true;
                break;
            }
        }
        float f = (float)v->pos;
#ifdef VNVOICE_HAS_LEVEL
        float g = v->gain * v->level * vol / 32768.0f;
#else
        float g = v->gain * vol / 32768.0f;
#endif
        out[i * 2] += ((float)v->cur[0] + ((float)v->next[0] - (float)v->cur[0]) * f) * g;
        out[i * 2 + 1] += ((float)v->cur[1] + ((float)v->next[1] - (float)v->cur[1]) * f) * g;
        v->pos += v->step;
        while (v->pos >= 1.0) {
            v->pos -= 1.0;
            v->cur[0] = v->next[0];
            v->cur[1] = v->next[1];
            if (!vnvoice_read_frame(v, v->next)) {
                v->done = true;
                break;
            }
        }
        if (v->done) {
            i++;
            break;
        }
    }
    return i;
}

static inline void vnvoice_clamp(float *out, int frames) {
    for (int i = 0; i < frames * 2; i++) out[i] = out[i] > 1 ? 1 : out[i] < -1 ? -1 : out[i];
}

static inline void vnvoice_fade_out(Voice *v, int ms, int rate) {
    if (!v) return;
    if (ms <= 0) {
        v->done = true;
        return;
    }
    v->target = 0;
    v->stopAtZero = true;
    v->delta = -v->gain / ((float)ms * (float)rate / 1000.0f);
}

#if defined(VNVOICE_HAS_DRWAV) && defined(VNVOICE_HAS_FILE) && defined(VNVOICE_WANT_WAV_FILE)
static size_t vnvoice_file_read(void *user, void *buf, size_t n) { return fread(buf, 1, n, (FILE *)user); }

static drwav_bool32 vnvoice_file_seek(void *user, int offset, drwav_seek_origin origin) {
    int whence = origin == DRWAV_SEEK_SET ? SEEK_SET : origin == DRWAV_SEEK_END ? SEEK_END : SEEK_CUR;
    return fseek((FILE *)user, offset, whence) == 0;
}

static drwav_bool32 vnvoice_file_tell(void *user, drwav_int64 *pos) {
    long p = ftell((FILE *)user);
    if (p < 0) return DRWAV_FALSE;
    *pos = p;
    return DRWAV_TRUE;
}

static bool vnvoice_init_wav_file(Voice *v, const char *real) {
    v->file = fopen(real, "rb");
    if (!v->file || !drwav_init(&v->wav, vnvoice_file_read, vnvoice_file_seek, vnvoice_file_tell, v->file, NULL)) {
        if (v->file) {
            fclose(v->file);
            v->file = NULL;
        }
        return false;
    }
    v->isWav = true;
    v->channels = v->wav.channels;
    v->rate = (int)v->wav.sampleRate;
    return true;
}
#endif

#if defined(VNVOICE_HAS_DRWAV) && defined(VNVOICE_HAS_OGG) && defined(VNVOICE_WANT_INIT_MEMORY)
static bool vnvoice_init_memory(Voice *v, const uint8_t *data, size_t size) {
    if (size >= 4 && !memcmp(data, "OggS", 4)) {
        int err = 0;
        v->ogg = stb_vorbis_open_memory(data, (int)size, &err, NULL);
        if (!v->ogg) return false;
        stb_vorbis_info info = stb_vorbis_get_info(v->ogg);
        v->channels = 2;
        v->rate = (int)info.sample_rate;
        return true;
    }
    if (!drwav_init_memory(&v->wav, data, size, NULL)) return false;
    v->isWav = true;
    v->channels = v->wav.channels;
    v->rate = (int)v->wav.sampleRate;
    return true;
}
#endif

#ifdef VNVOICE_HAS_PCM
static bool vnvoice_parse_wav(Voice *v, const uint8_t *d, size_t n) {
    if (n < 12 || memcmp(d, "RIFF", 4) || memcmp(d + 8, "WAVE", 4)) return false;
    size_t p = 12;
    bool fmt = false;
    while (p + 8 <= n) {
        uint32_t len = (uint32_t)d[p + 4] | (uint32_t)d[p + 5] << 8 | (uint32_t)d[p + 6] << 16 | (uint32_t)d[p + 7] << 24;
        if (!memcmp(d + p, "fmt ", 4) && len >= 16 && len <= n - p - 8) {
            uint16_t tag = (uint16_t)(d[p + 8] | (uint16_t)d[p + 9] << 8);
            if (tag != 1 && tag != 0xfffe) return false;
            v->pcmChannels = (int)(d[p + 10] | (uint16_t)d[p + 11] << 8);
            v->rate = (int)((uint32_t)d[p + 12] | (uint32_t)d[p + 13] << 8 | (uint32_t)d[p + 14] << 16 | (uint32_t)d[p + 15] << 24);
            v->pcmBits = (int)(d[p + 22] | (uint16_t)d[p + 23] << 8);
#ifdef VNVOICE_PCM_16BIT_ONLY
            fmt = v->pcmChannels >= 1 && v->pcmBits == 16 && v->rate > 0;
#else
            fmt = v->pcmChannels >= 1 && v->pcmChannels <= 2 && (v->pcmBits == 8 || v->pcmBits == 16) && v->rate > 0;
#endif
        } else if (!memcmp(d + p, "data", 4) && fmt) {
            size_t avail = n - (p + 8);
            if (len > avail) len = (uint32_t)avail;
            v->pcm = d + p + 8;
            v->pcmFrames = len / (uint32_t)(v->pcmChannels * v->pcmBits / 8);
            return true;
        }
        if (len > n - p - 8) break;
        p += 8 + (size_t)len + (len & 1);
    }
    return false;
}
#endif
