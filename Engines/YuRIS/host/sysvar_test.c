#include "vm.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static YR *init(u32 version) {
    YR *y = yr_alloc(sizeof(YR));
    yr_sysvars_init(y, version);
    return y;
}

int main(void) {
    static const int aligned[][2] = {
        { 53, 53 }, { 54, 54 }, { 55, 55 }, { 56, 56 }, { 57, 60 }, { 58, 61 }, { 59, 62 },
        { 115, 122 }, { 116, 123 }, { 120, 127 }, { 140, 147 }, { 237, 244 }, { 238, 245 },
    };
    YR *v491 = init(491), *v488 = init(488), *v484 = init(484), *v481 = init(481);
    for (size_t i = 0; i < sizeof aligned / sizeof aligned[0]; i++) {
        const YSysVar *a = &v491->sys[aligned[i][0]], *b = &v481->sys[aligned[i][1]];
        const YSysVar *c = &v488->sys[aligned[i][0]], *d = &v484->sys[aligned[i][0]];
        if (a->kind != b->kind || a->arg != b->arg) {
            fprintf(stderr, "491 id %d is not 481 id %d\n", aligned[i][0], aligned[i][1]);
            return 1;
        }
        if (c->kind != b->kind || c->arg != b->arg) {
            fprintf(stderr, "488 id %d is not 481 id %d\n", aligned[i][0], aligned[i][1]);
            return 1;
        }
        if (d->kind != b->kind || d->arg != b->arg) {
            fprintf(stderr, "484 id %d is not 481 id %d\n", aligned[i][0], aligned[i][1]);
            return 1;
        }
        assert(b->kind != S_OTHER);
    }
    assert(v488->sys[120].kind == S_CHR && v488->sys[127].kind != S_CHR);
    assert(v484->sys[120].kind == S_CHR && v484->sys[127].kind != S_CHR);
    YR *v495 = init(495);
    assert(v495->sys[60].kind == v481->sys[60].kind && v495->sys[127].kind == S_CHR);
    free(v491);
    free(v488);
    free(v484);
    free(v481);
    free(v495);
    puts("sysvar: ok");
    return 0;
}
