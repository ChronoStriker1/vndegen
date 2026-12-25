#ifndef CARCHIVE_STREAM_H
#define CARCHIVE_STREAM_H

#include "CArchive.h"

struct carchive_stream {
    int64_t length;
    int64_t position;
    const char *kind;
};

int64_t carchive_seek(struct archive *a, void *client, int64_t offset, int whence);
int64_t carchive_skip(struct archive *a, void *client, int64_t request);

#endif
