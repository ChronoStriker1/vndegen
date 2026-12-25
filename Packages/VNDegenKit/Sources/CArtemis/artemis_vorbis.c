// The Ogg Vorbis decoder for the Artemis engine's audio: stb_vorbis (third_party/stb_vorbis.c, MIT or public domain).
// Its functions are global, and the NScripter engine compiles its own copy into the same app, so this copy takes
// names of its own. artemis_vorbis.h declares the one the engine calls.
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#define STB_VORBIS_PREFIX artemis_
#include "../../../../Engines/Shared/third_party/stb_vorbis_names.h"
#include "third_party/stb_vorbis.c"
