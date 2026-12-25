// vnvideo: MPEG-1 and Ogg Theora movies for the native engines. See vnvideo.h.
//
// One decode thread per movie decodes in stream order, video and sound interleaved by time, into a ring of RGBA
// frames and a ring of float samples. It waits while either ring is full, so it runs a few frames ahead of the host.
#define _POSIX_C_SOURCE 200809L
#include "vnvideo.h"

#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "third_party/vnvideo_libs.h"

#include <ogg/ogg.h>
#include <opus.h>
#include <theora/theoradec.h>

enum {
    FRAME_SLOTS = 4,
    // Opus packets hold at most 120 ms, 5760 samples a channel at 48 kHz.
    OPUS_MAX_FRAMES = 5760,
    AUDIO_SECONDS = 4,
    READ_CHUNK = 64 * 1024,
};

typedef enum { FORMAT_MPEG, FORMAT_OGG } format_t;

enum { MP3_LOW = 8 * 1024, MP3_PACKET_MAX = 64 * 1024, MP3_BUFFER = MP3_LOW + MP3_PACKET_MAX };

typedef struct read_cursor {
    struct vnvideo *video;
    uint64_t position;
} read_cursor;

typedef struct mp3_state {
    read_cursor cursor;
    plm_demux_t *demux;
    drmp3dec decoder;
    uint8_t bytes[MP3_BUFFER];
    size_t length;
    int ended;
    float pcm[DRMP3_MAX_SAMPLES_PER_FRAME];
    float stereo[DRMP3_MAX_SAMPLES_PER_FRAME];
} mp3_state;

typedef struct ogg_state {
    ogg_sync_state sync;
    ogg_stream_state video_stream, audio_stream;
    int has_video_stream, has_audio_stream;
    th_info info;
    th_comment comment;
    th_setup_info *setup;
    th_dec_ctx *decoder;
    // A data packet read while the headers were being parsed, decoded first.
    ogg_packet first_video;
    unsigned char *first_video_data;
    OpusDecoder *opus;
    int opus_skip;
    int eof;
} ogg_state;

struct vnvideo {
    vnvideo_read_fn read;
    void *user;
    uint64_t size;
    read_cursor cursor;
    int loop;
    format_t format;
    vnvideo_info info;

    plm_t *plm;
    plm_video_t *elementary;
    mp3_state *mp3;
    ogg_state ogg;

    // Decode thread side: time decoded so far in this pass, and the clock offset of earlier passes of a loop.
    double video_time, audio_time, base;
    // The end of this pass's last frame, repeated frames included, and whether its sound stream has ended, after which
    // the sound is padded with silence up to the picture so the sound clock never stops short of it.
    double pass_end;
    int sound_ended;
    uint64_t audio_frames_decoded;
    float *pcm;

    pthread_t thread;
    pthread_mutex_t lock;
    pthread_cond_t wake;
    int stop, done;
    char error[160];

    // Frame ring: `count` decoded frames from `head`, each with the time it is due.
    uint8_t *slots[FRAME_SLOTS];
    double due[FRAME_SLOTS];
    int head, count;
    uint8_t *current;
    double current_due;
    // When the last frame of the last pass ends, set as decoding finishes, and whether the picture stream has ended.
    double end_time;
    int video_ended;
    int has_current;
    // Nothing is handed out until the frame ring first fills, the picture stream ends, the sound buffer is half full,
    // or decoding ends, so playback starts with frames in hand, even when the decoder starts slowly while the engine
    // loads a screen.
    atomic_int started;

    // Sound ring of interleaved floats.
    float *audio;
    size_t audio_capacity;
    _Atomic size_t audio_head, audio_tail;
    _Atomic uint64_t audio_frames_out;

    float *mix_buf;
    size_t mix_cap, mix_have;
    double mix_pos;
    _Atomic uint64_t mix_played, mix_consumed;
    atomic_int mix_out_rate;
};

// MARK: Reading

static int64_t read_at(read_cursor *c, void *buffer, size_t length) {
    vnvideo *v = c->video;
    if (!length || c->position >= v->size) return 0;
    if (length > v->size - c->position) length = (size_t)(v->size - c->position);
    int64_t got = v->read(v->user, c->position, buffer, length);
    if (got > 0) c->position += (uint64_t)got;
    return got;
}

// pl_mpeg's buffer, filled from the read callback as its own file callbacks fill it from a FILE.
static void buffer_load(plm_buffer_t *buffer, void *user) {
    read_cursor *c = user;
    if (buffer->discard_read_bytes) plm_buffer_discard_read_bytes(buffer);
    int64_t got = read_at(c, buffer->bytes + buffer->length, buffer->capacity - buffer->length);
    if (got > 0) buffer->length += (size_t)got;
    else buffer->has_ended = 1;
}

static void buffer_seek(plm_buffer_t *buffer, size_t offset, void *user) {
    (void)buffer;
    ((read_cursor *)user)->position = offset;
}

static size_t buffer_tell(plm_buffer_t *buffer, void *user) {
    (void)buffer;
    return (size_t)((read_cursor *)user)->position;
}

// MARK: Pixels

// Rec. 601 video range YCbCr 4:2:0 to RGBA, the colors MPEG-1 and Theora both use. `x0` and `y0` place the picture
// inside the planes, as Theora's picture region does.
static void yuv420_to_rgba(const uint8_t *y_plane, int y_stride, const uint8_t *cb_plane, int cb_stride,
                           const uint8_t *cr_plane, int cr_stride, int x0, int y0, int width, int height,
                           uint8_t *out) {
    for (int row = 0; row < height; row++) {
        const uint8_t *ys = y_plane + (size_t)(y0 + row) * y_stride + x0;
        const uint8_t *cbs = cb_plane + (size_t)((y0 + row) >> 1) * cb_stride;
        const uint8_t *crs = cr_plane + (size_t)((y0 + row) >> 1) * cr_stride;
        uint8_t *o = out + (size_t)row * width * 4;
        for (int x = 0; x < width; x++) {
            int c = (x0 + x) >> 1;
            int luma = 298 * (ys[x] - 16), cb = cbs[c] - 128, cr = crs[c] - 128;
            int r = (luma + 409 * cr + 128) >> 8;
            int g = (luma - 100 * cb - 208 * cr + 128) >> 8;
            int b = (luma + 516 * cb + 128) >> 8;
            o[0] = (uint8_t)(r < 0 ? 0 : r > 255 ? 255 : r);
            o[1] = (uint8_t)(g < 0 ? 0 : g > 255 ? 255 : g);
            o[2] = (uint8_t)(b < 0 ? 0 : b > 255 ? 255 : b);
            o[3] = 255;
            o += 4;
        }
    }
}

// MARK: Handing over

static void fail(vnvideo *v, const char *reason) {
    pthread_mutex_lock(&v->lock);
    if (!v->error[0]) snprintf(v->error, sizeof v->error, "%s", reason);
    pthread_mutex_unlock(&v->lock);
}

// The slot the next frame decodes into, after waiting for room. NULL when the movie is closing.
static uint8_t *free_slot(vnvideo *v) {
    pthread_mutex_lock(&v->lock);
    while (!v->stop && v->count == FRAME_SLOTS) pthread_cond_wait(&v->wake, &v->lock);
    uint8_t *slot = v->stop ? NULL : v->slots[(v->head + v->count) % FRAME_SLOTS];
    pthread_mutex_unlock(&v->lock);
    return slot;
}

static size_t audio_fill(vnvideo *v) {
    return atomic_load(&v->audio_tail) - atomic_load(&v->audio_head);
}

static int ready(vnvideo *v);

static void push_frame(vnvideo *v, double due) {
    pthread_mutex_lock(&v->lock);
    v->due[(v->head + v->count) % FRAME_SLOTS] = due;
    v->count++;
    ready(v);
    pthread_mutex_unlock(&v->lock);
}

static void end_video(vnvideo *v) {
    v->video_time = INFINITY;
    pthread_mutex_lock(&v->lock);
    v->video_ended = 1;
    ready(v);
    pthread_cond_broadcast(&v->wake);
    pthread_mutex_unlock(&v->lock);
}

// Queues interleaved samples, waiting for room. Returns 0 when the movie is closing.
static int push_audio(vnvideo *v, const float *samples, size_t frames) {
    size_t channels = (size_t)v->info.audio_channels, total = frames * channels;
    size_t tail = atomic_load(&v->audio_tail);
    pthread_mutex_lock(&v->lock);
    while (!v->stop && v->audio_capacity - (tail - atomic_load(&v->audio_head)) < total) {
        struct timespec until;
        clock_gettime(CLOCK_REALTIME, &until);
        until.tv_nsec += 5000000;
        if (until.tv_nsec >= 1000000000) {
            until.tv_nsec -= 1000000000;
            until.tv_sec++;
        }
        pthread_cond_timedwait(&v->wake, &v->lock, &until);
    }
    int stop = v->stop;
    pthread_mutex_unlock(&v->lock);
    if (stop) return 0;
    size_t at = tail % v->audio_capacity, first = v->audio_capacity - at < total ? v->audio_capacity - at : total;
    memcpy(v->audio + at, samples, first * sizeof(float));
    memcpy(v->audio, samples + first, (total - first) * sizeof(float));
    atomic_store(&v->audio_tail, tail + total);
    if (!atomic_load(&v->started)) {
        pthread_mutex_lock(&v->lock);
        ready(v);
        pthread_mutex_unlock(&v->lock);
    }
    v->audio_frames_decoded += frames;
    v->audio_time = (double)v->audio_frames_decoded / v->info.audio_rate - v->base;
    return 1;
}

// Once the sound stream has ended, pads it with a frame's worth of silence at a time, through the end of the
// picture's last frame, then stops it. Returns 0 when the movie is closing.
static int pad_sound(vnvideo *v) {
    size_t frames = (size_t)ceil(v->info.audio_rate / v->info.fps);
    if (!isfinite(v->video_time)) {
        // The picture has ended: pad only up to the end of its last frame.
        double left = v->pass_end - v->audio_time;
        if (left <= 0) {
            v->audio_time = INFINITY;
            return 1;
        }
        size_t needed = (size_t)ceil(left * v->info.audio_rate);
        if (needed < frames) frames = needed;
    }
    if (frames > OPUS_MAX_FRAMES) frames = OPUS_MAX_FRAMES;
    memset(v->pcm, 0, frames * (size_t)v->info.audio_channels * sizeof(float));
    return push_audio(v, v->pcm, frames);
}

// MARK: MPEG-1

static int mp3_fill(mp3_state *m) {
    while (!m->ended && m->length < MP3_LOW) {
        plm_packet_t *packet = plm_demux_decode(m->demux);
        if (!packet) {
            m->ended = 1;
            break;
        }
        if (packet->type != PLM_DEMUX_PACKET_AUDIO_1) continue;
        size_t take = packet->length < MP3_BUFFER - m->length ? packet->length : MP3_BUFFER - m->length;
        memcpy(m->bytes + m->length, packet->data, take);
        m->length += take;
    }
    return m->length > 0;
}

static int mp3_decode(mp3_state *m, drmp3dec_frame_info *info) {
    for (;;) {
        mp3_fill(m);
        if (!m->length) return 0;
        int samples = drmp3dec_decode_frame(&m->decoder, m->bytes, (int)m->length, m->pcm, info);
        size_t used = (size_t)info->frame_bytes;
        if (used > m->length) used = m->length;
        if (!used && m->ended) {
            m->length = 0;
            return 0;
        }
        memmove(m->bytes, m->bytes + used, m->length - used);
        m->length -= used;
        if (samples > 0) return samples;
        if (!used) return 0;
    }
}

static void mp3_rewind(mp3_state *m) {
    plm_demux_rewind(m->demux);
    drmp3dec_init(&m->decoder);
    m->length = 0;
    m->ended = 0;
}

static int mpeg_layer3(vnvideo *v) {
    mp3_state *m = calloc(1, sizeof *m);
    if (!m) return 0;
    m->cursor.video = v;
    plm_buffer_t *buffer = plm_buffer_create_with_callbacks(buffer_load, buffer_seek, buffer_tell, (size_t)v->size, &m->cursor);
    m->demux = buffer ? plm_demux_create(buffer, 1) : NULL;
    if (!m->demux) {
        free(m);
        return 0;
    }
    drmp3dec_init(&m->decoder);
    mp3_fill(m);
    int layer3 = 0;
    for (size_t i = 0; i + 1 < m->length; i++)
        if (m->bytes[i] == 0xFF && (m->bytes[i + 1] & 0xE0) == 0xE0) {
            layer3 = ((m->bytes[i + 1] >> 1) & 3) == 1;
            break;
        }
    drmp3dec_frame_info info;
    if (!layer3 || mp3_decode(m, &info) <= 0 || info.sample_rate <= 0) {
        plm_demux_destroy(m->demux);
        free(m);
        return 0;
    }
    mp3_rewind(m);
    v->mp3 = m;
    v->info.audio_rate = info.sample_rate;
    v->info.audio_channels = 2;
    return 1;
}

static int mpeg_open_elementary(vnvideo *v) {
    plm_buffer_t *buffer = plm_buffer_create_with_callbacks(buffer_load, buffer_seek, buffer_tell, (size_t)v->size, &v->cursor);
    v->elementary = buffer ? plm_video_create_with_buffer(buffer, 1) : NULL;
    if (!v->elementary || !plm_video_has_header(v->elementary)) return 0;
    v->info.width = plm_video_get_width(v->elementary);
    v->info.height = plm_video_get_height(v->elementary);
    v->info.fps = plm_video_get_framerate(v->elementary);
    return v->info.width > 0 && v->info.height > 0 && v->info.fps > 0;
}

static int mpeg_open(vnvideo *v, int elementary) {
    if (elementary) return mpeg_open_elementary(v);
    plm_buffer_t *buffer = plm_buffer_create_with_callbacks(buffer_load, buffer_seek, buffer_tell, (size_t)v->size, &v->cursor);
    v->plm = plm_create_with_buffer(buffer, 1);
    if (v->plm && plm_get_num_audio_streams(v->plm) > 0 && mpeg_layer3(v)) {
        plm_set_audio_enabled(v->plm, 0);
        if (v->plm->audio_decoder) plm_audio_destroy(v->plm->audio_decoder);
        v->plm->audio_decoder = NULL;
        v->plm->audio_buffer = NULL;
    }
    // The system header's stream counts. plm_probe, which scans packets instead, misses the video stream behind a
    // callback buffer.
    if (!v->plm || !plm_has_headers(v->plm) || plm_get_num_video_streams(v->plm) == 0) return 0;
    plm_set_loop(v->plm, 0);
    v->info.width = plm_get_width(v->plm);
    v->info.height = plm_get_height(v->plm);
    v->info.fps = plm_get_framerate(v->plm);
    if (!v->mp3 && plm_get_num_audio_streams(v->plm) > 0) {
        plm_set_audio_enabled(v->plm, 1);
        plm_set_audio_stream(v->plm, 0);
        v->info.audio_rate = plm_get_samplerate(v->plm);
        v->info.audio_channels = 2;
    } else if (!v->mp3) {
        plm_set_audio_enabled(v->plm, 0);
    }
    return v->info.width > 0 && v->info.height > 0 && v->info.fps > 0;
}

// Decodes the next frame or block of sound, whichever is due first. Returns 0 at the end of the stream.
static int mpeg_step(vnvideo *v) {
    if (isfinite(v->audio_time) && v->audio_time <= v->video_time) {
        if (v->sound_ended) return pad_sound(v);
        if (v->mp3) {
            drmp3dec_frame_info info;
            int frames = mp3_decode(v->mp3, &info);
            if (frames > 0) {
                const float *pcm = v->mp3->pcm;
                if (info.channels == 1) {
                    for (int i = 0; i < frames; i++) v->mp3->stereo[i * 2] = v->mp3->stereo[i * 2 + 1] = pcm[i];
                    pcm = v->mp3->stereo;
                }
                return push_audio(v, pcm, (size_t)frames);
            }
            v->sound_ended = 1;
            return 1;
        }
        plm_samples_t *samples = plm_decode_audio(v->plm);
        if (samples) return push_audio(v, samples->interleaved, samples->count);
        v->sound_ended = 1;
        return 1;
    }
    if (!isfinite(v->video_time)) return 0;
    uint8_t *slot = free_slot(v);
    if (!slot) return 0;
    plm_frame_t *frame = v->elementary ? plm_video_decode(v->elementary) : plm_decode_video(v->plm);
    if (!frame) {
        end_video(v);
        return isfinite(v->audio_time);
    }
    yuv420_to_rgba(frame->y.data, (int)frame->y.width, frame->cb.data, (int)frame->cb.width, frame->cr.data,
                   (int)frame->cr.width, 0, 0, v->info.width, v->info.height, slot);
    v->video_time = frame->time;
    v->pass_end = frame->time + 1.0 / v->info.fps;
    push_frame(v, v->base + frame->time);
    return 1;
}

static void mpeg_rewind(vnvideo *v) {
    if (v->elementary) {
        plm_video_rewind(v->elementary);
        return;
    }
    plm_rewind(v->plm);
    if (v->mp3) mp3_rewind(v->mp3);
}

// MARK: Ogg Theora and Opus

// Feeds the next page to the stream it belongs to. Returns 0 at the end of the file.
static int ogg_next_page(vnvideo *v) {
    ogg_state *s = &v->ogg;
    ogg_page page;
    while (ogg_sync_pageout(&s->sync, &page) != 1) {
        if (s->eof) return 0;
        char *buffer = ogg_sync_buffer(&s->sync, READ_CHUNK);
        int64_t got = read_at(&v->cursor, buffer, READ_CHUNK);
        if (got <= 0) {
            s->eof = 1;
            continue;
        }
        ogg_sync_wrote(&s->sync, (long)got);
    }
    int serial = ogg_page_serialno(&page);
    if (s->has_video_stream && serial == s->video_stream.serialno) ogg_stream_pagein(&s->video_stream, &page);
    else if (s->has_audio_stream && serial == s->audio_stream.serialno) ogg_stream_pagein(&s->audio_stream, &page);
    return 1;
}

static int ogg_next_packet(vnvideo *v, ogg_stream_state *stream, ogg_packet *packet) {
    while (ogg_stream_packetout(stream, packet) != 1)
        if (!ogg_next_page(v)) return 0;
    return 1;
}

static void ogg_close_streams(ogg_state *s) {
    if (s->decoder) th_decode_free(s->decoder);
    if (s->setup) th_setup_free(s->setup);
    th_comment_clear(&s->comment);
    th_info_clear(&s->info);
    if (s->opus) opus_decoder_destroy(s->opus);
    if (s->has_video_stream) ogg_stream_clear(&s->video_stream);
    if (s->has_audio_stream) ogg_stream_clear(&s->audio_stream);
    free(s->first_video_data);
    ogg_sync_clear(&s->sync);
    memset(s, 0, sizeof *s);
}

// Reads the beginning-of-stream pages, keeps the first Theora and the first Opus stream, and parses their headers.
// The movie's format goes to `info`, so a loop that reopens the stream leaves the published format alone.
static int ogg_open(vnvideo *v, vnvideo_info *info, char *error, size_t error_size) {
    ogg_state *s = &v->ogg;
    memset(s, 0, sizeof *s);
    ogg_sync_init(&s->sync);
    th_info_init(&s->info);
    th_comment_init(&s->comment);
    int theora_headers = 0, opus_headers = 0, channels = 0;
    // Beginning-of-stream pages come first in an Ogg file, one per stream.
    for (;;) {
        ogg_page page;
        if (ogg_sync_pageout(&s->sync, &page) != 1) {
            char *buffer = ogg_sync_buffer(&s->sync, READ_CHUNK);
            int64_t got = read_at(&v->cursor, buffer, READ_CHUNK);
            if (got <= 0) break;
            ogg_sync_wrote(&s->sync, (long)got);
            continue;
        }
        if (!ogg_page_bos(&page)) {
            // A data page: give it to its stream and stop looking for new streams.
            int serial = ogg_page_serialno(&page);
            if (s->has_video_stream && serial == s->video_stream.serialno) ogg_stream_pagein(&s->video_stream, &page);
            if (s->has_audio_stream && serial == s->audio_stream.serialno) ogg_stream_pagein(&s->audio_stream, &page);
            break;
        }
        ogg_stream_state stream;
        ogg_stream_init(&stream, ogg_page_serialno(&page));
        ogg_stream_pagein(&stream, &page);
        ogg_packet packet;
        if (ogg_stream_packetout(&stream, &packet) != 1) {
            ogg_stream_clear(&stream);
            continue;
        }
        if (!s->has_video_stream && th_decode_headerin(&s->info, &s->comment, &s->setup, &packet) > 0) {
            s->video_stream = stream;
            s->has_video_stream = 1;
            theora_headers = 1;
        } else if (!s->has_audio_stream && packet.bytes >= 19 && !memcmp(packet.packet, "OpusHead", 8)) {
            channels = packet.packet[9];
            s->opus_skip = packet.packet[10] | packet.packet[11] << 8;
            s->audio_stream = stream;
            s->has_audio_stream = 1;
            opus_headers = 1;
        } else {
            // Vorbis sound and other streams aren't played.
            ogg_stream_clear(&stream);
        }
    }
    if (!s->has_video_stream) {
        snprintf(error, error_size, "no Theora video stream");
        return 0;
    }
    // Theora has three header packets. The packet after them is the first frame, kept for the decode thread.
    ogg_packet packet;
    while (theora_headers < 3) {
        if (!ogg_next_packet(v, &s->video_stream, &packet)) break;
        int result = th_decode_headerin(&s->info, &s->comment, &s->setup, &packet);
        if (result < 0) break;
        if (result == 0) {
            s->first_video_data = malloc((size_t)packet.bytes);
            if (!s->first_video_data) break;
            memcpy(s->first_video_data, packet.packet, (size_t)packet.bytes);
            s->first_video = packet;
            s->first_video.packet = s->first_video_data;
            theora_headers = 3;
            break;
        }
        theora_headers++;
    }
    if (theora_headers < 3 || !s->setup) {
        snprintf(error, error_size, "incomplete Theora headers");
        return 0;
    }
    if (s->info.pixel_fmt != TH_PF_420) {
        snprintf(error, error_size, "Theora pixel format %d isn't 4:2:0", s->info.pixel_fmt);
        return 0;
    }
    s->decoder = th_decode_alloc(&s->info, s->setup);
    if (!s->decoder) {
        snprintf(error, error_size, "the Theora decoder could not start");
        return 0;
    }
    info->width = (int)s->info.pic_width;
    info->height = (int)s->info.pic_height;
    info->fps = s->info.fps_denominator ? (double)s->info.fps_numerator / s->info.fps_denominator : 30;
    // Opus has a second header, its tags, which carries nothing the decoder needs.
    if (s->has_audio_stream && opus_headers == 1 && ogg_next_packet(v, &s->audio_stream, &packet)) {
        int status = 0;
        if (channels >= 1 && channels <= 2) s->opus = opus_decoder_create(48000, channels, &status);
        if (s->opus && status == OPUS_OK) {
            info->audio_rate = 48000;
            info->audio_channels = channels;
        }
    }
    if (s->has_audio_stream && !s->opus) {
        ogg_stream_clear(&s->audio_stream);
        s->has_audio_stream = 0;
    }
    return 1;
}

static int ogg_step(vnvideo *v) {
    ogg_state *s = &v->ogg;
    ogg_packet packet;
    if (isfinite(v->audio_time) && v->audio_time <= v->video_time) {
        if (v->sound_ended) return pad_sound(v);
        if (!ogg_next_packet(v, &s->audio_stream, &packet)) {
            v->sound_ended = 1;
            return 1;
        } else {
            int frames = opus_decode_float(s->opus, packet.packet, (opus_int32)packet.bytes, v->pcm, OPUS_MAX_FRAMES, 0);
            if (frames < 0) return 1;
            const float *start = v->pcm;
            // The encoder's pre-skip: samples at the start that are only there to prime the decoder.
            int skip = s->opus_skip < frames ? s->opus_skip : frames;
            s->opus_skip -= skip;
            start += (size_t)skip * (size_t)v->info.audio_channels;
            return frames == skip || push_audio(v, start, (size_t)(frames - skip));
        }
    }
    if (!isfinite(v->video_time)) return 0;
    if (s->first_video.packet) {
        packet = s->first_video;
        s->first_video.packet = NULL;
    } else if (!ogg_next_packet(v, &s->video_stream, &packet)) {
        end_video(v);
        return isfinite(v->audio_time);
    }
    double due = v->video_time;
    v->video_time += 1.0 / v->info.fps;
    v->pass_end = v->video_time;
    // A duplicate frame repeats the last picture, which the host keeps showing.
    if (th_decode_packetin(s->decoder, &packet, NULL) != 0) return 1;
    th_ycbcr_buffer planes;
    if (th_decode_ycbcr_out(s->decoder, planes) != 0) return 1;
    uint8_t *slot = free_slot(v);
    if (!slot) return 0;
    yuv420_to_rgba(planes[0].data, planes[0].stride, planes[1].data, planes[1].stride, planes[2].data, planes[2].stride,
                   (int)s->info.pic_x, (int)s->info.pic_y, v->info.width, v->info.height, slot);
    push_frame(v, v->base + due);
    return 1;
}

static int ogg_rewind(vnvideo *v) {
    ogg_close_streams(&v->ogg);
    v->cursor.position = 0;
    vnvideo_info info = {0};
    char error[64];
    return ogg_open(v, &info, error, sizeof error);
}

// MARK: Decode thread

// Each pass of a movie starts both clocks at 0. A movie without sound never waits for it.
static void reset_clocks(vnvideo *v) {
    v->video_time = 0;
    v->audio_time = v->info.audio_rate ? 0 : INFINITY;
    v->pass_end = 0;
    v->sound_ended = 0;
}

static void *decode_thread(void *argument) {
    vnvideo *v = argument;
    reset_clocks(v);
    for (;;) {
        int more = v->format == FORMAT_MPEG ? mpeg_step(v) : ogg_step(v);
        pthread_mutex_lock(&v->lock);
        int stop = v->stop;
        pthread_mutex_unlock(&v->lock);
        if (stop) break;
        if (more) continue;
        if (!v->loop) break;
        // Start over, with the clock running on from the end of this pass.
        double length = v->pass_end;
        if (v->info.audio_rate) {
            double sound = (double)v->audio_frames_decoded / v->info.audio_rate - v->base;
            if (sound > length) length = sound;
        }
        if (length <= 0) {
            fail(v, "a looping movie decoded nothing");
            break;
        }
        v->base += length;
        reset_clocks(v);
        if (v->format == FORMAT_MPEG) mpeg_rewind(v);
        else if (!ogg_rewind(v)) {
            fail(v, "a looping movie could not start over");
            break;
        }
    }
    pthread_mutex_lock(&v->lock);
    v->end_time = v->base + v->pass_end;
    v->done = 1;
    ready(v);
    pthread_cond_broadcast(&v->wake);
    pthread_mutex_unlock(&v->lock);
    return NULL;
}

// MARK: Interface

static void destroy(vnvideo *v) {
    if (v->plm) plm_destroy(v->plm);
    if (v->elementary) plm_video_destroy(v->elementary);
    if (v->mp3) {
        plm_demux_destroy(v->mp3->demux);
        free(v->mp3);
    }
    if (v->format == FORMAT_OGG) ogg_close_streams(&v->ogg);
    for (int i = 0; i < FRAME_SLOTS; i++) free(v->slots[i]);
    free(v->current);
    free(v->audio);
    free(v->pcm);
    free(v->mix_buf);
    pthread_mutex_destroy(&v->lock);
    pthread_cond_destroy(&v->wake);
    free(v);
}

vnvideo *vnvideo_open(vnvideo_read_fn read, void *user, uint64_t size, int loop, char *error, size_t error_size) {
    char ignored[8];
    if (!error || !error_size) error = ignored, error_size = sizeof ignored;
    error[0] = 0;
    vnvideo *v = calloc(1, sizeof *v);
    if (!v) return NULL;
    v->read = read;
    v->user = user;
    v->size = size;
    v->cursor.video = v;
    v->loop = loop;
    pthread_mutex_init(&v->lock, NULL);
    pthread_cond_init(&v->wake, NULL);
    uint8_t magic[4] = {0};
    if (read_at(&v->cursor, magic, 4) != 4) {
        snprintf(error, error_size, "the movie is empty");
        destroy(v);
        return NULL;
    }
    v->cursor.position = 0;
    int opened;
    if (!memcmp(magic, "OggS", 4)) {
        v->format = FORMAT_OGG;
        opened = ogg_open(v, &v->info, error, error_size);
    } else if (magic[0] == 0 && magic[1] == 0 && magic[2] == 1 && (magic[3] == 0xBA || magic[3] == 0xB3)) {
        v->format = FORMAT_MPEG;
        opened = mpeg_open(v, magic[3] == 0xB3);
        if (!opened) snprintf(error, error_size, "not an MPEG-1 movie pl_mpeg can read");
    } else {
        snprintf(error, error_size, "unknown movie format %02x%02x%02x%02x", magic[0], magic[1], magic[2], magic[3]);
        opened = 0;
    }
    size_t pixels = (size_t)v->info.width * (size_t)v->info.height * 4;
    if (opened) {
        for (int i = 0; i < FRAME_SLOTS && opened; i++) opened = (v->slots[i] = malloc(pixels)) != NULL;
        opened = opened && (v->current = malloc(pixels)) != NULL;
        if (v->info.audio_rate) {
            v->audio_capacity = (size_t)v->info.audio_rate * (size_t)v->info.audio_channels * AUDIO_SECONDS;
            v->mix_cap = 16384 * (size_t)v->info.audio_channels;
            opened = opened && (v->audio = malloc(v->audio_capacity * sizeof(float))) != NULL &&
                     (v->pcm = malloc((size_t)OPUS_MAX_FRAMES * 2 * sizeof(float))) != NULL &&
                     (v->mix_buf = malloc(v->mix_cap * sizeof(float))) != NULL;
        }
        if (!opened) snprintf(error, error_size, "out of memory");
    }
    if (opened && pthread_create(&v->thread, NULL, decode_thread, v) != 0) {
        snprintf(error, error_size, "the decode thread could not start");
        opened = 0;
    }
    if (!opened) {
        destroy(v);
        return NULL;
    }
    return v;
}

void vnvideo_get_info(const vnvideo *video, vnvideo_info *info) {
    *info = video->info;
}

// Whether playback may start. The caller holds the lock.
static int ready(vnvideo *v) {
    if (!atomic_load(&v->started) && (v->count == FRAME_SLOTS || v->done || v->video_ended ||
                                      (v->audio_capacity && audio_fill(v) * 2 >= v->audio_capacity)))
        atomic_store(&v->started, 1);
    return atomic_load(&v->started);
}

const uint8_t *vnvideo_frame(vnvideo *v, double time, int *changed) {
    int moved = 0;
    pthread_mutex_lock(&v->lock);
    while (ready(v) && v->count > 0 && (v->due[v->head] <= time || !v->has_current)) {
        // Swap the due frame's buffer with the shown one, so nothing is copied.
        uint8_t *shown = v->current;
        v->current = v->slots[v->head];
        v->slots[v->head] = shown;
        v->current_due = v->due[v->head];
        v->head = (v->head + 1) % FRAME_SLOTS;
        v->count--;
        v->has_current = 1;
        moved = 1;
    }
    if (moved) pthread_cond_broadcast(&v->wake);
    int has = v->has_current;
    pthread_mutex_unlock(&v->lock);
    if (changed) *changed = moved;
    return has ? v->current : NULL;
}

size_t vnvideo_read_audio(vnvideo *v, float *out, size_t frames) {
    if (!v->info.audio_rate || !atomic_load(&v->started)) return 0;
    size_t channels = (size_t)v->info.audio_channels;
    size_t head = atomic_load(&v->audio_head), available = (atomic_load(&v->audio_tail) - head) / channels;
    if (frames > available) frames = available;
    size_t total = frames * channels, at = head % v->audio_capacity;
    size_t first = v->audio_capacity - at < total ? v->audio_capacity - at : total;
    memcpy(out, v->audio + at, first * sizeof(float));
    memcpy(out + first, v->audio, (total - first) * sizeof(float));
    atomic_store(&v->audio_head, head + total);
    atomic_fetch_add(&v->audio_frames_out, frames);
    return frames;
}

double vnvideo_audio_time(vnvideo *v) {
    if (!v->info.audio_rate) return 0;
    return (double)atomic_load(&v->audio_frames_out) / v->info.audio_rate;
}

size_t vnvideo_mix_audio(vnvideo *v, float *out, size_t frames, int out_rate, float volume) {
    int ch = v->info.audio_channels;
    if (v->info.audio_rate <= 0 || ch <= 0 || out_rate <= 0 || !v->mix_buf) return 0;
    double step = (double)v->info.audio_rate / out_rate;
    size_t cap = v->mix_cap / (size_t)ch;
    size_t total = 0;
    uint64_t used_total = 0;
    while (frames > 0) {
        double fit = ((double)cap - 2.0 - v->mix_pos) / step;
        if (!(fit >= 1.0)) break;
        size_t n = fit < (double)frames ? (size_t)fit : frames;
        size_t need = (size_t)(v->mix_pos + (double)n * step) + 2;
        if (need > cap) need = cap;
        if (v->mix_have < need)
            v->mix_have += vnvideo_read_audio(v, v->mix_buf + v->mix_have * (size_t)ch, need - v->mix_have);
        int drained = v->mix_have < need;
        size_t i = 0;
        for (; i < n; i++) {
            size_t k = (size_t)v->mix_pos;
            if (drained ? k >= v->mix_have : k + 1 >= v->mix_have) break;
            float f = (float)(v->mix_pos - (double)k);
            const float *a = v->mix_buf + k * (size_t)ch;
            const float *b = k + 1 < v->mix_have ? a + ch : a;
            float l = a[0] + (b[0] - a[0]) * f;
            float r = ch > 1 ? a[1] + (b[1] - a[1]) * f : l;
            out[i * 2] += l * volume;
            out[i * 2 + 1] += r * volume;
            v->mix_pos += step;
        }
        size_t used = (size_t)v->mix_pos;
        if (used > v->mix_have) used = v->mix_have;
        memmove(v->mix_buf, v->mix_buf + used * (size_t)ch, sizeof(float) * (v->mix_have - used) * (size_t)ch);
        v->mix_have -= used;
        v->mix_pos -= (double)used;
        total += i;
        used_total += used;
        if (i < n) break;
        out += n * 2;
        frames -= n;
    }
    atomic_fetch_add_explicit(&v->mix_played, (uint64_t)total, memory_order_relaxed);
    atomic_fetch_add_explicit(&v->mix_consumed, used_total, memory_order_relaxed);
    atomic_store_explicit(&v->mix_out_rate, out_rate, memory_order_relaxed);
    return total;
}

double vnvideo_mixed_time(const vnvideo *v) {
    if (v->info.audio_rate <= 0) return 0;
    int rate = atomic_load_explicit(&v->mix_out_rate, memory_order_relaxed);
    double p = rate > 0 ? (double)atomic_load_explicit(&v->mix_played, memory_order_relaxed) / rate : 0;
    double c = (double)atomic_load_explicit(&v->mix_consumed, memory_order_relaxed) / v->info.audio_rate;
    return c > p ? c : p;
}

int vnvideo_ended(vnvideo *v, double time) {
    pthread_mutex_lock(&v->lock);
    int ended = v->done && v->count == 0 && audio_fill(v) == 0 && time >= v->end_time;
    pthread_mutex_unlock(&v->lock);
    return ended;
}

const char *vnvideo_error(vnvideo *v) {
    pthread_mutex_lock(&v->lock);
    const char *error = v->error[0] ? v->error : NULL;
    pthread_mutex_unlock(&v->lock);
    return error;
}

void vnvideo_close(vnvideo *v) {
    if (!v) return;
    pthread_mutex_lock(&v->lock);
    v->stop = 1;
    pthread_cond_broadcast(&v->wake);
    pthread_mutex_unlock(&v->lock);
    pthread_join(v->thread, NULL);
    destroy(v);
}
