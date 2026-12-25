#pragma once
#include <map>

#include "game.h"

namespace s4 {

struct AudioChannel {
    int handle = 0;
};

inline int audioHandleOf(std::map<int, AudioChannel> &chans, int ch) {
    auto it = chans.find(ch);
    return it == chans.end() ? 0 : it->second.handle;
}

inline void audioUnprepare(std::map<int, AudioChannel> &chans, int ch) {
    if (int h = audioHandleOf(chans, ch)) game().audio.close(h);
    chans.erase(ch);
}

#define S4_AUDIO_HLL(lib, musicMap, soundMap)                                                                          \
    S4_HLL(lib, Music_Unprepare) { audioUnprepare(musicMap, c.i(0)); c.retInt(1); }                                    \
    S4_HLL(lib, Music_Play) { game().audio.play(audioHandleOf(musicMap, c.i(0))); c.retInt(1); }                       \
    S4_HLL(lib, Music_Stop) { game().audio.stop(audioHandleOf(musicMap, c.i(0))); c.retInt(1); }                       \
    S4_HLL(lib, Music_IsPlay) { c.retInt(game().audio.playing(audioHandleOf(musicMap, c.i(0)))); }                     \
    S4_HLL(lib, Music_SetLoopCount) { game().audio.setLoops(audioHandleOf(musicMap, c.i(0)), c.i(1)); c.retInt(1); }   \
    S4_HLL(lib, Music_GetLoopCount) { c.retInt(game().audio.loops(audioHandleOf(musicMap, c.i(0)))); }                 \
    S4_HLL(lib, Music_Pause) { game().audio.pause(audioHandleOf(musicMap, c.i(0)), true); c.retInt(1); }               \
    S4_HLL(lib, Music_Restart) { game().audio.pause(audioHandleOf(musicMap, c.i(0)), false); c.retInt(1); }            \
    S4_HLL(lib, Music_IsPause) { c.retInt(game().audio.paused(audioHandleOf(musicMap, c.i(0)))); }                     \
    S4_HLL(lib, Music_Fade) { game().audio.fade(audioHandleOf(musicMap, c.i(0)), c.i(1), c.i(2), c.i(3)); c.retInt(1); } \
    S4_HLL(lib, Music_StopFade) { game().audio.stopFade(audioHandleOf(musicMap, c.i(0))); c.retInt(1); }               \
    S4_HLL(lib, Music_IsFade) { c.retInt(game().audio.fading(audioHandleOf(musicMap, c.i(0)))); }                      \
    S4_HLL(lib, Music_GetPos) { c.retInt(int32_t(game().audio.positionMs(audioHandleOf(musicMap, c.i(0))))); }         \
    S4_HLL(lib, Music_GetLength) { c.retInt(int32_t(game().audio.lengthMs(audioHandleOf(musicMap, c.i(0))))); }        \
    S4_HLL(lib, Music_Seek) { game().audio.seekMs(audioHandleOf(musicMap, c.i(0)), c.i(1)); c.retInt(1); }             \
    S4_HLL(lib, Sound_Unprepare) { audioUnprepare(soundMap, c.i(0)); c.retInt(1); }                                    \
    S4_HLL(lib, Sound_Play) { game().audio.play(audioHandleOf(soundMap, c.i(0))); c.retInt(1); }                       \
    S4_HLL(lib, Sound_Stop) { game().audio.stop(audioHandleOf(soundMap, c.i(0))); c.retInt(1); }                       \
    S4_HLL(lib, Sound_IsPlay) { c.retInt(game().audio.playing(audioHandleOf(soundMap, c.i(0)))); }                     \
    S4_HLL(lib, Sound_Fade) { game().audio.fade(audioHandleOf(soundMap, c.i(0)), c.i(1), c.i(2), c.i(3)); c.retInt(1); } \
    S4_HLL(lib, Sound_StopFade) { game().audio.stopFade(audioHandleOf(soundMap, c.i(0))); c.retInt(1); }               \
    S4_HLL(lib, Sound_IsFade) { c.retInt(game().audio.fading(audioHandleOf(soundMap, c.i(0)))); }                      \
    S4_HLL(lib, Sound_GetTimeLength) { c.retInt(int32_t(game().audio.lengthMs(audioHandleOf(soundMap, c.i(0))))); }

}  // namespace s4
