#pragma once

// ApollonKillAura — native LeviLauncher mod (pl::Mod / PL_REGISTER_MOD).
// 1:1 port of the libReverseSigma KillAura + killItems + antiBot modules for
// Minecraft Bedrock 1.26.66.1 (arm64-v8a).
//
// No Dear ImGui, no JNI menu layer, no JNI_OnLoad export: all user surface is
// pl::modmenu modules + a floating SVG shortcut button (ButtonBuilder).
//
// UI single source of truth (2-entry SSOT pattern):
//   - settings_.killAura is the ONLY KillAura on/off state. The ModMenu
//     "Kill Aura" toggle, the floating button (StateChanged) and the always-on
//     keybind all funnel through applyKillAuraState(), so the button and the
//     ModMenu can never disagree.
//   - settings_.killAuraShortcut is the ONLY shortcut-button visibility state
//     (ButtonInfo.defaultVisible, re-seeded via syncMenuState()).
//   - The pl::modmenu module switch itself is Java-pref-backed (the launcher
//     persists `external_module_enabled_<id>` and re-asserts it over native
//     state), so it is treated as "controls armed": default-enabled, tracked
//     in moduleArmed_, and never driven from C++. While armed, the keybind
//     fires regardless of killAura — that is the "always-on" guarantee.

#include <string>

#include "kaura/AuraCore.h"
#include "kaura/AuraTypes.h"
#include "pl/Mod.hpp"

namespace kaura {

class KillAuraMod {
public:
    static KillAuraMod &instance();

    bool load(ll::mod::ModContext &context);
    bool enable(ll::mod::ModContext &context);
    bool disable(ll::mod::ModContext &context);
    bool unload(ll::mod::ModContext &context);

    [[nodiscard]] ll::mod::NativeMod &self() { return self_; }
    AuraSettings &settings() { return settings_; }

private:
    KillAuraMod() : self_(*ll::mod::NativeMod::current()) {}

    ll::mod::NativeMod &self_;
    AuraSettings settings_{};
    bool hooksInstalled_{false};
    bool menuRegistered_{false};
    bool moduleArmed_{true};      // last known ModMenu module-switch state
    bool keybindWasDown_{false};  // edge detection for the always-on keybind

    bool loadConfigFile();
    bool saveConfigFile();
    void registerMenu();
    void unregisterMenu();
    void syncMenuState();
    void applyKillAuraState(bool on, bool resyncMenu);
    void pushSettingsToEngine();
};

} // namespace kaura
