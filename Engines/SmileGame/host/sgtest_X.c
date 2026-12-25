#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sg.h"
#include "sg_D.h"

static int failures, checks;

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(cond)) {                                                                                                 \
            failures++;                                                                                                \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #cond);                                                 \
        }                                                                                                              \
    } while (0)

static u32 lit_pixel(u32 texel, u8 add) {
    R3 r;
    r3_init(&r, 16, 16);
    u32 fb[256];
    Cam cam = {.target = {8, 0, 8}, .pitch = 90, .yaw = 0, .distance = 10, .fov = 90};
    cam_update(&cam, 16, 16);
    const float fill[3] = {188 / 255.0f, 174 / 255.0f, 156 / 255.0f}, key[3] = {214 / 255.0f, 202 / 255.0f, 188 / 255.0f};
    const float dir[3] = {0, -1, 0};
    r3_light(&r, fill, key, dir);
    u32 px = texel;
    Image tex = {1, 1, &px};
    Vert a = {-2, 0, -2, 0, 0, 0}, b = {18, 0, -2, 0, 0, 0}, c = {18, 0, 18, 0, 0, 0}, d = {-2, 0, 18, 0, 0, 0};
    r3_begin(&r, fb, 0xff000000u);
    Tri t1 = {.v = {a, b, c}, .tex = &tex, .model = 1, .add = {add, add, add}};
    Tri t2 = {.v = {a, c, d}, .tex = &tex, .model = 1, .add = {add, add, add}};
    r3_tri_ex(&r, &cam, &t1, TRI_OPAQUE, TF_LIT);
    r3_tri_ex(&r, &cam, &t2, TRI_OPAQUE, TF_LIT);
    r3_flush(&r);
    u32 out = fb[8 * 16 + 8];
    r3_free(&r);
    return out;
}

static bool rgb(u32 p, int r, int g, int b) {
    int pr = (int)(p & 255), pg = (int)(p >> 8 & 255), pb = (int)(p >> 16 & 255);
    printf("  %d %d %d (want %d %d %d)\n", pr, pg, pb, r, g, b);
    return abs(pr - r) <= 1 && abs(pg - g) <= 1 && abs(pb - b) <= 1;
}

static void test_ambient_term(void) {
    CHECK(rgb(lit_pixel(0xffc8c8c8u, 0), 147, 136, 122));
    CHECK(rgb(lit_pixel(0xffc8c8c8u, 100), 221, 205, 184));
    CHECK(rgb(lit_pixel(0xff646464u, 60), 118, 109, 98));
}

static void test_dragon(const char *dir) {
    VNSmileGameConfig cfg = {.gameDir = dir, .saveDir = "/nonexistent-sgtest-x", .audioRate = 44100};
    char err[512];
    SG *g = (SG *)vnsmilegame_open(&cfg, err, sizeof err);
    CHECK(g != NULL);
    if (!g) return;
    Model *m = model_load(g, "res/character/3D/bluedragon/bluedragon.fbx");
    CHECK(m != NULL);
    if (m) {
        const Mesh *mesh = model_mesh(m);
        int match = 0;
        for (int i = 0; i < mesh->count; i++) match += mesh->tris[i].add[0] == 14 && mesh->tris[i].add[1] == 3 && mesh->tris[i].add[2] == 3;
        printf("dragon %d of %d triangles add 14 3 3\n", match, mesh->count);
        CHECK(mesh->count > 0 && match == mesh->count);
        model_free(m);
    }
    m = model_load(g, "samples/common/res/mapobject/Outdoor/Signboard_001.fbx");
    CHECK(m != NULL);
    if (m) {
        const Mesh *mesh = model_mesh(m);
        int zero = 0;
        for (int i = 0; i < mesh->count; i++) zero += !mesh->tris[i].add[0] && !mesh->tris[i].add[1] && !mesh->tris[i].add[2];
        CHECK(zero == mesh->count);
        model_free(m);
    }
    vnsmilegame_close((VNSmileGame *)g);
}

int main(void) {
    test_ambient_term();
    const char *sacred = getenv("SG_SACRED");
    if (sacred) test_dragon(sacred);
    else printf("SG_SACRED not set: Sacred checks skipped\n");
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
