#include "stream.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

enum { WINDOW_BUFFER = 1 << 20 };

struct window {
    struct carchive_stream stream;
    FILE *file;
    int64_t start;
    unsigned char buffer[WINDOW_BUFFER];
};

int64_t carchive_seek(struct archive *a, void *client, int64_t offset, int whence) {
    struct carchive_stream *s = client;
    int64_t target = whence == SEEK_SET ? offset : whence == SEEK_CUR ? s->position + offset : s->length + offset;
    if (target < 0) {
        archive_set_error(a, EINVAL, "Seek before the start of the %s", s->kind);
        return -1;
    }
    s->position = target > s->length ? s->length : target;
    return s->position;
}

int64_t carchive_skip(struct archive *a, void *client, int64_t request) {
    struct carchive_stream *s = client;
    int64_t before = s->position;
    if (carchive_seek(a, client, request, SEEK_CUR) < 0) return 0;
    return s->position - before;
}

static ssize_t window_read(struct archive *a, void *client, const void **out) {
    struct window *w = client;
    *out = w->buffer;
    int64_t left = w->stream.length - w->stream.position;
    if (left <= 0) return 0;
    size_t count = left < WINDOW_BUFFER ? (size_t)left : WINDOW_BUFFER;
    if (fseeko(w->file, (off_t)(w->start + w->stream.position), SEEK_SET) != 0) {
        archive_set_error(a, EIO, "The file could not be read");
        return -1;
    }
    size_t got = fread(w->buffer, 1, count, w->file);
    if (got == 0) {
        archive_set_error(a, EIO, "The file could not be read");
        return -1;
    }
    w->stream.position += (int64_t)got;
    return (ssize_t)got;
}

static int window_close(struct archive *a, void *client) {
    struct window *w = client;
    (void)a;
    fclose(w->file);
    free(w);
    return ARCHIVE_OK;
}

int carchive_open_window(struct archive *a, const char *path, int64_t start) {
    struct window *w = calloc(1, sizeof *w);
    if (!w) return ARCHIVE_FATAL;
    w->file = fopen(path, "rb");
    if (!w->file || fseeko(w->file, 0, SEEK_END) != 0) {
        if (w->file) fclose(w->file);
        free(w);
        archive_set_error(a, ENOENT, "The file could not be opened");
        return ARCHIVE_FATAL;
    }
    int64_t size = ftello(w->file);
    if (start < 0 || start > size) {
        fclose(w->file);
        free(w);
        archive_set_error(a, EINVAL, "The archive starts past the end of the file");
        return ARCHIVE_FATAL;
    }
    w->start = start;
    w->stream.length = size - start;
    w->stream.kind = "archive";
    archive_read_set_read_callback(a, window_read);
    archive_read_set_skip_callback(a, carchive_skip);
    archive_read_set_seek_callback(a, carchive_seek);
    archive_read_set_close_callback(a, window_close);
    archive_read_set_callback_data(a, w);
    return archive_read_open1(a);
}
