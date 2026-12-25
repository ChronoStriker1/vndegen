#include "ex.h"

#include <pthread.h>

#define DR_WAV_IMPLEMENTATION
#define DR_WAV_NO_STDIO
#define DRWAV_API static
#define DRWAV_PRIVATE static
#include "third_party/dr_wav.h"

#define STB_VORBIS_PREFIX ex_
#include "../../../../Engines/Shared/third_party/stb_vorbis_names.h"
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#include "third_party/stb_vorbis.c"
#undef L
#undef C
#undef R

#define VNVOICE_HAS_DRWAV
#define VNVOICE_HAS_OGG
#define VNVOICE_HAS_FILE
#define VNVOICE_WANT_WAV_FILE
#define VNVOICE_WANT_INIT_MEMORY
#include "../../../../Engines/Shared/vnvoice.h"

struct Mixer {
    int rate;
    pthread_mutex_t lock;
    Voice *v[EX_CHANNELS];
    float chanVol[EX_CHANNELS];
};

Mixer *mixer_new(int rate) {
    Mixer *m = ex_alloc(sizeof *m);
    m->rate = rate;
    for (int i = 0; i < EX_CHANNELS; i++) m->chanVol[i] = 1;
    pthread_mutex_init(&m->lock, NULL);
    return m;
}

void mixer_free(Mixer *m) {
    if (!m) return;
    for (int i = 0; i < EX_CHANNELS; i++) vnvoice_free_one(m->v[i]);
    pthread_mutex_destroy(&m->lock);
    free(m);
}

void mixer_mix(Mixer *m, float *out, int frames, bool paused) {
    memset(out, 0, sizeof(float) * (size_t)frames * 2);
    if (!m || paused) return;
    pthread_mutex_lock(&m->lock);
    for (int c = 0; c < EX_CHANNELS; c++) vnvoice_mix(m->v[c], m->chanVol[c], out, frames);
    pthread_mutex_unlock(&m->lock);
    vnvoice_clamp(out, frames);
}

static Voice *voice_wav_file(EX *e, const char *path) {
    char real[2048];
    if (ex_path_resolve(path, real, sizeof real) < 0) return NULL;
    Voice *v = ex_alloc(sizeof *v);
    if (!vnvoice_init_wav_file(v, real)) {
        ex_log(e, "can't open sound %s", path);
        free(v);
        return NULL;
    }
    return v;
}

static Voice *voice_memory(EX *e, u8 *data, size_t size, const char *name) {
    Voice *v = ex_alloc(sizeof *v);
    v->data = data;
    if (!vnvoice_init_memory(v, data, size)) {
        ex_log(e, "can't decode sound %s", name);
        vnvoice_free_one(v);
        return NULL;
    }
    return v;
}

static void ogg_unlock(u8 *d, size_t n) {
    static const int rot[8] = {2, 15, 7, 11, 1, 15, 23, 3};
    if (n < 512 || !memcmp(d, "OggS", 4)) return;
    u32 w0 = rd32(d);
    u32 key = (w0 << 2 | w0 >> 30) ^ 0x5367674fu;
    for (int i = 0; i < 128; i++) {
        u8 *p = d + 4 * i;
        u32 w = rd32(p);
        int r = rot[i & 7];
        w = (w << r | w >> (32 - r)) ^ key;
        p[0] = (u8)w;
        p[1] = (u8)(w >> 8);
        p[2] = (u8)(w >> 16);
        p[3] = (u8)(w >> 24);
    }
}

static Voice *voice_open(EX *e, const char *rel) {
    char *path = ex_game_path(e, rel);
    Voice *v = NULL;
    if (ex_file_exists(path)) {
        size_t n = strlen(path);
        if (n > 4 && ex_ieq(path + n - 4, ".wav")) v = voice_wav_file(e, path);
        else {
            size_t sz;
            u8 *d = ex_read_file(path, &sz);
            if (d) {
                ogg_unlock(d, sz);
                v = voice_memory(e, d, sz, rel);
            }
        }
    }
    free(path);
    return v;
}

static float channel_volume(EX *e, int ch) {
    if (e->muted) return 0;
    if (ch == EX_CH_VOICE) {
        int k = e->voiceChara >= 4 && e->voiceChara <= 7 ? e->voiceChara - 4 : 4;
        if (e->cfg.charMute[k]) return 0;
        return (float)e->volVoice / 100.0f * (float)e->cfg.charVol[k] / 70.0f;
    }
    int v = ch == EX_CH_MUSIC ? e->volBgm : ch == EX_CH_ENV ? e->volEnv : ch == EX_CH_LOOP ? e->volLoop : ch == EX_CH_UI ? e->volUi : e->volSe;
    return (float)v / 100.0f;
}

void snd_apply_volumes(EX *e) {
    Mixer *m = e->mixer;
    if (!m) return;
    pthread_mutex_lock(&m->lock);
    for (int ch = 0; ch < EX_CHANNELS; ch++) m->chanVol[ch] = channel_volume(e, ch);
    pthread_mutex_unlock(&m->lock);
}

static void start(EX *e, Voice *v, int ch, bool loop, int fadeMs, float vol) {
    if (!e->mixer || ch < 0 || ch >= EX_CHANNELS) {
        vnvoice_free_one(v);
        return;
    }
    v->loop = loop;
    v->step = (double)v->rate / (double)e->audioRate;
    v->gain = fadeMs > 0 ? 0 : vol;
    v->target = vol;
    v->delta = fadeMs > 0 ? vol / ((float)fadeMs * (float)e->audioRate / 1000.0f) : 0;
    Mixer *m = e->mixer;
    pthread_mutex_lock(&m->lock);
    Voice *old = m->v[ch];
    m->v[ch] = v;
    m->chanVol[ch] = channel_volume(e, ch);
    pthread_mutex_unlock(&m->lock);
    vnvoice_free_one(old);
}

void snd_play_file(EX *e, const char *rel, int ch) {
    Voice *v = voice_open(e, rel);
    if (!v) {
        ex_log(e, "missing sound %s", rel);
        return;
    }
    start(e, v, ch, false, 0, 1.0f);
}

void snd_play_id(EX *e, int id, int ch, bool loop, int fadeMs) {
    if (ch == EX_CH_LOOP) e->loopId = id;
    char rel[64];
    snprintf(rel, sizeof rel, "res/s/e/%03d.wav", id);
    Voice *v = voice_open(e, rel);
    if (!v) {
        snprintf(rel, sizeof rel, "res/s/v/%02d/%05d.v", id / 1000, id);
        v = voice_open(e, rel);
    }
    if (!v) {
        ex_log(e, "missing sound %d", id);
        return;
    }
    start(e, v, ch, loop, fadeMs, 1.0f);
}

bool snd_play_voice(EX *e, int id) {
    char rel[64];
    snprintf(rel, sizeof rel, "res/s/v/%02d/%05d.v", id / 1000, id);
    Voice *v = voice_open(e, rel);
    if (v) start(e, v, EX_CH_VOICE, false, 0, 1.0f);
    return v != NULL;
}

void snd_play_env(EX *e, int id, int volume) {
    e->envId = id;
    char rel[64];
    snprintf(rel, sizeof rel, "res/s/v/%02d/%05d.v", id / 1000, id);
    Voice *v = voice_open(e, rel);
    if (!v) {
        ex_log(e, "missing voice %d", id);
        return;
    }
    float vol = volume < 0 ? 0.0f : volume > 100 ? 1.0f : (float)volume / 100.0f;
    start(e, v, EX_CH_ENV, true, 0, vol);
}

void snd_play_music(EX *e, int track, int fadeMs) {
    e->musicTrack = track;
    char rel[64];
    snprintf(rel, sizeof rel, "res/s/m/m%02d.ogg", track);
    Voice *v = voice_open(e, rel);
    if (!v) {
        ex_log(e, "missing music %d", track);
        return;
    }
    start(e, v, 0, true, fadeMs, 1.0f);
}

void snd_stop(EX *e, int ch, int fadeMs) {
    if (ch == EX_CH_MUSIC) e->musicTrack = -1;
    if (ch == EX_CH_LOOP) e->loopId = -1;
    if (ch == EX_CH_ENV) e->envId = -1;
    if (!e->mixer || ch < 0 || ch >= EX_CHANNELS) return;
    pthread_mutex_lock(&e->mixer->lock);
    vnvoice_fade_out(e->mixer->v[ch], fadeMs, e->audioRate);
    pthread_mutex_unlock(&e->mixer->lock);
}

bool snd_playing(EX *e, int ch) {
    if (!e->mixer || ch < 0 || ch >= EX_CHANNELS) return false;
    pthread_mutex_lock(&e->mixer->lock);
    bool r = e->mixer->v[ch] && !e->mixer->v[ch]->done;
    pthread_mutex_unlock(&e->mixer->lock);
    return r;
}
