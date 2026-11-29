// Tests vnvideo.
//   vnvideo_test <testdata dir>      built-in checks on the small movies in Engines/Shared/testdata
//   vnvideo_test -play <movie>...    decodes each movie as fast as it can and prints its format, frames, sound and speed
#define _POSIX_C_SOURCE 200809L
#include "vnvideo.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    FILE *file;
} source;

static int64_t read_file(void *user, uint64_t offset, void *buffer, size_t length) {
    FILE *file = ((source *)user)->file;
    if (fseeko(file, (off_t)offset, SEEK_SET) != 0) return -1;
    return (int64_t)fread(buffer, 1, length, file);
}

static int failures;

static void check(int ok, const char *what) {
    if (!ok) {
        printf("FAIL %s\n", what);
        failures++;
    }
}

typedef struct {
    int frames, width, height, ended;
    double seconds, sound;
    uint8_t first[4];
} result;

static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

// Plays a movie on a simulated clock that steps one frame at a time, pulling its sound as an output would, until it
// ends or `limit` seconds pass. Returns 0 when it can't open.
static int play(const char *path, int loop, double limit, result *out, vnvideo_info *info) {
    source src = {fopen(path, "rb")};
    if (!src.file) return 0;
    fseeko(src.file, 0, SEEK_END);
    uint64_t size = (uint64_t)ftello(src.file);
    char error[160];
    vnvideo *video = vnvideo_open(read_file, &src, size, loop, error, sizeof error);
    if (!video) {
        printf("%s: %s\n", path, error);
        fclose(src.file);
        return 0;
    }
    vnvideo_get_info(video, info);
    memset(out, 0, sizeof *out);
    float *sound = malloc(48000 * 2 * sizeof(float));
    double step = 1.0 / info->fps, time = 0;
    struct timespec pause = {0, 200000};
    int idle = 0;
    // Frames come on a clock that waits for each one. The end is judged on the sound clock for a movie with sound, as
    // hosts judge it, so sound that stops short of the picture keeps the movie from ending.
    double clock = 0;
    while (time < limit && !(out->ended = vnvideo_ended(video, clock))) {
        int changed = 0;
        const uint8_t *frame = vnvideo_frame(video, time, &changed);
        if (frame && changed) {
            if (!out->frames) memcpy(out->first, frame + (size_t)(info->height / 2 * info->width + info->width / 2) * 4, 4);
            out->frames++;
        }
        // The decoder runs on its own thread, so the clock waits for each frame, which measures decoding speed. After
        // 20 ms with no new frame the movie is holding a picture, or has finished or stalled, and the clock moves on.
        if (!changed) {
            nanosleep(&pause, NULL);
            if (++idle < 100) continue;
        }
        idle = 0;
        if (info->audio_rate) {
            size_t want = (size_t)((time + step) * info->audio_rate) - (size_t)(vnvideo_audio_time(video) * info->audio_rate);
            size_t got = vnvideo_read_audio(video, sound, want > 48000 ? 48000 : want);
            for (size_t i = 0; i < got * (size_t)info->audio_channels; i++)
                out->sound = fmax(out->sound, fabs(sound[i]));
        }
        time += step;
        clock = info->audio_rate ? vnvideo_audio_time(video) : time;
        if (vnvideo_error(video)) break;
    }
    out->seconds = time;
    out->width = info->width;
    out->height = info->height;
    if (vnvideo_error(video)) printf("%s: %s\n", path, vnvideo_error(video));
    vnvideo_close(video);
    free(sound);
    fclose(src.file);
    return 1;
}

static int write_rate_zero_copy(const char *from, char *path, size_t path_size) {
    FILE *in = fopen(from, "rb");
    if (!in) return 0;
    uint8_t data[1 << 16];
    size_t size = fread(data, 1, sizeof data, in);
    fclose(in);
    int patched = 0;
    for (size_t i = 0; !patched && i + 8 <= size; i++) {
        if (memcmp(data + i, "\0\0\1\xB3", 4)) continue;
        data[i + 7] &= 0xF0;
        patched = 1;
    }
    const char *dir = getenv("TMPDIR");
    snprintf(path, path_size, "%s/vnvideo-rate0-XXXXXX", dir && *dir ? dir : "/tmp");
    int fd = mkstemp(path);
    if (fd < 0) return 0;
    FILE *out = fdopen(fd, "wb");
    int ok = out && fwrite(data, 1, size, out) == size;
    if (out) fclose(out);
    return ok && patched;
}

static int write_big_mp3_copy(const char *from, char *path, size_t path_size, int repeats) {
    FILE *in = fopen(from, "rb");
    if (!in) return 0;
    static uint8_t data[1 << 16], kept[1 << 16], sound[1 << 16], header[16];
    size_t size = fread(data, 1, sizeof data, in), kept_size = 0, sound_size = 0, header_size = 0;
    fclose(in);
    for (size_t i = 0; i + 6 <= size && !memcmp(data + i, "\0\0\1", 3);) {
        size_t length = data[i + 3] == 0xBA ? 12 : 6 + ((size_t)data[i + 4] << 8 | data[i + 5]);
        if (i + length > size) break;
        if (data[i + 3] != 0xC0) {
            memcpy(kept + kept_size, data + i, length);
            kept_size += length;
        } else {
            size_t at = i + 6;
            while (at < i + length && data[at] == 0xFF) at++;
            if ((data[at] & 0xC0) == 0x40) at += 2;
            at += (data[at] & 0xF0) == 0x20 ? 5 : (data[at] & 0xF0) == 0x30 ? 10 : 1;
            if (!header_size && at - (i + 6) <= sizeof header) {
                header_size = at - (i + 6);
                memcpy(header, data + i + 6, header_size);
            }
            memcpy(sound + sound_size, data + at, i + length - at);
            sound_size += i + length - at;
        }
        i += length;
    }
    size_t packet = header_size + sound_size * (size_t)repeats;
    if (!header_size || !sound_size || packet > 0xFFFF) return 0;
    const char *dir = getenv("TMPDIR");
    snprintf(path, path_size, "%s/vnvideo-bigmp3-XXXXXX", dir && *dir ? dir : "/tmp");
    int fd = mkstemp(path);
    if (fd < 0) return 0;
    FILE *out = fdopen(fd, "wb");
    if (!out) return 0;
    uint8_t start[6] = {0, 0, 1, 0xC0, (uint8_t)(packet >> 8), (uint8_t)packet};
    int ok = fwrite(kept, 1, kept_size, out) == kept_size && fwrite(start, 1, 6, out) == 6 &&
             fwrite(header, 1, header_size, out) == header_size;
    for (int i = 0; ok && i < repeats; i++) ok = fwrite(sound, 1, sound_size, out) == sound_size;
    fclose(out);
    return ok && packet > 32 * 1024;
}

static int near(int value, int expected) {
    return abs(value - expected) <= 8;
}

static void builtin(const char *dir) {
    char path[1024];
    result r;
    vnvideo_info info;

    snprintf(path, sizeof path, "%s/red-tone.mpg", dir);
    check(play(path, 0, 10, &r, &info), "MPEG-1 opens");
    check(info.width == 96 && info.height == 64 && fabs(info.fps - 30) < 0.01, "MPEG-1 size and rate");
    check(info.audio_rate == 44100 && info.audio_channels == 2, "MP2 sound format");
    check(r.frames >= 28 && r.frames <= 30, "MPEG-1 frame count");
    check(near(r.first[0], 192) && near(r.first[1], 32) && near(r.first[2], 64) && r.first[3] == 255, "MPEG-1 colors");
    check(r.sound > 0.08, "MP2 sound decoded");
    check(r.seconds < 1.2, "MPEG-1 ends after its last frame");

    char rate_zero[1024];
    check(write_rate_zero_copy(path, rate_zero, sizeof rate_zero), "MPEG-1 copy with frame rate code 0 written");
    check(play(rate_zero, 0, 10, &r, &info), "MPEG-1 with frame rate code 0 opens");
    check(fabs(info.fps - 30) < 0.01 && r.ended && r.frames >= 28 && r.seconds < 1.2,
          "MPEG-1 with frame rate code 0 plays at 30 fps and ends");
    unlink(rate_zero);

    snprintf(path, sizeof path, "%s/red-elementary.mpg", dir);
    check(play(path, 0, 10, &r, &info), "bare MPEG-1 video opens");
    check(info.width == 96 && info.height == 64 && fabs(info.fps - 30) < 0.01 && info.audio_rate == 0,
          "bare MPEG-1 video size, rate and no sound");
    check(r.frames >= 28 && r.frames <= 30, "bare MPEG-1 video frame count");
    check(near(r.first[0], 192) && near(r.first[1], 32) && near(r.first[2], 64), "bare MPEG-1 video colors");
    check(r.ended && r.seconds < 1.2, "bare MPEG-1 video ends after its last frame");
    check(play(path, 1, 2.5, &r, &info) && r.frames >= 60, "looping bare MPEG-1 video runs on");

    snprintf(path, sizeof path, "%s/red-tone-mp3.mpg", dir);
    check(play(path, 0, 10, &r, &info), "MPEG-1 with MP3 opens");
    check(info.width == 96 && info.height == 64 && fabs(info.fps - 30) < 0.01, "MPEG-1 with MP3 size and rate");
    check(info.audio_rate == 48000 && info.audio_channels == 2, "MP3 sound format");
    check(r.frames >= 28 && r.frames <= 30, "MPEG-1 with MP3 frame count");
    check(near(r.first[0], 192) && near(r.first[1], 32) && near(r.first[2], 64), "MPEG-1 with MP3 colors");
    check(r.sound > 0.08, "MP3 sound decoded");
    check(r.ended && r.seconds >= 0.95 && r.seconds < 1.2, "MPEG-1 with MP3 ends with its sound");
    snprintf(path, sizeof path, "%s/red-tone-mp3-mono.mpg", dir);
    check(play(path, 0, 10, &r, &info), "MPEG-1 with mono MP3 opens");
    check(info.audio_rate == 44100 && info.audio_channels == 2, "mono MP3 is played as stereo");
    check(r.sound > 0.08, "mono MP3 sound decoded");
    snprintf(path, sizeof path, "%s/red-tone-mp3.mpg", dir);
    check(play(path, 1, 2.5, &r, &info), "looping MPEG-1 with MP3 opens");
    check(r.frames >= 60 && r.sound > 0.08, "looping MPEG-1 with MP3 runs on with sound");
    char big_mp3[1024];
    check(write_big_mp3_copy(path, big_mp3, sizeof big_mp3, 5), "MPEG-1 copy with one 40 KiB MP3 packet written");
    check(play(big_mp3, 0, 20, &r, &info), "MPEG-1 with one 40 KiB MP3 packet opens");
    check(r.ended && r.sound > 0.08 && r.seconds >= 4.5 && r.seconds < 5.6, "a 40 KiB MP3 packet plays all 5 s of its sound");
    unlink(big_mp3);

    snprintf(path, sizeof path, "%s/red-tone.ogv", dir);
    check(play(path, 0, 10, &r, &info), "Theora with Opus opens");
    check(info.width == 96 && info.height == 64 && fabs(info.fps - 30) < 0.01, "Theora size and rate");
    check(info.audio_rate == 48000 && info.audio_channels == 2, "Opus sound format");
    check(r.frames >= 29 && r.frames <= 31, "Theora frame count");
    check(near(r.first[0], 192) && near(r.first[1], 32) && near(r.first[2], 64), "Theora colors");
    check(r.sound > 0.08, "Opus sound decoded");

    // A picture region smaller than the coded frame, and no sound.
    snprintf(path, sizeof path, "%s/green.ogv", dir);
    check(play(path, 0, 10, &r, &info), "silent Theora opens");
    check(info.width == 98 && info.height == 66 && info.audio_rate == 0, "picture region and no sound");
    check(r.frames == 12, "silent Theora frame count");
    check(near(r.first[0], 32) && near(r.first[1], 192) && near(r.first[2], 64), "picture region colors");

    // A looping movie keeps going past its end.
    check(play(path, 1, 2, &r, &info), "looping Theora opens");
    check(r.frames >= 47 && r.seconds >= 2, "looping movie runs on");
    snprintf(path, sizeof path, "%s/red-tone.mpg", dir);
    check(play(path, 1, 2.5, &r, &info), "looping MPEG-1 opens");
    check(r.frames >= 60, "looping MPEG-1 runs on");

    // Sound that ends long before the picture: the movie still plays to its last frame and ends.
    snprintf(path, sizeof path, "%s/short-sound.ogv", dir);
    check(play(path, 0, 10, &r, &info), "short sound opens");
    check(r.ended && r.frames >= 58 && r.seconds >= 1.95 && r.seconds < 2.5,
          "a movie whose sound ends early plays to its end");
    snprintf(path, sizeof path, "%s/short-sound.mpg", dir);
    check(play(path, 0, 10, &r, &info), "short MPEG sound opens");
    check(r.ended && r.frames >= 56 && r.seconds >= 1.95 && r.seconds < 2.5,
          "an MPEG-1 movie whose sound ends early plays to its end");

    // One picture and 8 s of sound: playback starts though the frame ring never fills, and lasts as long as the sound.
    snprintf(path, sizeof path, "%s/long-sound.ogv", dir);
    check(play(path, 0, 20, &r, &info), "long sound opens");
    check(r.ended && r.frames == 1 && r.seconds >= 7.9 && r.seconds < 8.5,
          "a movie whose sound outlasts its picture plays it all");

    // Repeated frames at the end still count toward the movie's length.
    snprintf(path, sizeof path, "%s/held-end.ogv", dir);
    check(play(path, 0, 10, &r, &info), "held ending opens");
    check(r.ended && r.seconds >= 0.99 && r.seconds < 1.2, "repeated last frames count toward the movie's length");

    char garbage[] = "/dev/null";
    check(!play(garbage, 0, 1, &r, &info), "an empty file is refused");
    printf(failures ? "%d failures\n" : "all vnvideo checks passed\n", failures);
}

int main(int argc, char **argv) {
    if (argc >= 3 && !strcmp(argv[1], "-play")) {
        for (int i = 2; i < argc; i++) {
            result r;
            vnvideo_info info;
            double start = now();
            if (!play(argv[i], 0, 1e9, &r, &info)) {
                failures++;
                continue;
            }
            double spent = now() - start;
            printf("%s: %dx%d %.3f fps, sound %d Hz x%d, %d frames over %.2f s, peak %.3f, decoded at %.0f fps\n",
                   argv[i], info.width, info.height, info.fps, info.audio_rate, info.audio_channels, r.frames,
                   r.seconds, r.sound, r.frames / spent);
        }
        return failures != 0;
    }
    if (argc != 2) {
        fprintf(stderr, "usage: vnvideo_test <testdata dir> | -play <movie>...\n");
        return 2;
    }
    builtin(argv[1]);
    return failures != 0;
}
