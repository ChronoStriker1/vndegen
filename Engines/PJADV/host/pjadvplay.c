#include "vnpjadv.h"
#include <stdlib.h>

#define VNPLAY_NAME "pjadvplay"
#define VNPLAY_TYPE VNPJADV
#define VNPLAY_CONFIG VNPJADVConfig
#define VNPLAY_PREFIX vnpjadv_
#define VNPLAY_MOUSE_LEFT VNPJADV_MOUSE_LEFT
#define VNPLAY_MOUSE_RIGHT VNPJADV_MOUSE_RIGHT
#define VNPLAY_FONTS_DIR PJ_FONTS_DIR
#define VNPLAY_W 1280
#define VNPLAY_H 720
#define VNPLAY_EXTRA_CFG .language = argc > 3 ? atoi(argv[3]) : 1
#include "vnplay.h"
