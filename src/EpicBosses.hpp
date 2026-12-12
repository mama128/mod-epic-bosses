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
};

class Epic_Bosses_PlayerScript : public PlayerScript
{
public:
    Epic_Bosses_PlayerScript() : PlayerScript("Epic_Bosses_PlayerScript") { }

    void OnPlayerLogin(Player* player) override;
    void OnPlayerMapChanged(Player* player) override;
};

void AddSC_mod_epic_bosses();

#endif // EPIC_BOSSES_HPP
