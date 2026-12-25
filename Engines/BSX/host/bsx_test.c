#include "bsx.h"
#include "strip.h"
#include "vnfont.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct BsaItem {
    const char *name;
    const u8 *data;
    size_t size;
} BsaItem;

static u8 *make_bsg(int w, int h, u32 bgra, size_t *outSize) {
    size_t pxBytes = (size_t)w * (size_t)h * 4;
    size_t total = 0x40 + pxBytes;
    u8 *d = bx_alloc(total);
    memcpy(d, "BSS-Graphics", 12);
    wr32(d + 0x12, (u32)pxBytes);
    d[0x16] = (u8)w;
    d[0x17] = (u8)(w >> 8);
    d[0x18] = (u8)h;
    d[0x19] = (u8)(h >> 8);
    d[0x30] = 0;
    d[0x31] = 0;
    wr32(d + 0x32, 0x40);
    wr32(d + 0x36, (u32)pxBytes);
    for (int i = 0; i < w * h; i++) wr32(d + 0x40 + 4 * (size_t)i, bgra);
    *outSize = total;
    return d;
}

static void write_bsa(const char *path, const BsaItem *items, int count) {
    size_t dataSize = 0, nameSize = 0;
    for (int i = 0; i < count; i++) {
        dataSize += items[i].size;
        nameSize += strlen(items[i].name) + 1;
    }
    u32 indexOff = (u32)(16 + dataSize);
    size_t total = indexOff + (size_t)count * 12 + nameSize;
    u8 *buf = bx_alloc(total);
    memcpy(buf, "BSArc", 5);
    buf[8] = 2;
    buf[10] = (u8)count;
    buf[11] = (u8)(count >> 8);
    wr32(buf + 12, indexOff);
    size_t dp = 16, np = 0;
    u8 *rec = buf + indexOff;
    u8 *names = rec + (size_t)count * 12;
    for (int i = 0; i < count; i++) {
        memcpy(buf + dp, items[i].data, items[i].size);
        wr32(rec + 12 * (size_t)i, (u32)np);
        wr32(rec + 12 * (size_t)i + 4, (u32)dp);
        wr32(rec + 12 * (size_t)i + 8, (u32)items[i].size);
        size_t len = strlen(items[i].name) + 1;
        memcpy(names + np, items[i].name, len);
        dp += items[i].size;
        np += len;
    }
    assert(bx_write_file(path, buf, total));
    free(buf);
}

typedef struct WPool {
    u8 *offs;
    size_t offLen;
    u8 *text;
    size_t textLen;
} WPool;

static void make_pool(const char *const *list, int count, WPool *p) {
    memset(p, 0, sizeof *p);
    size_t tcap = 16;
    p->offs = bx_alloc((size_t)(count ? count : 1) * 4);
    p->text = bx_alloc(tcap);
    for (int i = 0; i < count; i++) {
        wr32(p->offs + 4 * (size_t)i, (u32)(p->textLen / 2));
        size_t len = strlen(list[i]);
        while (p->textLen + (len + 1) * 2 > tcap) {
            tcap *= 2;
            p->text = bx_realloc(p->text, tcap);
        }
        for (size_t k = 0; k < len; k++) {
            p->text[p->textLen++] = (u8)list[i][k];
            p->text[p->textLen++] = 0;
        }
        p->text[p->textLen++] = 0;
        p->text[p->textLen++] = 0;
    }
    p->offLen = (size_t)count * 4;
}

static void free_pool(WPool *p) {
    free(p->offs);
    free(p->text);
}

static void write_script(const char *path, const char *ver, const u8 *code, size_t codeLen,
                         const char *const *labelNames, const u32 *labelOffs, int labelCount,
                         const char *const *strs, int strCount, const char *const *vars, int varCount,
                         const char *const *msgs, int msgCount) {
    WPool lp, sp, vp, mp;
    make_pool(labelNames, labelCount, &lp);
    make_pool(strs, strCount, &sp);
    make_pool(vars, varCount, &vp);
    make_pool(msgs, msgCount, &mp);

    u8 *labelTbl = bx_alloc((size_t)(labelCount ? labelCount : 1) * 8);
    for (int i = 0; i < labelCount; i++) {
        wr32(labelTbl + 8 * (size_t)i, labelOffs[i]);
        wr32(labelTbl + 8 * (size_t)i + 4, rd32(lp.offs + 4 * (size_t)i));
    }
    const u8 *secData[14] = {labelTbl, lp.text, sp.offs, sp.text, NULL, NULL, vp.offs, vp.text, NULL, NULL, NULL, NULL, mp.offs, mp.text};
    size_t secLen[14] = {(size_t)labelCount * 8, lp.textLen, sp.offLen, sp.textLen, 0, 0, vp.offLen, vp.textLen, 0, 0, 0, 0, mp.offLen, mp.textLen};

    size_t bodyLen = codeLen;
    for (int i = 0; i < 14; i++) bodyLen += secLen[i];
    u8 *buf = bx_alloc(168 + bodyLen);
    memcpy(buf, ver, strlen(ver));
    wr32(buf + 16, 16);
    wr32(buf + 20, 8);
    wr32(buf + 24, 2);
    wr32(buf + 28, 2);
    wr32(buf + 40, 0);
    wr32(buf + 44, 168);
    wr32(buf + 48, (u32)codeLen);
    wr32(buf + 52, (u32)msgCount);
    memcpy(buf + 168, code, codeLen);
    size_t off = 168 + codeLen;
    for (int i = 0; i < 14; i++) {
        wr32(buf + 56 + 8 * (size_t)i, (u32)off);
        wr32(buf + 60 + 8 * (size_t)i, (u32)secLen[i]);
        if (secLen[i]) memcpy(buf + off, secData[i], secLen[i]);
        off += secLen[i];
    }
    assert(bx_write_file(path, buf, 168 + bodyLen));
    free(buf);
    free(labelTbl);
    free_pool(&lp);
    free_pool(&sp);
    free_pool(&vp);
    free_pool(&mp);
}

static void rm_tree(const char *dir) {
    char *cmd = bx_fmt("rm -rf '%s'", dir);
    int rc = system(cmd);
    (void)rc;
    free(cmd);
}

static void test_config_detail_drag_close_does_not_index_oob(void) {
    char tmpl[] = "/tmp/bsx_cfg_XXXXXX";
    char *dir = mkdtemp(tmpl);
    assert(dir != NULL);

    u8 code[12] = {0x1d, 0, 0, 0, 0, 0, 0x1d, 0, 0, 0, 0, 0};
    const char *labels[] = {"boot"};
    const u32 labelOffs[] = {0};
    const char *vars[] = {"#day"};
    const char *msgs[] = {"Hello"};
    char *datPath = bx_fmt("%s/bsxx.dat", dir);
    write_script(datPath, "BSXScript 3.1", code, sizeof code, labels, labelOffs, 1, NULL, 0, vars, 1, msgs, 1);
    free(datPath);

    size_t imgSize = 0;
    u8 *img = make_bsg(200, 20, 0xff224466u, &imgSize);
    BsaItem items[] = {{"bar.bsg", img, imgSize}, {"btn.bsg", img, imgSize}};
    char *bsaPath = bx_fmt("%s/Graphics.bsa", dir);
    write_bsa(bsaPath, items, 2);
    free(bsaPath);
    free(img);

    const char *cfgText =
        "[main window]\nwidth = 800\nheight = 600\n"
        "[config screen]\n"
        "characters = 1\n"
        "character0 = btn, 2, 10, 10\n"
        "character0 detail = btn, 1, 10, 50\n"
        "voice01 = 01\nvoice01 mask = 1\n"
        "[detailed sound setting]\n"
        "base = bar\n"
        "volume0 bar = bar, 1, 100, 100\n"
        "volume1 bar = bar, 1, 100, 150\n";
    char *cfgPath = bx_fmt("%s/bsxx.cfg", dir);
    assert(bx_write_file(cfgPath, cfgText, strlen(cfgText)));
    free(cfgPath);

    VNBSXConfig cfg = {.gameDir = dir, .saveDir = dir, .audioRate = 44100, .startTime = 1};
    char err[256] = "";
    VNBSX *v = vnbsx_open(&cfg, err, sizeof err);
    assert(v != NULL);
    BX *b = (BX *)v;
    int origAtten = b->set.attenuation;
    assert(bx_config_open(b));

    b->mx = 20;
    b->my = 55;
    b->click = true;
    bx_config_update(b);

    b->mx = 150;
    b->my = 110;
    b->lDown = true;
    b->lPress = true;
    bx_config_update(b);
    b->lPress = false;

    b->rclick = true;
    bx_config_update(b);

    b->mx = 10;
    bx_config_update(b);
    assert(b->set.attenuation == origAtten);

    vnbsx_close(v);
    rm_tree(dir);
}

static void emit_set_arg_str(u8 *code, size_t *cp, i32 arg, i32 strIdx) {
    code[(*cp)++] = 0x12;
    code[(*cp)++] = 0;
    wr32(code + *cp, 0);
    *cp += 4;
    code[(*cp)++] = 4;
    code[(*cp)++] = 1;
    wr32(code + *cp, (u32)arg);
    *cp += 4;
    code[(*cp)++] = 1;
    code[(*cp)++] = 1;
    wr32(code + *cp, (u32)strIdx);
    *cp += 4;
}

static void test_data_title_from_custom_map_returns_to_title(void) {
    char tmpl[] = "/tmp/bsx_datatitle_XXXXXX";
    char *dir = mkdtemp(tmpl);
    assert(dir != NULL);

    u8 code[64];
    size_t cp = 0;
    code[cp++] = 0x1d;
    code[cp++] = 0;
    wr32(code + cp, 0);
    cp += 4;
    u32 titleOff = (u32)cp;
    emit_set_arg_str(code, &cp, 1, 0);
    code[cp++] = 0x37;

    const char *labels[] = {"boot", "title"};
    const u32 labelOffs[] = {0, titleOff};
    const char *strs[] = {"title"};
    const char *vars[] = {"#day"};
    const char *msgs[] = {"Hello"};
    char *datPath = bx_fmt("%s/bsxx.dat", dir);
    write_script(datPath, "BSXScript 3.1", code, cp, labels, labelOffs, 2, strs, 1, vars, 1, msgs, 1);
    free(datPath);

    size_t imgSize = 0;
    u8 *img = make_bsg(80, 20, 0xff224466u, &imgSize);
    BsaItem items[] = {{"btn.bsg", img, imgSize}};
    char *bsaPath = bx_fmt("%s/Graphics.bsa", dir);
    write_bsa(bsaPath, items, 1);
    free(bsaPath);
    free(img);

    const char *cfgText =
        "[main window]\nwidth = 800\nheight = 600\n"
        "[data screen]\ntitle button = btn, 1, 10, 10\n"
        "[config screen]\ntitle button = btn, 1, 10, 10\n";
    char *cfgPath = bx_fmt("%s/bsxx.cfg", dir);
    assert(bx_write_file(cfgPath, cfgText, strlen(cfgText)));
    free(cfgPath);

    VNBSXConfig cfg = {.gameDir = dir, .saveDir = dir, .audioRate = 44100, .startTime = 1};
    char err[256] = "";
    VNBSX *v = vnbsx_open(&cfg, err, sizeof err);
    assert(v != NULL);
    BX *b = (BX *)v;
    bx_phase_start(b, PH_CUSTOM_MAP);
    bx_open_data(b, true);
    b->mx = 20;
    b->my = 15;
    b->click = true;
    assert(vnbsx_frame(v, 20));
    assert(b->phase == PH_TITLE);

    vnbsx_close(v);
    rm_tree(dir);
}

static void test_config_title_from_custom_map_returns_to_title(void) {
    char tmpl[] = "/tmp/bsx_cfgtitle_XXXXXX";
    char *dir = mkdtemp(tmpl);
    assert(dir != NULL);

    u8 code[64];
    size_t cp = 0;
    code[cp++] = 0x1d;
    code[cp++] = 0;
    wr32(code + cp, 0);
    cp += 4;
    u32 titleOff = (u32)cp;
    emit_set_arg_str(code, &cp, 1, 0);
    code[cp++] = 0x37;

    const char *labels[] = {"boot", "title"};
    const u32 labelOffs[] = {0, titleOff};
    const char *strs[] = {"title"};
    const char *vars[] = {"#day"};
    const char *msgs[] = {"Hello"};
    char *datPath = bx_fmt("%s/bsxx.dat", dir);
    write_script(datPath, "BSXScript 3.1", code, cp, labels, labelOffs, 2, strs, 1, vars, 1, msgs, 1);
    free(datPath);

    size_t imgSize = 0;
    u8 *img = make_bsg(80, 20, 0xff224466u, &imgSize);
    BsaItem items[] = {{"btn.bsg", img, imgSize}};
    char *bsaPath = bx_fmt("%s/Graphics.bsa", dir);
    write_bsa(bsaPath, items, 1);
    free(bsaPath);
    free(img);

    const char *cfgText =
        "[main window]\nwidth = 800\nheight = 600\n"
        "[config screen]\ntitle button = btn, 1, 10, 10\n";
    char *cfgPath = bx_fmt("%s/bsxx.cfg", dir);
    assert(bx_write_file(cfgPath, cfgText, strlen(cfgText)));
    free(cfgPath);

    VNBSXConfig cfg = {.gameDir = dir, .saveDir = dir, .audioRate = 44100, .startTime = 1};
    char err[256] = "";
    VNBSX *v = vnbsx_open(&cfg, err, sizeof err);
    assert(v != NULL);
    BX *b = (BX *)v;
    bx_phase_start(b, PH_CUSTOM_MAP);
    assert(bx_config_open(b));
    b->mx = 20;
    b->my = 15;
    b->click = true;
    assert(vnbsx_frame(v, 20));
    assert(b->phase == PH_TITLE);

    vnbsx_close(v);
    rm_tree(dir);
}

static void test_data_save_only_plays_done_on_success(void) {
    char tmpl[] = "/tmp/bsx_savedone_XXXXXX";
    char *dir = mkdtemp(tmpl);
    assert(dir != NULL);

    u8 code[12] = {0x1d, 0, 0, 0, 0, 0, 0x1d, 0, 0, 0, 0, 0};
    const char *labels[] = {"boot"};
    const u32 labelOffs[] = {0};
    const char *vars[] = {"#day"};
    const char *msgs[] = {"Hello"};
    char *datPath = bx_fmt("%s/bsxx.dat", dir);
    write_script(datPath, "BSXScript 3.1", code, sizeof code, labels, labelOffs, 1, NULL, 0, vars, 1, msgs, 1);
    free(datPath);

    size_t imgSize = 0;
    u8 *img = make_bsg(10, 10, 0xff224466u, &imgSize);
    BsaItem gItems[] = {{"a.bsg", img, imgSize}};
    char *gPath = bx_fmt("%s/Graphics.bsa", dir);
    write_bsa(gPath, gItems, 1);
    free(gPath);
    free(img);

    size_t oggSize = 0;
    u8 *ogg = bx_read_file(BX_TEST_OGG, &oggSize);
    assert(ogg != NULL && oggSize > 0);
    BsaItem sItems[] = {{"done.ogg", ogg, oggSize}};
    char *sPath = bx_fmt("%s/sesys.bsa", dir);
    write_bsa(sPath, sItems, 1);
    free(sPath);
    free(ogg);

    const char *cfgText = "[main window]\nwidth = 800\nheight = 600\n[data screen]\ndata slots = 2\nslot0 pos = 10, 10\nslot1 pos = 200, 10\n";
    char *cfgPath = bx_fmt("%s/bsxx.cfg", dir);
    assert(bx_write_file(cfgPath, cfgText, strlen(cfgText)));
    free(cfgPath);

    char *blockDir = bx_fmt("%s/save/no001", dir);
    assert(bx_mkdirs(blockDir));

    VNBSXConfig cfg = {.gameDir = dir, .saveDir = dir, .audioRate = 44100, .startTime = 1};
    char err[256] = "";
    VNBSX *v = vnbsx_open(&cfg, err, sizeof err);
    assert(v != NULL);
    BX *b = (BX *)v;
    assert(vnbsx_frame(v, 20));
    bx_open_data(b, true);

    b->mx = 210;
    b->my = 20;
    b->click = true;
    bx_data_update(b);
    assert(!bx_snd_playing(b, CH_SYS));

    assert(rmdir(blockDir) == 0);
    free(blockDir);
    b->mx = 210;
    b->my = 20;
    b->click = true;
    bx_data_update(b);
    assert(bx_snd_playing(b, CH_SYS));

    vnbsx_close(v);
    rm_tree(dir);
}

static void test_museum_does_not_corrupt_map_autosave_mode(void) {
    char tmpl[] = "/tmp/bsx_museum_XXXXXX";
    char *dir = mkdtemp(tmpl);
    assert(dir != NULL);

    u8 code[12] = {0x1d, 0, 0, 0, 0, 0, 0x1d, 0, 0, 0, 0, 0};
    const char *labels[] = {"boot"};
    const u32 labelOffs[] = {0};
    const char *vars[] = {"#day"};
    const char *msgs[] = {"Hello"};
    char *datPath = bx_fmt("%s/bsxx.dat", dir);
    write_script(datPath, "BSXScript 3.1", code, sizeof code, labels, labelOffs, 1, NULL, 0, vars, 1, msgs, 1);
    free(datPath);

    const u8 cgDat[3] = {0, 0, 0};
    char *cgPath = bx_fmt("%s/cg.dat", dir);
    assert(bx_write_file(cgPath, cgDat, sizeof cgDat));
    free(cgPath);

    size_t imgSize = 0;
    u8 *img = make_bsg(40, 20, 0xff224466u, &imgSize);
    BsaItem gItems[] = {{"a.bsg", img, imgSize}};
    char *gPath = bx_fmt("%s/Graphics.bsa", dir);
    write_bsa(gPath, gItems, 1);
    free(gPath);
    free(img);

    const char *cfgText = "[main window]\nwidth = 800\nheight = 600\n";
    char *cfgPath = bx_fmt("%s/bsxx.cfg", dir);
    assert(bx_write_file(cfgPath, cfgText, strlen(cfgText)));
    free(cfgPath);

    VNBSXConfig cfg = {.gameDir = dir, .saveDir = dir, .audioRate = 44100, .startTime = 1};
    char err[256] = "";
    VNBSX *v = vnbsx_open(&cfg, err, sizeof err);
    assert(v != NULL);
    BX *b = (BX *)v;

    bx_phase_start(b, PH_TITLE);
    assert(bx_museum_open(b));
    b->rclick = true;
    bx_museum_update(b);
    assert(b->phase == PH_TITLE);

    bx_phase_end(b);
    bx_phase_start(b, PH_CUSTOM_MAP);
    bx_autosave(b);

    char *slot0 = bx_save_path(b, 0);
    size_t sz = 0;
    u8 *raw = bx_read_file(slot0, &sz);
    assert(raw != NULL);
    u32 infoLen = rd32(raw + 32);
    u32 mode = rd32(raw + 36 + infoLen + 0x24);
    free(raw);
    free(slot0);
    assert(mode == 9);

    bx_phase_reset(b);
    assert(bx_load_slot(b, 0));
    assert(b->phase == PH_CUSTOM_MAP);

    vnbsx_close(v);
    rm_tree(dir);
}

static void test_load_and_title_clear_replay_mode(void) {
    char tmpl[] = "/tmp/bsx_replay_XXXXXX";
    char *dir = mkdtemp(tmpl);
    assert(dir != NULL);

    u8 code[64];
    size_t cp = 0;
    code[cp++] = 0x1d;
    code[cp++] = 0;
    wr32(code + cp, 0);
    cp += 4;
    code[cp++] = 0x36;
    wr32(code + cp, 0xffffffffu);
    cp += 4;
    code[cp++] = 0x1d;
    code[cp++] = 0;
    wr32(code + cp, 1);
    cp += 4;

    const char *labels[] = {"boot", "title"};
    const u32 labelOffs[] = {0, 0};
    const char *vars[] = {"#day"};
    const char *msgs[] = {"First", "Second"};
    char *datPath = bx_fmt("%s/bsxx.dat", dir);
    write_script(datPath, "BSXScript 3.1", code, cp, labels, labelOffs, 2, NULL, 0, vars, 1, msgs, 2);
    free(datPath);

    const u8 cgDat[3] = {0, 0, 0};
    char *cgPath = bx_fmt("%s/cg.dat", dir);
    assert(bx_write_file(cgPath, cgDat, sizeof cgDat));
    free(cgPath);

    size_t imgSize = 0;
    u8 *img = make_bsg(10, 10, 0xff224466u, &imgSize);
    BsaItem gItems[] = {{"a.bsg", img, imgSize}};
    char *gPath = bx_fmt("%s/Graphics.bsa", dir);
    write_bsa(gPath, gItems, 1);
    free(gPath);
    free(img);

    const char *cfgText = "[main window]\nwidth = 800\nheight = 600\n";
    char *cfgPath = bx_fmt("%s/bsxx.cfg", dir);
    assert(bx_write_file(cfgPath, cfgText, strlen(cfgText)));
    free(cfgPath);

    VNBSXConfig cfg = {.gameDir = dir, .saveDir = dir, .audioRate = 44100, .startTime = 1};
    char err[256] = "";
    VNBSX *v = vnbsx_open(&cfg, err, sizeof err);
    assert(v != NULL);
    BX *b = (BX *)v;

    assert(vnbsx_frame(v, 20));
    assert(bx_save_slot(b, 1));

    b->replaying = true;
    assert(bx_load_slot(b, 1));
    assert(!b->replaying);

    bx_autosave(b);
    assert(bx_save_exists(b, 0));

    b->click = true;
    assert(vnbsx_frame(v, 20));
    assert(b->phase == PH_NONE);
    assert(b->text != NULL && strcmp(b->text, "Second") == 0);

    b->replaying = true;
    bx_system(b, "@title");
    assert(!b->replaying);

    vnbsx_close(v);
    rm_tree(dir);
}

static void test_title_start_resets_dress_without_uaf(void) {
    char tmpl[] = "/tmp/bsx_uaf_XXXXXX";
    char *dir = mkdtemp(tmpl);
    assert(dir != NULL);

    u8 code[12] = {0x1d, 0, 0, 0, 0, 0, 0x1d, 0, 0, 0, 0, 0};
    const char *labels[] = {"boot", "prologue"};
    const u32 labelOffs[] = {0, 0};
    const char *vars[] = {"#day"};
    const char *msgs[] = {"Start"};
    char *datPath = bx_fmt("%s/bsxx.dat", dir);
    write_script(datPath, "BSXScript 3.1", code, sizeof code, labels, labelOffs, 2, NULL, 0, vars, 1, msgs, 1);
    free(datPath);

    size_t imgSize = 0;
    u8 *img = make_bsg(80, 20, 0xff224466u, &imgSize);
    BsaItem gItems[] = {{"btn.bsg", img, imgSize}};
    char *gPath = bx_fmt("%s/Graphics.bsa", dir);
    write_bsa(gPath, gItems, 1);
    free(gPath);
    free(img);

    const char *cfgText = "[main window]\nwidth = 800\nheight = 600\n[title phase]\nstart = btn, 1, 10, 10\n";
    char *cfgPath = bx_fmt("%s/bsxx.cfg", dir);
    assert(bx_write_file(cfgPath, cfgText, strlen(cfgText)));
    free(cfgPath);

    VNBSXConfig cfg = {.gameDir = dir, .saveDir = dir, .audioRate = 44100, .startTime = 1};
    char err[256] = "";
    VNBSX *v = vnbsx_open(&cfg, err, sizeof err);
    assert(v != NULL);
    BX *b = (BX *)v;

    b->dressRec[0][0] = 5;
    b->dressAll = 3;
    bx_phase_start(b, PH_TITLE);
    b->mx = 20;
    b->my = 15;
    b->click = true;
    bx_phase_update(b);
    assert(b->phase == PH_NONE);
    assert(b->dressRec[0][0] == 0);
    assert(b->dressAll == 0);

    vnbsx_close(v);
    rm_tree(dir);
}

static void test_close_frees_thumb_and_anims(void) {
    char tmpl[] = "/tmp/bsx_leak_XXXXXX";
    char *dir = mkdtemp(tmpl);
    assert(dir != NULL);

    u8 code[12] = {0x1d, 0, 0, 0, 0, 0, 0x1d, 0, 0, 0, 0, 0};
    const char *labels[] = {"boot"};
    const u32 labelOffs[] = {0};
    const char *vars[] = {"#day"};
    const char *msgs[] = {"Leak"};
    char *datPath = bx_fmt("%s/bsxx.dat", dir);
    write_script(datPath, "BSXScript 3.1", code, sizeof code, labels, labelOffs, 1, NULL, 0, vars, 1, msgs, 1);
    free(datPath);

    size_t imgSize = 0;
    u8 *img = make_bsg(10, 10, 0xff224466u, &imgSize);
    BsaItem gItems[] = {{"a.bsg", img, imgSize}};
    char *gPath = bx_fmt("%s/Graphics.bsa", dir);
    write_bsa(gPath, gItems, 1);
    free(gPath);
    free(img);

    const char *animXml = "<layer fps=\"60\" begin=\"0\" end=\"10\"><frame no=\"0\" pos=\"0 0\" opacity=\"100\"/></layer>";
    BsaItem dItems[] = {{"move1.txt", (const u8 *)animXml, strlen(animXml)}};
    char *dPath = bx_fmt("%s/define.bsa", dir);
    write_bsa(dPath, dItems, 1);
    free(dPath);

    const char *cfgText = "[main window]\nwidth = 800\nheight = 600\n";
    char *cfgPath = bx_fmt("%s/bsxx.cfg", dir);
    assert(bx_write_file(cfgPath, cfgText, strlen(cfgText)));
    free(cfgPath);

    VNBSXConfig cfg = {.gameDir = dir, .saveDir = dir, .audioRate = 44100, .startTime = 1};
    char err[256] = "";
    VNBSX *v = vnbsx_open(&cfg, err, sizeof err);
    assert(v != NULL);
    BX *b = (BX *)v;
    bx_save_capture_thumb(b);
    bx_obj_put(b, OK_OVERLAY, 1, "a", 0, 0);
    bx_obj_keyframes(b, 1, "move1");
    assert(b->thumb != NULL && b->animCount == 1);

    vnbsx_close(v);
    rm_tree(dir);
}

static float peak_bsx_audio(VNBSX *v, int frames) {
    float *buf = bx_alloc(sizeof(float) * (size_t)frames * 2);
    vnbsx_audio(v, buf, frames);
    float peak = 0;
    for (int i = 0; i < frames * 2; i++) {
        float a = buf[i] < 0 ? -buf[i] : buf[i];
        if (a > peak) peak = a;
    }
    free(buf);
    return peak;
}

static void test_cmd_0x31_without_name_stops_all_bgv_loops(void) {
    char tmpl[] = "/tmp/bsx_bgvstop_XXXXXX";
    char *dir = mkdtemp(tmpl);
    assert(dir != NULL);

    u8 code[12] = {0x1d, 0, 0, 0, 0, 0, 0x1d, 0, 0, 0, 0, 0};
    const char *labels[] = {"boot"};
    const u32 labelOffs[] = {0};
    const char *strs[] = {"ab001"};
    const char *vars[] = {"#day"};
    const char *msgs[] = {"Hello"};
    char *datPath = bx_fmt("%s/bsxx.dat", dir);
    write_script(datPath, "BSXScript 3.1", code, sizeof code, labels, labelOffs, 1, strs, 1, vars, 1, msgs, 1);
    free(datPath);

    size_t imgSize = 0;
    u8 *img = make_bsg(10, 10, 0xff224466u, &imgSize);
    BsaItem gItems[] = {{"a.bsg", img, imgSize}};
    char *gPath = bx_fmt("%s/Graphics.bsa", dir);
    write_bsa(gPath, gItems, 1);
    free(gPath);
    free(img);

    size_t oggSize = 0;
    u8 *ogg = bx_read_file(BX_TEST_OGG, &oggSize);
    assert(ogg != NULL && oggSize > 0);
    BsaItem vItems[] = {{"ab001.ogg", ogg, oggSize}};
    char *vPath = bx_fmt("%s/Voice.bsa", dir);
    write_bsa(vPath, vItems, 1);
    free(vPath);
    free(ogg);

    const char *cfgText = "[main window]\nwidth = 800\nheight = 600\n";
    char *cfgPath = bx_fmt("%s/bsxx.cfg", dir);
    assert(bx_write_file(cfgPath, cfgText, strlen(cfgText)));
    free(cfgPath);

    VNBSXConfig cfg = {.gameDir = dir, .saveDir = dir, .audioRate = 44100, .startTime = 1};
    char err[256] = "";
    VNBSX *v = vnbsx_open(&cfg, err, sizeof err);
    assert(v != NULL);
    BX *b = (BX *)v;
    b->args[1] = (Val){1, 0};
    bx_cmd(b, 0x30);
    assert(peak_bsx_audio(v, 1024) > 0.01f);

    b->args[1] = (Val){0, 0};
    bx_cmd(b, 0x31);
    assert(peak_bsx_audio(v, 1024) == 0.0f);

    vnbsx_close(v);
    rm_tree(dir);
}

static void test_deeply_nested_layout_terminates(void) {
    char tmpl[] = "/tmp/bsx_layout_XXXXXX";
    char *dir = mkdtemp(tmpl);
    assert(dir != NULL);

    u8 code[12] = {0x1d, 0, 0, 0, 0, 0, 0x1d, 0, 0, 0, 0, 0};
    const char *labels[] = {"boot"};
    const u32 labelOffs[] = {0};
    const char *vars[] = {"#day"};
    const char *msgs[] = {"Hello"};
    char *datPath = bx_fmt("%s/bsxx.dat", dir);
    write_script(datPath, "BSXScript 3.1", code, sizeof code, labels, labelOffs, 1, NULL, 0, vars, 1, msgs, 1);
    free(datPath);

    size_t imgSize = 0;
    u8 *img = make_bsg(10, 10, 0xff224466u, &imgSize);
    BsaItem gItems[] = {{"a.bsg", img, imgSize}};
    char *gPath = bx_fmt("%s/Graphics.bsa", dir);
    write_bsa(gPath, gItems, 1);
    free(gPath);
    free(img);

    char deep[128];
    for (int i = 0; i < 40; i++) deep[i] = '[';
    deep[40] = '1';
    for (int i = 0; i < 40; i++) deep[41 + i] = ']';
    deep[81] = 0;
    BsaItem dItems[] = {{"deep.txt", (const u8 *)deep, 81}};
    char *dPath = bx_fmt("%s/define.bsa", dir);
    write_bsa(dPath, dItems, 1);
    free(dPath);

    const char *cfgText = "[main window]\nwidth = 800\nheight = 600\n";
    char *cfgPath = bx_fmt("%s/bsxx.cfg", dir);
    assert(bx_write_file(cfgPath, cfgText, strlen(cfgText)));
    free(cfgPath);

    VNBSXConfig cfg = {.gameDir = dir, .saveDir = dir, .audioRate = 44100, .startTime = 1};
    char err[256] = "";
    VNBSX *v = vnbsx_open(&cfg, err, sizeof err);
    assert(v != NULL);
    BX *b = (BX *)v;
    LNode *n = bx_layout_load(b, "deep");
    assert(n != NULL);
    bx_layout_free(n);

    vnbsx_close(v);
    rm_tree(dir);
}

static void test_log_scrollbar_top_reaches_first_entry(void) {
    char tmpl[] = "/tmp/bsx_logbar_XXXXXX";
    char *dir = mkdtemp(tmpl);
    assert(dir != NULL);

    u8 code[12] = {0x1d, 0, 0, 0, 0, 0, 0x1d, 0, 0, 0, 0, 0};
    const char *labels[] = {"boot"};
    const u32 labelOffs[] = {0};
    const char *vars[] = {"#day"};
    const char *msgs[] = {"Hello"};
    char *datPath = bx_fmt("%s/bsxx.dat", dir);
    write_script(datPath, "BSXScript 3.1", code, sizeof code, labels, labelOffs, 1, NULL, 0, vars, 1, msgs, 1);
    free(datPath);

    size_t upSize = 0, barSize = 0;
    u8 *upImg = make_bsg(20, 20, 0xff224466u, &upSize);
    u8 *barImg = make_bsg(20, 400, 0xff335577u, &barSize);
    BsaItem gItems[] = {{"up.bsg", upImg, upSize}, {"bar.bsg", barImg, barSize}};
    char *gPath = bx_fmt("%s/Graphics.bsa", dir);
    write_bsa(gPath, gItems, 2);
    free(gPath);
    free(upImg);
    free(barImg);

    size_t oggSize = 0;
    u8 *ogg = bx_read_file(BX_TEST_OGG, &oggSize);
    assert(ogg != NULL && oggSize > 0);
    BsaItem vItems[] = {{"first.ogg", ogg, oggSize}};
    char *vPath = bx_fmt("%s/Voice.bsa", dir);
    write_bsa(vPath, vItems, 1);
    free(vPath);
    free(ogg);

    const char *cfgText =
        "[main window]\nwidth = 800\nheight = 600\n"
        "[log screen]\nlines = 5\nleft pos = 150\nwidth = 500\n"
        "up button = up, 1, 700, 100\n"
        "down button = up, 1, 700, 520\n"
        "bar = bar, 1, 700, 120\n";
    char *cfgPath = bx_fmt("%s/bsxx.cfg", dir);
    assert(bx_write_file(cfgPath, cfgText, strlen(cfgText)));
    free(cfgPath);

    VNBSXConfig cfg = {.gameDir = dir, .saveDir = dir, .audioRate = 44100, .startTime = 1};
    char err[256] = "";
    VNBSX *v = vnbsx_open(&cfg, err, sizeof err);
    assert(v != NULL);
    BX *b = (BX *)v;

    b->logCount = 500;
    b->logs = bx_alloc(sizeof(LogEntry) * 500);
    for (int i = 0; i < 500; i++) {
        b->logs[i].text = bx_strdup("Line");
        b->logs[i].voice = i == 0 ? bx_strdup("first") : NULL;
    }

    assert(bx_log_open(b));
    b->mx = 710;
    b->my = 120;
    b->click = true;
    bx_log_update(b);
    bx_log_draw(b, b->screen);

    b->mx = 200;
    b->my = 30;
    b->click = true;
    bx_log_update(b);
    assert(bx_snd_playing(b, CH_VOICE));

    vnbsx_close(v);
    rm_tree(dir);
}

static void test_load_play_once_bgm_and_save_roundtrip(void) {
    char tmpl[] = "/tmp/bsx_bgm_XXXXXX";
    char *dir = mkdtemp(tmpl);
    assert(dir != NULL);

    u8 code[12] = {0x1d, 0, 0, 0, 0, 0, 0x1d, 0, 0, 0, 0, 0};
    const char *labels[] = {"boot"};
    const u32 labelOffs[] = {0};
    const char *strs[] = {"unused", "*bgm01"};
    const char *vars[] = {"#day", "#time"};
    const char *msgs[] = {"Music line"};
    char *datPath = bx_fmt("%s/bsxx.dat", dir);
    write_script(datPath, "BSXScript 3.1", code, sizeof code, labels, labelOffs, 1, strs, 2, vars, 2, msgs, 1);
    free(datPath);

    size_t imgSize = 0;
    u8 *img = make_bsg(10, 10, 0xff224466u, &imgSize);
    BsaItem gItems[] = {{"bg01.bsg", img, imgSize}};
    char *gPath = bx_fmt("%s/Graphics.bsa", dir);
    write_bsa(gPath, gItems, 1);
    free(gPath);
    free(img);

    size_t oggSize = 0;
    u8 *ogg = bx_read_file(BX_TEST_OGG, &oggSize);
    assert(ogg != NULL && oggSize > 0);
    BsaItem bItems[] = {{"bgm01.ogg", ogg, oggSize}};
    char *bPath = bx_fmt("%s/bgm.bsa", dir);
    write_bsa(bPath, bItems, 1);
    free(bPath);
    free(ogg);

    const char *cfgText = "[main window]\nwidth = 800\nheight = 600\n[bustup setting]\nch1 max wear no = 2\n";
    char *cfgPath = bx_fmt("%s/bsxx.cfg", dir);
    assert(bx_write_file(cfgPath, cfgText, strlen(cfgText)));
    free(cfgPath);

    VNBSXConfig cfg = {.gameDir = dir, .saveDir = dir, .audioRate = 44100, .startTime = 1};
    char err[256] = "";
    VNBSX *v = vnbsx_open(&cfg, err, sizeof err);
    assert(v != NULL);
    BX *b = (BX *)v;
    assert(vnbsx_frame(v, 20));

    b->args[1] = (Val){0, 0};
    b->args[2] = (Val){1, 1};
    bx_cmd(b, 0x2c);
    assert(b->bgmIndex == 1 && strcmp(b->bgmName, "bgm01") == 0);
    assert(bx_snd_playing(b, CH_BGM));

    b->globals[0].v = 7;
    b->globals[1].v = 2;
    b->locals[0].v = 42;
    b->dressRec[0][1] = 4;
    b->dressAll = 5;
    bx_obj_put(b, OK_BG, 0, "bg01", 0, 0);
    b->viewLevel = 2;
    b->sight = 0.5f;
    b->winLayer = true;
    b->menuLayer = true;
    b->infoLayer = false;
    assert(bx_save_slot(b, 1));

    bx_snd_stop(b, CH_BGM, 0);
    b->bgmName[0] = 0;
    b->bgmIndex = 0;
    b->globals[0].v = 0;
    b->locals[0].v = 0;
    b->dressRec[0][1] = 0;
    b->dressAll = 0;

    assert(bx_load_slot(b, 1));
    assert(b->bgmIndex == 1 && strcmp(b->bgmName, "bgm01") == 0);
    assert(bx_snd_playing(b, CH_BGM));
    assert(b->globals[0].v == 7 && b->globals[1].v == 2);
    assert(b->locals[0].v == 42);
    assert(b->dressRec[0][1] == 4 && b->dressAll == 5);
    assert(b->viewLevel == 2 && b->sight > 0.49f && b->sight < 0.51f);
    assert(b->winLayer == true && b->menuLayer == true && b->infoLayer == false);
    assert(bx_obj_find(b, OK_BG, 0) != NULL && strcmp(bx_obj_find(b, OK_BG, 0)->name, "bg01") == 0);

    assert(bx_save_slot(b, 2));
    bx_snd_stop(b, CH_BGM, 0);
    b->bgmName[0] = 0;
    assert(bx_load_slot(b, 2));
    assert(b->bgmIndex == 1 && strcmp(b->bgmName, "bgm01") == 0);
    assert(bx_snd_playing(b, CH_BGM));
    assert(b->globals[0].v == 7 && b->globals[1].v == 2 && b->locals[0].v == 42);
    assert(b->dressRec[0][1] == 4 && b->dressAll == 5);

    vnbsx_close(v);
    rm_tree(dir);
}

__attribute__((noinline)) static void dirty_stack(void) {
    volatile u8 pad[4096];
    memset((void *)pad, 0x7f, sizeof pad);
}

static void test_missing_achievement_db_does_not_use_uninit_size(void) {
    char tmpl[] = "/tmp/bsx_ach_XXXXXX";
    char *dir = mkdtemp(tmpl);
    assert(dir != NULL);

    u8 code[12] = {0x1d, 0, 0, 0, 0, 0, 0x1d, 0, 0, 0, 0, 0};
    const char *labels[] = {"boot"};
    const u32 labelOffs[] = {0};
    const char *vars[] = {"#day"};
    const char *msgs[] = {"Hi"};
    char *datPath = bx_fmt("%s/bsxx.dat", dir);
    write_script(datPath, "BSXScript 3.3", code, sizeof code, labels, labelOffs, 1, NULL, 0, vars, 1, msgs, 1);
    free(datPath);

    size_t imgSize = 0;
    u8 *img = make_bsg(10, 10, 0xff224466u, &imgSize);
    BsaItem gItems[] = {{"a.bsg", img, imgSize}};
    char *gPath = bx_fmt("%s/Graphics.bsa", dir);
    write_bsa(gPath, gItems, 1);
    free(gPath);
    free(img);

    const char *cfgText = "[main window]\nwidth = 800\nheight = 600\nachievement db = missing_ach\n";
    char *cfgPath = bx_fmt("%s/bsxx.cfg", dir);
    assert(bx_write_file(cfgPath, cfgText, strlen(cfgText)));
    free(cfgPath);

    VNBSXConfig cfg = {.gameDir = dir, .saveDir = dir, .audioRate = 44100, .startTime = 1};
    char err[256] = "";
    dirty_stack();
    VNBSX *v = vnbsx_open(&cfg, err, sizeof err);
    assert(v != NULL);
    BX *b = (BX *)v;
    assert(b->common != NULL);
    bx_mark_read(b, 0);
    vnbsx_close(v);

    VNBSX *v2 = vnbsx_open(&cfg, err, sizeof err);
    assert(v2 != NULL);
    assert(bx_msg_read((BX *)v2, 0));
    vnbsx_close(v2);
    rm_tree(dir);
}

static void test_script_rejects_oob_label_table(void) {
    char tmpl[] = "/tmp/bsx_lbl_XXXXXX";
    char *dir = mkdtemp(tmpl);
    assert(dir != NULL);

    u8 buf[512];
    memset(buf, 0, sizeof buf);
    memcpy(buf, "BSXScript 3.1", 13);
    wr32(buf + 44, 168);
    wr32(buf + 48, 16);
    wr32(buf + 56, 0x4000000u);
    wr32(buf + 60, 16);
    char *datPath = bx_fmt("%s/bsxx.dat", dir);
    assert(bx_write_file(datPath, buf, sizeof buf));

    char err[256] = "";
    Script *s = bx_script_load(datPath, err, sizeof err);
    assert(s == NULL);
    assert(strcmp(err, "bsxx.dat is damaged") == 0);
    free(datPath);
    rm_tree(dir);
}

static void test_strip_save_only_plays_done_on_success(void) {
    char tmpl[] = "/tmp/bsx_strip_XXXXXX";
    char *dir = mkdtemp(tmpl);
    assert(dir != NULL);

    u8 code[12] = {0x1d, 0, 0, 0, 0, 0, 0x1d, 0, 0, 0, 0, 0};
    const char *labels[] = {"boot"};
    const u32 labelOffs[] = {0};
    const char *vars[] = {"#day"};
    const char *msgs[] = {"Strip"};
    char *datPath = bx_fmt("%s/bsxx.dat", dir);
    write_script(datPath, "BSXScript 3.1", code, sizeof code, labels, labelOffs, 1, NULL, 0, vars, 1, msgs, 1);
    free(datPath);

    size_t imgSize = 0;
    u8 *img = make_bsg(10, 10, 0xff224466u, &imgSize);
    BsaItem gItems[] = {{"a.bsg", img, imgSize}};
    char *gPath = bx_fmt("%s/Graphics.bsa", dir);
    write_bsa(gPath, gItems, 1);
    free(gPath);
    free(img);

    size_t oggSize = 0;
    u8 *ogg = bx_read_file(BX_TEST_OGG, &oggSize);
    assert(ogg != NULL && oggSize > 0);
    BsaItem sItems[] = {{"done.ogg", ogg, oggSize}};
    char *sPath = bx_fmt("%s/sesys.bsa", dir);
    write_bsa(sPath, sItems, 1);
    free(sPath);
    free(ogg);

    const char *cfgText = "[main window]\nwidth = 800\nheight = 600\n";
    char *cfgPath = bx_fmt("%s/bsxx.cfg", dir);
    assert(bx_write_file(cfgPath, cfgText, strlen(cfgText)));
    free(cfgPath);

    char *blockDir = bx_fmt("%s/save/buex_ds00.dat", dir);
    assert(bx_mkdirs(blockDir));

    VNBSXConfig cfg = {.gameDir = dir, .saveDir = dir, .audioRate = 44100, .startTime = 1};
    char err[256] = "";
    VNBSX *v = vnbsx_open(&cfg, err, sizeof err);
    assert(v != NULL);
    BX *b = (BX *)v;

    Strip st;
    memset(&st, 0, sizeof st);
    st.slotCount = 1;
    st.slotThumbPos[0][0] = 10;
    st.slotThumbPos[0][1] = 10;
    st.menuSlot = -1;

    b->mx = 20;
    b->my = 20;
    b->click = true;
    bx_strip_data_update(b, &st);
    assert(!bx_snd_playing(b, CH_SYS));

    assert(rmdir(blockDir) == 0);
    free(blockDir);
    st.slotUsed[0] = false;
    b->mx = 20;
    b->my = 20;
    b->click = true;
    bx_strip_data_update(b, &st);
    assert(bx_snd_playing(b, CH_SYS));

    bx_strip_data_close(&st);
    vnbsx_close(v);
    rm_tree(dir);
}

static void test_font_resets_between_games(void) {
    const char *dirs[1] = {BX_FONTS_DIR};
    assert(vnfont_init(BX_FONTS_DIR "/fonts.tsv", dirs, 1) == 0);

    char tmpl1[] = "/tmp/bsx_font1_XXXXXX";
    char tmpl2[] = "/tmp/bsx_font2_XXXXXX";
    char *dir1 = mkdtemp(tmpl1);
    char *dir2 = mkdtemp(tmpl2);
    assert(dir1 != NULL && dir2 != NULL);

    const char *faces[2] = {"Courier New", "Arial"};
    char *gameDirs[2] = {dir1, dir2};
    for (int i = 0; i < 2; i++) {
        u8 code[12] = {0x1d, 0, 0, 0, 0, 0, 0x1d, 0, 0, 0, 0, 0};
        const char *labels[] = {"boot"};
        const u32 labelOffs[] = {0};
        const char *vars[] = {"#day"};
        const char *msgs[] = {"Font"};
        char *datPath = bx_fmt("%s/bsxx.dat", gameDirs[i]);
        write_script(datPath, "BSXScript 3.1", code, sizeof code, labels, labelOffs, 1, NULL, 0, vars, 1, msgs, 1);
        free(datPath);

        size_t imgSize = 0;
        u8 *img = make_bsg(10, 10, 0xff224466u, &imgSize);
        BsaItem gItems[] = {{"a.bsg", img, imgSize}};
        char *gPath = bx_fmt("%s/Graphics.bsa", gameDirs[i]);
        write_bsa(gPath, gItems, 1);
        free(gPath);
        free(img);

        char *cfgText = bx_fmt("[main window]\nwidth = 800\nheight = 600\n[default font]\nfontface = %s\n", faces[i]);
        char *cfgPath = bx_fmt("%s/bsxx.cfg", gameDirs[i]);
        assert(bx_write_file(cfgPath, cfgText, strlen(cfgText)));
        free(cfgPath);
        free(cfgText);
    }

    char err[256] = "";
    VNBSXConfig cfg1 = {.gameDir = dir1, .saveDir = dir1, .audioRate = 44100, .startTime = 1};
    VNBSX *v1 = vnbsx_open(&cfg1, err, sizeof err);
    assert(v1 != NULL);
    int monoI = bx_text_width("iiii", 24, 0);
    int monoW = bx_text_width("WWWW", 24, 0);
    assert(monoI == monoW);
    vnbsx_close(v1);

    VNBSXConfig cfg2 = {.gameDir = dir2, .saveDir = dir2, .audioRate = 44100, .startTime = 1};
    VNBSX *v2 = vnbsx_open(&cfg2, err, sizeof err);
    assert(v2 != NULL);
    int propI = bx_text_width("iiii", 24, 0);
    int propW = bx_text_width("WWWW", 24, 0);
    assert(propI < propW);
    vnbsx_close(v2);

    rm_tree(dir1);
    rm_tree(dir2);
}

int main(void) {
    test_config_detail_drag_close_does_not_index_oob();
    test_data_title_from_custom_map_returns_to_title();
    test_config_title_from_custom_map_returns_to_title();
    test_data_save_only_plays_done_on_success();
    test_museum_does_not_corrupt_map_autosave_mode();
    test_load_and_title_clear_replay_mode();
    test_title_start_resets_dress_without_uaf();
    test_close_frees_thumb_and_anims();
    test_cmd_0x31_without_name_stops_all_bgv_loops();
    test_deeply_nested_layout_terminates();
    test_log_scrollbar_top_reaches_first_entry();
    test_load_play_once_bgm_and_save_roundtrip();
    test_missing_achievement_db_does_not_use_uninit_size();
    test_script_rejects_oob_label_table();
    test_strip_save_only_plays_done_on_success();
    test_font_resets_between_games();
    printf("all bsx tests passed\n");
    return 0;
}
