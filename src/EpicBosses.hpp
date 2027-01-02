/*
 * Copyright (C) 2016-2026 AzerothCore <http://www.azerothcore.org/>
 * Licensed under the AGPL v3 license.
 */

#ifndef EPIC_BOSSES_HPP
#define EPIC_BOSSES_HPP

#include "ScriptMgr.h"
#include "Config.h"
#include "Creature.h"
#include "Player.h"
#include "Chat.h"
#include "ChatCommand.h"
#include "Optional.h"
#include <map>
#include <vector>
#include <string>

struct TransmogData
{
    float HealthPct;
    uint32 NewDisplayID;
};

struct AppearanceData
{
    uint32 TargetID = 0;
    bool IsCreatureEntry = false;
    float Scale = 0.0f;
    uint8 WeaponMode = 0; // 0 = Keep original, 1 = Clear/Hide, 2 = Copy from eEntryID, 3 = Custom ItemIDs
    uint32 CustomWeapons[3] = { 0, 0, 0 };
};

struct RenameData
{
    std::string Name;
    std::string SubName;
    bool HasCustomSubName = false;
};

struct EpicBossWeatherData
{
    uint32 Type;
    float Grade;
};

struct SpellData
{
    uint32 SpellID;
    uint32 IntervalMs;
    float HealthPct;
    uint32 TargetType;
    uint32 EmoteID;
    bool Triggered;
};

struct AggroResetData
{
    uint32 IntervalMs;
    float HealthPct;
    bool SwitchToRandom;
    uint32 EmoteID;
};

class Epic_Bosses_WorldScript : public WorldScript
{
public:
    Epic_Bosses_WorldScript() : WorldScript("Epic_Bosses_WorldScript") { }

    void OnAfterConfigLoad(bool reload) override;
    void OnStartup() override;
};

class Epic_Bosses_CreatureScript : public AllCreatureScript
{
public:
    Epic_Bosses_CreatureScript() : AllCreatureScript("Epic_Bosses_CreatureScript") { }

    void OnCreatureAddWorld(Creature* creature) override;
    void OnCreatureRemoveWorld(Creature* creature) override;
};

class Epic_Bosses_UnitScript : public UnitScript
{
public:
    Epic_Bosses_UnitScript() : UnitScript("Epic_Bosses_UnitScript") { }

    void OnUnitEnterCombat(Unit* unit, Unit* victim) override;
    void OnUnitDeath(Unit* unit, Unit* killer) override;
    void ModifyMeleeDamage(Unit* target, Unit* attacker, uint32& damage) override;
    void ModifySpellDamageTaken(Unit* target, Unit* attacker, int32& damage, SpellInfo const* spellInfo) override;
    void ModifyPeriodicDamageAurasTick(Unit* target, Unit* attacker, uint32& damage, SpellInfo const* spellInfo) override;
    void ModifyHealReceived(Unit* target, Unit* healer, uint32& addhealth, SpellInfo const* spellInfo) override;
};

class Epic_Bosses_PlayerScript : public PlayerScript
{
public:
    Epic_Bosses_PlayerScript() : PlayerScript("Epic_Bosses_PlayerScript") { }

    void OnPlayerLogin(Player* player) override;
    void OnPlayerLogout(Player* player) override;
    void OnPlayerMapChanged(Player* player) override;
};

class epic_bosses_commandscript : public CommandScript
{
public:
    epic_bosses_commandscript() : CommandScript("epic_bosses_commandscript") { }

    Acore::ChatCommands::ChatCommandTable GetCommands() const override;

    static bool HandleInfoCommand(ChatHandler* handler);
    static bool HandleStatusCommand(ChatHandler* handler);
    static bool HandleSyncCommand(ChatHandler* handler, Optional<std::string> subArg);
    static bool HandleToggleCommand(ChatHandler* handler);
    static bool HandleSetCommand(ChatHandler* handler, Optional<std::string> keyArg, Optional<std::string> valArg);

    static bool HandleAffixListCommand(ChatHandler* handler);
    static bool HandleAffixSetCommand(ChatHandler* handler, Optional<Acore::ChatCommands::Tail> listArg);
    static bool HandleAffixToggleCommand(ChatHandler* handler, Optional<std::string> affixArg);
    static bool HandleAffixRerollCommand(ChatHandler* handler, Optional<uint32> countArg);
    static bool HandleAffixClearCommand(ChatHandler* handler);

    static bool HandleTargetAuraCommand(ChatHandler* handler, Optional<uint32> spellIdArg);
    static bool HandleTargetAppearanceCommand(ChatHandler* handler, Optional<std::string> modelArg, Optional<float> scaleArg, Optional<uint32> weaponModeArg);
    static bool HandleTargetRenameCommand(ChatHandler* handler, Optional<Acore::ChatCommands::Tail> textArg);
    static bool HandleTargetTypeCommand(ChatHandler* handler, Optional<uint32> typeIdArg);
    static bool HandleTargetBlockAICommand(ChatHandler* handler, Optional<std::string> stateArg);
    static bool HandleTargetWeatherCommand(ChatHandler* handler, Optional<uint32> typeArg, Optional<float> gradeArg);
    static bool HandleTargetShakeCommand(ChatHandler* handler, Optional<uint32> shakeIdArg);
    static bool HandleTargetSoundCommand(ChatHandler* handler, Optional<uint32> soundIdArg);
    static bool HandleTargetYellCommand(ChatHandler* handler, Optional<Acore::ChatCommands::Tail> textArg);
    static bool HandleTargetTransmogCommand(ChatHandler* handler, Optional<float> hpPctArg, Optional<uint32> displayIdArg);
    static bool HandleTargetWeaponsCommand(ChatHandler* handler, Optional<uint32> mainHandArg, Optional<uint32> offHandArg, Optional<uint32> rangedArg);
    static bool HandleTargetSpellCommand(ChatHandler* handler, Optional<std::string> spellOrClearArg, Optional<uint32> intervalMsArg, Optional<float> healthPctArg, Optional<uint32> targetTypeArg, Optional<uint32> emoteIdArg);
    static bool HandleTargetAggroResetCommand(ChatHandler* handler, Optional<std::string> intervalOrClearArg, Optional<float> healthPctArg, Optional<uint32> switchRandomArg, Optional<uint32> emoteIdArg);
    static bool HandleTargetForceBossCommand(ChatHandler* handler, Optional<std::string> stateArg);
    static bool HandleTargetExcludeImmCommand(ChatHandler* handler, Optional<std::string> stateArg);
    static bool HandleTargetExcludeElemCommand(ChatHandler* handler, Optional<std::string> stateArg);
    static bool HandleTargetClearCommand(ChatHandler* handler);
};

void AddSC_mod_epic_bosses();

#endif // EPIC_BOSSES_HPP
