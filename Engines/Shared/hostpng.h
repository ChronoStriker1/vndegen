#pragma once

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned hostpng_crc_table[256];

static unsigned hostpng_crc(const unsigned char *b, size_t n, unsigned c) {
    if (!hostpng_crc_table[1])
        for (unsigned i = 0; i < 256; i++) {
            unsigned v = i;
            for (int k = 0; k < 8; k++) v = v & 1 ? 0xedb88320u ^ (v >> 1) : v >> 1;
            hostpng_crc_table[i] = v;
        }
    for (size_t i = 0; i < n; i++) c = hostpng_crc_table[(c ^ b[i]) & 0xff] ^ (c >> 8);
    return c;
}

static void hostpng_be32(unsigned char *p, unsigned v) {
    p[0] = (unsigned char)(v >> 24);
    p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8);
    p[3] = (unsigned char)v;
}

static void hostpng_chunk(FILE *f, const char *type, const unsigned char *data, size_t n) {
    unsigned char h[8];
    hostpng_be32(h, (unsigned)n);
    memcpy(h + 4, type, 4);
    fwrite(h, 1, 8, f);
    if (n) fwrite(data, 1, n, f);
    unsigned c = hostpng_crc((const unsigned char *)type, 4, 0xffffffffu);
    c = hostpng_crc(data, n, c) ^ 0xffffffffu;
    hostpng_be32(h, c);
    fwrite(h, 1, 4, f);
}

static int write_png(const char *path, const uint32_t *src, int sw, int sh, int scale, int alpha) {
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    int w = sw / scale, h = sh / scale;
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    unsigned char ihdr[13];
    hostpng_be32(ihdr, (unsigned)w);
    hostpng_be32(ihdr + 4, (unsigned)h);
    ihdr[8] = 8;
    ihdr[9] = alpha ? 6 : 2;
    ihdr[10] = 0;
    ihdr[11] = 0;
    ihdr[12] = 0;
    hostpng_chunk(f, "IHDR", ihdr, 13);
    int bpp = alpha ? 4 : 3;
    size_t row = (size_t)w * (size_t)bpp + 1, raw = row * (size_t)h;
    unsigned char *r = malloc(raw);
    if (!r) { fclose(f); return 0; }
    for (int y = 0; y < h; y++) {
        r[(size_t)y * row] = 0;
        for (int x = 0; x < w; x++) {
            uint32_t p = src[(size_t)y * (size_t)scale * (size_t)sw + (size_t)x * (size_t)scale];
            r[(size_t)y * row + 1 + (size_t)x * (size_t)bpp] = (unsigned char)(p & 0xff);
            r[(size_t)y * row + 2 + (size_t)x * (size_t)bpp] = (unsigned char)((p >> 8) & 0xff);
            r[(size_t)y * row + 3 + (size_t)x * (size_t)bpp] = (unsigned char)((p >> 16) & 0xff);
            if (alpha) r[(size_t)y * row + 4 + (size_t)x * (size_t)bpp] = (unsigned char)(p >> 24);
        }
    }
    size_t blocks = (raw + 65534) / 65535;
    unsigned char *z = malloc(raw + blocks * 5 + 6);
    if (!z) { free(r); fclose(f); return 0; }
    size_t zn = 0;
    z[zn++] = 0x78;
    z[zn++] = 0x01;
    unsigned a = 1, b = 0;
    for (size_t i = 0; i < raw; i++) {
        a = (a + r[i]) % 65521;
        b = (b + a) % 65521;
    }
    for (size_t off = 0; off < raw; off += 65535) {
        size_t len = raw - off < 65535 ? raw - off : 65535;
        z[zn++] = (unsigned char)(off + len >= raw);
        z[zn++] = (unsigned char)(len & 0xff);
        z[zn++] = (unsigned char)(len >> 8);
        z[zn++] = (unsigned char)(~len & 0xff);
        z[zn++] = (unsigned char)((~len >> 8) & 0xff);
        memcpy(z + zn, r + off, len);
        zn += len;
    }
    hostpng_be32(z + zn, b << 16 | a);
    zn += 4;
    hostpng_chunk(f, "IDAT", z, zn);
    hostpng_chunk(f, "IEND", NULL, 0);
    free(z);
    free(r);
    int ok = !ferror(f);
    return fclose(f) == 0 && ok;
}
