# mod-epic-bosses (AzerothCore 3.3.5a)

![mod-epic-bosses](https://raw.githubusercontent.com/mama128/mod-epic-bosses/main/banner.png)

**`mod-epic-bosses`** is an in-memory C++ module for **AzerothCore 3.3.5a (Wrath of the Lich King)** designed to elevate combat encounters, replayability, immersion ("Game Feel"), and custom RP boss creation — with **zero permanent SQL or client MPQ edits**.

Entirely driven by its configuration file and live in-game controls (requiring no recompilation or database edits), this module brings **Mythic+-inspired Dungeon & Raid Affixes**, visual/audio/atmospheric effects, **non-intrusive custom spell rotations with synchronized animations, threat/aggro resets, standardized TBC/WotLK Vanilla boss immunities, natural Vanilla & TBC elemental immunity neutralization, and full RAM-only RP encounter overhauls (constant model & weapon swaps, custom names/titles, creature type overrides, and native AI blocking)** to any creature (`EntryID`).

It also ships with an **optional (but strongly recommended) lightweight Lua client addon (`addons/EpicBossesUI/`)** that syncs in real time via `CHAT_MSG_ADDON` (prefix `EBS`, **zero packets sent to Playerbots**) to provide a spacious **7-tab Control Panel (`/eboss`)** (`Affixes`, `Tuning`, `Systems`, `Immunities`, `Target RP`, `FX Studio`, `Options`), live RAM tuning of all 8 affixes, rotation pools, all 12 subsystems, interactive 7-school Vanilla/TBC elemental strip, **Smooth Weather & Dual-Layer Camera Shake Studio**, a **real-time Target Inspector & complete RP/FX/Spells/Weapons/Threat Editor**, a movable **Floating Affix & Boss HUD** (with live **Necrotic** stack tracking), instance affix entry banners, combat alerts, subtle creature tooltips, and a native **Interface → AddOns** options panel.

> **Want to scale enemy levels, stats, quest XP, and loot money across Vanilla, TBC, and WotLK (with Overworld promotion & an optional live-tuning UI addon)?** Check out **[mod-global-scaling](https://github.com/mama128/mod-global-scaling)**.
>
> **Want scaled creatures, dungeons, raids, quests, and chests to also drop level-appropriate equipment (with optional Personal Loot, boss emblems & UI addon)?** Check out **[mod-global-scaling-loot](https://github.com/mama128/mod-global-scaling-loot)**.
> 
> **Want dynamic Overworld Zone Objectives, Wanted Bounty Hunts (with live compass radar), Dungeon/Raid Objectives, Daily Contracts, and Streak rewards (with an optional live-tuning UI addon)?** Check out **[mod-global-scaling-objectives](https://github.com/mama128/mod-global-scaling-objectives)**.
> 
> **Want to rebalance classes, spells, talents, glyphs, procs, SP/AP coefficients, and pets live via `.ini` files (with an optional live tooltip addon)?** Check out **[mod-class-balancing](https://github.com/mama128/mod-class-balancing)**.

> 📋 **Recent Changes:** See [CHANGELOG.md](CHANGELOG.md) for the full version history.

---

## 🛡️ Non-Intrusive & Safe Architecture

- **Zero Database, DBC, or MPQ Modifications:** Nothing is written to or altered in your `acore_world` database (`creature_template`, `creature_equip_template`, `smart_scripts`, etc.) or client `.dbc`/`.mpq` files. All affixes, mechanics, immunities, visual/RP overrides, and AI swaps run purely in server memory (RAM) via AzerothCore C++ hooks.
- **100% Compatible with `mod-global-scaling` & `mod-playerbots`:** Affixes such as *Fortified* and *Tyrannical* use damage-taken reduction hooks instead of altering `MaxHealth`, avoiding any conflict with `mod-global-scaling`'s health cache. The companion addon strictly targets subscribed human players (**zero `CHAT_MSG_ADDON` packets sent to Playerbots**).
- **Full Reversibility & Live Hot-Reloading (`.reload config`):** Every RAM-only edit made via `.epicbosses set`, `.epicbosses affix`, `.epicbosses target`, or `/eboss` leaves `mod_epic_bosses.conf` untouched. Disabling a system or running `.reload config` cleanly restores creatures to their native Blizzlike state (model, scale, weapons, name/title, `CreatureTemplate::type`, client query cache, native AI, and database immunities).

---

## ✨ Key Features

The module features **14 core systems** (13 encounter/RP/immunity modules + the new **Dungeon & Raid Affixes** engine), all individually toggleable and tunable in `mod_epic_bosses.conf` or live in-game via `/eboss`:

<details>
<summary><strong>1. Dungeon & Raid Affixes Engine (<code>EpicBosses.Affixes</code>) — New in v2.0.0</strong></summary>

Add dynamic, Mythic+-inspired combat affixes to **5-man Dungeons** (Vanilla, TBC, WotLK, including UBRS), **Raids** (10/20/25/40 Normal & Heroic), and optionally **Overworld** zones (`EpicBosses.Affixes.Enable = 0` by default — enable in `.conf` or with 1 click in `/eboss`). Battlegrounds & Arenas are strictly excluded.

#### The 8 Affixes
| Affix | Scope | Default Effect (All Tunable Live in RAM) |
| :--- | :--- | :--- |
| **`fortified`** | Non-Bosses | Non-boss enemies deal **`+20%`** damage and take **`-15%`** damage. |
| **`tyrannical`** | Bosses | Bosses (`IsDungeonBoss`, `rank 2/3`, World Bosses, `ForceBossCreatures`) deal **`+20%`** damage and take **`-20%`** damage. |
| **`raging`** | All Enemies | Below **`30%` HP**, enemies roar and deal **`+35%`** damage. |
| **`bolstering`** | Non-Bosses | Non-boss deaths empower nearby in-combat non-boss allies within **`30 yd`**: **`+12%`** damage dealt & **`-8%`** damage taken per stack (max **`5`** stacks). |
| **`vampiric`** | All Enemies | Enemies heal for **`25%`** of melee & direct spell damage dealt (capped at **`5%`** of their Max HP per hit). |
| **`necrotic`** | All Enemies | Enemy melee hits stack **`-3%`** healing received on players/pets (max **`15`** stacks, **`8s`** duration, tracked live on the `EpicBossesUI` HUD). |
| **`sanguine`** | Non-Bosses | Non-boss deaths release a **`10 yd`** blood pulse healing nearby in-combat foes for **`10%`** Max HP and dealing **`6%`** Max HP Shadow damage to nearby players. |
| **`volcanic`** | Combat Pulse | Every **`10s`** in combat, triggers a Fire eruption under a random in-combat player (preferring ranged players `> 8 yd` from their attacker) for **`10%`** Max HP Fire damage. |

#### Rotation Modes (`EpicBosses.Affixes.RotationMode`)
- **`0` (Fixed):** Always uses `EpicBosses.Affixes.FixedList`.
- **`1` (Per-Instance — Default):** Rolls `EpicBosses.Affixes.Count` (1–4) random affixes from `EpicBosses.Affixes.Pool` per `InstanceId` (automatically avoiding simultaneous *Fortified* + *Tyrannical* unless needed to reach `Count`) and caches them until instance reset or `.epicbosses affix reroll`.
- **`2` (Daily):** Deterministic daily rotation shared across all instances.
- **`3` (Weekly):** Deterministic weekly rotation shared across all instances.
- **Live Override:** Toggling or rerolling affixes via `/eboss` or `.epicbosses affix` immediately overrides the active instance (or Overworld) without restarting.

</details>

<details>
<summary><strong>2. Spawn Cosmetic Auras (<code>EpicBosses.Auras</code>)</strong></summary>

Automatically applies a purely visual spell aura (`SpellID`) to the boss as soon as it spawns into the world (`OnCreatureAddWorld`) and re-applies it on combat pull if cleared by a reset.
- **Format:** `"CreatureID SpellID, CreatureID2 SpellID2"`
- **100% Live Reversible & Auto-Scaled:** Tracked per GUID so disabling `Auras` or running `.reload config` removes applied auras cleanly, and Rank-1 *Thorns* (`467`) / *Lightning Shield* (`324`) auto-scale to the creature's level.
- **Examples (Ragefire Chasm):** Intense Fire Aura (`46231`) on Taragaman (`11520`), Shadowform (`16567`) on Jergosh (`11518`), or Green Poison Aura (`22577`) on Bazzalan (`11519`).

</details>

<details>
<summary><strong>3. Aggro Sounds and Roars (<code>EpicBosses.Sounds</code>)</strong></summary>

Plays a distance-based sound effect or voice line (`SoundID`) when the boss enters combat (`OnUnitEnterCombat`).
- **Format:** `"CreatureID SoundID, CreatureID2 SoundID2"`
- **Examples:** C'Thun's Terrifying Laugh (`8580`), Satyr Laugh (`8593`), or Beast Roar (`7136`).

</details>

<details>
<summary><strong>4. Dual-Layer Screen-Shaking Camera Effects (<code>EpicBosses.CameraShake.*</code>) — Upgraded in v2.1.0</strong></summary>

Combines repeated native WoW 3.3.5a `SMSG_CAMERA_SHAKE` pulses (`Pulses = 2`) with smooth DirectX-9-safe damped `WorldFrame` camera shake in `EpicBossesUI` for all human players within **100 yards** (zero packets to Playerbots).
- **Configurable Triggers & Intensity:** Tune `IntensityPct` (`10–300%`), `DurationMs` (`300–5000 ms`), `Pulses` (`1–5`), `Events` bitmask (`1=Aggro`, `2=Phase/Transmog`, `4=Boss Death`, default `3`), and `AllBosses` (`1` = auto-apply epic shake to all Dungeon/Raid/World bosses) in `.conf` or live in `/eboss fx`.
- **Per-Boss Format:** `"CreatureID ShakeType, CreatureID2 ShakeType2"` (Shake IDs `1`–`65`, where `65` is a heavy earthquake shake).

</details>

<details>
<summary><strong>5. In-Combat Phase Transmogrification (<code>EpicBosses.Transmog</code>)</strong></summary>

Monitors the boss's health every second (`1000 ms`) and dynamically transforms its model (`DisplayID`) when dropping below a configured HP percentage threshold, accompanied by a visual transformation flash (`Spell 24085`). Automatically restores the creature's native (or `Appearance`-overridden) model if the encounter resets/wipes.
- **Format:** `"CreatureID HealthPct NewDisplayID, CreatureID2 HealthPct2 NewDisplayID2"`
- **Examples:** Taragaman (`11520`) transforms into a Giant Doomguard (`10469`) at `50.0%` HP; Jergosh (`11518`) transforms into a Voidwalker (`4609`) at `40.0%` HP.

</details>

<details>
<summary><strong>6. Combat Pull Announcement Yells (<code>EpicBosses.Yells</code>)</strong></summary>

The boss yells a custom red-text announcement phrase in universal chat upon being engaged.
- **Format:** `"CreatureID|Text, CreatureID2|Text2"` (uses the `|` pipe character as a separator between the Creature ID and the text).

</details>

<details>
<summary><strong>7. Smooth Weather Manipulation (<code>EpicBosses.Weather.*</code>) — Upgraded in v2.1.0</strong></summary>

WeatherVibe-inspired localized boss weather for human players within `Weather.Radius` (default `120 yd`, zero packets to Playerbots). Smoothly ramps IN across stepped Light → Medium → Heavy tiers on aggro (`FadeInSec = 6`, `Steps = 5`, `IntensityPct = 100`) and smoothly fades OUT back to clear sky on boss death, evade, or despawn (`FadeOutSec = 8`). Works seamlessly with `ActivateWeather = 1` in `worldserver.conf` and alongside `mod-weather-vibe`.
- **Weather Types:** `1` = Rain (`3/4/5`), `2` = Snow (`6/7/8`), `3` = Sandstorm (`22/41/42`), `86` = Thunders.
- **Intensity:** `0.1` to `1.0` (strictly clamped to `[0.0001, 0.9999]` with smooth client interpolation).
- **Format:** `"CreatureID WeatherType Intensity, CreatureID2 WeatherType2 Intensity2"`
- *(Note: Weather effects are rendered by the client in outdoor zones and open-sky instances such as Zul'Gurub or Ruins of Ahn'Qiraj).*

</details>

<details>
<summary><strong>8. Custom Boss Spells & Animations (<code>EpicBosses.Spells</code>)</strong></summary>

Assigns **multiple active spells/abilities** and **synchronized physical animations** (`EmoteID`) to any boss or mob without disrupting native combat cycles. You can list the same `CreatureID` multiple times to build a full custom rotation.
- **Non-Intrusive Post-Cast Cooldown Cycle:** Custom spells never interrupt an ongoing cast/channel or fire while the creature is stunned/confused/fleeing. If a spell is ready while the creature is busy (casting, on GCD, out of range/LoS, silenced, etc.), it stays queued and retries every second until it succeeds (`SPELL_CAST_OK`). The next `IntervalMs` cooldown starts **after** a successful cast (at most one custom spell fires per 1-second tick), and the emote only plays when the spell actually lands.
- **Format:** `"CreatureID SpellID IntervalMs HealthPct TargetType EmoteID Triggered, ..."`

| Parameter | Description | Values / Examples |
| :--- | :--- | :--- |
| **CreatureID** | Creature Entry ID | e.g., `11520` (Taragaman) |
| **SpellID** | Spell ID from `Spell.dbc` | e.g., `27577` (Charge), `8599` (Enrage), `16727` (War Stomp) |
| **IntervalMs** | Minimum cooldown after each cast (ms) | e.g., `12000` (12s after cast succeeds), or `0` for a **one-time phase cast** |
| **HealthPct** | HP% threshold to start casting | `100.0` (entire fight), `30.0` (only when HP% is `<= 30%`) |
| **TargetType** | Target selection logic | `0` = Current Victim (Tank), `1` = Self, `2` = Random Alive Player (40 yds) |
| **EmoteID** | Forced physical body animation | `0` = Native spell anim, `15` = Roar, `18` = 2H Slam, `53` = Directed Cast, `54` = Omni Cast |
| **Triggered** | Cast behavior | `0` = Normal cast (uses cast bar & GCD), `1` = Instant cast (still waits if creature is already casting) |

</details>

<details>
<summary><strong>9. Boss Aggro / Threat Reset (<code>EpicBosses.AggroReset</code>)</strong></summary>

Wipes the boss's threat table (`ResetAllThreat()`) on a repeating timer or as a one-time phase transition, with an option to immediately force the boss onto a random nearby player.
- **Format:** `"CreatureID IntervalMs HealthPct SwitchToRandom EmoteID, ..."`

| Parameter | Description | Values / Examples |
| :--- | :--- | :--- |
| **CreatureID** | Creature Entry ID | e.g., `11520` |
| **IntervalMs** | Cooldown timer in milliseconds | e.g., `20000` (every 20s), or `0` for a **one-time phase threat wipe** |
| **HealthPct** | HP% threshold to trigger | `100.0` (entire fight), `50.0` (only when HP% is `<= 50%`) |
| **SwitchToRandom** | Target switch behavior | `1` = Adds threat to a random alive player within 40 yds, `0` = Simply reset boss threat |
| **EmoteID** | Animation played on threat wipe | `15` = Battle Roar, `0` = None |

</details>

<details>
<summary><strong>10. Boss Immunities & Vanilla/TBC Elemental Neutralization (<code>EpicBosses.Immunities</code>)</strong></summary>

When running legacy encounters on WotLK or scaled level 80 servers, two opposite issues occur:
1. In Classic/Vanilla (`expansion == 0`), many dungeon bosses, rare elites, and even some raid bosses lack standardized `MechanicImmuneMask` flags in the database, allowing players to trivialize encounters via stuns, kiting, disarms, or hard crowd control.
2. Across both **Vanilla (`expansion == 0`)** and **The Burning Crusade (`expansion == 1`)**, many creatures (such as Blackrock/Molten Core Fire Elementals, Ragnaros, Onyxia, Outland Elementals, Al'ar, The Curator, Supremus, and boss-summoned elemental adds) have **hardcoded innate elemental school immunities** that completely lock out specific caster specs (Fire Mage, Frost Mage, Destruction Warlock, Elemental Shaman, etc.).

This system automatically upgrades **Vanilla Dungeon Bosses, Raid Bosses, World Bosses, Rare Elites (`rank == 2`), and custom `ForceBossCreatures`** to TBC/WotLK boss immunity standards (ignoring normal/elite trash adds, friendly NPCs, player pets, and triggers), and independently **neutralizes natural elemental school immunities on Vanilla and TBC creatures** (including boss-summoned adds) while keeping buff/aura immunities and player pets/guardians/totems untouched — and every toggle/mask can now be flipped live via `/eboss systems`:

| Category Toggle | Behavior / Affected Mechanics |
| :--- | :--- |
| **`Vanilla.Stun`** | Blocks all Stun mechanics and auras (*Hammer of Justice*, *Cheap Shot*, *Kidney Shot*, *Deep Freeze*, *Intercept*, etc.). |
| **`Vanilla.SilenceInterrupt`** | Blocks all Silence & Interrupt / Decast effects (*Kick*, *Counterspell*, *Pummel*, *Mind Freeze*, *Wind Shear*, *Silence*, *Gag Order*, etc.). |
| **`Vanilla.CrowdControl`** | Blocks all Hard Crowd Control (*Polymorph*, *Hex*, *Fear*, *Charm/Mind Control*, *Sleep*, *Banish*, *Cyclone*, *Shackle Undead*, *Turn Evil*, *Sap*, *Gouge*, *Repentance*, *Blind*, *Horror/Death Coil*, *Freeze*). |
| **`Vanilla.Movement`** | Blocks all Root, Snare, and Kiting mechanics (*Frost Nova*, *Entangling Roots*, *Movement Speed Slows*, *Chains of Ice*, *Death Grip*, and *Knockbacks* like *Typhoon*/*Thunderstorm*). **Does NOT block tank melee attack-speed debuffs** (*Thunder Clap*, *Icy Touch*, *Infected Wounds*). |
| **`Vanilla.Disarm`** | Blocks all Main-Hand, Off-Hand, and Ranged/Shield Disarms (*Warrior Disarm*, *Rogue Dismantle*, *Psychic Horror Disarm*, *Chimera Shot - Scorpid*). |
| **`Vanilla.RemoveElementalImmunities`** | Strips **innate/natural** elemental school immunities on **Vanilla (`expansion == 0`)** creatures (e.g., Blackrock/Molten Core Fire Elementals, Ragnaros, Onyxia) so caster specs are no longer locked out. **Strictly preserves buff and aura-based immunities** (phase shields, *Chromaggus* Shimmer, *Divine Shield*, etc.). |
| **`TBC.RemoveElementalImmunities`** | Strips **innate/natural** elemental school immunities on **TBC (`expansion == 1`)** creatures (e.g., Outland Elementals, Karazhan / SSC / Tempest Keep / Black Temple mobs, boss-summoned elemental adds, and bosses such as *Al'ar* or *The Curator*). **Strictly preserves buff and aura-based immunities**. |
| **`Vanilla` / `TBC.RemoveElementalImmunities.AffectNonBosses`** | Configured independently per expansion. When set to `1` (default), also strips natural elemental immunities from regular trash, elites, and boss-summoned adds (not just bosses). Set to `0` for bosses only. |
| **`Vanilla` / `TBC.RemoveElementalImmunities.SchoolMask`** | Configured independently per expansion. Bitmask of spell schools to neutralize (`1` = Physical, `2` = Holy, `4` = Fire, `8` = Nature, `16` = Frost, `32` = Shadow, `64` = Arcane). Default `126` (`2+4+8+16+32+64`) covers all magic/elemental schools while leaving Physical immunity untouched. |

- **Pre-Configured Encounter Exclusions:** Includes out-of-the-box exclusion lists (`ExcludedCreatures`, `ExcludedStunCreatures`, `ExcludedSilenceInterruptCreatures`, `ExcludedCrowdControlCreatures`, `ExcludedMovementCreatures`, `ExcludedDisarmCreatures`, `ExcludedElementalImmunityCreatures`) for encounters whose official strategies rely on kicking heals/lethal casts, stunning, freezing, kiting, disarming, or intentional magic immunity (such as *Kel'Thuzad*, *Prophet Skeram*, *Princess Yauj*, *Viscidus*, *Emperor Vek'nilash*, *Ossirian*, *High Inquisitor Whitemane*, *Princess Moira*, *Gluth*, *Herod*, *General Drakkisath*, etc.). `ExcludedElementalImmunityCreatures` applies to both Vanilla and TBC creatures.

</details>

<details>
<summary><strong>11. Constant Appearance & Weapon Override (<code>EpicBosses.Appearance</code>)</strong></summary>

Permanently overrides a creature's model **even out of combat** (unlike `Transmog`, which only triggers at an HP threshold in combat). Because the WoW 3.3.5a client binds skeletal animations and creature voice/sound sets to the `DisplayID`, the transformed creature automatically adopts the new model's animations and sound effects. Can also be tested live on any selected creature via `/eboss target` or `.epicbosses target appearance`.
- **Format:** `"CreatureID TargetModel [Scale] [WeaponMode] [MainHandID OffHandID RangedID], ..."`

| Parameter | Description | Values / Examples |
| :--- | :--- | :--- |
| **CreatureID** | Creature Entry ID to transform | e.g., `11520` (Taragaman the Hungerer) or `11997` (Mannoroth) |
| **TargetModel** | New model source | Direct `DisplayID` (e.g., `21135`), Creature Entry prefixed with `e` (e.g., `e11997` to copy model & scale), or `0` to keep the native model and only change scale/weapons |
| **Scale** | Optional scale override | `0.0` = keep native/target scale, or custom float (e.g., `1.2`) |
| **WeaponMode** | Optional visual weapon override | `0` = Keep original weapons, `1` = Hide/clear all weapons, `2` = Copy weapons from `eEntryID` (`creature_equip_template`), `3` = Equip custom ItemIDs (`MainHandID [OffHandID] [RangedID]`) |

</details>

<details>
<summary><strong>12. Creature Rename & Optional Title (<code>EpicBosses.Rename</code>)</strong></summary>

Renames any creature purely in server RAM and pushes `SMSG_CREATURE_QUERY_RESPONSE` packets to players so nameplates, target frames, tooltips, combat logs, and yells display the custom name and optional `<Title>`. Can also be tested live via `/eboss target` or `.epicbosses target rename`.
- **Format:** `"CreatureID|NewName, ..."` or `"CreatureID|NewName|NewTitle, ..."`
  - Omit the second `|` to keep the creature's native subname/title.
  - End with a trailing `|` (e.g., `"11520|Mannoroth the Destructor|"`) to clear the native title.

</details>

<details>
<summary><strong>13. Creature Classification / Type Override (<code>EpicBosses.CreatureType</code>)</strong></summary>

Overrides a creature's classification (`CreatureTemplate::type`) purely in server RAM and syncs client tooltips via `SMSG_CREATURE_QUERY_RESPONSE`. Server-side combat mechanics that check creature type (*Exorcism*, *Holy Wrath*, *Shackle Undead*, *Scare Beast*, *Turn Evil*, Hunter tracking, etc.) work automatically with the new type. Can also be tested live via `/eboss target` or `.epicbosses target type`.
- **Format:** `"CreatureID TypeID, ..."`
- **Valid `CreatureType.dbc` IDs:** `1` = Beast, `2` = Dragonkin, `3` = Demon, `4` = Elemental, `5` = Giant, `6` = Undead, `7` = Humanoid, `8` = Critter, `9` = Mechanical, `10` = Not specified, `11` = Totem, `12` = Non-combat Pet, `13` = Gas Cloud.

</details>

<details>
<summary><strong>14. Block Native Creature AI (<code>EpicBosses.BlockNativeAI</code>)</strong></summary>

Replaces listed creatures' native C++ or SmartAI scripts in memory with a clean melee-only AI (retaining standard aggro, chasing, melee attacks, and evade reset). Suppresses all native spells, phases, yells, and scripted sounds so **only** your configured `EpicBosses` abilities, yells, sounds, and phase morphs run — ideal for rebuilding historical or custom RP encounters on top of existing creatures. Can also be toggled live via `/eboss target` or `.epicbosses target blockai`.
- **Format:** `"CreatureID1, CreatureID2, ..."`
- *(Note: When disabled or removed via `.reload config`, the creature's native AI is automatically re-initialized once it is out of combat.)*

</details>

---

## 🧩 Companion Client Addon (`EpicBossesUI` v2.1.0) — Optional & Recommended

While `mod-epic-bosses` is **100% plug-and-play server-side** and works even if players install nothing, **installing the included `EpicBossesUI` Lua addon (`addons/EpicBossesUI/`) is strongly recommended** to control affixes, tune parameters, manage immunities, preview Atmosphere FX, and edit RP/combat encounters live in-game with zero MPQ patches (`EpicBosses.AddonSync = 1`, prefix `EBS`, zero packets sent to Playerbots):

- **Spacious 7-Tab Control Panel (`540 × 560` — `/eboss` or `/epicbosses`, Full Readable Labels):**
  - **Affixes:** View active zone/instance affixes and rotation source, click any of the **8 affix buttons** to toggle them live (with live formula tooltips), `Reroll Affixes`, `Disable Here`, `Reset Override`, **`Exclude Map`**, 4 **Quick Affix Presets** (`Boss Rush`, `Trash Chaos`, `Healer Test`, `All 8 Affixes`), an interactive **Random Pool / Fixed List** configurator, and full scope/rotation controls.
  - **Tuning (`/eboss tuning`):** Alternating shaded full-name numeric editors for all 20 parameters across all 8 affixes + **Restore `.conf`**.
  - **Systems (`/eboss systems`):** Clean 3×4 grid with hover tooltips for all 12 immersion/RP subsystems (`Cosmetic Auras`, `Aggro Sounds`, `Camera Shake`, `Phase Transmog`, `Aggro Yells`, `Boss Weather`, `Custom Spells`, `Threat Resets`, `Appearance Swap`, `Creature Rename`, `Creature Type`, `Block Native AI`) + Master Module controls.
  - **Immunities (`/eboss immunities`):** Dedicated tab for all Vanilla Boss CC toggles, **interactive 7-school clickable buttons** (`Physical`, `Holy`, `Fire`, `Nature`, `Frost`, `Shadow`, `Arcane`) + presets for both **Vanilla** and **TBC Elemental Strip**, and per-target live overrides (`Force Boss`, `Exclude CC`, `Exclude Elem`).
  - **Target RP (`/eboss target`):** Real-time creature inspector paired with a complete live RAM editor: `Aura Spell ID` + 7 quick Aura pills, `Model / eID + Scale + Weapon Mode`, **Custom Weapons (`Main-Hand / Off-Hand / Ranged` ItemIDs)**, `Name | Title`, `Creature Type`, `Weather`, `Camera Shake`, `Aggro Sound (Play & Set)`, `Phase Transmog`, `Aggro Yell`, **Custom Combat Spells**, and **Threat Resets**.
  - **FX Studio (`/eboss fx`):** Complete **Smooth Weather & Dual-Layer Camera Shake** tuning panel (server `Fade In/Out`, `Steps`, `Intensity %`, `Radius`, `Server Strength %`, `Duration`, `Pulses`, `All Bosses Auto-Shake`, `On Aggro / Phase / Boss Death` triggers, client strength `%`) with 1-click **`Test Shake`**, **`Test Weather Cycle`**, and **`Clear Sky`**.
  - **Options (`/eboss options`):** Independently toggle the Floating HUD, HUD lock, auto target inspection, creature tooltips, instance affix entry banners, combat alerts (*Raging* / *Volcanic*), sounds, client Camera Shake, Minimap button, window position reset, and `/eboss demo` preview mode.
- **Movable Floating Affix & Boss HUD (`/eboss hud`) & Draggable Minimap Button:** Live compact overlay displaying active zone affixes, live **Necrotic** stack & countdown readout, target combat state, and quick `Panel` / `Reroll` / `No Affix` buttons, plus a draggable Minimap dragon icon (default `165°` so it sits cleanly alongside `GlobalScalingUI` and `GlobalScalingLootUI`).
- **Instance Entry Banners, Combat Alerts, Creature Tooltips & Blizzard `Interface → AddOns` Panel:** Displays an affix banner upon entering Dungeons/Raids, pops combat toasts on *Raging* / *Volcanic* procs, adds `[EB]` lines to creature tooltips, and integrates natively under **Interface → AddOns → Epic Bosses**.

---

## 🛠️ In-Game Commands (`.epicbosses` & `/eboss`)

<details>
<summary><strong>Click to view all server <code>.epicbosses</code> and client addon <code>/eboss</code> commands</strong></summary>

### Server Commands (`.epicbosses`)

| Command | Security Level | Description |
| :--- | :--- | :--- |
| `.epicbosses info` | Player | Displays module status, immunity/elemental strip settings, affix rotation mode, current zone affixes, and configured entry counts. |
| `.epicbosses status` | Player | Inspects the selected creature's Entry/DiffEntry, expansion, boss flag, type, active zone affixes, and live *Bolstering* stacks. |
| `.epicbosses affix list` | Player | Lists all 8 available affixes and displays the active affixes for your current map/instance. |
| `.epicbosses sync [target]` | Player | Called automatically by `EpicBossesUI` to subscribe to live `CHAT_MSG_ADDON` (`EBS`) updates (add `target` to inspect only the selected creature). |
| `.epicbosses toggle` | Administrator | Toggles the entire `mod-epic-bosses` module ON or OFF live in RAM. |
| `.epicbosses set <key> [value]` | Administrator | Live RAM-only tuning of all 64+ configuration keys (subsystems, Smooth Weather, Dual-Layer Camera Shake, `testshake`, `testweather`, immunities, elemental masks, affix toggles, `affixpool`, `affixfixed`, `affixexcludemap`, rotation, and all 20 affix numeric values). Run `.epicbosses set` with no arguments to print every valid key. |
| `.epicbosses affix set <list\|none\|all>` | Administrator | Overrides active affixes in the current instance/zone (e.g., `.epicbosses affix set tyrannical,raging,volcanic` or `none`). |
| `.epicbosses affix toggle <affix>` | Administrator | Toggles a single affix ON or OFF live in the current instance/zone (or in `FixedList` if affixes are inactive here). |
| `.epicbosses affix reroll [count]` | Administrator | Randomly rerolls `count` (1–4) affixes from the configured pool for the current instance/zone. |
| `.epicbosses affix clear` | Administrator | Clears any custom/rolled override for the current instance/zone so it falls back to the active rotation mode. |
| `.epicbosses target aura <SpellID\|0>` | Administrator | Applies or clears a live RAM cosmetic aura on the selected creature's Entry ID. |
| `.epicbosses target appearance <Model\|eID\|0\|clear> [scale] [wepMode]` | Administrator | Applies or clears a live RAM appearance/scale/weapon-mode override on the selected creature's Entry ID. |
| `.epicbosses target weapons <MH> [OH] [Ranged]` | Administrator | Equips custom ItemIDs (`WeaponMode = 3`) on the selected creature's Entry ID (`0 0 0` restores native weapons). |
| `.epicbosses target rename <Name[\|Title]\|clear>` | Administrator | Renames (with optional `<Title>`) or restores the selected creature's Entry ID in RAM & client cache. |
| `.epicbosses target type <1-13\|0>` | Administrator | Overrides (`1`–`13`) or restores (`0`) the selected creature's `CreatureTemplate::type` in RAM. |
| `.epicbosses target blockai [on\|off]` | Administrator | Toggles `BlockNativeAI` in RAM for the selected creature's Entry ID (takes effect out of combat). |
| `.epicbosses target weather <type\|0> [grade]` | Administrator | Sets or clears localized smooth weather (`1=Rain, 2=Snow, 3=Sandstorm, 86=Thunders`) on the selected creature's Entry ID. |
| `.epicbosses target shake <0-65>` | Administrator | Sets or clears Camera Shake ID on the selected creature's Entry ID (immediately previews shake). |
| `.epicbosses target sound <SoundID\|0>` | Administrator | Sets or clears aggro Sound ID on the selected creature's Entry ID (immediately previews sound). |
| `.epicbosses target yell <text\|clear>` | Administrator | Sets or clears aggro Yell text on the selected creature's Entry ID. |
| `.epicbosses target transmog <hpPct> <displayId>` | Administrator | Sets or clears in-combat Phase Transmog (`0 0` to clear) on the selected creature's Entry ID. |
| `.epicbosses target spell <SpellID\|clear> [cdMs] [hpPct] [tgt] [emote]` | Administrator | Adds a live custom combat spell or clears all custom spells on the selected creature's Entry ID. |
| `.epicbosses target aggroreset <cdMs\|clear> [hpPct] [switch] [emote]` | Administrator | Adds a live threat reset or clears all threat resets on the selected creature's Entry ID. |
| `.epicbosses target forceboss / excludeimm / excludeelem [on\|off]` | Administrator | Toggles `ForceBoss`, CC Immunity Exclusion, or Elemental Strip Exclusion in RAM for the selected creature's Entry ID. |
| `.epicbosses target clear` | Administrator | Clears all live RAM RP, FX, spell, and threat-reset overrides on the selected creature's Entry ID. |

### Client Addon Commands (`/eboss` or `/epicbosses`)

| Command | Description |
| :--- | :--- |
| `/eboss` | Opens or closes the **Epic Bosses UI** control panel (also via Minimap icon or **Interface → AddOns → Epic Bosses**). |
| `/eboss tuning` | Opens the **Tuning** tab (live numeric parameters for all 8 affixes). |
| `/eboss systems` | Opens the **Systems** tab (all 12 immersion/RP subsystems). |
| `/eboss immunities` | Opens the **Immunities** tab (Vanilla CC + interactive 7-school Vanilla/TBC Elemental Strip). |
| `/eboss target` | Inspects the selected creature and opens the **Target RP & Combat Editor** tab. |
| `/eboss fx` | Opens the **FX Studio** tab (Smooth Weather & Dual-Layer Camera Shake). |
| `/eboss testshake [pct]` | Triggers an immediate Dual-Layer Camera Shake test. |
| `/eboss testweather [1\|2\|3\|86\|0]` | Smoothly fades in Rain (`1`), Snow (`2`), Sandstorm (`3`), Thunders (`86`), or fades out to clear sky (`0`). |
| `/eboss hud` | Toggles the movable **Floating Affix & Boss HUD** ON or OFF. |
| `/eboss reroll` | Shortcut for `.epicbosses affix reroll`. |
| `/eboss sync` | Requests a fresh full sync from the server. |
| `/eboss demo` | Previews the Floating HUD, Instance Affix Banner, and Combat Alert toast. |
| `/eboss minimap` | Toggles the Minimap button ON or OFF. |

</details>

---

## ⚙️ Configuration Example

<details>
<summary><strong>Click to view full configuration example (Ragefire Chasm, Vanilla/TBC Immunities, RP Overhaul & Affixes)</strong></summary>

Below is an example combining **Ragefire Chasm** boss enhancements, **Vanilla Boss Immunities & Vanilla/TBC Elemental Neutralization**, an **RP Boss Overhaul**, and **Dungeon & Raid Affixes**:

```ini
[worldserver]
[EpicBosses]

EpicBosses.Enable = 1

# 1. Cosmetic Auras (CreatureID SpellID)
EpicBosses.Auras.Enable = 1
EpicBosses.Auras = "11517 23511, 11518 16567, 11519 22577, 11520 46231"

# 2. Aggro Sounds and Roars (CreatureID SoundID)
EpicBosses.Sounds.Enable = 1
EpicBosses.Sounds = "11517 7136, 11518 8316, 11519 8593, 11520 8580"

# 3. Dual-Layer Camera Shakes (CreatureID ShakeType[1-65])
EpicBosses.CameraShake.Enable       = 1
EpicBosses.CameraShake.IntensityPct = 100
EpicBosses.CameraShake.DurationMs   = 1200
EpicBosses.CameraShake.Pulses       = 2
EpicBosses.CameraShake.Events       = 3
EpicBosses.CameraShake.AllBosses    = 0
EpicBosses.CameraShake = "11517 65, 11518 64, 11519 63, 11520 65"

# 4. In-Combat Transmogrification / Phase Change (CreatureID HealthPct NewDisplayID)
EpicBosses.Transmog.Enable = 1
EpicBosses.Transmog = "11517 50.0 14352, 11518 40.0 4609, 11519 30.0 18635, 11520 50.0 10469"

# 5. Pull Announcement Yells (CreatureID|Text)
EpicBosses.Yells.Enable = 1
EpicBosses.Yells = "11517|My cave! You should not have come!, 11518|The Burning Blade will consume this world!, 11519|The poison already flows through your veins..., 11520|I smell the delicious scent of your mortal souls..."

# 6. Smooth Weather Manipulation (CreatureID WeatherType[1=Rain,2=Snow,3=Sandstorm,86=Thunders] Intensity[0.1-1.0])
EpicBosses.Weather.Enable       = 1
EpicBosses.Weather.FadeInSec    = 6
EpicBosses.Weather.FadeOutSec   = 8
EpicBosses.Weather.Steps        = 5
EpicBosses.Weather.IntensityPct = 100
EpicBosses.Weather.Radius       = 120
EpicBosses.Weather = "11517 3 1.0, 11518 1 1.0, 11519 1 0.5, 11520 2 1.0"

# 7. Custom Boss Spells & Animations (CreatureID SpellID IntervalMs HealthPct TargetType EmoteID Triggered)
EpicBosses.Spells.Enable = 1
EpicBosses.Spells = "11517 16727 12000 100.0 0 18 1, 11518 20741 10000 100.0 0 54 1, 11519 29293 15000 75.0 0 53 1, 11520 27577 14000 100.0 2 0 1, 11520 8599 0 30.0 1 15 1"

# 8. Boss Aggro / Threat Reset (CreatureID IntervalMs HealthPct SwitchToRandom EmoteID)
EpicBosses.AggroReset.Enable = 1
EpicBosses.AggroReset = "11520 20000 100.0 1 15"

# 9. Vanilla Boss Immunities & Vanilla/TBC Elemental Immunity Neutralization
EpicBosses.Immunities.Enable = 1
EpicBosses.Immunities.Vanilla.Stun = 1
EpicBosses.Immunities.Vanilla.SilenceInterrupt = 1
EpicBosses.Immunities.Vanilla.CrowdControl = 1
EpicBosses.Immunities.Vanilla.Movement = 1
EpicBosses.Immunities.Vanilla.Disarm = 1
EpicBosses.Immunities.Vanilla.RemoveElementalImmunities = 1
EpicBosses.Immunities.Vanilla.RemoveElementalImmunities.AffectNonBosses = 1
EpicBosses.Immunities.Vanilla.RemoveElementalImmunities.SchoolMask = 126
EpicBosses.Immunities.TBC.RemoveElementalImmunities = 1
EpicBosses.Immunities.TBC.RemoveElementalImmunities.AffectNonBosses = 1
EpicBosses.Immunities.TBC.RemoveElementalImmunities.SchoolMask = 126
EpicBosses.Immunities.ForceBossCreatures = "7023,7274,7359,7603,7604,7605,7606,7607,7608,7797,13233,13596,9025,9026,9031,9041,9042,9056,9033,11143,17307,17536"
EpicBosses.Immunities.ExcludedCreatures = "15543,3673,3669,3670,3671"
EpicBosses.Immunities.ExcludedStunCreatures = "10440,1853,15516"
EpicBosses.Immunities.ExcludedSilenceInterruptCreatures = "15990,15953,15954,16065,16064,16062,16063,15263,15516,15341,15340,14517,14507,14510,14509,11380,12018,11988,12118,11518,4831,4832,7800,3977,3976,6487,4543,8929,9019,9017,9056,10811,10997,10438,10436,1853,10508,10503,10506,11486,11489,11492,9236,9736,7358,7271,7272,5721,5710,4275"
EpicBosses.Immunities.ExcludedCrowdControlCreatures = "15299"
EpicBosses.Immunities.ExcludedMovementCreatures = "15932,11583,15339,10363"
EpicBosses.Immunities.ExcludedDisarmCreatures = "3975,9568,12017,10429,10363,10808,15516,11382"
EpicBosses.Immunities.ExcludedElementalImmunityCreatures = "15275"

# 10. Constant Appearance & Weapons (CreatureID TargetModel [Scale] [WeaponMode] [MainHand OffHand Ranged])
EpicBosses.Appearance.Enable = 1
EpicBosses.Appearance = "11520 e17880 1.2 1"

# 11. Creature Rename & Optional Title (CreatureID|NewName[|NewTitle])
EpicBosses.Rename.Enable = 1
EpicBosses.Rename = "11520|Mannoroth|The Destructor"

# 12. Creature Classification / Type Override (CreatureID TypeID [1-13])
EpicBosses.CreatureType.Enable = 1
EpicBosses.CreatureType = "11520 3"

# 13. Block Native Creature AI (CreatureID1, CreatureID2, ...)
EpicBosses.BlockNativeAI.Enable = 1
EpicBosses.BlockNativeAI = "11520"

# 14. Companion Addon Sync (EpicBossesUI)
EpicBosses.AddonSync = 1

# 15. Dungeon & Raid Affixes
EpicBosses.Affixes.Enable = 1
EpicBosses.Affixes.AffectDungeons = 1
EpicBosses.Affixes.AffectRaids = 1
EpicBosses.Affixes.AffectOverworld = 0
EpicBosses.Affixes.RotationMode = 1
EpicBosses.Affixes.Count = 2
EpicBosses.Affixes.AnnounceOnEnter = 1
EpicBosses.Affixes.Pool = "all"
EpicBosses.Affixes.FixedList = "fortified,raging"
EpicBosses.Affixes.ExcludedMaps = ""
```

</details>

---

## 🔄 Disabling or Modifying Features Live In-Game

<details>
<summary><strong>Click to view live hot-reloading & revert behavior (<code>/eboss</code> & <code>.reload config</code>)</strong></summary>

You can toggle affixes, tune numeric values, flip subsystems/immunities, or test RP overrides live in RAM at any time via **`/eboss`** or `.epicbosses` commands without touching `mod_epic_bosses.conf`.

To edit persistent defaults or revert all RAM-only experiments:

1. Open `mod_epic_bosses.conf` inside your server's `configs/modules/` directory.
2. Adjust any setting (or leave your defaults untouched if you just want to undo live RAM changes).
3. In-game, run `.reload config` (or click **Restore `.conf`** in `/eboss`).
4. **Immediate Effect:**
   - **Affixes:** Clears live instance overrides/rolls, applies your `.conf` rotation/tuning immediately, and syncs all subscribed `EpicBossesUI` clients.
   - **Combat Timers (`Spells`, `Transmog`, `AggroReset`):** Check config state every second and stop or update immediately.
   - **RP Overrides (`Appearance`, `Rename`, `CreatureType`, `BlockNativeAI`):** Already-tracked creatures sync or cleanly revert their model, scale, weapons, name/title, client query cache, RAM `CreatureType`, and native AI (once out of combat) within 1 second.
   - **Immunities & Elemental Neutralization:** Automatically re-evaluated on spawn (`OnCreatureAddWorld`), combat pull (`OnUnitEnterCombat`), and within 1 second for nearby tracked creatures.

</details>

---

## 🖼️ Showcase

<details>
<summary><strong>Click to view in-game screenshots</strong></summary>

<br>

<img width="4096" height="2021" alt="1" src="https://github.com/user-attachments/assets/d306ce87-0018-465c-a21b-c08bd66d1a94" />
<img width="4096" height="2012" alt="2" src="https://github.com/user-attachments/assets/facae836-2405-464a-a11e-77b45b314cb6" />

</details>

---

## 🛠️ Installation & Upgrading

### 1. Server Module Installation
1. Clone or copy the `mod-epic-bosses` directory into your AzerothCore `modules/` folder:
   ```bash
   cd /path/to/azerothcore-wotlk/modules
   git clone https://github.com/mama128/mod-epic-bosses.git mod-epic-bosses
   ```
2. Re-run **CMake** and compile your AzerothCore solution.
3. Copy `conf/mod_epic_bosses.conf.dist` into your server's `configs/modules/` folder and rename it to `mod_epic_bosses.conf`.
4. Edit `mod_epic_bosses.conf` (or tune live in-game via `/eboss`) and reload changes at any time using `.reload config`.

### 2. Client Companion Addon Installation (Optional & Recommended)
1. Copy the folder `addons/EpicBossesUI/` from this repository into your WoW 3.3.5a client:
   ```text
   <WoW_3.3.5a>/Interface/AddOns/EpicBossesUI/
   ```
2. Launch WoW, click **AddOns** on the character selection screen, and enable **Epic Bosses UI**.
3. Log in, click the Minimap dragon button (or type `/eboss` / open **Interface → AddOns → Epic Bosses**), and verify the status reads **Synced**.

### Upgrading to `v2.1.0`
- Pull **both** `src/EpicBosses.hpp` and `src/EpicBosses.cpp`, rebuild the **`modules`** target in Visual Studio (`RelWithDebInfo`), then build **`worldserver`**.
- Merge the new `EpicBosses.Weather.*` (`FadeInSec`, `FadeOutSec`, `Steps`, `IntensityPct`, `Radius`) and `EpicBosses.CameraShake.*` (`IntensityPct`, `DurationMs`, `Pulses`, `Events`, `AllBosses`) keys from `conf/mod_epic_bosses.conf.dist` into your active `configs/modules/mod_epic_bosses.conf`.
- Update `addons/EpicBossesUI/` in `<WoW_3.3.5a>/Interface/AddOns/EpicBossesUI/` and `/reload` to unlock the 7-tab `EpicBossesUI` v2.1.0 (dedicated `Immunities` & `FX Studio` tabs, Rotation Pool editor, and full Target RP/FX/Spells/Weapons controls).

---

## Compatibility & License

- **Core:** AzerothCore WotLK 3.3.5a (build `12340`)
- **Footprint:** 100% RAM-only — zero core patches, zero SQL writes, zero client DBC/MPQ edits (all affixes, immunities, RP overrides, and AI swaps revert cleanly via `.reload config`)
- **Client Addon:** Optional `EpicBossesUI` (`CHAT_MSG_ADDON`, prefix `EBS`, zero packets sent to Playerbots); 100% functional server-side without the addon
- **Compatible Modules & Playstyles:**
  - Full ecosystem synergy (zero hard C++ dependencies): [`mod-global-scaling`](https://github.com/mama128/mod-global-scaling) (*Fortified*/*Tyrannical* use damage reduction hooks instead of altering `MaxHealth`), [`mod-global-scaling-loot`](https://github.com/mama128/mod-global-scaling-loot), [`mod-global-scaling-objectives`](https://github.com/mama128/mod-global-scaling-objectives) (distinct Overworld vs. Instance affix pools), and [`mod-class-balancing`](https://github.com/mama128/mod-class-balancing)
  - `mod-playerbots`, solo play, and group/raid play
- **License:** [GNU AGPL v3](https://www.gnu.org/licenses/agpl-3.0.en.html)

