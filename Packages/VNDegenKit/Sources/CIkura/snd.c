#include "ikura.h"

#include <math.h>
#include <pthread.h>

#define STB_VORBIS_PREFIX ik_
#include "../../../../Engines/Shared/third_party/stb_vorbis_names.h"
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#include "third_party/stb_vorbis.c"

#undef L
#undef C
#undef R

#define VNVOICE_HAS_OGG
#define VNVOICE_HAS_PCM
#define VNVOICE_PCM_16BIT_ONLY
#include "../../../../Engines/Shared/vnvoice.h"

struct Mixer {
    pthread_mutex_t lock;
    Movie *movie;
    Voice *ch[IK_CHANNELS];
    float vol[IK_CHANNELS];
};

static float volume_gain(int v) {
    if (v <= 0) return 0;
    if (v >= 255) return 1;
    return powf(10.0f, -1000.0f * log2f(255.0f / (float)v) / 2000.0f);
}

void snd_volume(IK *t, int ch, int v) {
    float g = volume_gain(v);
    pthread_mutex_lock(&t->mixer->lock);
    if (ch == CH_SE)
        for (int i = CH_SE; i < IK_CHANNELS; i++) t->mixer->vol[i] = g;
    else t->mixer->vol[ch] = g;
    pthread_mutex_unlock(&t->mixer->lock);
}

static Voice *sound_open(IK *t, u8 *data, size_t size, const char *name) {
    Voice *s = ik_alloc(sizeof *s);
    s->data = data;
    s->gain = s->target = 1;
    if (size >= 12 && !memcmp(data, "RIFF", 4) && !memcmp(data + 8, "WAVE", 4)) {
        if (!vnvoice_parse_wav(s, data, size)) {
            ik_log(t, "can't decode sound %s", name);
            vnvoice_free_one(s);
            return NULL;
        }
    } else {
        int err;
        s->ogg = stb_vorbis_open_memory(data, (int)size, &err, NULL);
        if (!s->ogg) {
            ik_log(t, "can't decode sound %s", name);
            vnvoice_free_one(s);
            return NULL;
        }
        stb_vorbis_info info = stb_vorbis_get_info(s->ogg);
        s->channels = info.channels;
        s->rate = (int)info.sample_rate;
    }
    s->step = (double)s->rate / (double)t->audioRate;
    return s;
}

void snd_init(IK *t) {
    t->mixer = ik_alloc(sizeof *t->mixer);
    pthread_mutex_init(&t->mixer->lock, NULL);
    for (int i = 0; i < IK_CHANNELS; i++) t->mixer->vol[i] = volume_gain(IK_DEFAULT_VOLUME);
}

void snd_close(IK *t) {
    if (!t->mixer) return;
    for (int i = 0; i < IK_CHANNELS; i++) vnvoice_free_one(t->mixer->ch[i]);
    pthread_mutex_destroy(&t->mixer->lock);
    free(t->mixer);
    t->mixer = NULL;
}

static void install(IK *t, int ch, Voice *s) {
    pthread_mutex_lock(&t->mixer->lock);
    Voice *old = t->mixer->ch[ch];
    t->mixer->ch[ch] = s;
    pthread_mutex_unlock(&t->mixer->lock);
    vnvoice_free_one(old);
}

static void play(IK *t, int ch, int kind, const char *name, bool loop) {
    size_t n;
    u8 *d = store_load(&t->store, kind, name, &n);
    if (!d) {
        ik_log(t, "missing sound %s", name);
        install(t, ch, NULL);
        return;
    }
    Voice *s = sound_open(t, d, n, name);
    if (s) s->loop = loop;
    if (t->trace) ik_log(t, "sound %d %s%s", ch, name, loop ? " loop" : "");
    install(t, ch, s);
}

void snd_se_load(IK *t, int slot, const char *name) {
    if (slot < 0 || slot >= IK_SLOTS) return;
    snprintf(t->seNames[slot], sizeof t->seNames[slot], "%s", name);
}

void snd_se_play(IK *t, int slot, bool loop) {
    if (slot < 0 || slot >= IK_SLOTS || !t->seNames[slot][0]) return;
    play(t, CH_SE + slot, AR_SE, t->seNames[slot], loop);
}

void snd_se_stop(IK *t, int slot) {
    if (slot >= 0 && slot < IK_SLOTS) install(t, CH_SE + slot, NULL);
}

void snd_voice(IK *t, const char *name) { play(t, CH_VOICE, AR_VOICE, name, false); }

void snd_voice_stop(IK *t) { install(t, CH_VOICE, NULL); }

bool snd_voice_playing(IK *t) {
    pthread_mutex_lock(&t->mixer->lock);
    Voice *s = t->mixer->ch[CH_VOICE];
    bool on = s && !s->done;
    pthread_mutex_unlock(&t->mixer->lock);
    return on;
}

void snd_bgm(IK *t, const char *name, bool loop) {
    bool named = !strcmp(store_name(&t->store, AR_BGM, t->bgmName), store_name(&t->store, AR_BGM, name));
    pthread_mutex_lock(&t->mixer->lock);
    Voice *s = t->mixer->ch[CH_BGM];
    bool same = s && !s->done && s->delta >= 0 && named;
    pthread_mutex_unlock(&t->mixer->lock);
    if (same) return;
    snprintf(t->bgmName, sizeof t->bgmName, "%s", name);
    t->bgmLoop = loop;
    play(t, CH_BGM, AR_BGM, name, loop);
}

void snd_bgm_fade(IK *t, int ms) {
    t->bgmName[0] = 0;
    if (ms <= 0) {
        install(t, CH_BGM, NULL);
        return;
    }
    pthread_mutex_lock(&t->mixer->lock);
    Voice *s = t->mixer->ch[CH_BGM];
    if (s) {
        s->target = 0;
        s->stopAtZero = true;
        s->delta = -1.0f / ((float)ms / 1000.0f * (float)t->audioRate);
    }
    pthread_mutex_unlock(&t->mixer->lock);
}

void snd_set_movie(IK *t, Movie *m) {
    pthread_mutex_lock(&t->mixer->lock);
    t->mixer->movie = m;
    pthread_mutex_unlock(&t->mixer->lock);
}

void snd_mix(IK *t, float *out, int frames) {
    memset(out, 0, sizeof(float) * (size_t)frames * 2);
    if (!t->mixer || t->paused) return;
    pthread_mutex_lock(&t->mixer->lock);
    for (int c = 0; c < IK_CHANNELS; c++) vnvoice_mix(t->mixer->ch[c], t->mixer->vol[c], out, frames);
    if (t->mixer->movie) movie_mix(t->mixer->movie, out, frames, t->mixer->vol[CH_BGM], t->audioRate);
    pthread_mutex_unlock(&t->mixer->lock);
    vnvoice_clamp(out, frames);
}
