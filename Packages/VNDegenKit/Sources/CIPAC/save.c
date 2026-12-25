#include "ipac.h"
#include "ip_casepath.h"

#include <sys/stat.h>
#include <time.h>

#define RAW_SIZE 6952204
#define SYS_SIZE 5510796
#define O_SIZE 0x30
#define O_NAME 0x31
#define O_TEXT 0x46
#define O_SCENE 0x146
#define O_TITLE 0x15f
#define O_SCRIPT 0x19f
#define O_POS 0x1c0
#define O_BG 0x1c5
#define O_RULE 0x1e5
#define O_SCALE 0x230
#define O_SPEED 0x23e
#define O_SPRITE 0x24a
#define O_SLOTX 0x2aa
#define O_BGMFLAG 0x598
#define O_BGM 0x599
#define O_VOICE 0x59b
#define O_FLAGS 0x5bb
#define O_LOG 0xa44
#define O_LINE 0x541648
#define O_OBJ 0x54168c
#define OBJ_STRIDE 0x58
#define LOG_MAX (O_LINE - O_LOG - 4)

static const int spriteOrder[SP_COUNT] = {SP_C, SP_R, SP_L};

static char *slot_path(IP *t, int slot) { return ip_fmt("%s/_DAT%04d.DAT", t->saveDir, slot); }

bool save_exists(IP *t, int slot) {
    char *p = slot_path(t, slot);
    bool ok = ip_file_exists(p);
    free(p);
    return ok;
}

static u8 *read_packed(const char *path, size_t want) {
    size_t n;
    u8 *d = ip_read_file(path, &n);
    if (!d) return NULL;
    u8 *raw = NULL;
    if (n >= 8 && !memcmp(d, "IEL1", 4)) {
        size_t full = rd32(d + 4);
        if (full >= want) raw = lzss_decode(d + 8, n - 8, want ? want : full);
    } else if (n >= want) {
        raw = d;
        d = NULL;
    }
    free(d);
    return raw;
}

bool save_info(IP *t, int slot, SlotInfo *info) {
    char *p = slot_path(t, slot);
    char real[2048];
    struct stat st;
    u8 *raw = ip_casepath_resolve(p, real, sizeof real) >= 0 && stat(real, &st) == 0 ? read_packed(real, 0x200) : NULL;
    free(p);
    if (!raw) return false;
    memset(info, 0, sizeof *info);
    snprintf(info->scene, sizeof info->scene, "%.*s", O_TITLE - O_SCENE, (const char *)raw + O_SCENE);
    free(raw);
    time_t mt = st.st_mtime;
    struct tm tm;
    localtime_r(&mt, &tm);
    info->month = tm.tm_mon + 1;
    info->day = tm.tm_mday;
    info->hour = tm.tm_hour;
    info->minute = tm.tm_min;
    return true;
}

static void put_str(u8 *raw, size_t off, size_t max, const char *s) {
    size_t n = s ? strlen(s) : 0;
    if (n >= max) n = max - 1;
    if (n) memcpy(raw + off, s, n);
    raw[off + n] = 0;
}

static void get_str(const u8 *raw, size_t off, size_t max, char *out, size_t outSize) {
    size_t n = 0;
    while (n < max && raw[off + n]) n++;
    if (n >= outSize) n = outSize - 1;
    memcpy(out, raw + off, n);
    out[n] = 0;
}

static void put_f32(u8 *p, float v) {
    u32 u;
    memcpy(&u, &v, 4);
    wr32(p, u);
}

static float get_f32(const u8 *p) {
    u32 u = rd32(p);
    float v;
    memcpy(&v, &u, 4);
    return v;
}

static size_t put_log(IP *t, u8 *raw) {
    size_t o = O_LOG + 4;
    int first = 0;
    for (;;) {
        size_t need = 0;
        for (int i = first; i < t->logCount; i++) {
            LogEntry *e = &t->logs[i];
            need += 1 + (e->voice[0] ? strlen(e->voice) + 2 : 0) + (e->name ? strlen(e->name) : 0) + 1 + strlen(e->text) + 1;
        }
        if (need <= LOG_MAX || first >= t->logCount) break;
        first++;
    }
    for (int i = first; i < t->logCount; i++) {
        LogEntry *e = &t->logs[i];
        raw[o++] = 0xff;
        if (e->voice[0]) {
            raw[o++] = '#';
            size_t n = strlen(e->voice);
            memcpy(raw + o, e->voice, n);
            o += n;
            raw[o++] = 0;
        }
        size_t n = e->name ? strlen(e->name) : 0;
        if (n) memcpy(raw + o, e->name, n);
        o += n;
        raw[o++] = 0;
        n = strlen(e->text);
        memcpy(raw + o, e->text, n);
        o += n;
        raw[o++] = 0;
    }
    wr32(raw + O_LOG, (u32)(o - O_LOG - 4));
    return o;
}

static void get_log(IP *t, const u8 *raw) {
    for (int i = 0; i < t->logCount; i++) {
        free(t->logs[i].name);
        free(t->logs[i].text);
    }
    t->logCount = 0;
    size_t len = rd32(raw + O_LOG), o = O_LOG + 4, end = O_LOG + 4 + (len < LOG_MAX ? len : LOG_MAX);
    while (o < end && raw[o] == 0xff) {
        o++;
        char voice[32] = "";
        if (raw[o] == '#') {
            o++;
            get_str(raw, o, 31, voice, sizeof voice);
            o += strlen((const char *)raw + o) + 1;
        }
        const char *name = (const char *)raw + o;
        o += strlen(name) + 1;
        const char *text = (const char *)raw + o;
        o += strlen(text) + 1;
        t->logs = ip_realloc(t->logs, sizeof(LogEntry) * (size_t)(t->logCount + 1));
        LogEntry *e = &t->logs[t->logCount++];
        e->name = *name ? ip_strdup(name) : NULL;
        e->text = ip_strdup(text);
        snprintf(e->voice, sizeof e->voice, "%s", voice);
    }
}

static bool write_packed(IP *t, const char *path, const u8 *raw, size_t n) {
    size_t zn;
    u8 *z = lzss_encode(raw, n, &zn);
    u8 *file = ip_alloc(zn + 8);
    memcpy(file, "IEL1", 4);
    wr32(file + 4, (u32)n);
    memcpy(file + 8, z, zn);
    free(z);
    ip_mkdirs(t->saveDir);
    bool ok = ip_write_file(path, file, zn + 8);
    free(file);
    return ok;
}

bool save_slot(IP *t, int slot) {
    if (!t->sc || !t->msgText) return false;
    u8 *raw = ip_alloc(RAW_SIZE);
    raw[O_SIZE] = (u8)t->pitch;
    put_str(raw, O_NAME, O_TEXT - O_NAME, t->msgName);
    put_str(raw, O_TEXT, O_SCENE - O_TEXT, t->msgRaw);
    put_str(raw, O_SCENE, O_TITLE - O_SCENE, t->sceneName);
    put_str(raw, O_TITLE, O_SCRIPT - O_TITLE, t->title);
    put_str(raw, O_SCRIPT, O_POS - O_SCRIPT, t->sc->name);
    wr32(raw + O_POS, (u32)t->msgOff);
    put_str(raw, O_BG, O_RULE - O_BG, t->bgName);
    put_str(raw, O_RULE, 0x20, t->ruleName[0] ? t->ruleName : "!");
    put_f32(raw + O_SCALE, 800);
    put_f32(raw + O_SCALE + 4, 600);
    wr16(raw + O_SPEED, (u16)t->speed);
    raw[O_SPEED + 3] = 1;
    for (int k = 0; k < SP_COUNT; k++) {
        Sprite *s = &t->spr[spriteOrder[k]];
        put_str(raw, O_SPRITE + (size_t)k * 0x20, 0x20, s->img && s->name[0] ? s->name : "!");
    }
    static const u16 slotX[6] = {400, 600, 200, 600, 600, 600};
    for (int k = 0; k < 6; k++) wr16(raw + O_SLOTX + k * 2, slotX[k]);
    raw[O_BGMFLAG] = 1;
    raw[O_BGM] = (u8)(t->bgmNumber ? t->bgmNumber + 100 : 255);
    put_str(raw, O_VOICE, 0x20, t->msgVoice);
    for (int i = 0; i < IP_VARS; i++) raw[O_FLAGS + i] = (u8)t->vf[i];
    put_log(t, raw);
    wr32(raw + O_LINE, (u32)t->msgLine);
    for (int i = 0; i < IP_OBJS; i++) {
        Obj *o = &t->obj[i];
        if (!o->img) continue;
        u8 *r = raw + O_OBJ + (size_t)i * OBJ_STRIDE;
        r[0] = 1;
        r[1] = o->vis ? 1 : 0;
        put_f32(r + 4, (float)o->x);
        put_f32(r + 8, (float)o->y);
        put_f32(r + 12, (float)o->alpha);
        put_f32(r + 16, (float)o->mx);
        put_f32(r + 20, (float)o->my);
        put_f32(r + 24, (float)o->malpha);
        put_str(r, 0x38, OBJ_STRIDE - 0x38, o->name);
    }
    char *p = slot_path(t, slot);
    bool ok = write_packed(t, p, raw, RAW_SIZE);
    if (!ok) ip_log(t, "can't write %s", p);
    free(p);
    free(raw);
    if (ok) save_system(t);
    return ok;
}

bool load_slot(IP *t, int slot) {
    char *p = slot_path(t, slot);
    u8 *raw = read_packed(p, RAW_SIZE);
    free(p);
    if (!raw) return false;
    char script[64], name[64];
    get_str(raw, O_SCRIPT, O_POS - O_SCRIPT, script, sizeof script);
    Script *sc = script_load(t, script);
    if (!sc) {
        ip_log(t, "save %d names a missing script", slot);
        free(raw);
        return false;
    }
    game_to_title(t);
    t->sc = sc;
    int pos = (int)rd32(raw + O_POS);
    t->pc = sc->count - 1;
    for (int i = 0; i < sc->count; i++)
        if (sc->st[i].off >= pos) {
            t->pc = i;
            break;
        }
    t->inGame = true;
    t->menuEnabled = true;
    if (raw[O_SIZE]) t->pitch = raw[O_SIZE];
    for (int i = 0; i < IP_VARS; i++) t->vf[i] = raw[O_FLAGS + i];
    get_str(raw, O_SCENE, O_TITLE - O_SCENE, t->sceneName, sizeof t->sceneName);
    get_str(raw, O_BG, O_RULE - O_BG, name, sizeof name);
    snprintf(t->bgName, sizeof t->bgName, "%s", name[0] != '!' ? name : "");
    t->bg = t->bgName[0] ? image_get(t, PK_BG, t->bgName) : NULL;
    for (int k = 0; k < SP_COUNT; k++) {
        get_str(raw, O_SPRITE + (size_t)k * 0x20, 0x20, name, sizeof name);
        gfx_set_sprite(t, spriteOrder[k], name[0] && name[0] != '!' ? name : NULL);
    }
    get_str(raw, O_RULE, 0x20, name, sizeof name);
    snprintf(t->ruleName, sizeof t->ruleName, "%s", name[0] != '!' ? name : "");
    int sp = rd16(raw + O_SPEED);
    t->speed = sp > 0 ? sp : 4;
    for (int i = 0; i < IP_OBJS; i++) {
        const u8 *r = raw + O_OBJ + (size_t)i * OBJ_STRIDE;
        if (!r[0]) continue;
        Obj *o = &t->obj[i];
        get_str(r, 0x38, OBJ_STRIDE - 0x38, o->name, sizeof o->name);
        o->img = image_get(t, PK_PARTS, o->name);
        o->vis = r[1] != 0;
        o->x = (int)get_f32(r + 4);
        o->y = (int)get_f32(r + 8);
        o->alpha = clampi((int)get_f32(r + 12), 0, 255);
        o->mx = (int)get_f32(r + 16);
        o->my = (int)get_f32(r + 20);
        o->malpha = (int)get_f32(r + 24);
    }
    get_log(t, raw);
    get_str(raw, O_VOICE, 0x20, name, sizeof name);
    if (name[0] && sc->st[t->pc].kind != S_VOICE) snprintf(t->voice, sizeof t->voice, "%s", name);
    int bgm = raw[O_BGM];
    if (bgm != 255 && bgm) snd_bgm(t, bgm, 0);
    gfx_apply_now(t);
    t->wait = W_NONE;
    free(raw);
    return true;
}

#define O_CGSEEN 0x9a2
#define O_SCENESEEN 0xa22

static bool move_damaged(IP *t, const char *path) {
    char real[2048];
    if (ip_casepath_resolve(path, real, sizeof real) <= 0) return true;
    char bak[2100];
    snprintf(bak, sizeof bak, "%s.damaged", real);
    for (int i = 1; ip_file_exists(bak) && i < 1000; i++)
        snprintf(bak, sizeof bak, "%s.damaged.%d", real, i);
    if (rename(real, bak) != 0) {
        ip_log(t, "unreadable save %s could not be moved aside", real);
        return false;
    }
    ip_casepath_changed(real);
    ip_casepath_changed(bak);
    ip_log(t, "unreadable save %s moved to %s", real, bak);
    return true;
}

static ReadScript *read_script(IP *t, const char *script, bool create) {
    if (!script || !*script) return NULL;
    for (int i = 0; i < t->readScriptCount; i++)
        if (ip_ieq(t->readScripts[i].name, script)) return &t->readScripts[i];
    if (!create) return NULL;
    t->readScripts = ip_realloc(t->readScripts, sizeof(ReadScript) * (size_t)(t->readScriptCount + 1));
    ReadScript *rs = &t->readScripts[t->readScriptCount++];
    memset(rs, 0, sizeof *rs);
    rs->name = ip_strdup(script);
    return rs;
}

bool ip_read_has(IP *t, const char *script, int line) {
    if (line < 0 || line > 1000000) return false;
    ReadScript *rs = read_script(t, script, false);
    int byte = line >> 3;
    return rs && byte < rs->bytes && ((rs->bits[byte] >> (line & 7)) & 1);
}

void ip_read_mark(IP *t, const char *script, int line) {
    if (line < 0 || line > 1000000) return;
    ReadScript *rs = read_script(t, script, true);
    if (!rs) return;
    int byte = line >> 3;
    if (byte >= rs->bytes) {
        int nb = byte + 16;
        rs->bits = ip_realloc(rs->bits, (size_t)nb);
        memset(rs->bits + rs->bytes, 0, (size_t)(nb - rs->bytes));
        rs->bytes = nb;
    }
    u8 bit = (u8)(1 << (line & 7));
    if (!(rs->bits[byte] & bit)) {
        rs->bits[byte] |= bit;
        t->readDirty = true;
    }
}

void ip_read_free(IP *t) {
    for (int i = 0; i < t->readScriptCount; i++) {
        free(t->readScripts[i].name);
        free(t->readScripts[i].bits);
    }
    free(t->readScripts);
    t->readScripts = NULL;
    t->readScriptCount = 0;
}

static int hex_nibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static char *read_path(IP *t) { return ip_fmt("%s/VNDegenRead.dat", t->saveDir); }

static void load_read_marks(IP *t) {
    ip_read_free(t);
    t->readDirty = false;
    t->readBlocked = false;
    char *p = read_path(t);
    bool existed = ip_file_exists(p);
    size_t n = 0;
    u8 *d = ip_read_file(p, &n);
    if (!d || n < 6 || memcmp(d, "VNDR1\n", 6)) {
        if (existed) t->readBlocked = !move_damaged(t, p);
        free(d);
        free(p);
        return;
    }
    free(p);
    size_t i = 6;
    while (i < n) {
        size_t s = i;
        while (i < n && d[i] != '\n') i++;
        size_t end = i;
        if (i < n) i++;
        if (end > s && d[end - 1] == '\r') end--;
        size_t eq = s;
        while (eq < end && d[eq] != '=') eq++;
        if (eq == s || eq == end) continue;
        char *name = ip_alloc(eq - s + 1);
        memcpy(name, d + s, eq - s);
        size_t hlen = (end - eq - 1) / 2;
        if (hlen && hlen <= 131072) {
            ReadScript *rs = read_script(t, name, true);
            if (rs) {
                free(rs->bits);
                rs->bits = ip_alloc(hlen);
                rs->bytes = (int)hlen;
                for (size_t b = 0; b < hlen; b++) {
                    int hi = hex_nibble((char)d[eq + 1 + b * 2]), lo = hex_nibble((char)d[eq + 2 + b * 2]);
                    rs->bits[b] = hi >= 0 && lo >= 0 ? (u8)(hi << 4 | lo) : 0;
                }
            }
        }
        free(name);
    }
    free(d);
}

static void save_read_marks(IP *t) {
    if (!t->readDirty || t->readBlocked) return;
    size_t cap = 256, n = 0;
    char *out = ip_alloc(cap);
    memcpy(out, "VNDR1\n", 6);
    n = 6;
    for (int i = 0; i < t->readScriptCount; i++) {
        ReadScript *rs = &t->readScripts[i];
        int len = rs->bytes;
        while (len > 0 && !rs->bits[len - 1]) len--;
        if (!len) continue;
        size_t need = strlen(rs->name) + 1 + (size_t)len * 2 + 1;
        if (n + need + 1 > cap) {
            cap = (n + need + 1) * 2;
            out = ip_realloc(out, cap);
        }
        size_t nl = strlen(rs->name);
        memcpy(out + n, rs->name, nl);
        n += nl;
        out[n++] = '=';
        static const char hex[] = "0123456789abcdef";
        for (int b = 0; b < len; b++) {
            out[n++] = hex[rs->bits[b] >> 4];
            out[n++] = hex[rs->bits[b] & 0xf];
        }
        out[n++] = '\n';
    }
    char *p = read_path(t);
    ip_mkdirs(t->saveDir);
    if (ip_write_file(p, out, n)) t->readDirty = false;
    else ip_log(t, "can't write %s", p);
    free(p);
    free(out);
}

static char *sys_path(IP *t) { return ip_fmt("%s/_SYSDAT.DAT", t->saveDir); }

void load_system(IP *t) {
    char *p = sys_path(t);
    bool existed = ip_file_exists(p);
    size_t n = 0;
    u8 *d = ip_read_file(p, &n);
    free(t->sys);
    t->sysBlocked = false;
    if (!d || n != SYS_SIZE) {
        if (existed) t->sysBlocked = !move_damaged(t, p);
        free(d);
        d = ip_alloc(SYS_SIZE);
        static const u8 head[8] = {0, 1, 1, 1, 0, 0x80, 0x80, 0x80};
        memcpy(d, head, 8);
        memset(d + 8, 0xff, 16);
        memset(d + 24, 1, 16);
        d[0x28] = 0x80;
        d[0x2a] = 1;
        d[0x2c] = 0x80;
        d[0x2e] = 180;
    }
    free(p);
    t->sys = d;
    for (int i = 0; i < IP_VARS && O_FLAGS + i < O_CGSEEN; i++) t->vw[i] = d[O_FLAGS + i];
    t->voiceOn = d[0x01] != 0;
    t->bgmOn = d[0x02] != 0;
    t->seOn = d[0x03] != 0;
    t->volBgm = d[0x05];
    t->volSe = d[0x06];
    t->volVoice = d[0x07];
    t->speedSlider = d[0x28];
    t->skipUnread = d[0x2a] != 0;
    t->autoMode = d[0x2b] != 0;
    t->autoSlider = d[0x2c];
    t->voiceWait = d[0x2d] != 0;
    t->winAlpha = d[0x2e];
    t->textSpeed = 32 - t->speedSlider * 32 / 255;
    load_read_marks(t);
}

void save_system(IP *t) {
    if (!t->sys) load_system(t);
    if (t->sysBlocked) {
        ip_log(t, "refusing to overwrite unreadable _SYSDAT.DAT");
        save_read_marks(t);
        return;
    }
    u8 *d = t->sys;
    for (int i = 0; i < IP_VARS && O_FLAGS + i < O_CGSEEN; i++) d[O_FLAGS + i] = (u8)t->vw[i];
    d[0x01] = t->voiceOn;
    d[0x02] = t->bgmOn;
    d[0x03] = t->seOn;
    d[0x05] = (u8)t->volBgm;
    d[0x06] = (u8)t->volSe;
    d[0x07] = (u8)t->volVoice;
    d[0x28] = (u8)t->speedSlider;
    d[0x2a] = t->skipUnread;
    d[0x2b] = t->autoMode ? 0x80 : 0;
    d[0x2c] = (u8)t->autoSlider;
    d[0x2d] = t->voiceOn && t->voiceWait;
    d[0x2e] = (u8)t->winAlpha;
    char *p = sys_path(t);
    ip_mkdirs(t->saveDir);
    if (!ip_write_file(p, t->sys, SYS_SIZE)) ip_log(t, "can't write %s", p);
    else t->sysDirty = false;
    free(p);
    save_read_marks(t);
}

bool cg_seen(IP *t, int page, int slot) {
    if (!t->sys || page < 1 || page > 32 || slot < 1 || slot > 64) return false;
    return t->sys[O_CGSEEN + (page - 1) * 8 + (slot - 1) / 8] >> ((slot - 1) % 8) & 1;
}

void cg_mark(IP *t, const char *name) {
    if (!t->sys) return;
    for (int i = 0; i < t->vlistCount; i++) {
        VListItem *v = &t->vlist[i];
        if (!ip_ieq(v->img, name) || v->page < 1 || v->page > 32 || v->slot < 1 || v->slot > 64) continue;
        t->sys[O_CGSEEN + (v->page - 1) * 8 + (v->slot - 1) / 8] |= (u8)(1 << ((v->slot - 1) % 8));
        t->sysDirty = true;
    }
}

bool scene_seen(IP *t, int n) {
    if (!t->sys || n < 1 || n > 64) return false;
    return t->sys[O_SCENESEEN + (n - 1) / 8] >> ((n - 1) % 8) & 1;
}

void scene_mark(IP *t, int n) {
    if (!t->sys || n < 1 || n > 64) return;
    t->sys[O_SCENESEEN + (n - 1) / 8] |= (u8)(1 << ((n - 1) % 8));
    t->sysDirty = true;
}
