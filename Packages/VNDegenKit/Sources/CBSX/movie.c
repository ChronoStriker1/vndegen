#include "bsx.h"
#include "vnvideo.h"

#include <sys/types.h>

struct Movie {
    FILE *file;
    u64 size;
    vnvideo *video;
    vnvideo_info info;
    double clock;
    u32 lastNow;
    char name[64];
    int newFrames;
};

static int64_t read_movie(void *user, uint64_t offset, void *buffer, size_t length) {
    Movie *m = user;
    if (offset >= m->size) return 0;
    if (length > m->size - offset) length = (size_t)(m->size - offset);
    if (fseeko(m->file, (off_t)offset, SEEK_SET) != 0) return -1;
    return (int64_t)fread(buffer, 1, length, m->file);
}

static void movie_free(Movie *m) {
    if (!m) return;
    if (m->video) vnvideo_close(m->video);
    if (m->file) fclose(m->file);
    free(m);
}

void bx_movie_stop(BX *b) {
    Movie *m = b->movie;
    if (!m) return;
    if (m->clock > 0)
        bx_log(b, "movie %s: %d new frames in %.0f ms, %.2f a second, made at %.2f", m->name, m->newFrames, m->clock * 1000,
               m->newFrames / m->clock, m->info.fps);
    bx_mixer_lock(b->mixer, true);
    b->movie = NULL;
    bx_mixer_lock(b->mixer, false);
    movie_free(m);
    b->shownDirty = true;
}

bool bx_movie_play(BX *b, const char *name) {
    bx_movie_stop(b);
    char rel[2048], real[2048];
    snprintf(rel, sizeof rel, "%s/movie/%s.mpg", b->gameDir, name);
    if (bx_path_resolve(rel, real, sizeof real) <= 0) {
        bx_log(b, "missing movie %s", name);
        return false;
    }
    Movie *m = bx_alloc(sizeof *m);
    snprintf(m->name, sizeof m->name, "%s", name);
    m->file = fopen(real, "rb");
    if (!m->file || fseeko(m->file, 0, SEEK_END) != 0) {
        movie_free(m);
        return false;
    }
    m->size = (u64)ftello(m->file);
    char err[256] = "";
    m->video = vnvideo_open(read_movie, m, m->size, 0, err, sizeof err);
    if (!m->video) {
        bx_log(b, "can't play movie %s: %s", name, err);
        movie_free(m);
        return false;
    }
    vnvideo_get_info(m->video, &m->info);
    m->lastNow = b->now;
    bx_log(b, "movie %s: %dx%d at %.2f fps, sound %d Hz", name, m->info.width, m->info.height, m->info.fps, m->info.audio_rate);
    bx_mixer_lock(b->mixer, true);
    b->movie = m;
    bx_mixer_lock(b->mixer, false);
    return true;
}

void bx_movie_mix(BX *b, float *out, int frames, float vol) {
    if (b->movie) vnvideo_mix_audio(b->movie->video, out, (size_t)frames, b->audioRate, vol);
}

static double movie_time(BX *b, Movie *m) {
    (void)b;
    if (m->info.audio_rate > 0) return vnvideo_mixed_time(m->video);
    return m->clock;
}

bool bx_movie_update(BX *b) {
    Movie *m = b->movie;
    if (!m) return false;
    m->clock += (double)(b->now - m->lastNow) / 1000.0;
    m->lastNow = b->now;
    if (b->click || b->rclick || b->skipMode || vnvideo_ended(m->video, movie_time(b, m))) {
        b->click = b->rclick = false;
        const char *err = vnvideo_error(m->video);
        if (err) bx_log(b, "movie stopped: %s", err);
        bx_movie_stop(b);
        return false;
    }
    return true;
}

bool bx_movie_draw(BX *b, u32 *dst) {
    Movie *m = b->movie;
    if (!m) return false;
    int changed = 0;
    const u8 *px = vnvideo_frame(m->video, movie_time(b, m), &changed);
    if (px && changed) m->newFrames++;
    size_t n = (size_t)b->W * (size_t)b->H;
    if (!px) {
        for (size_t i = 0; i < n; i++) dst[i] = 0xff000000u;
        return true;
    }
    int mw = m->info.width, mh = m->info.height;
    for (int y = 0; y < b->H; y++) {
        const u8 *row = px + (size_t)(y * mh / b->H) * (size_t)mw * 4;
        u32 *d = dst + (size_t)y * b->W;
        for (int x = 0; x < b->W; x++) {
            const u8 *p = row + (size_t)(x * mw / b->W) * 4;
            d[x] = (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | 0xff000000u;
        }
    }
    return true;
}
