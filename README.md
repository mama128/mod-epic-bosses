# mod-epic-bosses (AzerothCore 3.3.5a)

![mod-epic-bosses](https://raw.githubusercontent.com/mama128/mod-epic-bosses/main/banner.png)

**`mod-epic-bosses`** is a C++ module for **AzerothCore 3.3.5a (Wrath of the Lich King)** designed to enhance immersion ("Game Feel"), combat encounters, and custom RP boss creation.

Entirely driven by its configuration file (requiring no recompilation or database edits), this module lets you attach visual, audio, and atmospheric effects, **non-intrusive custom spell rotations with synchronized animations, threat/aggro resets, standardized TBC/WotLK Vanilla boss immunities, natural Vanilla & TBC elemental immunity neutralization, and full RAM-only RP encounter overhauls (constant model & weapon swaps, custom names/titles, creature type overrides, and native AI blocking)** to any creature (`EntryID`).

> **Want to scale enemy levels, stats, quest XP, and loot money across Vanilla, TBC, and WotLK?** Check out **[mod-global-scaling](https://github.com/mama128/mod-global-scaling)**.
>
> **Want scaled creatures, dungeons, raids, quests, and chests to also drop level-appropriate equipment?** Check out **[mod-global-scaling-loot](https://github.com/mama128/mod-global-scaling-loot)**.
>
> **Want to rebalance classes, spells, talents, glyphs, procs, SP/AP coefficients, and pets live via `.ini` files (with an optional tooltip addon)?** Check out **[mod-class-balancing](https://github.com/mama128/mod-class-balancing)**.


> 📋 **Recent Changes:** See [CHANGELOG.md](CHANGELOG.md) for the full version history.

---

## 🛡️ Non-Intrusive & Safe Architecture

- **Zero Database or DBC Modifications:** Nothing is written to or altered in your `acore_world` database (`creature_template`, `creature_equip_template`, `smart_scripts`, etc.) or client `.dbc` files. All mechanics, immunities, visual/RP overrides, and AI swaps run purely in server memory (RAM) via AzerothCore C++ hooks.
- **Full Reversibility:** Disabling the module, toggling off an individual system, or removing a creature's `EntryID` from the `.conf` file restores the creature back to its native Blizzlike state including original model, scale, weapons, name/title, `CreatureTemplate::type`, client query cache, native AI, and database immunities.
- **Live Hot-Reloading (`.reload config`):** Add, tweak, or disable spells, timers, visual effects, immunity exclusions, and RP overrides live in-game without restarting `worldserver`.

---

## ✨ Key Features

The module features **13 independent systems** that can be individually enabled, disabled, and customized in `mod_epic_bosses.conf`:

<details>
<summary><strong>1. Spawn Cosmetic Auras (<code>EpicBosses.Auras</code>)</strong></summary>

Automatically applies a purely visual spell aura (`SpellID`) to the boss as soon as it spawns into the world (`OnCreatureAddWorld`) and re-applies it on combat pull if cleared by a reset.
- **Format:** `"CreatureID SpellID, CreatureID2 SpellID2"`
- **Examples (Ragefire Chasm):** Intense Fire Aura (`46231`) on Taragaman (`11520`), Shadowform (`16567`) on Jergosh (`11518`), or Green Poison Aura (`33902`) on Bazzalan (`11519`).

</details>

<details>
<summary><strong>2. Aggro Sounds and Roars (<code>EpicBosses.Sounds</code>)</strong></summary>

Plays a distance-based sound effect or voice line (`SoundID`) when the boss enters combat (`OnUnitEnterCombat`).
- **Format:** `"CreatureID SoundID, CreatureID2 SoundID2"`
- **Examples:** C'Thun's Terrifying Laugh (`8580`), Satyr Laugh (`8593`), or Beast Roar (`7136`).

</details>

<details>
<summary><strong>3. Screen-Shaking Camera Effects (<code>EpicBosses.CameraShake</code>)</strong></summary>

Shakes the screen of all players within a **100-yard radius** around the boss upon pull by sending the `SMSG_CAMERA_SHAKE` packet directly to nearby clients.
- **Format:** `"CreatureID ShakeType, CreatureID2 ShakeType2"` (Shake IDs range from `1` to `65`, where `65` is a heavy earthquake shake).

</details>

<details>
<summary><strong>4. In-Combat Phase Transmogrification (<code>EpicBosses.Transmog</code>)</strong></summary>

Monitors the boss's health every second (`1000 ms`) and dynamically transforms its model (`DisplayID`) when dropping below a configured HP percentage threshold, accompanied by a visual transformation flash (`Spell 24085`). Automatically restores the creature's native (or `Appearance`-overridden) model if the encounter resets/wipes.
- **Format:** `"CreatureID HealthPct NewDisplayID, CreatureID2 HealthPct2 NewDisplayID2"`
- **Examples:** Taragaman (`11520`) transforms into a Giant Doomguard (`10469`) at `50.0%` HP; Jergosh (`11518`) transforms into a Voidwalker (`4609`) at `40.0%` HP.

</details>

<details>
<summary><strong>5. Combat Pull Announcement Yells (<code>EpicBosses.Yells</code>)</strong></summary>

The boss yells a custom red-text announcement phrase in universal chat upon being engaged.
- **Format:** `"CreatureID|Text, CreatureID2|Text2"` (uses the `|` pipe character as a separator between the Creature ID and the text).

</details>

<details>
<summary><strong>6. Localized Weather Manipulation (<code>EpicBosses.Weather</code>)</strong></summary>

Instantly changes the weather for all players within a **100-yard radius** when the boss is engaged by sending a direct `SMSG_WEATHER` packet to nearby players (bypassing the global `WeatherMgr` so only players fighting the boss are affected).
- **Weather Types:** `0` = Fine/Clear, `1` = Rain, `2` = Snow, `3` = Sandstorm.
- **Intensity:** `0.1` to `1.0`.
- **Format:** `"CreatureID WeatherType Intensity, CreatureID2 WeatherType2 Intensity2"`
- *(Note: Weather effects are rendered by the client in outdoor zones and open-sky instances such as Zul'Gurub or Ruins of Ahn'Qiraj).*

</details>

<details>
<summary><strong>7. Custom Boss Spells & Animations (<code>EpicBosses.Spells</code>)</strong></summary>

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
<summary><strong>8. Boss Aggro / Threat Reset (<code>EpicBosses.AggroReset</code>)</strong></summary>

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
<summary><strong>9. Boss Immunities & Vanilla/TBC Elemental Neutralization (<code>EpicBosses.Immunities</code>)</strong></summary>

When running legacy encounters on WotLK or scaled level 80 servers, two opposite issues occur:
1. In Classic/Vanilla (`expansion == 0`), many dungeon bosses, rare elites, and even some raid bosses lack standardized `MechanicImmuneMask` flags in the database, allowing players to trivialize encounters via stuns, kiting, disarms, or hard crowd control.
2. Across both **Vanilla (`expansion == 0`)** and **The Burning Crusade (`expansion == 1`)**, many creatures (such as Blackrock/Molten Core Fire Elementals, Ragnaros, Onyxia, Outland Elementals, Al'ar, The Curator, Supremus, and boss-summoned elemental adds) have **hardcoded innate elemental school immunities** that completely lock out specific caster specs (Fire Mage, Frost Mage, Destruction Warlock, Elemental Shaman, etc.).

This system automatically upgrades **Vanilla Dungeon Bosses, Raid Bosses, World Bosses, Rare Elites (`rank == 2`), and custom `ForceBossCreatures`** to TBC/WotLK boss immunity standards (ignoring normal/elite trash adds, friendly NPCs, player pets, and triggers), and independently **neutralizes natural elemental school immunities on Vanilla and TBC creatures** (including boss-summoned adds) while keeping buff/aura immunities and player pets/guardians/totems untouched:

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
<summary><strong>10. Constant Appearance & Weapon Override (<code>EpicBosses.Appearance</code>)</strong></summary>

Permanently overrides a creature's model **even out of combat** (unlike `Transmog`, which only triggers at an HP threshold in combat). Because the WoW 3.3.5a client binds skeletal animations and creature voice/sound sets to the `DisplayID`, the transformed creature automatically adopts the new model's animations and sound effects.
- **Format:** `"CreatureID TargetModel [Scale] [WeaponMode] [MainHandID OffHandID RangedID], ..."`

| Parameter | Description | Values / Examples |
| :--- | :--- | :--- |
| **CreatureID** | Creature Entry ID to transform | e.g., `11520` (Taragaman the Hungerer) or `11997` (Mannoroth) |
| **TargetModel** | New model source | Direct `DisplayID` (e.g., `21135`), Creature Entry prefixed with `e` (e.g., `e11997` to copy model & scale), or `0` to keep the native model and only change scale/weapons |
| **Scale** | Optional scale override | `0.0` = keep native/target scale, or custom float (e.g., `1.2`) |
| **WeaponMode** | Optional visual weapon override | `0` = Keep original weapons, `1` = Hide/clear all weapons, `2` = Copy weapons from `eEntryID` (`creature_equip_template`), `3` = Equip custom ItemIDs (`MainHandID [OffHandID] [RangedID]`) |

- **Examples:**
  - Turn Taragaman the Hungerer (`11520`) into Mannoroth's model (`e11997`), scale `1.2`, and hide the Sword: `"11520 e11997 1.2 1"`
  - Turn Mannoroth (`11997`) into Taragaman the Hungerer (`e11520`) and force the Warglaives of Azzinoth (`32837` / `32838`): `"11997 e11520 1.0 3 32837 32838 0"`

</details>

<details>
<summary><strong>11. Creature Rename & Optional Title (<code>EpicBosses.Rename</code>)</strong></summary>

Renames any creature purely in server RAM and pushes `SMSG_CREATURE_QUERY_RESPONSE` packets to players so nameplates, target frames, tooltips, combat logs, and yells display the custom name and optional `<Title>`.
- **Format:** `"CreatureID|NewName, ..."` or `"CreatureID|NewName|NewTitle, ..."`
  - Omit the second `|` to keep the creature's native subname/title.
  - End with a trailing `|` (e.g., `"11520|Mannoroth the Destructor|"`) to clear the native title.

</details>

<details>
<summary><strong>12. Creature Classification / Type Override (<code>EpicBosses.CreatureType</code>)</strong></summary>

Overrides a creature's classification (`CreatureTemplate::type`) purely in server RAM and syncs client tooltips via `SMSG_CREATURE_QUERY_RESPONSE`. Server-side combat mechanics that check creature type (*Exorcism*, *Holy Wrath*, *Shackle Undead*, *Scare Beast*, *Turn Evil*, Hunter tracking, etc.) work automatically with the new type.
- **Format:** `"CreatureID TypeID, ..."`
- **Valid `CreatureType.dbc` IDs:** `1` = Beast, `2` = Dragonkin, `3` = Demon, `4` = Elemental, `5` = Giant, `6` = Undead, `7` = Humanoid, `8` = Critter, `9` = Mechanical, `10` = Not specified, `11` = Totem, `12` = Non-combat Pet, `13` = Gas Cloud.

</details>

<details>
<summary><strong>13. Block Native Creature AI (<code>EpicBosses.BlockNativeAI</code>)</strong></summary>

Replaces listed creatures' native C++ or SmartAI scripts in memory with a clean melee-only AI (retaining standard aggro, chasing, melee attacks, and evade reset). Suppresses all native spells, phases, yells, and scripted sounds so **only** your configured `EpicBosses` abilities, yells, sounds, and phase morphs run — ideal for rebuilding historical or custom RP encounters on top of existing creatures.
- **Format:** `"CreatureID1, CreatureID2, ..."`
- *(Note: When disabled or removed via `.reload config`, the creature's native AI is automatically re-initialized once it is out of combat.)*

</details>

---

## ⚙️ Configuration Example

<details>
<summary><strong>Click to view full configuration example (Ragefire Chasm, Vanilla/TBC Immunities & RP Boss Overhaul)</strong></summary>

Below is an example combining **Ragefire Chasm** boss enhancements, **Vanilla Boss Immunities & Vanilla/TBC Elemental Neutralization**, and an **RP Boss Overhaul** (re-imagining Entry `11520` as *Mannoroth the Destructor* with custom spells and blocked native AI):

```ini
[worldserver]
[EpicBosses]

EpicBosses.Enable = 1

# 1. Cosmetic Auras (CreatureID SpellID)
EpicBosses.Auras.Enable = 1
EpicBosses.Auras = "11517 23511, 11518 16567, 11519 33902, 11520 46231"

# 2. Aggro Sounds and Roars (CreatureID SoundID)
EpicBosses.Sounds.Enable = 1
EpicBosses.Sounds = "11517 7136, 11518 8316, 11519 8593, 11520 8580"

# 3. Camera Shakes (CreatureID ShakeType[1-65])
EpicBosses.CameraShake.Enable = 1
EpicBosses.CameraShake = "11517 65, 11518 64, 11519 63, 11520 65"

# 4. In-Combat Transmogrification / Phase Change (CreatureID HealthPct NewDisplayID)
EpicBosses.Transmog.Enable = 1
EpicBosses.Transmog = "11517 50.0 14352, 11518 40.0 4609, 11519 30.0 18635, 11520 50.0 10469"

# 5. Pull Announcement Yells (CreatureID|Text)
EpicBosses.Yells.Enable = 1
EpicBosses.Yells = "11517|My cave! You should not have come!, 11518|The Burning Blade will consume this world!, 11519|The poison already flows through your veins..., 11520|I smell the delicious scent of your mortal souls..."

# 6. Weather Manipulation (CreatureID WeatherType[1=Rain,2=Snow,3=Sandstorm] Intensity[0.1-1.0])
EpicBosses.Weather.Enable = 1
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
```

</details>

---

## 🔄 Disabling or Modifying Features Live In-Game

<details>
<summary><strong>Click to view live hot-reloading & revert behavior (<code>.reload config</code>)</strong></summary>

You can disable the entire module, toggle individual systems, or adjust RP overrides and immunity exclusions at any time without restarting the server:

1. Open `mod_epic_bosses.conf` inside your server's `configs/modules/` directory.
2. Set `EpicBosses.Enable = 0` to turn off the entire module, or disable any specific toggle (e.g., `EpicBosses.Spells.Enable = 0`, `EpicBosses.Appearance.Enable = 0`, `EpicBosses.BlockNativeAI.Enable = 0`, `EpicBosses.Immunities.Vanilla.RemoveElementalImmunities = 0`, or `EpicBosses.Immunities.TBC.RemoveElementalImmunities = 0`).
3. In-game, run the GM command:
   ```text
   .reload config
   ```
4. **Immediate Effect:**
   - **Combat Timers (`Spells`, `Transmog`, `AggroReset`):** Check config state every second and stop or update immediately.
   - **RP Overrides (`Appearance`, `Rename`, `CreatureType`, `BlockNativeAI`):** Already-tracked creatures sync or cleanly revert their model, scale, weapons, name/title, client query cache, RAM `CreatureType`, and native AI (once out of combat) within 1 second. If you add a brand-new `EntryID` to a creature that was already spawned, target it and run `.respawn` (or engage it once) to attach live tracking.
   - **Immunities & Elemental Neutralization:** Automatically re-evaluated on spawn (`OnCreatureAddWorld`) and on combat pull (`OnUnitEnterCombat`), preserving or restoring native database immunities for both Vanilla and TBC creatures.
   - If an already-spawned boss still displays a spawn cosmetic aura after disabling `Auras`, targeting it and typing `.respawn` resets its visual state back to normal.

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

## 🛠️ Installation & Usage

1. Clone or copy the `mod-epic-bosses` directory into your AzerothCore `modules/` folder:
   ```bash
   cd /path/to/azerothcore-wotlk/modules
   git clone https://github.com/mama128/mod-epic-bosses.git mod-epic-bosses
   ```
2. Re-run **CMake** and compile your AzerothCore solution.
3. Copy `conf/mod_epic_bosses.conf.dist` into your server's `configs/modules/` folder and rename it to `mod_epic_bosses.conf`.
4. Edit `mod_epic_bosses.conf` to customize your encounters and reload changes live in-game at any time using `.reload config`.
