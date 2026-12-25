#include "eagls.h"

#include <pthread.h>

#define DR_WAV_IMPLEMENTATION
#define DR_WAV_NO_STDIO
#define DRWAV_API static
#define DRWAV_PRIVATE static
#include "third_party/dr_wav.h"

#define STB_VORBIS_PREFIX eg_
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
    Voice *v[EG_CHANNELS];
    float chanVol[EG_CHANNELS];
    Movie *movie;
    float movieVol;
};

Mixer *mixer_new(int rate) {
    Mixer *m = eg_alloc(sizeof *m);
    m->rate = rate;
    for (int i = 0; i < EG_CHANNELS; i++) m->chanVol[i] = 1;
    m->movieVol = 1;
    pthread_mutex_init(&m->lock, NULL);
    return m;
}

void mixer_free(Mixer *m) {
    if (!m) return;
    for (int i = 0; i < EG_CHANNELS; i++) vnvoice_free_one(m->v[i]);
    pthread_mutex_destroy(&m->lock);
    free(m);
}

void mixer_set_movie(Mixer *m, Movie *mv, int channel) {
    (void)channel;
    pthread_mutex_lock(&m->lock);
    m->movie = mv;
    pthread_mutex_unlock(&m->lock);
}

void mixer_mix(Mixer *m, float *out, int frames, bool paused) {
    memset(out, 0, sizeof(float) * (size_t)frames * 2);
    if (!m || paused) return;
    pthread_mutex_lock(&m->lock);
    for (int c = 0; c < EG_CHANNELS; c++) vnvoice_mix(m->v[c], m->chanVol[c], out, frames);
    if (m->movie) movie_mix(m->movie, out, frames, m->movieVol, m->rate);
    pthread_mutex_unlock(&m->lock);
    vnvoice_clamp(out, frames);
}

static Voice *voice_wav_file(EG *e, const char *path) {
    char real[2048];
    if (eg_path_resolve(path, real, sizeof real) < 0) return NULL;
    Voice *v = eg_alloc(sizeof *v);
    if (!vnvoice_init_wav_file(v, real)) {
        eg_log(e, "can't open sound %s", path);
        free(v);
        return NULL;
    }
    return v;
}

static Voice *voice_memory(EG *e, u8 *data, size_t size, const char *name) {
    Voice *v = eg_alloc(sizeof *v);
    v->data = data;
    if (!vnvoice_init_memory(v, data, size)) {
        eg_log(e, "can't decode sound %s", name);
        vnvoice_free_one(v);
        return NULL;
    }
    return v;
}

static Voice *voice_find(EG *e, const char *name) {
    char rel[512];
    if (strchr(name, '\\') || strchr(name, '/')) {
        snprintf(rel, sizeof rel, "%s", name);
        for (char *p = rel; *p; p++)
            if (*p == '\\') *p = '/';
        static const char *exts[] = {".wav", ".ogg"};
        for (int i = 0; i < 2; i++) {
            char path[2048];
            snprintf(path, sizeof path, "%s/%s%s", e->dataDir, rel, exts[i]);
            if (!eg_file_exists(path)) continue;
            if (i == 0) return voice_wav_file(e, path);
            size_t n;
            u8 *d = eg_read_file(path, &n);
            return d ? voice_memory(e, d, n, name) : NULL;
        }
        const char *base = strrchr(rel, '/') + 1;
        name = base;
    }
    static const char *exts[] = {".ogg", ".wav", ""};
    Pak *p = &e->pak[PK_WAVE];
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < 3; i++) {
            char buf[256];
            if (pass == 0) snprintf(buf, sizeof buf, "%s%s", name, exts[i]);
            else snprintf(buf, sizeof buf, "haku_%s%s", name, exts[i]);
            const PakEntry *pe = pak_find(p, buf);
            if (!pe) continue;
            size_t n;
            u8 *d = pak_read(p, pe, &n);
            return d ? voice_memory(e, d, n, name) : NULL;
        }
    return NULL;
}

static float channel_volume(EG *e, int ch) {
    if (e->mute) return 0;
    int v = ch <= 1 ? e->volBgm : ch == 6 ? e->volVoice : e->volSe;
    return (float)v / 100.0f;
}

void snd_volumes(EG *e) {
    pthread_mutex_lock(&e->mixer->lock);
    for (int c = 0; c < EG_CHANNELS; c++) e->mixer->chanVol[c] = channel_volume(e, c);
    e->mixer->movieVol = e->mute ? 0 : (float)e->volMovie / 100.0f;
    pthread_mutex_unlock(&e->mixer->lock);
}

static void fade_out(EG *e, Voice *v, int ms) { vnvoice_fade_out(v, ms, e->audioRate); }

void snd_play(EG *e, const char *name, int mode, int ch, int fadeMs) {
    if (ch < 0 || ch >= EG_CHANNELS) return;
    if (ch <= 1) {
        bool stop = mode == 3 || mode == 4 || !name || !*name || !strcmp(name, "0") || !strcmp(name, "NULL");
        if (mode == 4) e->bgmName[0][0] = e->bgmName[1][0] = 0;
        snprintf(e->bgmName[ch], sizeof e->bgmName[ch], "%s", stop ? "" : name);
        e->bgmLoop[ch] = mode == 1 || mode == 6;
    }
    Mixer *m = e->mixer;
    if (mode == 3 || mode == 4 || !name || !*name || !strcmp(name, "0") || !strcmp(name, "NULL")) {
        pthread_mutex_lock(&m->lock);
        if (mode == 4) {
            for (int c = 0; c <= 1; c++) fade_out(e, m->v[c], fadeMs);
        } else fade_out(e, m->v[ch], fadeMs);
        pthread_mutex_unlock(&m->lock);
        return;
    }
    Voice *v = voice_find(e, name);
    if (!v) {
        eg_log(e, "missing sound %s", name);
        return;
    }
    v->loop = mode == 1 || mode == 6;
    v->step = (double)v->rate / (double)e->audioRate;
    v->gain = fadeMs > 0 ? 0 : 1;
    v->target = 1;
    v->delta = fadeMs > 0 ? 1.0f / ((float)fadeMs * (float)e->audioRate / 1000.0f) : 0;
    pthread_mutex_lock(&m->lock);
    Voice *old = m->v[ch];
    m->v[ch] = v;
    m->chanVol[ch] = channel_volume(e, ch);
    pthread_mutex_unlock(&m->lock);
    vnvoice_free_one(old);
}

void snd_stop_all(EG *e) {
    pthread_mutex_lock(&e->mixer->lock);
    for (int c = 0; c < EG_CHANNELS; c++)
        if (e->mixer->v[c]) e->mixer->v[c]->done = true;
    pthread_mutex_unlock(&e->mixer->lock);
}

bool snd_playing(EG *e, int ch) {
    if (ch < 0 || ch >= EG_CHANNELS) return false;
    pthread_mutex_lock(&e->mixer->lock);
    bool r = e->mixer->v[ch] && !e->mixer->v[ch]->done;
    pthread_mutex_unlock(&e->mixer->lock);
    return r;
}
