#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/godot.hpp>

#include "client/extension/battle_sim.hpp"
#include "client/extension/campaign_sim.hpp"

namespace {

void initialize(godot::ModuleInitializationLevel level) {
  if (level != godot::MODULE_INITIALIZATION_LEVEL_SCENE) return;
  GDREGISTER_CLASS(client::CampaignSim);  // First, because battles refer to it.
  GDREGISTER_CLASS(client::BattleSim);
}

void terminate(godot::ModuleInitializationLevel) {}

}  // namespace

// Godot looks this function up by name; see client/tpv.gdextension.
extern "C" GDExtensionBool GDE_EXPORT
tpv_extension_init(GDExtensionInterfaceGetProcAddress get_proc_address,
                   GDExtensionClassLibraryPtr library, GDExtensionInitialization* initialization) {
  godot::GDExtensionBinding::InitObject init(get_proc_address, library, initialization);
  init.register_initializer(initialize);
  init.register_terminator(terminate);
  init.set_minimum_library_initialization_level(godot::MODULE_INITIALIZATION_LEVEL_SCENE);
  return init.init();
}
