#include "anim.h"
#include "vnemote.h"

#include <assert.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct vnemote {
    int resets;
    float lastMouth;
    int setCalls;
};

static struct vnemote *gLastModel;

static vnemote *mock_open(const uint8_t *data, size_t size, uint32_t key, char *err, size_t errSize) {
    (void)data;
    (void)size;
    (void)key;
    (void)err;
    (void)errSize;
    gLastModel = calloc(1, sizeof *gLastModel);
    return gLastModel;
}

static void mock_close(vnemote *m) {
    if (gLastModel == m) gLastModel = NULL;
    free(m);
}

static void mock_set_variable(vnemote *m, const char *name, float value, float ticks, float easing) {
    (void)ticks;
    (void)easing;
    m->setCalls++;
    if (!strcmp(name, "face_mouth")) m->lastMouth = value;
}

static int mock_progress(vnemote *m, float ticks) {
    (void)m;
    (void)ticks;
    return 1;
}

static int mock_build(vnemote *m) {
    (void)m;
    return 0;
}

static const vnemote_draw *mock_draws(vnemote *m, int *count) {
    (void)m;
    *count = 0;
    return NULL;
}

static const vnemote_vertex *mock_vertices(vnemote *m, int *count) {
    (void)m;
    *count = 0;
    return NULL;
}

static const uint8_t *mock_texture(vnemote *m, uint32_t index, int *w, int *h) {
    (void)m;
    (void)index;
    *w = *h = 0;
    return NULL;
}

static const vnemote_stencil *mock_stencils(vnemote *m, int *count) {
    (void)m;
    *count = 0;
    return NULL;
}

static void mock_set_detail(vnemote *m, float px) {
    (void)m;
    (void)px;
}

static void mock_reset(vnemote *m) { m->resets++; }

static const vnemote_api_v1 MOCK_API = {
    .version = 1,
    .open = mock_open,
    .close = mock_close,
    .set_variable = mock_set_variable,
    .progress = mock_progress,
    .build = mock_build,
    .draws = mock_draws,
    .vertices = mock_vertices,
    .texture = mock_texture,
    .stencils = mock_stencils,
    .set_detail = mock_set_detail,
    .reset = mock_reset,
};

const vnemote_api_v1 *vnemote_get_api_v1(void) { return &MOCK_API; }

static void write_gax(const char *path, const u8 *plain, size_t size) {
    u8 key[16];
    for (int i = 0; i < 16; i++) key[i] = (u8)(0x21 + i);
    u8 *out = an_alloc(size + 20);
    wr32(out, 0x01000000u);
    memcpy(out + 4, key, 16);
    memcpy(out + 20, plain, size);
    an_gax_crypt(key, out + 20, size, true);
    assert(an_write_file(path, out, size + 20));
    free(out);
}

static void write_psbpack(const char *path, const char *name) {
    size_t nameLen = strlen(name) + 1;
    u32 offset = (u32)(8 + 12 + nameLen);
    const u8 payload[4] = {'P', 'S', 'B', 0};
    size_t total = offset + sizeof payload;
    u8 *buf = an_alloc(total);
    wr32(buf, 1);
    wr32(buf + 8, offset);
    wr32(buf + 12, sizeof payload);
    memcpy(buf + 20, name, nameLen);
    memcpy(buf + offset, payload, sizeof payload);
    assert(an_write_file(path, buf, total));
    free(buf);
}

static size_t put_preset(u8 *dst, const char *name, const char *var, const char *val) {
    size_t p = 0;
    wr32(dst + p, 9);
    wr32(dst + p + 4, 0);
    p += 8;
    size_t n = strlen(name) + 1;
    memcpy(dst + p, name, n);
    p += n;
    n = strlen(var) + 1;
    memcpy(dst + p, var, n);
    p += n;
    n = strlen(val) + 1;
    memcpy(dst + p, val, n);
    p += n;
    dst[p++] = 0;
    return p;
}

static void rm_tree(const char *dir) {
    char *cmd = an_fmt("rm -rf '%s'", dir);
    int rc = system(cmd);
    (void)rc;
    free(cmd);
}

int main(void) {
    char tmpl[] = "/tmp/anim_emote_XXXXXX";
    char *dir = mkdtemp(tmpl);
    assert(dir != NULL);
    char *cgDir = an_fmt("%s/cg", dir);
    assert(an_mkdirs(cgDir));
    free(cgDir);

    char *psbPath = an_fmt("%s/cg/psbpack.dat", dir);
    write_psbpack(psbPath, "hero.psb");
    free(psbPath);

    u8 def[512];
    memset(def, 0, sizeof def);
    size_t dp = 0;
    dp += put_preset(def + dp, "AllReset", "face_mouth", "0");
    dp += put_preset(def + dp, "PoseA", "face_mouth", "10");
    dp += put_preset(def + dp, "PoseB", "face_mouth", "30");
    char *defPath = an_fmt("%s/test_define.dat", dir);
    write_gax(defPath, def, dp);
    free(defPath);

    u8 code[128];
    size_t cp = 0;
    code[cp++] = 0x4b;
    wr32(code + cp, 0);
    cp += 4;
    code[cp++] = 0x52;
    code[cp++] = 0x43;
    wr32(code + cp, 0);
    cp += 4;
    wr32(code + cp, 1);
    cp += 4;
    code[cp++] = 0x81;
    code[cp++] = 0x43;
    wr32(code + cp, 0);
    cp += 4;
    wr32(code + cp, 2);
    cp += 4;
    wr32(code + cp, 0);
    cp += 4;
    code[cp++] = 0xe1;
    wr32(code + cp, 4);
    cp += 4;
    wr32(code + cp, 1);
    cp += 4;
    code[cp++] = 0x4b;
    wr32(code + cp, 0);
    cp += 4;
    code[cp++] = 0x52;
    code[cp++] = 0x43;
    wr32(code + cp, 0);
    cp += 4;
    wr32(code + cp, 1);
    cp += 4;
    code[cp++] = 0x81;
    code[cp++] = 0x43;
    wr32(code + cp, 0);
    cp += 4;
    wr32(code + cp, 3);
    cp += 4;
    wr32(code + cp, 0);
    cp += 4;
    code[cp++] = 0xe1;
    wr32(code + cp, 4);
    cp += 4;
    wr32(code + cp, 2);
    cp += 4;

    const char *strs[] = {"bg01", "hero.psb", "PoseA", "PoseB", "Line"};
    size_t strBytes = 0;
    for (int i = 0; i < 5; i++) strBytes += strlen(strs[i]) + 1;
    u32 codeEnd = (u32)(8 + cp);
    u8 *sce = an_alloc(codeEnd + strBytes);
    wr32(sce, codeEnd);
    wr32(sce + 4, codeEnd);
    memcpy(sce + 8, code, cp);
    size_t sp = codeEnd;
    for (int i = 0; i < 5; i++) {
        size_t len = strlen(strs[i]) + 1;
        memcpy(sce + sp, strs[i], len);
        sp += len;
    }
    char *scePath = an_fmt("%s/test_sce.dat", dir);
    write_gax(scePath, sce, codeEnd + strBytes);
    free(scePath);
    free(sce);

    u8 *sys = an_alloc(0x80000);
    char *sysPath = an_fmt("%s/test_system.dat", dir);
    write_gax(sysPath, sys, 0x80000);
    free(sysPath);
    free(sys);

    VNANIMConfig cfg = {.gameDir = dir, .saveDir = dir, .audioRate = 44100, .startTime = 1};
    char err[256] = "";
    VNANIM *v = vnanim_open(&cfg, err, sizeof err);
    assert(v != NULL);
    AN *a = (AN *)v;

    assert(vnanim_frame(v, 16));
    assert(gLastModel != NULL);
    assert(fabsf(gLastModel->lastMouth - 10.0f) < 0.01f);
    int resetsAfterFirstScene = gLastModel->resets;
    assert(an_save_slot(a, 0));

    a->textComplete = true;
    a->clicked = true;
    assert(vnanim_frame(v, 16));
    assert(fabsf(gLastModel->lastMouth - 30.0f) < 0.01f);
    assert(gLastModel->resets > resetsAfterFirstScene);
    assert(an_save_slot(a, 1));

    assert(an_load_slot(a, 0));
    an_emote_prepare(a);
    assert(fabsf(gLastModel->lastMouth - 10.0f) < 0.01f);
    int resetsAfterSaveA = gLastModel->resets;

    assert(an_load_slot(a, 1));
    an_emote_prepare(a);
    assert(fabsf(gLastModel->lastMouth - 30.0f) < 0.01f);
    assert(gLastModel->resets > resetsAfterSaveA);

    vnanim_close(v);
    rm_tree(dir);
    printf("emote serial tests passed\n");
    return 0;
}
