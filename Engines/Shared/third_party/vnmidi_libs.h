// The libraries vnmidi.c compiles into itself: TinySoundFont, TinyMidiLoader, and stb_vorbis, which TinySoundFont uses
// to decode SF3 samples. Their functions get internal linkage, or a vnmidi_ prefix, so an engine that compiles its own
// copies links beside vnmidi without duplicate symbols. The pragma keeps the compiler's warnings about upstream code,
// which stays unmodified, out of builds that turn warnings into errors.
#pragma GCC system_header
// GCC reports this one after inlining, where the system header no longer hides it.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#endif

#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#define STB_VORBIS_PREFIX vnmidi_
#include "stb_vorbis_names.h"
#define TSF_STATIC
#define TML_STATIC
#include "stb_vorbis/stb_vorbis.c"
#define TSF_IMPLEMENTATION
#include "tsf/tsf.h"
#define TML_IMPLEMENTATION
#include "tsf/tml.h"
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif
