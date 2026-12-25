#include "ex.h"

#define TEXT_PAD 10
#define NAME_PAD 12
#define WAIT_FRAME_MS 150
#define BUBBLE_SIZE 27
#define BUBBLE_LINE 32

static void style_parse(TextStyle *t, char **f, int pitch, int size, int color, int shadow) {
    t->pitch = field_int(f[pitch]);
    t->size = field_int(f[size]);
    t->color = colorref((u32)field_int(f[color]));
    t->shadow = colorref((u32)field_int(f[shadow]));
}

static void shadow_parse(MsgFrame *m, char *spec) {
    char *p[6] = {0};
    int n = 0;
    for (char *s = spec; s && n < 6;) {
        p[n++] = s;
        char *c = strchr(s, ';');
        if (!c) break;
        *c = 0;
        s = c + 1;
    }
    if (n >= 3) {
        m->text.shadow = colorref((u32)strtoul(p[0], NULL, 0));
        m->text.shx = field_int(p[1]);
        m->text.shy = field_int(p[2]);
        m->text.shadowOn = (strtoul(p[0], NULL, 0) >> 24) == 0;
    }
    if (n >= 6) {
        m->name.shadow = colorref((u32)strtoul(p[3], NULL, 0));
        m->name.shx = field_int(p[4]);
        m->name.shy = field_int(p[5]);
        m->name.shadowOn = (strtoul(p[3], NULL, 0) >> 24) == 0;
    }
}

void msg_define(EX *e, char *args) {
    char *f[72];
    int n = split_csv(args, f, 72);
    if (n < 59) {
        ex_log(e, "short message area definition (%d fields)", n);
        return;
    }
    int id = field_int(f[0]);
    if (id < 0 || id >= EX_FRAMES) return;
    MsgFrame *m = &e->msg.frames[id];
    image_free(m->img);
    memset(m, 0, sizeof *m);
    m->used = true;
    m->img = image_load(e, f[4]);
    m->x = field_int(f[7]);
    m->y = field_int(f[8]);
    m->tx = field_int(f[11]);
    m->ty = field_int(f[12]);
    m->tw = field_int(f[13]);
    m->th = field_int(f[14]);
    m->nx = field_int(f[15]);
    m->ny = field_int(f[16]);
    m->nw = field_int(f[17]);
    m->nh = field_int(f[18]);
    style_parse(&m->text, f, 44, 45, 48, 49);
    style_parse(&m->name, f, 53, 54, 57, 58);
    shadow_parse(m, f[38]);
}

void msg_wait_mark(EX *e, char *args) {
    char *f[8];
    int n = split_csv(args, f, 8);
    if (n < 5) return;
    image_free(e->msg.waitImg);
    e->msg.waitImg = image_load(e, f[4]);
    e->msg.waitX = field_int(f[1]);
    e->msg.waitY = field_int(f[2]);
    e->msg.waitFrames = field_int(f[3]) > 0 ? field_int(f[3]) : 1;
}

void msg_ctrl_define(EX *e, char *args) {
    char *raw = ex_strdup(args);
    char *f[40];
    int n = split_csv(args, f, 40);
    if (n < 7 || e->msg.ctrlCount >= EX_CTRLS) {
        free(raw);
        return;
    }
    Ctrl *c = &e->msg.ctrls[e->msg.ctrlCount++];
    memset(c, 0, sizeof *c);
    c->id = field_int(f[0]);
    c->x = field_int(f[4]);
    c->y = field_int(f[5]);
    if (strchr(f[6], ';')) {
        char *p = f[6];
        for (int k = 0; p && k < 22; k++) {
            char *s = strchr(p, ';');
            if (s) *s = 0;
            if (k == 17) c->knob = image_load(e, p);
            p = s ? s + 1 : NULL;
        }
        c->img = image_load(e, f[3]);
        c->slider = true;
        c->value = e->windowAlpha;
        c->states = 1;
    } else {
        Image *plain = image_load(e, f[3]);
        c->img = image_load(e, f[6]);
        c->states = c->img && plain && plain->w > 0 ? c->img->w / plain->w : 1;
        if (c->states < 1) c->states = 1;
        if (!c->img) {
            c->img = plain;
            plain = NULL;
            c->states = 1;
        }
        image_free(plain);
        if (n > 29) {
            c->action = field_int(f[12]);
            if (c->action == 135 && !e->sysmenuSpec) {
                e->sysmenuSpec = raw;
                raw = NULL;
            }
            c->action2 = field_int(f[19]);
            c->tipX = field_int(f[27]);
            c->tipY = field_int(f[28]);
            c->tip = image_load(e, f[29]);
        }
    }
    free(raw);
}

void msg_free(EX *e) {
    Msg *m = &e->msg;
    for (int i = 0; i < EX_FRAMES; i++) image_free(m->frames[i].img);
    for (int i = 0; i < m->ctrlCount; i++) {
        image_free(m->ctrls[i].img);
        image_free(m->ctrls[i].knob);
        image_free(m->ctrls[i].tip);
    }
    image_free(m->waitImg);
    msg_clear_bubbles(e);
    free(m->chars);
    free(m->name);
    for (int i = 0; i < m->embCount; i++) free(m->emb[i].str);
    free(m->emb);
    memset(m, 0, sizeof *m);
}

static MsgFrame *frame(EX *e) {
    MsgFrame *f = &e->msg.frames[e->msg.frame];
    return f->used ? f : &e->msg.frames[0];
}

void msg_set_frame(EX *e, int id) {
    if (id >= 0 && id < EX_FRAMES && e->msg.frames[id].used) e->msg.frame = id;
}

void msg_show(EX *e, bool on, int ms) {
    Msg *m = &e->msg;
    float to = on ? 255.0f : 0.0f;
    m->shown = on;
    if (ms > 0 && !e->skipping && !e->ctrlHeld) anim_start(e, &m->fade, m->a, to, ms, 0);
    else {
        m->fade.active = false;
        m->a = to;
    }
}

void msg_temp_hide(EX *e, bool hide, int ms) {
    Msg *m = &e->msg;
    float to = hide ? 0.0f : 255.0f;
    m->tempHidden = hide;
    if (ms > 0 && !e->skipping && !e->ctrlHeld) anim_start(e, &m->tempFade, m->tempA, to, ms, 0);
    else {
        m->tempFade.active = false;
        m->tempA = to;
    }
}

void msg_clear(EX *e) {
    Msg *m = &e->msg;
    m->count = m->visible = 0;
    m->nameLen = 0;
    m->active = false;
    for (int i = 0; i < m->embCount; i++) {
        free(m->emb[i].str);
        m->emb[i].str = NULL;
    }
    m->embCount = m->embNext = 0;
}

static u32 *decode(const char *sjis, int *len, bool **italic) {
    size_t n = strlen(sjis);
    u32 *out = ex_alloc(sizeof(u32) * (n + 1));
    bool *it = italic ? ex_alloc(n + 1) : NULL;
    int k = 0;
    bool on = false;
    for (const u8 *p = (const u8 *)sjis; *p;) {
        if (p[0] == '{' && p[1] == 'I' && p[2] == ':' && p[3] && p[4] == '}') {
            on = p[3] == '1';
            p += 5;
            continue;
        }
        if (p[0] == '\r') {
            p++;
            continue;
        }
        u32 cp;
        p += ex_sjis_decode(p, &cp);
        if (it) it[k] = on;
        out[k++] = cp;
    }
    *len = k;
    if (italic) *italic = it;
    return out;
}

static void layout(EX *e, const u32 *cps, const bool *it, int n) {
    Msg *m = &e->msg;
    MsgFrame *f = frame(e);
    m->chars = ex_realloc(m->chars, sizeof(PlacedChar) * (size_t)(n + 1));
    int size = f->text.size > 0 ? f->text.size : 32;
    int left = f->x + f->tx + TEXT_PAD, right = f->x + f->tx + f->tw + TEXT_PAD;
    int x = left, line = 0;
    int k = 0;
    for (int i = 0; i < n;) {
        if (cps[i] == '\n') {
            x = left;
            line++;
            i++;
            continue;
        }
        int j = i, w = 0;
        while (j < n && cps[j] != ' ' && cps[j] != '\n') w += text_advance(e, cps[j++], size);
        if (x > left && x + w > right) {
            x = left;
            line++;
        }
        for (; i < j; i++) {
            m->chars[k++] = (PlacedChar){cps[i], (i16)x, (i16)line, it && it[i]};
            x += text_advance(e, cps[i], size);
        }
        if (i < n && cps[i] == ' ') {
            if (x > left) {
                m->chars[k++] = (PlacedChar){' ', (i16)x, (i16)line, false};
                x += text_advance(e, ' ', size);
            }
            i++;
        }
    }
    m->count = k;
}

static void parse_embedded(EX *e, char **s, int ns) {
    Msg *m = &e->msg;
    for (int i = 0; i < m->embCount; i++) free(m->emb[i].str);
    m->embCount = m->embNext = 0;
    for (int si = 0; si < ns && m->embCount < EX_EMBEDDED; si++) {
        const char *p = s[si];
        if (si == 0) {
            if (strncmp(p, "1,", 2)) continue;
            p += 2;
        }
        int head[8];
        int k = 0;
        for (; k < 8 && *p; k++) {
            head[k] = (int)strtol(p, NULL, 10);
            const char *c = strchr(p, ',');
            p = c ? c + 1 : p + strlen(p);
        }
        if (k < 8 || head[0] != 2) continue;
        Embedded *b = &m->emb[m->embCount++];
        memset(b, 0, sizeof *b);
        b->op = head[1];
        b->at = head[5];
        int nv = head[2];
        for (int j = 0; j < nv && *p; j++) {
            if (j < 16) b->v[j] = (i32)strtol(p, NULL, 10);
            const char *c = strchr(p, ',');
            p = c ? c + 1 : p + strlen(p);
        }
        b->nv = nv > 16 ? 16 : nv;
        if (head[3] > 0 && *p) b->str = ex_strdup(p);
    }
}

static void bubble_free(Bubble *b) {
    image_free(b->mask);
    free(b->text);
    memset(b, 0, sizeof *b);
}

void msg_clear_bubbles(EX *e) {
    for (int i = 0; i < e->msg.bubbleCount; i++) bubble_free(&e->msg.bubbles[i]);
    e->msg.bubbleCount = 0;
}

static bool bubble_add(EX *e, const char *spec, const char *text, int who) {
    if (strncmp(spec, "258,", 4)) return false;
    char *buf = ex_strdup(spec);
    char *f[24];
    int n = split_csv(buf, f, 24);
    if (n < 13) {
        free(buf);
        return false;
    }
    int ax = field_int(f[7]), ay = field_int(f[8]), file = field_int(f[12]);
    Msg *m = &e->msg;
    if (m->bubbleCount >= EX_BUBBLES) bubble_free(&m->bubbles[0]), memmove(&m->bubbles[0], &m->bubbles[1], sizeof(Bubble) * (EX_BUBBLES - 1)), m->bubbleCount--;
    Bubble *b = &m->bubbles[m->bubbleCount++];
    memset(b, 0, sizeof *b);
    char rel[64];
    snprintf(rel, sizeof rel, "res/g/ch/fd/%04d.gyu", file);
    b->mask = image_load(e, rel);
    int h = b->mask ? b->mask->h : 120;
    b->x = ay * 16 / 9;
    b->y = 1071 - ax * 9 / 16 - h / 2;
    b->alpha = field_int(f[5]) > 0 ? field_int(f[5]) : 204;
    b->color = who == 3 ? 0x8c281eu : 0x281ed2u;
    b->edge = colorref((u32)field_int(f[4]));
    b->text = ex_strdup(text);
    free(buf);
    return true;
}

void msg_start(EX *e, Op *op) {
    Msg *m = &e->msg;
    if (!m->emb) m->emb = ex_alloc(sizeof(Embedded) * EX_EMBEDDED);
    int who = op->nv ? op->v[0] : 1;
    const char *name = op->ns > 0 ? op->s[0] : "*";
    const char *text = op->ns > 1 ? op->s[1] : "";
    free(m->name);
    m->name = NULL;
    m->nameLen = 0;
    if (strcmp(name, "*")) m->name = decode(name, &m->nameLen, NULL);
    else {
        const char *def = chara_name(e, who);
        if (def && *def) m->name = decode(def, &m->nameLen, NULL);
    }
    bool *it = NULL;
    int n;
    u32 *cps = decode(text, &n, &it);
    layout(e, cps, it, n);
    free(cps);
    free(it);
    parse_embedded(e, op->s + 2, op->ns > 2 ? op->ns - 2 : 0);
    m->bubbleMode = op->ns > 2 && bubble_add(e, op->s[2], text, who);
    m->visible = 0;
    m->start = e->now;
    m->active = true;
    m->textId = op->nv > 1 ? op->v[1] : -1;
    m->speaker = who;
    snd_stop(e, EX_CH_VOICE, 0);
    e->voiceChara = who;
    bool voiced = m->textId >= 0 && chara_voiced(e, who) && snd_play_voice(e, m->textId);
    const char *shown = strcmp(name, "*") ? name : chara_name(e, who);
    history_add(e, shown, text, voiced ? m->textId : -1);
    free(e->memo);
    e->memo = ex_strdup(text);
}

bool msg_typing(EX *e) {
    Msg *m = &e->msg;
    return m->active && m->visible < m->count;
}

void msg_finish(EX *e) {
    Msg *m = &e->msg;
    m->visible = m->count;
    m->doneAt = e->now;
}

void msg_tick(EX *e) {
    Msg *m = &e->msg;
    if (!m->active) return;
    u32 t = e->now - m->start;
    if (m->visible < m->count) {
        int speed = e->textMs > 0 && !e->skipping && !e->ctrlHeld ? e->textMs : 0;
        int v = speed ? (int)(t / (u32)speed) : m->count;
        m->visible = v > m->count ? m->count : v;
        if (m->visible >= m->count) m->doneAt = e->now;
    }
    while (m->embNext < m->embCount && (u32)m->emb[m->embNext].at <= t) vm_exec_embedded(e, &m->emb[m->embNext++]);
}

void msg_flush_embedded(EX *e) {
    Msg *m = &e->msg;
    while (m->embNext < m->embCount) vm_exec_embedded(e, &m->emb[m->embNext++]);
}

static void draw_string(EX *e, u32 *dst, const TextStyle *st, const PlacedChar *c, int baseline, int alpha) {
    if (c->cp == ' ') return;
    if (st->shadowOn) text_glyph(e, dst, EX_W, EX_H, c->cp, c->x + st->shx, baseline + st->shy, st->size, st->shadow, alpha, c->italic);
    text_glyph(e, dst, EX_W, EX_H, c->cp, c->x, baseline, st->size, st->color, alpha, c->italic);
}

static int knob_w(const Image *k) { return k ? (k->w >= 2 * k->h ? k->w / 2 : k->w) : 0; }

static void draw_ctrls(EX *e, u32 *dst, int alpha) {
    Msg *m = &e->msg;
    for (int i = 0; i < m->ctrlCount; i++) {
        Ctrl *c = &m->ctrls[i];
        if (!c->img) continue;
        if (c->slider) {
            blit(dst, EX_W, EX_H, c->img, c->x, c->y, alpha);
            if (c->knob) blit_part(dst, EX_W, EX_H, c->knob, m->dragging == c ? knob_w(c->knob) % c->knob->w : 0, 0, knob_w(c->knob), c->knob->h, c->x + (c->img->w - knob_w(c->knob)) * c->value / 255, c->y, alpha);
            continue;
        }
        int w = c->img->w / c->states;
        int state = (c->on && c->states >= 6 ? 3 : 0) + (c->states > 1 && m->ctrlHover == c->id ? 1 : 0);
        blit_part(dst, EX_W, EX_H, c->img, state * w, 0, w, c->img->h, c->x, c->y, alpha);
        if (m->ctrlHover == c->id && c->tip) blit(dst, EX_W, EX_H, c->tip, c->x + c->tipX, c->y + c->tipY, alpha);
    }
}

void msg_draw(EX *e, u32 *dst) {
    Msg *m = &e->msg;
    if (m->fade.active) m->a = anim_value(e, &m->fade, m->a);
    if (m->tempFade.active) m->tempA = anim_value(e, &m->tempFade, m->tempA);
    int alpha = (int)(m->a * m->tempA / 255.0f);
    int balpha = m->userHidden ? 0 : 255;
    if (m->userHidden) alpha = 0;
    MsgFrame *f = frame(e);
    for (int i = 0; i < m->bubbleCount && balpha > 0; i++) {
        Bubble *b = &m->bubbles[i];
        if (b->mask) {
            const Image *k = b->mask;
            for (int y = 0; y < k->h; y++) {
                int sy = b->y + y;
                if (sy < 0 || sy >= EX_H) continue;
                for (int x = 0; x < k->w; x++) {
                    int sx = b->x + x;
                    if (sx < 0 || sx >= EX_W) continue;
                    u32 v = k->px[(size_t)y * (size_t)k->w + (size_t)x] & 0xff;
                    if (!v) continue;
                    bool edge = false;
                    for (int dy = -2; dy <= 2 && !edge; dy++)
                        for (int dx = -2; dx <= 2 && !edge; dx++) {
                            int nx = x + dx, ny = y + dy;
                            if (dx * dx + dy * dy > 4) continue;
                            if (nx < 0 || ny < 0 || nx >= k->w || ny >= k->h || !(k->px[(size_t)ny * (size_t)k->w + (size_t)nx] & 0xff)) edge = true;
                        }
                    u32 col = edge ? b->edge : (v > 230 ? 230 : v) * 0x010101u;
                    u32 a = edge ? 200 : (u32)b->alpha;
                    u32 *d = &dst[(size_t)sy * EX_W + (size_t)sx];
                    u32 dp = *d, ia = 255 - a;
                    u32 r = ((col & 0xff) * a + (dp & 0xff) * ia) / 255, g = ((col >> 8 & 0xff) * a + (dp >> 8 & 0xff) * ia) / 255, bl = ((col >> 16 & 0xff) * a + (dp >> 16 & 0xff) * ia) / 255;
                    *d = r | g << 8 | bl << 16 | 0xff000000u;
                }
            }
        }
        int w = b->mask ? b->mask->w : 600, h = b->mask ? b->mask->h : 120;
        int lines = text_wrap_sjis(e, NULL, b->text, 0, 0, 4000, BUBBLE_LINE, BUBBLE_SIZE, 0, 0, 0, 8);
        int widest = text_block_width(e, b->text, BUBBLE_SIZE);
        int top = b->y + (h - lines * BUBBLE_LINE) / 2;
        text_wrap_sjis(e, dst, b->text, b->x + (w - widest) / 2, top, 4000, BUBBLE_LINE, BUBBLE_SIZE, b->color, 0, balpha, 8);
    }
    if (m->ctrlShown && !m->userHidden) draw_ctrls(e, dst, 255);
    if (alpha <= 0) return;
    if (!m->bubbleMode || !m->active) {
        if (f->img) blit(dst, EX_W, EX_H, f->img, f->x, f->y, alpha * e->windowAlpha / 255);
    }
    if (!m->active || m->bubbleMode) return;
    if (m->nameLen) {
        TextStyle *st = &f->name;
        int size = st->size > 0 ? st->size : 32;
        int asc = text_ascent(e, size), desc = text_descent(e, size);
        int base = f->y + f->ny + (f->nh - asc - desc) / 2 + asc + 2;
        int x = f->x + f->nx + NAME_PAD;
        for (int i = 0; i < m->nameLen; i++) {
            PlacedChar c = {m->name[i], (i16)x, 0, false};
            draw_string(e, dst, st, &c, base, alpha);
            x += text_advance(e, m->name[i], size);
        }
    }
    TextStyle *st = &f->text;
    int size = st->size > 0 ? st->size : 32;
    int pitch = st->pitch > 0 ? st->pitch : size + 16;
    int top = f->y + f->ty + pitch - text_descent(e, size);
    for (int i = 0; i < m->visible && i < m->count; i++) draw_string(e, dst, st, &m->chars[i], top + m->chars[i].line * pitch, alpha);
    if (m->visible >= m->count && m->waitImg && e->wait == W_TEXT) {
        int fw = m->waitImg->w / m->waitFrames;
        int k = (int)((e->now / WAIT_FRAME_MS) % (u32)m->waitFrames);
        blit_part(dst, EX_W, EX_H, m->waitImg, k * fw, 0, fw, m->waitImg->h, m->waitX, m->waitY, alpha);
    }
}

static bool ctrl_hit(EX *e, Ctrl *c) {
    if (!c->img) return false;
    int w = c->slider ? c->img->w : c->img->w / c->states, h = c->img->h;
    return e->mouseX >= c->x && e->mouseX < c->x + w && e->mouseY >= c->y && e->mouseY < c->y + h;
}

static void ctrl_action(EX *e, Ctrl *c) {
    Msg *m = &e->msg;
    switch (c->action) {
    case 259:
        if (m->textId >= 0) snd_play_voice(e, m->textId);
        break;
    case 143:
        e->autoMode = !e->autoMode;
        e->skipping = false;
        break;
    case 144:
        e->skipping = !e->skipping;
        e->autoMode = false;
        break;
    case 268:
        e->muted = !e->muted;
        snd_apply_volumes(e);
        break;
    case 162:
        m->userHidden = true;
        break;
    default:
        e->pendingAction = c->action;
        break;
    }
}

bool msg_input(EX *e) {
    Msg *m = &e->msg;
    int prev = m->ctrlHover;
    m->ctrlHover = -1;
    bool visible = m->ctrlShown && !m->userHidden && m->a * m->tempA > 0;
    if (!visible) {
        m->dragging = NULL;
        return false;
    }
    for (int i = 0; i < m->ctrlCount; i++) {
        Ctrl *c = &m->ctrls[i];
        c->on = (c->action == 143 && e->autoMode) || (c->action == 144 && e->skipping) || (c->action == 268 && e->muted);
    }
    if (m->dragging) {
        Ctrl *c = m->dragging;
        if (!e->lDown) {
            m->dragging = NULL;
            cfg_save(e);
        } else {
            int span = c->img->w - knob_w(c->knob);
            int v = span > 0 ? (e->mouseX - c->x - knob_w(c->knob) / 2) * 255 / span : 0;
            c->value = v < 0 ? 0 : v > 255 ? 255 : v;
            e->windowAlpha = c->value;
            e->cfg.windowT = 100 - (c->value * 100 + 127) / 255;
        }
        e->lPress = false;
        return true;
    }
    for (int i = 0; i < m->ctrlCount; i++) {
        Ctrl *c = &m->ctrls[i];
        if (!ctrl_hit(e, c)) continue;
        m->ctrlHover = c->id;
        (void)prev;
        if (e->lPress) {
            e->lPress = false;
            if (c->slider) m->dragging = c;
            else ctrl_action(e, c);
        }
        return true;
    }
    return false;
}

void history_add(EX *e, const char *name, const char *text, int voice) {
    int slot = (e->histHead + e->histCount) % EX_HISTORY;
    if (e->histCount == EX_HISTORY) {
        slot = e->histHead;
        e->histHead = (e->histHead + 1) % EX_HISTORY;
    } else e->histCount++;
    HistEntry *h = &e->history[slot];
    free(h->name);
    free(h->text);
    free(h->state);
    h->name = name ? ex_strdup(name) : NULL;
    h->text = ex_strdup(text ? text : "");
    h->voice = voice;
    h->state = e->view.active || e->extra ? NULL : save_state(e, &h->stateLen);
}

void history_truncate(EX *e, int count) {
    if (count < e->histCount) e->histCount = count < 0 ? 0 : count;
}

void history_free(EX *e) {
    for (int i = 0; i < EX_HISTORY; i++) {
        free(e->history[i].name);
        free(e->history[i].text);
        free(e->history[i].state);
    }
    memset(e->history, 0, sizeof e->history);
    e->histCount = e->histHead = 0;
}
