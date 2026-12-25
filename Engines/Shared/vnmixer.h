#pragma once

#include <pthread.h>

#define VNVOICE_HAS_OGG
#define VNVOICE_HAS_PCM
#define VNVOICE_EXTRA_FIELDS \
    size_t size;             \
    int ch;                  \
    Voice *then;
#include "vnvoice.h"

struct Mixer {
    int rate;
    pthread_mutex_t lock;
    Voice *v[VNMIXER_SLOTS];
    Voice *retired;
    float chanVol[VNMIXER_CHANNELS];
#ifdef VNMIXER_EXTRA_FIELDS
    VNMIXER_EXTRA_FIELDS
#endif
};

static void vnmixer_voice_free(Voice *v) {
    while (v) {
        Voice *n = v->then;
        vnvoice_free_one(v);
        v = n;
    }
}

static void vnmixer_init(struct Mixer *m, int rate) {
    m->rate = rate > 0 ? rate : 44100;
    for (int i = 0; i < VNMIXER_CHANNELS; i++) m->chanVol[i] = 1;
    pthread_mutex_init(&m->lock, NULL);
}

static void vnmixer_destroy(struct Mixer *m) {
    if (!m) return;
    for (int i = 0; i < VNMIXER_SLOTS; i++) vnmixer_voice_free(m->v[i]);
    vnmixer_voice_free(m->retired);
    pthread_mutex_destroy(&m->lock);
    free(m);
}

static void vnmixer_mix(struct Mixer *m, float *out, int frames, bool paused) {
    memset(out, 0, sizeof(float) * (size_t)frames * 2);
    if (!m || paused) return;
    pthread_mutex_lock(&m->lock);
    for (int s = 0; s < VNMIXER_SLOTS; s++) {
        int i = 0;
        while (i < frames) {
            Voice *v = m->v[s];
            if (!v) break;
            if (v->done) {
                if (v->then && !v->stopAtZero) {
                    m->v[s] = v->then;
                    v->then = m->retired;
                    m->retired = v;
                    continue;
                }
                break;
            }
            i += vnvoice_mix(v, m->chanVol[v->ch], out + i * 2, frames - i);
        }
    }
    pthread_mutex_unlock(&m->lock);
    vnvoice_clamp(out, frames);
}

static Voice *vnmixer_open_voice_mem(struct Mixer *m, int ch, uint8_t *d, size_t n, size_t skip, bool loop) {
    Voice *v = calloc(1, sizeof *v);
    if (!v) abort();
    v->data = d;
    v->size = n;
    int err = 0;
    if (n >= skip + 4 && !memcmp(d + skip, "OggS", 4)) {
        v->ogg = stb_vorbis_open_memory(d + skip, (int)(n - skip), &err, NULL);
        if (v->ogg) v->rate = (int)stb_vorbis_get_info(v->ogg).sample_rate;
    }
    if ((!v->ogg && !vnvoice_parse_wav(v, d, n)) || v->rate <= 0) {
        vnmixer_voice_free(v);
        return NULL;
    }
    v->loop = loop;
    v->step = (double)v->rate / (double)m->rate;
    v->gain = 1;
    v->target = 1;
    v->ch = ch;
    return v;
}

static void vnmixer_install(struct Mixer *m, int slot, Voice *v) {
    if (!m || slot < 0 || slot >= VNMIXER_SLOTS) {
        vnmixer_voice_free(v);
        return;
    }
    pthread_mutex_lock(&m->lock);
    Voice *gone = m->v[slot], *retired = m->retired;
    m->v[slot] = v;
    m->retired = NULL;
    pthread_mutex_unlock(&m->lock);
    vnmixer_voice_free(gone);
    vnmixer_voice_free(retired);
}

static void vnmixer_stop(struct Mixer *m, int slot, int fadeMs) {
    if (!m || slot < 0 || slot >= VNMIXER_SLOTS) return;
    pthread_mutex_lock(&m->lock);
    Voice *v = m->v[slot];
    if (v) {
        vnvoice_fade_out(v, fadeMs, m->rate);
        v->stopAtZero = true;
    }
    Voice *retired = m->retired;
    m->retired = NULL;
    pthread_mutex_unlock(&m->lock);
    vnmixer_voice_free(retired);
}

static void vnmixer_set_volume(struct Mixer *m, int ch, float v) {
    if (!m || ch < 0 || ch >= VNMIXER_CHANNELS) return;
    pthread_mutex_lock(&m->lock);
    m->chanVol[ch] = v < 0 ? 0 : v > 1 ? 1 : v;
    Voice *retired = m->retired;
    m->retired = NULL;
    pthread_mutex_unlock(&m->lock);
    vnmixer_voice_free(retired);
}

static bool vnmixer_playing(struct Mixer *m, int slot) {
    if (!m || slot < 0 || slot >= VNMIXER_SLOTS) return false;
    pthread_mutex_lock(&m->lock);
    Voice *v = m->v[slot], *retired = m->retired;
    bool r = v && (!v->done || v->then) && !v->stopAtZero;
    m->retired = NULL;
    pthread_mutex_unlock(&m->lock);
    vnmixer_voice_free(retired);
    return r;
}
