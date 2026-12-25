// stb_vorbis's functions under names of their own. The NScripter engine compiles its own stb_vorbis into the same app,
// and stb_vorbis's functions are global, so this copy renames them. Include before stb_vorbis.c.
#pragma once
#define STB_VORBIS_PREFIX s4_
#include "../../../../../Engines/Shared/third_party/stb_vorbis_names.h"
