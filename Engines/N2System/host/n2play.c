// Plays a N2System game in an SDL window on Linux, for testing by hand. Not part of the app.
//   n2play <gameDir> [saveDir]
#include "vnn2.h"

#define VNPLAY_NAME "n2play"
#define VNPLAY_TYPE VNN2
#define VNPLAY_CONFIG VNN2Config
#define VNPLAY_PREFIX vnn2_
#define VNPLAY_MOUSE_LEFT VNN2_MOUSE_LEFT
#define VNPLAY_MOUSE_RIGHT VNN2_MOUSE_RIGHT
#define VNPLAY_FONTS_DIR N2_FONTS_DIR
#define VNPLAY_W 800
#define VNPLAY_H 600
#include "vnplay.h"
