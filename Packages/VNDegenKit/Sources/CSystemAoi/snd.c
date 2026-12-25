#include "sa.h"

#define STB_VORBIS_PREFIX sa_
#include "../../../../Engines/Shared/third_party/stb_vorbis_names.h"
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#include "third_party/stb_vorbis.c"
#undef L
#undef C
#undef R

#define VNVOICE_HAS_LOOP_POINTS
#define VNMIXER_SLOTS CH_COUNT
#define VNMIXER_CHANNELS CH_COUNT
#define VNMIXER_EXTRA_FIELDS                    \
    Vfs *vfs;                                   \
    void (*log)(void *ctx, const char *msg);    \
    void *logCtx;
#include "../../../../Engines/Shared/vnmixer.h"

Mixer *sa_mixer_new(int rate, Vfs *vfs) {
    Mixer *m = sa_alloc(sizeof *m);
    vnmixer_init(m, rate);
    m->vfs = vfs;
    return m;
}

void sa_mixer_free(Mixer *m) { vnmixer_destroy(m); }

void sa_mixer_mix(Mixer *m, float *out, int frames, bool paused) { vnmixer_mix(m, out, frames, paused); }

static void mlog(Mixer *m, const char *what, const char *name) {
    if (!m->log) return;
    char *t = sa_fmt("%s %s", what, name);
    m->log(m->logCtx, t);
    free(t);
}

static Voice *open_voice(Mixer *m, int ch, const char *name, bool loop) {
    size_t n;
    u8 *d = sa_vfs_read(m->vfs, name, &n);
    if (!d) {
        mlog(m, "missing sound", name);
        return NULL;
    }
    size_t skip = 0;
    if (n >= 0x40 && !memcmp(d, "AoiOgg", 6)) {
        for (size_t k = 6; k + 4 <= 0x40; k++)
            if (!memcmp(d + k, "OggS", 4)) {
                skip = k;
                break;
            }
    }
    Voice *v = vnmixer_open_voice_mem(m, ch, d, n, skip, loop);
    if (!v) mlog(m, "can't decode sound", name);
    return v;
}

void sa_play(Mixer *m, int ch, const char *name) {
    if (!m || !name || !*name) return;
    Voice *v = open_voice(m, ch, name, false);
    if (v) vnmixer_install(m, ch, v);
}

void sa_play_loop(Mixer *m, int ch, const char *name, double loopTo, double loopFrom) {
    if (!m || !name || !*name) return;
    Voice *v = open_voice(m, ch, name, true);
    if (!v) return;
    if (loopFrom > loopTo && loopFrom > 0) {
        v->loopStart = (u32)(loopTo * v->rate + 0.5);
        v->loopEnd = (u32)(loopFrom * v->rate + 0.5);
    }
    vnmixer_install(m, ch, v);
}

void sa_stop(Mixer *m, int ch, int fadeMs) { vnmixer_stop(m, ch, fadeMs); }

void sa_set_volume(Mixer *m, int ch, float v) { vnmixer_set_volume(m, ch, v); }

bool sa_playing(Mixer *m, int ch) { return vnmixer_playing(m, ch); }

void sa_mixer_set_log(Mixer *m, void (*log)(void *ctx, const char *msg), void *ctx) {
    m->log = log;
    m->logCtx = ctx;
}
