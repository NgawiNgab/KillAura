#include "kaura/KillAuraMod.h"

#include <cstdio>
#include <dlfcn.h>
#include <filesystem>
#include <fstream>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

#include "kaura/AuraConfig.h"
#include "kaura/re/Hooks.h"
#include "kaura/re/Logger.h"
#include "pl/ModMenu.hpp"

namespace kaura {

namespace {
constexpr const char *kModId = "apollon_killaura";
constexpr const char *kModuleId = "apollon_killaura.main";
constexpr const char *kButtonId = "apollon_killaura.aura_btn";

// Config default strings seeded from the live settings so registration
// (current_value = default_value) always shows the true state in the menu.
std::string boolVal(bool v) { return v ? "1" : "0"; }
std::string intVal(int v) { return std::to_string(v); }
// Shortest round-trip decimal ("3.0", "3.5") — matches how the JSON config
// serializes the same values.
std::string floatVal(float v) { return nlohmann::json(v).dump(); }
std::string listVal(const std::vector<std::string> &v) {
    std::string out;
    for (std::size_t i = 0; i < v.size(); ++i) {
        if (i) out += ',';
        out += v[i];
    }
    return out;
}

// Minimal sword SVG used by the floating shortcut buttons.
constexpr const char *kSwordSvg =
    "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' width='24' "
    "height='24'><path fill='%23ffffff' d='M6.92 5 5 6.92l3.16 3.16-2.34 "
    "2.34 5.02 5.02 2.34-2.34L16.34 18 18.26 16.08 6.92 5zM19 5l-2.34 "
    "2.34-1.42-1.42-1.18 1.18 4.24 4.24 1.18-1.18-1.42-1.42L19 5z'/></svg>";

std::filesystem::path configFilePath(ll::mod::NativeMod &self) {
    return self.getConfigDir() / kConfigFileName;
}

// unregisterModule/unregisterButton take std::string_view, whose mangled
// name depends on the libc++ ABI flavor (__ndk1 vs __1) libpreloader.so was
// built with. Resolving them dynamically (trying both spellings) keeps every
// link-time pl::/ll:: import free of std-type mangling, so dlopen cannot
// fail on a toolchain/ABI variance again.
template <typename Fn>
Fn resolveAnyOf(const std::initializer_list<const char *> &names) {
    for (const char *n : names) {
        if (void *p = dlsym(RTLD_DEFAULT, n)) return reinterpret_cast<Fn>(p);
    }
    return nullptr;
}

void unregisterModmenuModule(std::string_view moduleId) {
    using Fn = void (*)(std::string_view);
    const auto fn = resolveAnyOf<Fn>({
        // libstdc++ / libc++ default (__1) flavor:
        "_ZN2pl7modmenu16unregisterModuleESt17basic_string_viewIcSt11char_"
        "traitsIcEE",
        // NDK libc++ __ndk1 flavor:
        "_ZN2pl7modmenu16unregisterModuleENSt3__117basic_string_viewIcNS1_"
        "11char_traitsIcEEEE",
        "_ZN2pl7modmenu16unregisterModuleENSt6__ndk117basic_string_viewIcNS1_"
        "11char_traitsIcEEEE",
    });
    if (fn != nullptr) {
        fn(moduleId);
    } else {
        re::logWarn("pl::modmenu::unregisterModule unavailable; module stays "
                    "registered");
    }
}

void unregisterModmenuButton(std::string_view buttonId) {
    using Fn = void (*)(std::string_view);
    const auto fn = resolveAnyOf<Fn>({
        "_ZN2pl7modmenu16unregisterButtonESt17basic_string_viewIcSt11char_"
        "traitsIcEE",
        "_ZN2pl7modmenu16unregisterButtonENSt3__117basic_string_viewIcNS1_"
        "11char_traitsIcEEEE",
        "_ZN2pl7modmenu16unregisterButtonENSt6__ndk117basic_string_viewIcNS1_"
        "11char_traitsIcEEEE",
    });
    if (fn != nullptr) {
        fn(buttonId);
    } else {
        re::logWarn("pl::modmenu::unregisterButton unavailable; button stays "
                    "registered");
    }
}
} // namespace

KillAuraMod &KillAuraMod::instance() {
    static KillAuraMod inst;
    return inst;
}

bool KillAuraMod::loadConfigFile() {
    std::error_code ec;
    std::filesystem::create_directories(self_.getConfigDir(), ec);
    const auto path = configFilePath(self_);
    std::ifstream in(path, std::ios::binary);
    if (!in.good()) {
        // First run: write the defaults.
        saveConfigFile();
        return true;
    }
    std::string text((std::istreambuf_iterator<char>(in)),
                     std::istreambuf_iterator<char>());
    if (!deserializeConfig(text, settings_)) {
        re::logWarn("config.json parse failed; keeping defaults");
        return false;
    }
    return true;
}

bool KillAuraMod::saveConfigFile() {
    std::error_code ec;
    std::filesystem::create_directories(self_.getConfigDir(), ec);
    std::ofstream out(configFilePath(self_), std::ios::binary | std::ios::trunc);
    if (!out.good()) return false;
    out << serializeConfig(settings_);
    return true;
}

void KillAuraMod::pushSettingsToEngine() { re::HookManager::instance().updateSettings(settings_); }

void KillAuraMod::applyKillAuraState(bool on, bool resyncMenu) {
    // Single funnel for every KillAura writer (ModMenu toggle, floating
    // button StateChanged, always-on keybind). One state, one engine push,
    // one JSON save — the surfaces cannot diverge.
    settings_.killAura = on;
    pushSettingsToEngine();
    saveConfigFile();
    if (resyncMenu) syncMenuState();
}

void KillAuraMod::syncMenuState() {
    if (!menuRegistered_) return;
    // UnregisterModule also drops linked buttons (preloader semantics), so
    // rebuild both. Registration re-seeds every config current_value from
    // settings_ (current_value = default_value) and ButtonInfo.defaultVisible
    // from killAuraShortcut — the only way to push C++-initiated state into
    // the ModMenu display (the SDK has no setConfig/setButtonState API).
    unregisterModmenuModule(kModuleId); // also removes kButtonId
    menuRegistered_ = false;
    registerMenu();
}

void KillAuraMod::registerMenu() {
    if (menuRegistered_) return;
    // A key-up may have been missed while the module was disarmed; never let
    // a stale edge swallow the first press after (re)registration.
    keybindWasDown_ = false;
    using namespace pl::modmenu;

    ModuleBuilder b(kModuleId, "Apollon KillAura");
    b.description("KillAura / killItems / antiBot ported 1:1 from Apollon "
                  "(libReverseSigma) for Minecraft 1.26.66.1")
        .modId(kModId)
        // Module switch = "controls armed" (Java persists this pref and
        // re-asserts it over native state, so C++ never drives it). While
        // armed, the keybind works even with killAura off — always-on.
        .defaultEnabled(moduleArmed_)
        .onToggle([this](std::string_view, bool enabled) {
            moduleArmed_ = enabled;
            if (!enabled) {
                // Hiding the controls must not leave the aura running.
                applyKillAuraState(false, /*resyncMenu=*/true);
            } else {
                syncMenuState(); // re-seed current_value + button visibility
            }
        })
        .onConfigChanged(
            [this](std::string_view, std::string_view key, std::string_view value) {
                if (!applyConfigKey(settings_, std::string(key), std::string(value)))
                    return;
                pushSettingsToEngine();
                saveConfigFile();
                if (key == "killAuraShortcut") {
                    // Entry 2 of the SSOT pair: shortcut-button visibility.
                    syncMenuState(); // re-seeds ButtonInfo.defaultVisible
                }
                // "killAura" (entry 1) needs no resync: the preloader already
                // stored current_value before invoking this callback.
            })
        .onKeybind([this](std::string_view, std::string_view key, bool isDown) {
            if (key != "killAuraKey") return;
            if (isDown && !keybindWasDown_) {
                applyKillAuraState(!settings_.killAura, /*resyncMenu=*/true);
            }
            keybindWasDown_ = isDown;
        })
        // Core controls — keys mirror sigma's config parser. Defaults are
        // seeded from settings_ so the menu always shows the true state.
        .config("killAura", "Kill Aura", ConfigType::Toggle,
                boolVal(settings_.killAura))
        // Radio option labels follow the verified engine mapping
        // (0 Single, 1 Multi, 2 Switch — 2 has no sigma branch).
        .config("auraType", "Aura Type", ConfigType::Radio,
                intVal(static_cast<int>(settings_.auraType)), "Single,Multi,Switch",
                "", "killAura")
        .config("killRange", "Kill Range", ConfigType::SliderFloat,
                floatVal(settings_.killRange), "1.0", "8.0", "killAura")
        .config("minKillAuraCPS", "Min CPS", ConfigType::SliderInt,
                intVal(settings_.minKillAuraCps), "1", "30", "killAura")
        .config("maxKillAuraCPS", "Max CPS", ConfigType::SliderInt,
                intVal(settings_.maxKillAuraCps), "1", "30", "killAura")
        .config("rotations", "Rotations", ConfigType::Toggle,
                boolVal(settings_.rotations), "", "", "killAura")
        .config("rotationsRange", "Rotations Range", ConfigType::SliderFloat,
                floatVal(settings_.rotationsRange), "0.0", "180.0", "rotations")
        .config("swing", "Swing", ConfigType::Toggle, boolVal(settings_.swing), "",
                "", "killAura")
        .config("hurtCheck", "Hurt Check", ConfigType::Toggle,
                boolVal(settings_.hurtCheck), "", "", "killAura")
        .config("emulateNativeAttack", "Emulate Native Attack",
                ConfigType::Toggle, boolVal(settings_.emulateNativeAttack), "",
                "", "killAura")
        // Always-on shortcut key (Android key code, "0" = unbound). Fires
        // from pl::input key dispatch whenever the module is armed — no
        // menu-open requirement, independent of the killAura toggle.
        .config("killAuraKey", "Kill Aura Key", ConfigType::Keybind,
                settings_.killAuraKey, "", "", "killAura")
        // Sub-modules.
        .config("killItems", "Kill Near Items", ConfigType::Toggle,
                boolVal(settings_.killItems))
        .config("antiBot", "Anti Bot", ConfigType::Toggle,
                boolVal(settings_.antiBot))
        .config("friendList", "Friend List", ConfigType::Text,
                listVal(settings_.friendList))
        .config("botList", "Bot List", ConfigType::Text,
                listVal(settings_.botList), "", "", "antiBot")
        // Entry 2 of the SSOT pair: controls the floating button's visibility
        // (ButtonInfo.defaultVisible). killItemsShortcut stays an authentic
        // Apollon key: a second button would mirror the module's enabled
        // state (the SDK's only button-state channel), not killItems.
        .config("killAuraShortcut", "Kill Aura Shortcut Button",
                ConfigType::Toggle, boolVal(settings_.killAuraShortcut))
        .config("killItemsShortcut", "Kill Items Shortcut Button",
                ConfigType::Toggle, boolVal(settings_.killItemsShortcut));

    menuRegistered_ = b.registerModule();
    if (!menuRegistered_) {
        re::logError("failed to register the ModMenu module");
        return;
    }

    // Floating SVG shortcut button (replaces sigma's nativeKeyHandler hook).
    // The launcher places newly registered buttons at screen center by
    // default (InbuiltOverlayManager#showExternalButtonsForModule) and shows
    // it only while moduleArmed && defaultVisible.
    ButtonBuilder btn(kButtonId, "Kill Aura Shortcut");
    btn.moduleId(kModuleId)
        .modId(kModId)
        .label("Aura")
        .behavior(ButtonBehavior::Toggle)
        .defaultVisible(settings_.killAuraShortcut)
        .svgIcon(kSwordSvg)
        .onEvent([this](std::string_view, ButtonEvent event, float value) {
            if (event == ButtonEvent::StateChanged) {
                // Java already flipped the button's visual before dispatching;
                // adopting value keeps button <-> state consistent by
                // construction, then the resync pushes it to the menu.
                applyKillAuraState(value != 0.0f, /*resyncMenu=*/true);
            }
        });
    if (!btn.registerButton()) {
        re::logError("failed to register the floating shortcut button");
    }
}

void KillAuraMod::unregisterMenu() {
    if (!menuRegistered_) return;
    unregisterModmenuModule(kModuleId);
    unregisterModmenuButton(kButtonId);
    menuRegistered_ = false;
}

bool KillAuraMod::load(ll::mod::ModContext &context) {
    self_.getLogger().info("ApollonKillAura loading (1.26.66.1 port of libReverseSigma)");

    std::error_code ec;
    std::filesystem::create_directories(self_.getConfigDir(), ec);
    std::filesystem::create_directories(self_.getDataDir(), ec);
    loadConfigFile();
    return true;
}

bool KillAuraMod::enable(ll::mod::ModContext &context) {
    pushSettingsToEngine();
    re::HookManager::instance().install(settings_);
    hooksInstalled_ = true;
    registerMenu();
    self_.getLogger().info("ApollonKillAura enabled");
    return true;
}

bool KillAuraMod::disable(ll::mod::ModContext &context) {
    unregisterMenu();
    if (hooksInstalled_) {
        re::HookManager::instance().uninstall();
        hooksInstalled_ = false;
    }
    self_.getLogger().info("ApollonKillAura disabled");
    return true;
}

bool KillAuraMod::unload(ll::mod::ModContext &context) {
    saveConfigFile();
    self_.getLogger().info("ApollonKillAura unloaded");
    return true;
}

} // namespace kaura
