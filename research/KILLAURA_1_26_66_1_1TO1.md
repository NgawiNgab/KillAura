# KillAura 1.26.60.4 → 1.26.66.1 (arm64-v8a) — 1:1 Address / Offset Map

Cross-version reverse-engineering deliverable for the strict 1:1 port of the Apollon
Client KillAura (`libReverseSigma.so`, orig. target 1.26.60.4) to Minecraft Bedrock
**1.26.66.1** `libminecraftpe.so`. Every value below was obtained by **byte-level
matching** between the two game binaries and by direct disassembly of the sigma engine
— never from the deobfuscation guide's tables (see §7 for the guide discrepancy).

## 1. Binaries

| build | size | sha256 | version string |
|---|---|---|---|
| 1.26.60.4 (OLD) | 342,231,392 B | `4e7f97ecf1989edfaa7ca4805acc907a63bd4c56f1b1965079b2c47f63e3a7c4` | `1.26.60.04_RC3` |
| 1.26.66.1 (NEW) | 342,231,392 B | `3c24bf3a20471be41449f1e5cd9354c657995468e412d1631d9828b3f3824892` | `1.26.66.01_RC0` |
| libReverseSigma.so | 3,473,688 B | md5 `36d11ec57eb682b02f4aa48523f7780e` | Apollon KillAura engine |

Both game builds have RX `LOAD[1]` with `p_vaddr == p_offset == 0`, so **RVAs = file
offsets**. Method: prologue/anchor identification in OLD, masked-window byte matching
into NEW (PC-relative instructions canonicalized to NOP), instruction-by-instruction
side-by-side diff (24/24 identical per target), plus independent pattern scans for
struct offsets.

## 2. Function RVA map (OLD → NEW)

Each row: the NEW address was proven by a 40-instruction side-by-side diff that is
**24/24 byte-identical** (only branch target immediates differ, all by a constant
shift). `Prologues.cpp`'s 16-byte expected prologues were re-extracted at the NEW
RVAs and are **byte-identical for all 7 prologue-checked functions** (saved:
`/home/user/re_workspace/new_prologues.json`) — no source change needed there.

| symbol | 1.26.60.4 RVA | 1.26.66.1 RVA | Δ | notes |
|---|---|---|---|---|
| `RVA_NORMAL_TICK` (sigma detour 0x0ABB30) | `0x0AF5E460` | `0x0AF5EB10` | +0x6B0 | vtable 26/248 |
| `RVA_ROTATION_APPLY` (sigma detour 0x0AB7D4) | `0x10383480` | `0x103840B4` | +0xC34 | non-virtual |
| `RVA_ACTOR_LIST_FETCH` | `0x10B16414` | `0x10B17048` | +0xC34 | thunk; branch targets differ; vtable 327/414 + 182/241 |
| `RVA_ACTOR_TYPE_ID` | `0x10B13684` | `0x10B142B8` | +0xC34 | vtable 142 (414×2, 144) |
| `RVA_GAMEMODE_ATTACK` | `0x1009CBA4` | `0x1009D7D8` | +0xC34 | non-virtual |
| `RVA_GET_COMPONENT` | `0x0FDABBFC` | `0x0FDAC830` | +0xC34 | twin `0x0FDAC6D8` excluded (59/60 vs 50/60 insns @60; twin spacing 0x158 in both builds) |
| `RVA_INTERACTION_CHECK` | `0x0FD8E120` | `0x0FD8ED54` | +0xC34 | non-virtual; component-registry lookup |
| `RVA_GET_NAME_COMPONENT` | `0x0FD881D4` | `0x0FD88E08` | +0xC34 | non-virtual; body byte-identical, hash `0xB6DE4F53…` |
| `RVA_ACTOR_CLASSIFIER` | `0x101C2D7C` | `0x101C39B0` | +0xC34 | 40/40 vs 34/40 disambiguation |
| `RVA_SWING` | `0x0AF60D78` | `0x0AF61428` | +0xC34 | vtable 111/248 |
| `RVA_ENA_A` | `0x09B6BBD4` | `0x09B6BD74` | +0x400 | non-virtual |
| `RVA_ENA_B` | `0x09B94C98` | `0x09B94E38` | +0x1A0 | non-virtual; vtable 313/437 |

Vtable indices are **identical in both builds** (`vt_old_out.json` / `vt_new_out.json`);
no reloc hits for the non-virtual rows (they are plain functions, not vtable entries).

## 3. Component-ID contract (base + RVA) — `api.compIdX = api.base + RVA`

The three component-ID "constants" are **not integers**; they are absolute runtime
addresses of three globals in the game's `.bss`, formed as `base + RVA`. Sigma
passes these full 64-bit addresses as the second argument of the slot-`0x357BA0`
call. **Note (corrected this session): the callee ignores its second argument in
both builds** — slot `0x357BA0` is a *fixed* component getter: it looks up hash
`0xFD3B0613` = FNV-1a(`"AttributesComponent"`) from `actor+0x10` and always returns
the Attributes component (health float at `+0x7C`); `w1/x1` is never read. The
three comp-id calls therefore all yield the same component — consistent with the
engine reading `+0x7C` after every one of them. The port still passes
`base + RVA` (exactly what sigma passes); passing the raw constants would not
crash, but would deviate from sigma's actual call.

| slot (sigma file) | OLD global RVA | NEW global RVA (Δ +0xB80) |
|---|---|---|
| `0x357C38` (compA, health) | `0x141D8F48` | `0x141D9AC8` |
| `0x357C40` (compB) | `0x141D8D68` | `0x141D98E8` |
| `0x357C48` (compC) | `0x141D9E30` | `0x141DA9B0` |

Contract (triple-confirmed):

1. **Writers** in sigma: `add x8, x20/x21(base), x8; str x8, [x9, #imm]`
   (comp-id writer `0xc4914` → slot `0xc48`; getComponent-fn writer `0xc5f54` → `0xba0`)
   — slots hold `base + RVA`.
2. **Engine** loads the slots **unmodified** and passes them straight to
   `getComponent(actor, slot_value)` (`0xabbe4: ldr x1, [x9, #0xc38]` → `blr` @ `0xabbf4`;
   compB `0xac858`; compC `0xac894`), i.e. the game receives `base + RVA` as the key.
3. **Game callers** pass adrp+add runtime addresses of the same globals (e.g. `0x99b9824`).

The old-address compC leftovers at `0x141D9E30` inside the NEW binary (2 sites,
`0x101a6830`/`0x101a6960`) are **unrelated** vector/string code that now occupies the
old address; all 15 real compC callers moved to `0x141DA9B0`.

**Port rule: `api.compIdX = api.base + RVA_NEW` (full `uintptr_t`, matching sigma's
call).**

## 4. Struct field offsets — verification status in 1.26.66.1

| field | offset | verified in 1.26.66.1 by |
|---|---|---|
| `lp/a → position` (Vec3) | `0x228` | NORMAL_TICK window: offset sets identical (31 shared, 0 differing) |
| `lp → level` | `0x1F0` | same window |
| `lp → gameMode` | `0xA08` | same window + sigma `0xabc18` |
| `lp → interaction` comp | `0xCA8` | same window; ENA tail `fn(lp[0xCA8])` |
| `lp → dim/block ref` | `0x1E0` | sigma `0xabc2c` guard |
| `actor → AABB ptr` | `0x230` | sigma `0xabebc: adds x8,x0,#0x230; ldr x8,[x8]`; game pattern `ldr x?,[x?,#0x230] → ldr s?,[x?,#0x18]`: **5/5 OLD sites shifted exactly +0xC34 in NEW** (`0xfd8cfa0→0xfd8dbd4`, …) |
| `AABB → width / height` | `0x18 / 0x1C` | sigma antiBot: `[aabb+0x18]` and `[aabb+0x1C]` vs `0.05f` (`0xac010`/`0xac02c`); same 5 game sites |
| `actor → name` (embedded libc++ string) | `0xB28` | sigma `0xabf44: ldrb w9,[x14,#0xb28]` (self-name compare vs `lp+0xB28`, set at `0xabe4c`); NEW game SSO copy-out helper `0x89802e0 → 0x8980480` byte-identical (`ldrb w10,[x9,#0xb28]`, long path `+0xb30/+0xb38`); sampled direct-load sites OLD↔NEW pair at constant +0x1A0 |
| `actor → hurtTime` | `0x1B4` | NORMAL_TICK window + sigma `0xac8c0` |
| `actor → rotation` (yaw,pitch) | `0x238` | ROTATION_APPLY window (offset sets identical) |
| `actor → unknown` | `0x48C` | sigma `0xac8c8` (loaded with hurtTime into candidate) |
| `level → attack-desc owner` | `0x1D8` | sigma `0xabd9c: adds x8,x20,#0x1d8; ldr x24,[x8]`; game pattern (load + stores at `+0x18/+0x2C/+0x30/+0x34`): **87 sites in both builds** |
| `Level → mActorManager` | `0x478` | ACTOR_LIST_FETCH thunk `ldr x0,[x0,#0x478]` (byte-identical) |
| health comp → health (float) | `0x7C` | OLD getter `0x101a9ad0: ldr s0,[x0,#0x7c]; ret`; **NEW: 3 exact matches** (`0xe1d09fc`, `0x101aa4c4`, `0x101aa704`); sigma engine reads `+0x7C` after every compA call |
| name comp → std::string | `0x48` | sigma `0xac108: ldrb w8,[x0,#0x48]!` immediately after the `getNameComponent` slot call (`blr` @ `0xac0fc`); NEW getNameComponent body byte-identical |
| **tag fetch base field** | **`0x140` (NOT `0xA00`)** | sigma `FUN_001AECD0` (`0xaecd0`, single caller `0xabfb0`): raw word `b1050008` = `ADDS x8, x0, #0x140`; then `vec=*(actor+0x140); (end-begin)>0x20; e=*(begin+0x20); tag==4; return e+0x10`. **Sigma never reads `actor+0xA00`** (all `#0xa00` hits are adrp-page globals / PLT). The game's fn-table accessor thunk `add x0,x0,#0x140; mov w1,#5` (doc slot `0x457bf8`, OLD `0xFA73088`) is byte-identical in NEW (`0xFA73CBC`) → field unchanged in 1.26.66.1. **Port fix: `fetchTagString` reads `+0x140`.** |
| eye height delta | `-1.62` | sigma `0xabbb8` region: `pos.y + 0xBFCF5C29 (-1.62f)` |

## 5. Engine semantics re-verified against sigma bytes (corrections included)

Re-traced this session from `libReverseSigma.so` engine `0x0ABB30`:

- **Self-skip**: pointer `actor == lp` (`0xabeb4`) **and** memcmp of the embedded
  `actor+0xB28` name against `lp+0xB28` name (`0xabf44–0xabf9c`, equal → skip).
- **Named/nametag branch**: `interactionCheck(actor)` (slot `0x357BA8`, `blr` @ `0xabefc`)
  false → nametag path (`getNameComponent` → FNV-1a); true → named path.
- **Distance gate**: named path requires `dist ≤ 500.0f` (`0xabf2c: mov w8,#0x43FA0000`).
- **antiBot (named path, sigma order)**:
  1. `tagStr = FUN_001AECD0(actor)` (+0x140 fetch) length `< 2` → skip (`0xac008`).
  2. **AABB width/height `< 0.05f` → skip** (`0xac010–0xac044` reads `[aabb+0x18+4]`
     and `[aabb+0x18]` vs `0x3D4CCCCC` = 0.05f). The 1.26.60 RE doc's "velocity < 0.05"
     wording is a **misreading** — the port's width/height check is correct.
- **botList**: mutex `+0x4F0` (doc `0x4584F0`), head `+0x60`, entries stride 0x18,
  compared against **tagStr** (`0xac050–0xac2ec`).
- **friendList**: mutex `+0x4C8` (doc `0x4584C8`), head `+0x40`, compared against
  **tagStr** (`0xac618–0xac6c0`).
- The third list (mutex `+0x518`, head `+0x658`, actor-name keyed, flag-gated at
  `+0x358008`) is **candidate bookkeeping** (stores into entries), not a skip list —
  no port change needed.
- **Health gate**: `getComponent(actor, compA)` → `float at +0x7C`, `fcvtps != 0` alive.
- **hurtCheck**: `*(int*)(actor+0x1B4) >= 2` → no attack (`0xac8c0` stored per-candidate).
- **Collect radius**: `rotations||targetLock ? rotationsRange : killRange` (config float
  at game `+0x7ac` compared at `0xac1d4`); attack radius always killRange.
- **Attack**: descOwner = `level+0x1D8`; writes `+0x18=1`, `+0x2C=hitY`, `+0x30=range`,
  `+0x34=dz`, then `GameMode::attack(gameMode, actor, 1, &jitteredPos)`.
- **Swing**: `fn[0x357C00](lp, 4, 0)`; **ENA tail**: `fn[0x357C10](lp[0xCA8]);
  fn[0x357C30](lp[0xCA8])` under the emulate flag.
- **FNV name checks** (nametag path): `0xE1BED951` fireball → dist ≤ 10 + antiFireball;
  `0xF228491F` item → dist ≤ 6 + killItems (attack at raw pos, no desc writes).

Sigma engine slot map (file addresses, = doc Ghidra − 0x100000): attack `0x357B88`,
swing `0x357C00`, ENA_A/B `0x357C10/0x357C30`, getComponent `0x357BA0`, comp-ids
`0x357C38/40/48`, interaction `0x357BA8`, name-comp `0x357BB0`, actor-manager fetch
`0x357B78`.

## 6. Guide §6 (deobfuscation document) discrepancy — IMPORTANT

The deobfuscation guide's version-delta table does **not** match the downloaded
1.26.66.1 binary: claimed `Actor virtual → 0x0af65dec`, `BlockSource → 0x10374160`,
`useItemOn → 0x1009fe48`, `SurvivalMode → 0x0a20b4` all mismatch byte-matched reality.
**Byte-level matching (§2) is ground truth** for this binary. Do not use the guide's
§6 addresses for 1.26.66.1.

## 7. Port change list derived from this document

1. `src/kaura/re/Offsets.h` — all 12 `RVA_*` constants → NEW RVAs (§2); header comment
   updated to 1.26.66.1. `PROLOGUE_*` bytes unchanged (verified identical).
2. `src/kaura/re/GameAccess.cpp` —
   - `api.compIdA/B/C = api.base + 0x141D9AC8 / 0x141D98E8 / 0x141DA9B0` (§3).
   - `fetchTagString`: field `0xA00` → `0x140` (§4 last row).
   - `buildSnapshot`: assign `out.aabbComp = aabb` (the unconditional `0.6f` width
     write in Hooks was dead because the pointer was never stored).
3. `src/kaura/re/Prologues.cpp` — no byte changes; comment notes verification on
   1.26.66.1.
