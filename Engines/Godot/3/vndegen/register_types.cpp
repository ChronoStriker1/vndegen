#include "register_types.h"

#include <vngd.h>

#include "../../vngd_exports.h"
#include "../../vngd_steam.h"

bool vngd::steam_wanted = false;
static vngd::Steam *steam = nullptr;

void register_vndegen_types() {
	if (vngd::steam_wanted) {
		ClassDB::register_class<vngd::Steam>();
		steam = memnew(vngd::Steam);
		Engine::get_singleton()->add_singleton(Engine::Singleton("Steam", steam));
	}
}

// Godot frees the Engine, with its list of singletons, and every registered class when the game stops.
void unregister_vndegen_types() {
	if (steam) {
		memdelete(steam);
		steam = nullptr;
	}
}

#if defined(IPHONE_ENABLED)
// Godot's iOS export generates these for the game's iOS plugins. VNDegen leaves out Godot's iOS platform code, and runs
// Windows games, which have none.
void godot_ios_plugins_initialize() {}
void godot_ios_plugins_deinitialize() {}
#endif
