#ifndef SGPLAY_H
#define SGPLAY_H

#include <SDL.h>
#include <stdbool.h>

#include "vnsmilegame.h"

static inline int sgplay_vk(SDL_Keycode k) {
    switch (k) {
    case SDLK_RETURN: case SDLK_KP_ENTER: return 0x0d;
    case SDLK_SPACE: return 0x20;
    case SDLK_ESCAPE: return 0x1b;
    case SDLK_LEFT: return 0x25;
    case SDLK_UP: return 0x26;
    case SDLK_RIGHT: return 0x27;
    case SDLK_DOWN: return 0x28;
    case SDLK_LSHIFT: case SDLK_RSHIFT: return 0x10;
    default:
        if (k >= SDLK_a && k <= SDLK_z) return 'A' + (k - SDLK_a);
        return -1;
    }
}

static inline void sgplay_audio_cb(void *u, Uint8 *stream, int len) {
    vnsmilegame_audio((VNSmileGame *)u, (float *)stream, len / 8);
}

static inline void sgplay_loop(VNSmileGame *game, const char *title, bool withAudio) {
    int w, h;
    vnsmilegame_pixels(game, &w, &h);
    SDL_Init(SDL_INIT_VIDEO | (withAudio ? SDL_INIT_AUDIO : 0));
    SDL_Window *win = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, SDL_WINDOW_RESIZABLE);
    SDL_Renderer *r = SDL_CreateRenderer(win, -1, SDL_RENDERER_PRESENTVSYNC);
    SDL_RenderSetLogicalSize(r, w, h);
    SDL_Texture *tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, w, h);
    SDL_AudioDeviceID dev = 0;
    if (withAudio) {
        SDL_AudioSpec want = {.freq = 44100, .format = AUDIO_F32SYS, .channels = 2, .samples = 1024, .callback = sgplay_audio_cb, .userdata = game}, have;
        dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
        if (dev) SDL_PauseAudioDevice(dev, 0);
    }
    Uint32 last = SDL_GetTicks(), shown = ~0u;
    for (bool running = true; running;) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = false;
            else if ((e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) && !e.key.repeat) {
                int k = sgplay_vk(e.key.keysym.sym);
                if (k >= 0) vnsmilegame_key(game, k, e.type == SDL_KEYDOWN);
            }
        }
        Uint32 now = SDL_GetTicks();
        if (!vnsmilegame_frame(game, now - last)) running = false;
        last = now;
        if (vnsmilegame_frame_serial(game) != shown) {
            shown = vnsmilegame_frame_serial(game);
            SDL_UpdateTexture(tex, NULL, vnsmilegame_pixels(game, &w, &h), w * 4);
        }
        SDL_RenderClear(r);
        SDL_RenderCopy(r, tex, NULL, NULL);
        SDL_RenderPresent(r);
    }
    if (dev) SDL_CloseAudioDevice(dev);
    SDL_Quit();
}

#endif
