#include "pj.h"

#define STB_VORBIS_PREFIX pj_
#include "../../../../Engines/Shared/third_party/stb_vorbis_names.h"
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#include "third_party/stb_vorbis.c"
#undef L
#undef C
#undef R

enum { SLOTS_BGM = 1, SLOTS_SE = 16, SLOTS_VOICE = 2, SLOTS = SLOTS_BGM + SLOTS_SE + SLOTS_VOICE };

#define VNMIXER_SLOTS SLOTS
#define VNMIXER_CHANNELS CH_COUNT
#include "../../../../Engines/Shared/vnmixer.h"

static int slot_index(int ch, int slot) {
    int base = ch == CH_BGM ? 0 : ch == CH_SE ? SLOTS_BGM : SLOTS_BGM + SLOTS_SE;
    int n = ch == CH_BGM ? SLOTS_BGM : ch == CH_SE ? SLOTS_SE : SLOTS_VOICE;
    return slot >= 0 && slot < n ? base + slot : -1;
}

Mixer *pj_mixer_new(int rate) {
    Mixer *m = pj_alloc(sizeof *m);
    vnmixer_init(m, rate);
    return m;
}

void pj_mixer_free(Mixer *m) { vnmixer_destroy(m); }

void pj_mixer_mix(Mixer *m, float *out, int frames, bool paused) { vnmixer_mix(m, out, frames, paused); }

static Voice *open_voice(PJ *p, int ch, const char *name, bool loop) {
    size_t n;
    u8 *d = pj_pac_read(&p->pac, name, &n);
    if (!d) {
        pj_log(p, "missing sound %s", name);
        return NULL;
    }
    Voice *v = vnmixer_open_voice_mem(p->mix, ch, d, n, 0, loop);
    if (!v) pj_log(p, "can't decode sound %s", name);
    return v;
}

void pj_play(PJ *p, int ch, int slot, const char *name, bool loop) {
    if (!p->mix || !name || !*name) return;
    Voice *v = open_voice(p, ch, name, loop);
    if (v) vnmixer_install(p->mix, slot_index(ch, slot), v);
}

void pj_play_intro(PJ *p, int ch, int slot, const char *intro, const char *body) {
    if (!p->mix) return;
    Voice *a = open_voice(p, ch, intro, false), *b = open_voice(p, ch, body, true);
    if (a) a->then = b;
    else a = b;
    if (a) vnmixer_install(p->mix, slot_index(ch, slot), a);
}

void pj_stop(PJ *p, int ch, int slot, int fadeMs) { vnmixer_stop(p->mix, slot_index(ch, slot), fadeMs); }

void pj_set_volume(PJ *p, int ch, float v) { vnmixer_set_volume(p->mix, ch, v); }

bool pj_playing(PJ *p, int ch, int slot) { return vnmixer_playing(p->mix, slot_index(ch, slot)); }
