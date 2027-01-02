# Changelog — mod-epic-bosses

All notable changes to **`mod-epic-bosses`** are documented in this file.

---

## [v2.1.0] - 2027-01-02 — Smooth Weather & Dual-Layer Camera Shake FX, 7-Tab `EpicBossesUI`, Full Live RAM Target/Immunity/Pool Controls & Playerbot SFINAE Fix

### Added
- **Atmosphere FX — WeatherVibe-Inspired Smooth Weather (`EpicBosses.Weather.*`):**
  - Boss weather smoothly ramps IN across stepped Light → Medium → Heavy tiers on aggro (`Weather.FadeInSec = 6`, `Steps = 5`, `IntensityPct = 100`, `Radius = 120 yd`) and smoothly fades OUT to clear sky (`WEATHER_STATE_FINE`) on boss death (`OnUnitDeath`), evade (`EpicBossWeatherMonitorEvent`), or despawn (`OnCreatureRemoveWorld`, `Weather.FadeOutSec = 8`).
  - Automatically maps `.conf` shorthand (`1=Rain`, `2=Snow`, `3=Sandstorm`, `86=Thunders`) to native 3.3.5a `WeatherState` IDs (`3/4/5`, `6/7/8`, `22/41/42`), clamps non-fine grades strictly within `[0.0001, 0.9999]` with smooth client interpolation, and works seamlessly with `ActivateWeather = 1` in `worldserver.conf` (and alongside `mod-weather-vibe`).
- **Dual-Layer Camera Shake (`EpicBosses.CameraShake.*`):**
  - Combines repeated native WoW 3.3.5a `SMSG_CAMERA_SHAKE` pulses (`Pulses = 2`, `350 ms` spacing) with damped `SHAKE` packets driving smooth DirectX-9-safe inward-clamped `WorldFrame` camera shake in `EpicBossesUI`.
  - Configurable `IntensityPct` (`10–300%`), `DurationMs` (`300–5000 ms`), `Pulses` (`1–5`), `Events` bitmask (`1=Aggro`, `2=Phase/Transmog`, `4=Boss Death`, default `3`), and `AllBosses` (`1` = auto-apply epic shake on every Dungeon/Raid/World Boss).
- **Expanded Live RAM Commands (`.epicbosses set` & `.epicbosses target`):**
  - Added Atmosphere FX keys (`weatherin`, `weatherout`, `weathersteps`, `weatherpct`, `weatherrad`, `shakepct`, `shakedur`, `shakepulses`, `shakeevents`, `shakeallbosses`), instant live tests (`testshake [pct]`, `testweather [1|2|3|86|0]`), `affixpool`, `affixfixed`, and `affixexcludemap` (toggle current Map ID exclusion live).
  - Added live per-target RAM commands: `.epicbosses target weather`, `shake`, `sound`, `yell`, `transmog`, `weapons` (`WeaponMode = 3` custom MH/OH/Ranged ItemIDs), `spell` (add/clear custom combat spells), `aggroreset` (add/clear threat resets), `forceboss`, `excludeimm`, `excludeelem`, plus optional `[weaponMode]` on `target appearance`.
- **Overhauled 7-Tab `EpicBossesUI` v2.1.0 (`540 × 560` — Zero Contractions, Zero Overflow):**
  - **Affixes Tab:** Added **Quick Affix Presets** (`Boss Rush`, `Trash Chaos`, `Healer Test`, `All 8 Affixes`), **Exclude Current Map** toggle, and an interactive **Random Pool / Fixed List** configurator box.
  - **Tuning Tab:** Rebuilt as an alternating shaded full-name table with generous `Apply` button spacing.
  - **Systems Tab:** Full readable subsystem labels with hover tooltips and a Master Control & Shortcuts panel.
  - **New Dedicated `Immunities` Tab (`/eboss immunities`):** Full-name Vanilla CC toggles, **interactive 7-school clickable buttons** (`Physical`, `Holy`, `Fire`, `Nature`, `Frost`, `Shadow`, `Arcane`) + presets for both **Vanilla** and **TBC Elemental Strip**, and live **Selected Target Immunity Overrides** (`Force Boss`, `Exclude CC`, `Exclude Elem`).
  - **Expanded `Target RP` Tab (`/eboss target`):** Auto-fills live target FX via `TGTFX`, adds 7 quick Aura pills (`Fire`, `Frost`, `Shadow`, `Toxic`, `Arcane`, `Storm`, `Thorns`), Weapon Mode selector, Custom ItemID Weapons (`Main-Hand / Off-Hand / Ranged`), Weather, Camera Shake, Sound (`Play & Set`), Phase Transmog, Aggro Yell, Custom Combat Spells, and Threat Resets.
  - **New Dedicated `FX Studio` Tab (`/eboss fx`):** Full server & client Smooth Weather + Camera Shake controls with 1-click **`Test Shake`**, cycling **`Test Weather Cycle`**, and **`Clear Sky`** buttons (synced via `FXCFG`).

### Fixed & Improved
- **100% Reversible & Level-Scaled Cosmetic Auras:** Tracked `AppliedAuraSpellId` inside `CreatureRPState` so toggling `Auras.Enable` off or removing an entry via `.reload config` immediately strips the aura from already-spawned creatures, and auto-scaled Rank-1 *Thorns* (`467`) and *Lightning Shield* (`324`) to creature level in both `Auras` and `Spells`. Replaced invalid 3.3.5a example Spell ID `33902` with `22577` in `mod_epic_bosses.conf.dist` and `README.md`.
- **Portable SFINAE Playerbot Detection (`IsBotSessionSafe`):** Upgraded `IsLikelyBotPlayer()` to detect `IsHeadless()` / `IsBot()` across all AzerothCore / `mod-playerbots` forks and filtered bots out of `SendCreatureQueryOverrideToPlayer`, weather packets, and camera shake packets.
- **MSVC `C1061`-Proof `HandleSetCommand`:** Refactored the `.epicbosses set` dispatcher into flat lookup tables (`boolOpts`, `uintOpts`) to prevent nested-block compiler limits.

---

## [v2.0.0] - 2026-12-30 — Dungeon & Raid Affixes, Live RAM Control & Companion Addon (`EpicBossesUI`)

### Added
- **Dungeon & Raid Affixes Engine (`EpicBosses.Affixes.*` — RAM-Only, Zero SQL/MPQ, Playerbot-Safe):**
  - 8 Mythic+-inspired combat affixes designed for full compatibility with `mod-global-scaling` (uses damage-taken reduction hooks instead of altering `MaxHealth`):
    - **`Fortified`** (non-bosses: `+DmgPct%` outgoing damage, `-RedPct%` incoming damage)
    - **`Tyrannical`** (bosses: `+DmgPct%` outgoing damage, `-RedPct%` incoming damage)
    - **`Raging`** (all enemies below `HpPct%` HP roar and deal `+DmgPct%` damage)
    - **`Bolstering`** (non-boss deaths empower nearby in-combat non-boss allies within `Radius` yd with stackable `+DmgPct%` / `-RedPct%`, up to `MaxStacks`)
    - **`Vampiric`** (enemies heal for `HealPct%` of melee/spell damage dealt, capped at `CapPct%` Max HP per hit)
    - **`Necrotic`** (enemy melee stacks `-PctPerStack%` healing received on players/pets up to `MaxStacks` for `DurationSec`, synced live to `EpicBossesUI`)
    - **`Sanguine`** (non-boss deaths pulse blood within `Radius` yd: heals nearby in-combat foes for `HealPct%` Max HP and splashes nearby players for `DmgPct%` Max HP Shadow damage)
    - **`Volcanic`** (periodically erupts Fire under an in-combat player every `IntervalSec`, preferring ranged players `> 8 yd` from their attacker, for `DmgPct%` Max HP Fire damage)
  - 4 rotation modes (`0` = Fixed, `1` = Per-Instance [default], `2` = Daily, `3` = Weekly), configurable pool, count (`1`–`4`), per-map exclusions (`ExcludedMaps`), optional Overworld toggle (`AffectOverworld = 0` by default), and automatic Battleground/Arena exclusion.
  - Chat entry announcement on Dungeon/Raid entrance (`AnnounceOnEnter = 1`).
- **Companion WoW 3.3.5a Client Addon (`addons/EpicBossesUI/`):**
  - **5-Tab Control Panel (`/eboss` or `/epicbosses`):**
    - **Affixes:** Live zone/instance affix status, 8 interactive toggle buttons with dynamic formula tooltips, `Reroll` / `Set None` / `Reset Rot.`, and live scope/rotation controls (`Affixes ON/OFF`, `Rotation Mode`, `Count`, `Dun`, `Raid`, `OW`, `Announce`).
    - **Tuning (`/eboss tuning`):** Live RAM-only numeric editors for all 20 affix parameters + 1-click **Restore `.conf`**.
    - **Systems (`/eboss systems`):** 1-click toggles for all 12 immersion/RP subsystems, all Vanilla CC immunities, and Vanilla/TBC Elemental Immunity stripping (`ON/OFF`, `AffectNonBosses`, custom `SchoolMask` + `126` / `127` presets).
    - **Target & Live RP Editor (`/eboss target`):** Real-time creature inspector (Entry/DiffEntry, Expansion, Boss flag, Type, Scale, Applied CC Immunities, Stripped Elemental Schools, Active Features, live *Raging* / *Bolstering* status) paired with live RAM RP editing (`Aura`, `Appearance + Scale`, `Rename Name|Title`, `CreatureType`, `BlockNativeAI`, `Clear All`).
    - **Options:** Individual display/alert toggles, `/eboss demo` preview, and window position reset.
  - **Movable Floating Affix & Boss HUD (`/eboss hud`) & Draggable Minimap Button (`165°` default):** Compact live overlay with real-time **Necrotic** stack/timer readout, quick `Panel` / `Reroll` / `No Affix` buttons, and right-click quick action menu.
  - **Instance Affix Entry Banners, Combat Alerts, Creature Tooltips (`[EB]`) & Native Blizzard `Interface → AddOns → Epic Bosses` Panel.**
- **In-Game Command Suite (`.epicbosses` — `epic_bosses_commandscript`):**
  - Player commands: `.epicbosses info`, `.epicbosses status`, `.epicbosses affix list`, `.epicbosses sync [target]`.
  - Admin commands: `.epicbosses toggle`, `.epicbosses set <key> [value]` (51 live RAM-only config keys), `.epicbosses affix <set|toggle|reroll|clear>`, and `.epicbosses target <aura|appearance|rename|type|blockai|clear>`.
- **Silent Addon Sync Protocol (`CHAT_MSG_ADDON`, prefix `EBS`, `EpicBosses.AddonSync = 1`):**
  - Strictly targets subscribed human players with **zero packets sent to Playerbots** and pushes real-time updates on `.reload config`, `.epicbosses` commands, map changes, target inspection, and combat affix events (`NEC`, `EVENT`).

### Upgrading from v1.x
- Pull the updated `src/EpicBosses.hpp` and `src/EpicBosses.cpp` and recompile `worldserver`.
- Copy sections `14` (`EpicBosses.AddonSync`) and `15` (`EpicBosses.Affixes.*`) from `conf/mod_epic_bosses.conf.dist` into your active `configs/modules/mod_epic_bosses.conf` (affixes default to `0` if omitted).
- Copy `addons/EpicBossesUI/` into `<WoW_3.3.5a>/Interface/AddOns/EpicBossesUI/` and enable **Epic Bosses UI** on the character select screen.

---

## [v1.2.0] — TBC Elemental Immunity Neutralization & Full Innate Immunity Engine

### Added
- **TBC Natural Elemental Immunity Neutralization (`expansion == 1`):**
  - `EpicBosses.Immunities.TBC.RemoveElementalImmunities`: Strips innate elemental school immunities on TBC creatures (Outland elementals, Karazhan / SSC / Tempest Keep / Black Temple mobs, and bosses such as *Al'ar* or *The Curator*) while strictly preserving encounter shields and buff-based immunities.
  - `EpicBosses.Immunities.TBC.RemoveElementalImmunities.AffectNonBosses`: Independently controls whether regular TBC trash, elites, and boss-summoned adds are affected in addition to bosses.
  - `EpicBosses.Immunities.TBC.RemoveElementalImmunities.SchoolMask`: Independent spell school bitmask for TBC creatures (default `126` = Holy, Fire, Nature, Frost, Shadow, and Arcane; Physical untouched).
- **Shared Elemental Exclusions:** `EpicBosses.Immunities.ExcludedElementalImmunityCreatures` now supports both Vanilla and TBC creature entries.

### Changed & Improved
- **Comprehensive Innate Elemental Immunity Handling (Vanilla & TBC):**
  - Neutralizes native `CreatureTemplate` school immunity masks purely in server RAM (with full backup and restoration on `.reload config`).
  - Directly inspects `m_spellImmune` (`IMMUNITY_SCHOOL` & `IMMUNITY_DAMAGE`) and strips innate permanent passive / `creature_template_addon` / `creature_addon` elemental immunity auras, fixing previously immune elementals across both Vanilla and TBC (e.g., *Molten Elemental*, *Firelord*, *Abyssal Flamewalker*).
  - Performs a 200 ms post-spawn re-check so innate immunities applied during `LoadCreaturesAddon()`, `InitializeAI()`, or `Reset()` are reliably neutralized before combat.
- **Boss-Summoned Add Coverage:** Refined the elemental immunity filter to exclude only player-owned/controlled units (`IsPet()`, `IsGuardian()`, `IsPlayerOwnedOrControlled()`) instead of all summons, allowing boss-summoned elemental adds (e.g., *Ember of Al'ar*, *Flame of Azzinoth*, *Astral Flare*) to be properly stripped while keeping player pets, guardians, and totems untouched.
- **Strict Encounter Safety:** Timed combat buffs/shields (`!IsPermanent()`), externally cast shields (e.g., Shield Generators, crystals, players), full invulnerability masks (`127` when Physical is excluded), and mid-combat script-applied strat immunities are never stripped.
- **Vanilla CC Standardization Isolation:** Stun, Silence/Interrupt, Hard CC, Movement, and Disarm immunity upgrades remain strictly scoped to Vanilla (`expansion == 0`) bosses.
- **Documentation & Config Polish:** Updated `conf/mod_epic_bosses.conf.dist` and `README.md` with the new TBC elemental options and cleaned up configuration examples.

### Upgrading from v1.1.0
- Backwards-compatible with `v1.1.0` configs: pull the latest changes, re-run CMake, and recompile.
- Optionally copy the `EpicBosses.Immunities.TBC.RemoveElementalImmunities*` entries from `conf/mod_epic_bosses.conf.dist` into your active `mod_epic_bosses.conf` and run `.reload config`.

---

## [v1.1.0] — RP Encounter Overhaul & Non-Intrusive Spell Cycle

### Added
- **Constant Appearance & Weapon Override (`EpicBosses.Appearance`):** Permanently replace any creature's model (even out of combat) using a direct `DisplayID` or another creature's `eEntryID`, automatically adopting the target model's animations and sound sets. Supports optional scale overrides and 4 visual weapon modes (`0` = keep original, `1` = hide/clear weapons, `2` = copy from `creature_equip_template`, `3` = explicit custom ItemIDs for Main-Hand, Off-Hand, and Ranged). Fully compatible with in-combat HP Transmog phases.
- **Creature Rename & Optional Title (`EpicBosses.Rename`):** Rename any creature in server RAM and push `SMSG_CREATURE_QUERY_RESPONSE` updates to players (nameplates, target frames, tooltips, combat logs, and yells), with support for custom `<Titles>` or clearing native titles.
- **Creature Classification / Type Override (`EpicBosses.CreatureType`):** Override `CreatureTemplate::type` (Beast, Dragonkin, Demon, Elemental, Giant, Undead, Humanoid, Mechanical, etc. — IDs `1`–`13`) in server memory and sync client tooltips. Native server mechanics (*Exorcism*, *Holy Wrath*, *Shackle Undead*, *Scare Beast*, *Turn Evil*, Hunter tracking) automatically respect the overridden type.
- **Block Native Creature AI (`EpicBosses.BlockNativeAI`):** Swap listed creatures' native C++ or SmartAI scripts in memory with a clean melee-only AI (retaining aggro, chasing, melee attacks, and evade reset), suppressing native spells, phases, yells, and scripted sounds so only configured `EpicBosses` abilities and effects run.

### Changed & Improved
- **Non-Intrusive Post-Cast Spell Cycle (`EpicBosses.Spells`):**
  - Custom spells no longer interrupt or overlap ongoing casts/channels and wait while the creature is stunned, confused, or fleeing.
  - Verifies `SpellCastResult` (`SPELL_CAST_OK`) before starting the next cooldown or playing synchronized emotes.
  - Ready spells blocked by GCD, range, LoS, or silence remain queued and retry every second until cast successfully, then start the next `IntervalMs` countdown from the actual cast time (at most one custom spell per 1-second tick).
- **Live Sync & Reversibility:** Disabling the module, toggling off any RP feature, or removing a creature's `EntryID` and running `.reload config` cleanly restores the native model, scale, weapons, name/title, `CreatureTemplate::type`, client query cache, and native AI (once out of combat).

### Upgrading from v1.0.0
- Backwards-compatible with `v1.0.0` configs: pull the latest changes, re-run CMake, and recompile.
- Optionally copy sections `10. Appearance`, `11. Rename`, `12. CreatureType`, and `13. BlockNativeAI` from `conf/mod_epic_bosses.conf.dist` into your active `mod_epic_bosses.conf` and run `.reload config`.

---

## [v1.0.0] — Initial Release

### Added
- **In-Memory, Config-Driven Architecture:** Enhances boss encounters purely in RAM via `mod_epic_bosses.conf` with hot-reload support (`.reload config`) and no permanent SQL or DBC edits.
- **Atmospheric & Visual Encounter Effects:** Configurable spawn auras, aggro sounds, localized weather effects, camera shakes, and custom yells.
- **Combat Phases & Mechanics:** HP-threshold model transmogrifications, custom timed combat spells, and configurable threat resets.
- **Standardized Boss Immunities:** Applies consistent TBC/WotLK-style crowd-control immunities to Vanilla bosses.
