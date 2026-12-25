#include "bsx.h"

#include <pthread.h>

#define STB_VORBIS_PREFIX bx_
#include "../../../../Engines/Shared/third_party/stb_vorbis_names.h"
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#include "third_party/stb_vorbis.c"
#undef L
#undef C
#undef R

#define VNVOICE_HAS_OGG
#define VNVOICE_HAS_LEVEL
#define VNVOICE_EXTRA_FIELDS \
    int ch;                  \
    char key[32], name[32];
#include "../../../../Engines/Shared/vnvoice.h"

#define LOOPS 16
#define SLOTS (CH_COUNT * 2 + LOOPS)

struct Mixer {
    int rate;
    pthread_mutex_t lock;
    Voice *v[SLOTS];
    float chanVol[CH_COUNT];
};

Mixer *bx_mixer_new(int rate) {
    Mixer *m = bx_alloc(sizeof *m);
    m->rate = rate;
    for (int i = 0; i < CH_COUNT; i++) m->chanVol[i] = 1;
    pthread_mutex_init(&m->lock, NULL);
    return m;
}

void bx_mixer_free(Mixer *m) {
    if (!m) return;
    for (int i = 0; i < SLOTS; i++) vnvoice_free_one(m->v[i]);
    pthread_mutex_destroy(&m->lock);
    free(m);
}

void bx_mixer_mix(Mixer *m, float *out, int frames, bool paused) {
    memset(out, 0, sizeof(float) * (size_t)frames * 2);
    if (!m || paused) return;
    pthread_mutex_lock(&m->lock);
    for (int s = 0; s < SLOTS; s++) {
        Voice *v = m->v[s];
        if (v) vnvoice_mix(v, m->chanVol[v->ch], out, frames);
    }
    pthread_mutex_unlock(&m->lock);
    vnvoice_clamp(out, frames);
}

static float channel_volume(BX *b, int ch) {
    bool voice = ch == CH_VOICE || ch == CH_VOICE2 || ch == CH_BGV;
    int v = ch == CH_BGM ? b->volBgm : ch == CH_BGS ? b->volBgs : ch == CH_BGV ? b->volBgv : voice ? b->volVoice : b->volSe;
    return (float)v / 100.0f * (float)b->volMaster / 100.0f;
}

void bx_snd_volumes(BX *b) {
    if (!b->mixer) return;
    pthread_mutex_lock(&b->mixer->lock);
    for (int c = 0; c < CH_COUNT; c++) b->mixer->chanVol[c] = channel_volume(b, c);
    pthread_mutex_unlock(&b->mixer->lock);
}

static void fade_out(BX *b, Voice *v, int ms) { vnvoice_fade_out(v, ms, b->audioRate); }

static Voice *open_voice(BX *b, int ch, int ix, const char *name, bool loop, int fadeMs) {
    size_t n;
    u8 *d = bx_res_read(&b->arc, ix, name, &n);
    if (!d) {
        bx_log(b, "missing sound %s", name);
        return NULL;
    }
    Voice *v = bx_alloc(sizeof *v);
    v->data = d;
    int err = 0;
    v->ogg = n >= 4 && !memcmp(d, "OggS", 4) ? stb_vorbis_open_memory(d, (int)n, &err, NULL) : NULL;
    if (!v->ogg) {
        bx_log(b, "can't decode sound %s", name);
        vnvoice_free_one(v);
        return NULL;
    }
    v->rate = (int)stb_vorbis_get_info(v->ogg).sample_rate;
    v->loop = loop;
    v->step = (double)v->rate / (double)b->audioRate;
    v->gain = fadeMs > 0 ? 0 : 1;
    v->target = 1;
    v->level = ch == CH_VOICE || ch == CH_VOICE2 || ch == CH_BGV ? (float)bx_voice_level(b, name, ch == CH_BGV) / 100.0f : 1;
    v->delta = fadeMs > 0 ? 1.0f / ((float)fadeMs * (float)b->audioRate / 1000.0f) : 0;
    v->ch = ch;
    return v;
}

void bx_snd_play(BX *b, int ch, int ix, const char *name, bool loop, int fadeMs) {
    if (!b->mixer || ch < 0 || ch >= CH_COUNT || !name || !*name) return;
    Voice *v = open_voice(b, ch, ix, name, loop, fadeMs);
    if (!v) return;
    Mixer *m = b->mixer;
    pthread_mutex_lock(&m->lock);
    Voice *gone = m->v[ch + CH_COUNT];
    m->v[ch + CH_COUNT] = m->v[ch];
    fade_out(b, m->v[ch + CH_COUNT], fadeMs);
    m->v[ch] = v;
    m->chanVol[ch] = channel_volume(b, ch);
    pthread_mutex_unlock(&m->lock);
    vnvoice_free_one(gone);
}

void bx_snd_stop(BX *b, int ch, int fadeMs) {
    if (!b->mixer || ch < 0 || ch >= CH_COUNT) return;
    pthread_mutex_lock(&b->mixer->lock);
    fade_out(b, b->mixer->v[ch], fadeMs);
    pthread_mutex_unlock(&b->mixer->lock);
}

bool bx_snd_playing(BX *b, int ch) {
    if (!b->mixer || ch < 0 || ch >= CH_COUNT) return false;
    pthread_mutex_lock(&b->mixer->lock);
    bool r = b->mixer->v[ch] && !b->mixer->v[ch]->done && !b->mixer->v[ch]->stopAtZero;
    pthread_mutex_unlock(&b->mixer->lock);
    return r;
}

void bx_snd_loop(BX *b, int ch, const char *key, int ix, const char *name) {
    if (!b->mixer || !name || !*name) return;
    Mixer *m = b->mixer;
    pthread_mutex_lock(&m->lock);
    int slot = -1;
    bool same = false;
    for (int s = CH_COUNT * 2; s < SLOTS; s++)
        if (m->v[s] && m->v[s]->ch == ch && !strcmp(m->v[s]->key, key)) {
            slot = s;
            same = !m->v[s]->done && !m->v[s]->stopAtZero && !strcmp(m->v[s]->name, name);
        }
    pthread_mutex_unlock(&m->lock);
    if (same) return;
    Voice *v = open_voice(b, ch, ix, name, true, 0);
    if (!v) return;
    snprintf(v->key, sizeof v->key, "%s", key);
    snprintf(v->name, sizeof v->name, "%s", name);
    Voice *gone = NULL;
    pthread_mutex_lock(&m->lock);
    for (int s = CH_COUNT * 2; s < SLOTS && slot < 0; s++)
        if (!m->v[s] || m->v[s]->done) slot = s;
    if (slot < 0) slot = CH_COUNT * 2;
    gone = m->v[slot];
    m->v[slot] = v;
    m->chanVol[ch] = channel_volume(b, ch);
    pthread_mutex_unlock(&m->lock);
    vnvoice_free_one(gone);
}

void bx_snd_loop_stop(BX *b, int ch, const char *key, int fadeMs) {
    if (!b->mixer) return;
    pthread_mutex_lock(&b->mixer->lock);
    for (int s = CH_COUNT * 2; s < SLOTS; s++) {
        Voice *v = b->mixer->v[s];
        if (v && v->ch == ch && (!key || !strcmp(v->key, key))) fade_out(b, v, fadeMs);
    }
    pthread_mutex_unlock(&b->mixer->lock);
}

void bx_snd_loop_level(BX *b, int ch, const char *key, float level) {
    if (!b->mixer) return;
    pthread_mutex_lock(&b->mixer->lock);
    for (int s = CH_COUNT * 2; s < SLOTS; s++) {
        Voice *v = b->mixer->v[s];
        if (v && v->ch == ch && (!key || !strcmp(v->key, key))) v->level = level;
    }
    pthread_mutex_unlock(&b->mixer->lock);
}

void bx_mixer_lock(Mixer *m, bool lock) {
    if (!m) return;
    if (lock) pthread_mutex_lock(&m->lock);
    else pthread_mutex_unlock(&m->lock);
}

float bx_mixer_volume(Mixer *m, int ch) { return m ? m->chanVol[ch] : 0; }
