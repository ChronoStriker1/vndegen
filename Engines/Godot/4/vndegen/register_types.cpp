#include "register_types.h"

#include <vngd.h>

#include "../../vngd_exports.h"
#include "../../vngd_steam.h"
#include "vngd_eos.h"

bool vngd::steam_wanted = false;
bool vngd::eos::wanted = false;
static vngd::Steam *steam = nullptr;
static vngd::eos::IEOSStandIn *eos = nullptr;

void initialize_vndegen_module(ModuleInitializationLevel p_level) {
	if (p_level == MODULE_INITIALIZATION_LEVEL_SCENE && vngd::steam_wanted) {
		GDREGISTER_CLASS(vngd::Steam);
		steam = memnew(vngd::Steam);
		Engine::get_singleton()->add_singleton(Engine::Singleton("Steam", steam));
	}
	if (p_level == MODULE_INITIALIZATION_LEVEL_SCENE && vngd::eos::wanted) {
		eos = vngd::eos::start();
	}
}

void uninitialize_vndegen_module(ModuleInitializationLevel p_level) {
	if (p_level == MODULE_INITIALIZATION_LEVEL_SCENE && steam) {
		Engine::get_singleton()->remove_singleton("Steam");
		memdelete(steam);
		steam = nullptr;
	}
	if (p_level == MODULE_INITIALIZATION_LEVEL_SCENE && eos) {
		Engine::get_singleton()->remove_singleton("IEOS");
		memdelete(eos);
		eos = nullptr;
	}
}
