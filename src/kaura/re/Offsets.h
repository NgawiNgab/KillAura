#pragma once

// ============================================================================
// ApollonKillAura — reverse-engineered offsets for Minecraft Bedrock 1.26.66.1
// (arm64-v8a).
//
// The original values were extracted from libReverseSigma.so (Apollon engine,
// orig. target 1.26.60.4) by emulating its obfuscated JNI_OnLoad decoder under
// Unicorn ARM64 (research/KILLAURA_1_26_60_RE.md). Every RVA below was then
// re-resolved to 1.26.66.1 by byte-level matching between the two
// libminecraftpe.so builds (24/24 side-by-side identical per target) — see
// research/KILLAURA_1_26_66_1_1TO1.md for the full OLD→NEW map, vtable
// indices, and the component-ID base+RVA contract.
//
// NOTE: these are build-specific. The resolver verifies the expected prologue
// bytes in memory before any hook is installed (fail-safe if Mojang ships an
// update).
// ============================================================================

#include <cstdint>

namespace kaura::re {

// ---- hooked functions (detour targets) ------------------------------------
// sigma detour 0x0ABB30 (KillAura engine, orig slot sigma+0x35AEB0)
constexpr std::uint32_t RVA_NORMAL_TICK = 0x0AF5EB10u;
// sigma detour 0x0AB7D4 (rotations injector, orig slot sigma+0x35AEA8)
constexpr std::uint32_t RVA_ROTATION_APPLY = 0x103840B4u;

// ---- called functions (decoded from sigma's fn-pointer table) --------------
constexpr std::uint32_t RVA_ACTOR_LIST_FETCH = 0x10B17048u; // ldr x0,[x0,#0x478]
constexpr std::uint32_t RVA_ACTOR_TYPE_ID = 0x10B142B8u;
constexpr std::uint32_t RVA_GAMEMODE_ATTACK = 0x1009D7D8u;
constexpr std::uint32_t RVA_GET_COMPONENT = 0x0FDAC830u;
constexpr std::uint32_t RVA_INTERACTION_CHECK = 0x0FD8ED54u;
constexpr std::uint32_t RVA_GET_NAME_COMPONENT = 0x0FD88E08u;
constexpr std::uint32_t RVA_ACTOR_CLASSIFIER = 0x101C39B0u;
constexpr std::uint32_t RVA_SWING = 0x0AF61428u;
constexpr std::uint32_t RVA_ENA_A = 0x09B6BD74u;
constexpr std::uint32_t RVA_ENA_B = 0x09B94E38u;

// ---- struct member offsets -------------------------------------------------
constexpr std::uint64_t OFF_LP_LEVEL = 0x1F0;        // LocalPlayer -> Level*
constexpr std::uint64_t OFF_LP_GAMEMODE = 0xA08;     // LocalPlayer -> GameMode*
constexpr std::uint64_t OFF_LP_INTERACTION = 0xCA8;  // interaction component
constexpr std::uint64_t OFF_LP_STATEVECTOR = 0x228;  // Vec3 position
constexpr std::uint64_t OFF_ACTOR_POS = 0x228;       // Vec3 position
constexpr std::uint64_t OFF_ACTOR_AABB = 0x230;      // AABB component ptr (actor[0x46])
constexpr std::uint64_t OFF_ACTOR_NAME = 0xB28;      // embedded libc++ string (actor[0x165])
constexpr std::uint64_t OFF_ACTOR_HURT_TIME = 0x1B4; // int
constexpr std::uint64_t OFF_ACTOR_ROTATION = 0x238;  // Vec2 {yaw, pitch}
constexpr std::uint64_t OFF_ACTOR_UNKNOWN_48C = 0x48C;
constexpr std::uint64_t OFF_LEVEL_ACTOR_SUBSYS = 0x1D8; // level[0x3B] attack-desc owner
constexpr std::uint64_t OFF_LEVEL_ACTORMGR = 0x478;     // Level::mActorManager
constexpr std::uint64_t OFF_AABB_WIDTH = 0x18;          // float (also antiBot check)
constexpr std::uint64_t OFF_AABB_HEIGHT = 0x1C;         // float (also antiBot check)
constexpr std::uint64_t OFF_COMPONENT_HEALTH = 0x7C;    // float inside health comp
constexpr std::uint64_t OFF_NAMECOMP_STRING = 0x48;     // std::string inside name comp
constexpr std::uint64_t OFF_ACTOR_TAG_VECTOR = 0x140;   // tag vector ptr (sigma FUN_001AECD0)

// libc++ std::string layout (SSO): byte0 & 1 ? long {cap,size,data} : short {size<<1, data}
constexpr std::uint64_t STR_LONG_SIZE = 0x8;
constexpr std::uint64_t STR_LONG_DATA = 0x10;
constexpr std::uint64_t STR_SHORT_DATA = 0x1;

// ---- expected in-memory prologues (first 16 bytes; captured on 1.26.60,
// re-extracted at the 1.26.66.1 RVAs and byte-identical) ---------------------
extern const unsigned char PROLOGUE_NORMAL_TICK[16];
extern const unsigned char PROLOGUE_ROTATION_APPLY[16];
extern const unsigned char PROLOGUE_ACTOR_LIST[16];
extern const unsigned char PROLOGUE_GAMEMODE_ATTACK[16];
extern const unsigned char PROLOGUE_SWING[16];
extern const unsigned char PROLOGUE_GET_COMPONENT[16];
extern const unsigned char PROLOGUE_GET_NAME[16];

} // namespace kaura::re
