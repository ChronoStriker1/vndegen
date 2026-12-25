#include <stdio.h>
#include <stdlib.h>

#include "sgplay.h"

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: sgplay gameDir [saveDir]\n");
        return 2;
    }
    VNSmileGameConfig cfg = {.gameDir = argv[1], .saveDir = argc > 2 ? argv[2] : NULL, .audioRate = 44100, .logPath = "/dev/stderr", .fallbackFont = getenv("SG_FALLBACK_FONT")};
    char err[512];
    VNSmileGame *game = vnsmilegame_open(&cfg, err, sizeof err);
    if (!game) {
        fprintf(stderr, "%s\n", err);
        return 1;
    }
    sgplay_loop(game, vnsmilegame_title(game), true);
    vnsmilegame_close(game);
    return 0;
}
