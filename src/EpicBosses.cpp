/*
 * Copyright (C) 2016-2026 AzerothCore <http://www.azerothcore.org/>
 * Licensed under the AGPL v3 license.
 */

#include "EpicBosses.hpp"
#include "ScriptedCreature.h"
#include "Log.h"
#include "Opcodes.h"
#include "Map.h"
#include "GridNotifiers.h"
#include "GridNotifiersImpl.h"
#include "WorldPacket.h"
#include "WorldSession.h"
#include "ObjectMgr.h"
#include "Random.h"
#include "SpellDefines.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "SpellAuras.h"
#include "SpellAuraEffects.h"
#include "SharedDefines.h"
#include "DBCStores.h"
#include <algorithm>
#include <sstream>
#include <list>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <shared_mutex>
#include <mutex>
#include <atomic>
#include <limits>
#include <type_traits>
#include <cmath>
#include <functional>

namespace
{
    class EpicBossCallbackEvent : public BasicEvent
    {
    public:
        explicit EpicBossCallbackEvent(std::function<void()> callback)
            : _callback(std::move(callback)) { }

        bool Execute(uint64, uint32) override
        {
            if (_callback)
                _callback();
            return true;
        }

        bool IsDeletable() const override { return true; }

    private:
        std::function<void()> _callback;
    };

    // Clean melee-only AI used when BlockNativeAI is active:
    // blocks native spells, phases, yells, and scripted sounds while preserving standard aggro, chasing, melee, and evade.
    class EpicBossBlankAI : public ScriptedAI
    {
    public:
        explicit EpicBossBlankAI(Creature* creature) : ScriptedAI(creature) { }

        void Reset() override { }

        void UpdateAI(uint32 /*diff*/) override
        {
            if (!UpdateVictim())
                return;

            DoMeleeAttackIfReady();
        }
    };

    WorldPacket BuildCustomCreatureQueryPacket(
        CreatureTemplate const* ci,
        uint32 entry,
        std::string const& overrideName,
        bool hasNameOverride,
        std::string const& overrideSubName,
        bool hasSubNameOverride,
        uint32 overrideType,
        bool hasTypeOverride,
        LocaleConstant loc_idx)
    {
        std::string Name = ci->Name;
        std::string Title = ci->SubName;

        if (loc_idx >= LOCALE_enUS)
        {
            if (CreatureLocale const* cl = sObjectMgr->GetCreatureLocale(entry))
            {
                ObjectMgr::GetLocaleString(cl->Name, loc_idx, Name);
                ObjectMgr::GetLocaleString(cl->Title, loc_idx, Title);
            }
        }

        if (hasNameOverride)
            Name = overrideName;

        if (hasSubNameOverride)
            Title = overrideSubName;

        uint32 creatureType = hasTypeOverride ? overrideType : ci->type;

        WorldPacket data(SMSG_CREATURE_QUERY_RESPONSE, 100);
        data << uint32(entry);                                       // creature entry
        data << Name;
        data << uint8(0) << uint8(0) << uint8(0);                    // name2, name3, name4, always empty
        data << Title;
        data << ci->IconName;                                        // "Directions" for guard, string for Icons 2.3.0
        data << uint32(ci->type_flags);                              // flags
        data << uint32(creatureType);                                // CreatureType.dbc
        data << uint32(ci->family);                                  // CreatureFamily.dbc
        data << uint32(ci->rank);                                    // Creature Rank (elite, boss, etc.)
        data << uint32(ci->KillCredit[0]);                           // new in 3.1, kill credit
        data << uint32(ci->KillCredit[1]);                           // new in 3.1, kill credit
        if (ci->GetModelByIdx(0))
            data << uint32(ci->GetModelByIdx(0)->CreatureDisplayID); // Modelid1
        else
            data << uint32(0);
        if (ci->GetModelByIdx(1))
            data << uint32(ci->GetModelByIdx(1)->CreatureDisplayID); // Modelid2
        else
            data << uint32(0);
        if (ci->GetModelByIdx(2))
            data << uint32(ci->GetModelByIdx(2)->CreatureDisplayID); // Modelid3
        else
            data << uint32(0);
        if (ci->GetModelByIdx(3))
            data << uint32(ci->GetModelByIdx(3)->CreatureDisplayID); // Modelid4
        else
            data << uint32(0);
        data << float(ci->ModHealth);                                // dmg/hp modifier
        data << float(ci->ModMana);                                  // dmg/mana modifier
        data << uint8(ci->RacialLeader);

        CreatureQuestItemList const* items = sObjectMgr->GetCreatureQuestItemList(entry);
        if (items)
            for (std::size_t i = 0; i < MAX_CREATURE_QUEST_ITEMS; ++i)
                data << (i < items->size() ? uint32((*items)[i]) : uint32(0));
        else
            for (std::size_t i = 0; i < MAX_CREATURE_QUEST_ITEMS; ++i)
                data << uint32(0);

        data << uint32(ci->movementId);                              // CreatureMovementInfo.dbc
        return data;
    }
}

namespace EpicBossConfig
{
    std::shared_mutex ConfigMutex;
    std::atomic<uint64> ConfigRevision(1);
    std::atomic<bool> WorldStarted(false);

    bool Enable = true;
    bool AurasEnable = true;
    bool SoundsEnable = true;
    bool CameraShakeEnable = true;
    bool TransmogEnable = true;
    bool YellsEnable = true;
    bool WeatherEnable = true;
    bool SpellsEnable = true;
    bool AggroResetEnable = true;

    // RP / Encounter Overhaul Systems (RAM-Only, Reversible)
    bool AppearanceEnable = true;
    bool RenameEnable = true;
    bool CreatureTypeEnable = true;
    bool BlockNativeAIEnable = true;

    // Vanilla Boss Immunities Configuration (TBC/WotLK Standardization)
    bool ImmunitiesEnable = true;
    bool VanillaBossStunImmunity = true;
    bool VanillaBossSilenceInterruptImmunity = true;
    bool VanillaBossCrowdControlImmunity = true;
    bool VanillaBossMovementImmunity = true;
    bool VanillaBossDisarmImmunity = true;

    // Natural Elemental School Immunity Neutralization (Preserves Buff/Aura Immunities)
    bool VanillaRemoveElementalImmunities = true;
    bool VanillaRemoveElementalImmunitiesAffectNonBosses = true;
    uint32 VanillaElementalImmunitySchoolMask = SPELL_SCHOOL_MASK_MAGIC; // 126 = Holy|Fire|Nature|Frost|Shadow|Arcane

    bool TBCRemoveElementalImmunities = true;
    bool TBCRemoveElementalImmunitiesAffectNonBosses = true;
    uint32 TBCElementalImmunitySchoolMask = SPELL_SCHOOL_MASK_MAGIC; // 126 = Holy|Fire|Nature|Frost|Shadow|Arcane

    std::set<uint32> ForceBossCreatures;
    std::set<uint32> ImmunityExcludedCreatures;
    std::set<uint32> StunImmunityExcludedCreatures;
    std::set<uint32> SilenceInterruptExcludedCreatures;
    std::set<uint32> CrowdControlExcludedCreatures;
    std::set<uint32> MovementExcludedCreatures;
    std::set<uint32> DisarmExcludedCreatures;
    std::set<uint32> ElementalImmunityExcludedCreatures;

    std::map<uint32, uint32> Auras;
    std::map<uint32, uint32> Sounds;
    std::map<uint32, uint32> CameraShakes;
    std::map<uint32, TransmogData> Transmogs;
    std::map<uint32, std::string> Yells;
    std::map<uint32, EpicBossWeatherData> Weathers;
    std::map<uint32, std::vector<SpellData>> Spells;
    std::map<uint32, std::vector<AggroResetData>> AggroResets;

    std::map<uint32, AppearanceData> Appearances;
    std::map<uint32, RenameData> Renames;
    std::map<uint32, uint32> CreatureTypes;
    std::set<uint32> BlockNativeAICreatures;

    struct StrippedImmunityEntry
    {
        uint32 SpellId = 0;
        SpellImmunity ImmunityType = IMMUNITY_SCHOOL;
        uint32 SchoolMask = 0;
        uint32 KeptSchoolMask = 0;
    };

    struct BossImmunityState
    {
        bool AppliedStunImmunity = false;
        bool AppliedSilenceInterruptImmunity = false;
        bool AppliedCrowdControlImmunity = false;
        bool AppliedMovementImmunity = false;
        bool AppliedDisarmImmunity = false;
        uint8 RemovedNaturalSchoolMask = 0;
        std::vector<uint32> RemovedInnateImmunityAuras;
        std::vector<StrippedImmunityEntry> StrippedSpellImmunities;
    };

    struct CreatureRPState
    {
        bool Initialized = false;
        uint32 OriginalNativeDisplayId = 0;
        uint32 OriginalDisplayId = 0;
        float OriginalScale = 1.0f;
        uint32 OriginalVirtualItems[3] = { 0, 0, 0 };
        std::string OriginalName;

        bool AppearanceApplied = false;
        bool ScaleApplied = false;
        bool WeaponsModified = false;
        bool NameApplied = false;
        bool NativeAIBlocked = false;
        bool QueryOverridden = false;
        uint64 LastSyncedRevision = 0;
    };

    struct NativeTemplateBackupData
    {
        uint32 Type = 0;
        std::string Name;
        std::string SubName;
    };

    struct NativeLocaleBackupData
    {
        std::vector<std::string> Name;
        std::vector<std::string> Title;
    };

    std::shared_mutex ImmunityCacheMutex;
    std::unordered_map<uint64, BossImmunityState> ImmunityCache;
    std::unordered_set<uint64> ActiveEventCreatures;

    // Protected strictly by RPStateMutex (leaf lock, never nested with ConfigMutex)
    std::shared_mutex RPStateMutex;
    std::unordered_map<uint64, CreatureRPState> RPStateCache;
    std::unordered_set<uint64> ActiveSyncCreatures;

    // Protected strictly by NativeTemplateMutex (leaf lock, never nested)
    std::mutex NativeTemplateMutex;
    std::unordered_map<uint32, NativeTemplateBackupData> NativeTemplateBackup;
    std::unordered_map<uint32, NativeLocaleBackupData> NativeLocaleBackup;
    std::unordered_map<uint32, uint32> NativeSchoolMaskBackup;

    // Protected strictly by QuerySyncMutex (leaf lock, never nested; SendPacket always outside lock)
    std::mutex QuerySyncMutex;
    std::unordered_set<uint32> QueryModifiedEntries;
    std::unordered_set<uint32> AllTouchedEntries;
    std::unordered_map<uint64, std::unordered_map<uint32, uint64>> PlayerSentQueryRevision;
}

template <typename T, typename = void>
struct HasSnakeSpellSchoolImmuneMask : std::false_type {};

template <typename T>
struct HasSnakeSpellSchoolImmuneMask<T, std::void_t<decltype(std::declval<T const*>()->spell_school_immune_mask)>> : std::true_type {};

template <typename T, typename = void>
struct HasPascalSpellSchoolImmuneMask : std::false_type {};

template <typename T>
struct HasPascalSpellSchoolImmuneMask<T, std::void_t<decltype(std::declval<T const*>()->SpellSchoolImmuneMask)>> : std::true_type {};

template <typename T, typename = void>
struct HasCamelSpellSchoolImmuneMask : std::false_type {};

template <typename T>
struct HasCamelSpellSchoolImmuneMask<T, std::void_t<decltype(std::declval<T const*>()->spellSchoolImmuneMask)>> : std::true_type {};

template <typename T, typename = void>
struct HasSchoolImmuneMask : std::false_type {};

template <typename T>
struct HasSchoolImmuneMask<T, std::void_t<decltype(std::declval<T const*>()->SchoolImmuneMask)>> : std::true_type {};

template <typename T>
static uint32 GetTemplateSchoolImmuneMaskField(T const* cInfo)
{
    if (!cInfo)
        return 0u;
    if constexpr (HasSnakeSpellSchoolImmuneMask<T>::value)
        return cInfo->spell_school_immune_mask;
    else if constexpr (HasPascalSpellSchoolImmuneMask<T>::value)
        return cInfo->SpellSchoolImmuneMask;
    else if constexpr (HasCamelSpellSchoolImmuneMask<T>::value)
        return cInfo->spellSchoolImmuneMask;
    else if constexpr (HasSchoolImmuneMask<T>::value)
        return cInfo->SchoolImmuneMask;
    else
        return 0u;
}

template <typename T>
static void SetTemplateSchoolImmuneMaskField(T* cInfo, uint32 mask)
{
    if (!cInfo)
        return;
    if constexpr (HasSnakeSpellSchoolImmuneMask<T>::value)
        cInfo->spell_school_immune_mask = mask;
    else if constexpr (HasPascalSpellSchoolImmuneMask<T>::value)
        cInfo->SpellSchoolImmuneMask = mask;
    else if constexpr (HasCamelSpellSchoolImmuneMask<T>::value)
        cInfo->spellSchoolImmuneMask = mask;
    else if constexpr (HasSchoolImmuneMask<T>::value)
        cInfo->SchoolImmuneMask = mask;
}

template <typename T, typename = void>
struct HasGetSpawnIdMethod : std::false_type {};

template <typename T>
struct HasGetSpawnIdMethod<T, std::void_t<decltype(std::declval<T const*>()->GetSpawnId())>> : std::true_type {};

static uint32 GetCreatureSpawnIdSafe(Creature const* creature)
{
    if (!creature)
        return 0u;
    if constexpr (HasGetSpawnIdMethod<Creature>::value)
        return creature->GetSpawnId();
    else
        return 0u;
}

template <typename T, typename = void>
struct HasPublicSpellImmune : std::false_type {};

template <typename T>
struct HasPublicSpellImmune<T, std::void_t<decltype(std::declval<T const*>()->m_spellImmune[IMMUNITY_SCHOOL])>> : std::true_type {};

template <typename T, typename = void>
struct HasPairSecondSpellId : std::false_type {};

template <typename T>
struct HasPairSecondSpellId<T, std::void_t<decltype(std::declval<T const&>().first), decltype(std::declval<T const&>().second.spellId)>> : std::true_type {};

template <typename T, typename = void>
struct HasPairSecondIntegral : std::false_type {};

template <typename T>
struct HasPairSecondIntegral<T, std::void_t<decltype(std::declval<T const&>().first), decltype(std::declval<T const&>().second)>>
    : std::bool_constant<std::is_integral_v<std::decay_t<decltype(std::declval<T const&>().second)>>> {};

template <typename T, typename = void>
struct HasDirectSpellId : std::false_type {};

template <typename T>
struct HasDirectSpellId<T, std::void_t<decltype(std::declval<T const&>().spellId), decltype(std::declval<T const&>().type)>> : std::true_type {};

template <typename UnitT>
static std::vector<EpicBossConfig::StrippedImmunityEntry> CollectSpellImmuneEntries(UnitT const* unit, SpellImmunity immType)
{
    std::vector<EpicBossConfig::StrippedImmunityEntry> result;
    if constexpr (HasPublicSpellImmune<UnitT>::value)
    {
        auto const& container = unit->m_spellImmune[immType];
        for (auto const& elem : container)
        {
            using ElemT = std::decay_t<decltype(elem)>;
            if constexpr (HasPairSecondSpellId<ElemT>::value)
            {
                result.push_back({ static_cast<uint32>(elem.second.spellId), immType, static_cast<uint32>(elem.first), 0u });
            }
            else if constexpr (HasPairSecondIntegral<ElemT>::value)
            {
                result.push_back({ static_cast<uint32>(elem.second), immType, static_cast<uint32>(elem.first), 0u });
            }
            else if constexpr (HasDirectSpellId<ElemT>::value)
            {
                result.push_back({ static_cast<uint32>(elem.spellId), immType, static_cast<uint32>(elem.type), 0u });
            }
        }
    }
    return result;
}

static uint32 GetOriginalNativeSchoolImmuneMask(uint32 entry, CreatureTemplate const* cInfo)
{
    {
        std::lock_guard<std::mutex> tplLock(EpicBossConfig::NativeTemplateMutex);
        auto it = EpicBossConfig::NativeSchoolMaskBackup.find(entry);
        if (it != EpicBossConfig::NativeSchoolMaskBackup.end())
            return it->second;
    }
    return GetTemplateSchoolImmuneMaskField(cInfo);
}

static bool IsInCreatureAddonAuras(Creature const* creature, uint32 spellId)
{
    auto hasAuraInAddon = [spellId](CreatureAddon const* addon) -> bool
    {
        if (!addon)
            return false;
        for (uint32 id : addon->auras)
            if (id == spellId)
                return true;
        return false;
    };

    uint32 masterEntry = creature->GetEntry();
    if (hasAuraInAddon(sObjectMgr->GetCreatureTemplateAddon(masterEntry)))
        return true;

    if (CreatureTemplate const* cInfo = creature->GetCreatureTemplate())
    {
        if (cInfo->Entry != masterEntry && hasAuraInAddon(sObjectMgr->GetCreatureTemplateAddon(cInfo->Entry)))
            return true;
    }

    if (uint32 spawnId = GetCreatureSpawnIdSafe(creature))
    {
        if (hasAuraInAddon(sObjectMgr->GetCreatureAddon(spawnId)))
            return true;
    }

    return false;
}

static bool IsPureSchoolImmunitySpell(SpellInfo const* spellInfo)
{
    if (!spellInfo)
        return false;

    bool foundImmunity = false;
    for (uint8 i = 0; i < MAX_SPELL_EFFECTS; ++i)
    {
        if (spellInfo->Effects[i].Effect == 0)
            continue;

        if (spellInfo->Effects[i].Effect != SPELL_EFFECT_APPLY_AURA ||
            (spellInfo->Effects[i].ApplyAuraName != SPELL_AURA_SCHOOL_IMMUNITY &&
             spellInfo->Effects[i].ApplyAuraName != SPELL_AURA_DAMAGE_IMMUNITY))
        {
            return false;
        }
        foundImmunity = true;
    }
    return foundImmunity;
}

static uint32 GetSpellImmunitySchoolMask(SpellInfo const* spellInfo)
{
    if (!spellInfo)
        return 0u;

    uint32 mask = 0u;
    for (uint8 i = 0; i < MAX_SPELL_EFFECTS; ++i)
    {
        if (spellInfo->Effects[i].Effect == SPELL_EFFECT_APPLY_AURA &&
            (spellInfo->Effects[i].ApplyAuraName == SPELL_AURA_SCHOOL_IMMUNITY ||
             spellInfo->Effects[i].ApplyAuraName == SPELL_AURA_DAMAGE_IMMUNITY))
        {
            mask |= (static_cast<uint32>(spellInfo->Effects[i].MiscValue) & 0x7Fu);
        }
    }
    return mask;
}

static std::string TrimString(const std::string& str)
{
    size_t first = str.find_first_not_of(" \t\r\n");
    if (first == std::string::npos)
        return "";
    size_t last = str.find_last_not_of(" \t\r\n");
    return str.substr(first, (last - first + 1));
}

static std::set<uint32> ParseUInt32Set(const std::string& str)
{
    std::set<uint32> result;
    std::stringstream ss(str);
    std::string item;
    while (std::getline(ss, item, ','))
    {
        std::stringstream ss2(item);
        std::string subItem;
        while (ss2 >> subItem)
        {
            if (!subItem.empty())
            {
                try
                {
                    result.insert(static_cast<uint32>(std::stoul(subItem)));
                }
                catch (...) {}
            }
        }
    }
    return result;
}

template <typename MapType>
static typename MapType::const_iterator FindBossEntry(const MapType& mapData, Creature const* creature)
{
    if (!creature)
        return mapData.end();

    uint32 masterEntry = creature->GetEntry();
    auto it = mapData.find(masterEntry);
    if (it != mapData.end())
        return it;

    if (CreatureTemplate const* cInfo = creature->GetCreatureTemplate())
    {
        if (cInfo->Entry != masterEntry)
            return mapData.find(cInfo->Entry);
    }
    return mapData.end();
}

static bool IsPlayerOwnedOrControlled(Unit const* unit)
{
    if (!unit)
        return false;
    if (unit->IsPlayer())
        return true;

    if (Unit const* owner = unit->GetCharmerOrOwner())
    {
        if (owner->IsPlayer())
            return true;
        if (owner != unit)
            return IsPlayerOwnedOrControlled(owner);
    }
    return false;
}

static bool IsFriendlyOrCityNPC(Creature const* creature, CreatureTemplate const* cInfo)
{
    if (!creature || !cInfo)
        return false;

    if (cInfo->npcflag != 0 || creature->GetUInt32Value(UNIT_NPC_FLAGS) != 0)
        return true;

    if (creature->IsCivilian() || creature->IsGuard() || ((cInfo->flags_extra & 0x00008002) != 0))
        return true;

    if (FactionTemplateEntry const* factionTemplate = creature->GetFactionTemplateEntry())
    {
        if ((factionTemplate->ourMask & 7) != 0 || (factionTemplate->friendlyMask & 7) != 0)
            return true;

        if (factionTemplate->faction != 0 && factionTemplate->faction != 70 && (factionTemplate->hostileMask & 7) == 0)
        {
            if (FactionEntry const* factionEntry = sFactionStore.LookupEntry(factionTemplate->faction))
            {
                if (factionEntry->CanHaveReputation())
                    return true;
            }
        }
    }

    return false;
}

// Resolves a creature's configured query overrides (Rename + CreatureType) without nested locks
static void ResolveEntryQueryOverrides(
    uint32 entry,
    bool& outHasName,
    std::string& outName,
    bool& outHasSubName,
    std::string& outSubName,
    bool& outHasType,
    uint32& outType)
{
    outHasName = false;
    outHasSubName = false;
    outHasType = false;
    outType = 0;

    std::shared_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
    if (!EpicBossConfig::Enable)
        return;

    if (EpicBossConfig::RenameEnable)
    {
        auto itRename = EpicBossConfig::Renames.find(entry);
        if (itRename != EpicBossConfig::Renames.end())
        {
            outHasName = !itRename->second.Name.empty();
            outName = itRename->second.Name;
            outHasSubName = itRename->second.HasCustomSubName;
            outSubName = itRename->second.SubName;
        }
    }

    if (EpicBossConfig::CreatureTypeEnable)
    {
        auto itType = EpicBossConfig::CreatureTypes.find(entry);
        if (itType != EpicBossConfig::CreatureTypes.end())
        {
            outHasType = true;
            outType = itType->second;
        }
    }
}

// Applies or restores CreatureTemplate (Name, SubName, type, spell_school_immune_mask) and CreatureLocale purely in server RAM.
// Ensures CMSG_CREATURE_QUERY (including non-English client locales like frFR) always returns the live RAM values.
static void ApplyOrRevertRAMCreatureTemplateOverrides()
{
    if (!EpicBossConfig::WorldStarted.load(std::memory_order_acquire))
        return;

    bool activeTypes = false;
    bool activeRenames = false;
    std::map<uint32, uint32> configuredTypes;
    std::map<uint32, RenameData> configuredRenames;
    std::set<uint32> activeQueryEntries;
    std::set<uint32> touchedEntries;

    bool stripImmunitiesActive = false;
    bool vanillaStrip = false;
    bool vanillaAffectNonBosses = false;
    uint32 vanillaStripMask = 0u;
    bool tbcStrip = false;
    bool tbcAffectNonBosses = false;
    uint32 tbcStripMask = 0u;
    std::set<uint32> forceBossCreatures;
    std::set<uint32> excludedElementalCreatures;

    {
        std::shared_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        if (EpicBossConfig::Enable)
        {
            if (EpicBossConfig::CreatureTypeEnable)
            {
                activeTypes = true;
                configuredTypes = EpicBossConfig::CreatureTypes;
                for (auto const& kv : configuredTypes)
                {
                    activeQueryEntries.insert(kv.first);
                    touchedEntries.insert(kv.first);
                }
            }

            if (EpicBossConfig::RenameEnable)
            {
                activeRenames = true;
                configuredRenames = EpicBossConfig::Renames;
                for (auto const& kv : configuredRenames)
                {
                    activeQueryEntries.insert(kv.first);
                    touchedEntries.insert(kv.first);
                }
            }

            if (EpicBossConfig::ImmunitiesEnable)
            {
                stripImmunitiesActive      = true;
                vanillaStrip               = EpicBossConfig::VanillaRemoveElementalImmunities;
                vanillaAffectNonBosses     = EpicBossConfig::VanillaRemoveElementalImmunitiesAffectNonBosses;
                vanillaStripMask           = EpicBossConfig::VanillaElementalImmunitySchoolMask & 0x7Fu;
                tbcStrip                   = EpicBossConfig::TBCRemoveElementalImmunities;
                tbcAffectNonBosses         = EpicBossConfig::TBCRemoveElementalImmunitiesAffectNonBosses;
                tbcStripMask               = EpicBossConfig::TBCElementalImmunitySchoolMask & 0x7Fu;
                forceBossCreatures         = EpicBossConfig::ForceBossCreatures;
                excludedElementalCreatures = EpicBossConfig::ElementalImmunityExcludedCreatures;
            }

            for (auto const& kv : EpicBossConfig::Appearances)
                touchedEntries.insert(kv.first);
            for (uint32 entry : EpicBossConfig::BlockNativeAICreatures)
                touchedEntries.insert(entry);
            for (auto const& kv : EpicBossConfig::Auras)
                touchedEntries.insert(kv.first);
            for (auto const& kv : EpicBossConfig::Transmogs)
                touchedEntries.insert(kv.first);
            for (auto const& kv : EpicBossConfig::Spells)
                touchedEntries.insert(kv.first);
            for (auto const& kv : EpicBossConfig::AggroResets)
                touchedEntries.insert(kv.first);
        }
    }

    {
        std::lock_guard<std::mutex> tplLock(EpicBossConfig::NativeTemplateMutex);

        // 1. Restore all previously modified CreatureTemplate entries back to their native DB values in RAM
        for (auto const& kv : EpicBossConfig::NativeTemplateBackup)
        {
            if (CreatureTemplate const* cInfo = sObjectMgr->GetCreatureTemplate(kv.first))
            {
                CreatureTemplate* mutableInfo = const_cast<CreatureTemplate*>(cInfo);
                mutableInfo->type = kv.second.Type;
                mutableInfo->Name = kv.second.Name;
                mutableInfo->SubName = kv.second.SubName;
            }
        }

        // 2. Restore all previously modified CreatureLocale entries back to their native DB values in RAM
        for (auto const& kv : EpicBossConfig::NativeLocaleBackup)
        {
            if (CreatureLocale const* cl = sObjectMgr->GetCreatureLocale(kv.first))
            {
                CreatureLocale* mutableLocale = const_cast<CreatureLocale*>(cl);
                mutableLocale->Name = kv.second.Name;
                mutableLocale->Title = kv.second.Title;
            }
        }

        // 2b. Restore all previously stripped CreatureTemplate spell_school_immune_mask values in RAM
        for (auto const& kv : EpicBossConfig::NativeSchoolMaskBackup)
        {
            if (CreatureTemplate const* cInfo = sObjectMgr->GetCreatureTemplate(kv.first))
                SetTemplateSchoolImmuneMaskField(const_cast<CreatureTemplate*>(cInfo), kv.second);
        }

        auto ensureTemplateBackedUp = [](uint32 entry, CreatureTemplate const* cInfo)
        {
            if (EpicBossConfig::NativeTemplateBackup.find(entry) == EpicBossConfig::NativeTemplateBackup.end())
            {
                EpicBossConfig::NativeTemplateBackupData backup;
                backup.Type = cInfo->type;
                backup.Name = cInfo->Name;
                backup.SubName = cInfo->SubName;
                EpicBossConfig::NativeTemplateBackup[entry] = std::move(backup);
            }
        };

        auto ensureLocaleBackedUp = [](uint32 entry, CreatureLocale const* cl)
        {
            if (EpicBossConfig::NativeLocaleBackup.find(entry) == EpicBossConfig::NativeLocaleBackup.end())
            {
                EpicBossConfig::NativeLocaleBackupData backup;
                backup.Name = cl->Name;
                backup.Title = cl->Title;
                EpicBossConfig::NativeLocaleBackup[entry] = std::move(backup);
            }
        };

        // 3. Apply active CreatureType overrides in RAM (including DifficultyEntry variants)
        if (activeTypes)
        {
            auto applyTypeToEntry = [&](uint32 entry, uint32 newType)
            {
                if (entry == 0)
                    return;

                if (CreatureTemplate const* cInfo = sObjectMgr->GetCreatureTemplate(entry))
                {
                    ensureTemplateBackedUp(entry, cInfo);
                    const_cast<CreatureTemplate*>(cInfo)->type = newType;
                }
            };

            for (auto const& kv : configuredTypes)
            {
                uint32 masterEntry = kv.first;
                uint32 newType = kv.second;
                applyTypeToEntry(masterEntry, newType);

                if (CreatureTemplate const* masterInfo = sObjectMgr->GetCreatureTemplate(masterEntry))
                {
                    for (uint32 diffEntry : masterInfo->DifficultyEntry)
                    {
                        if (diffEntry != 0 && configuredTypes.find(diffEntry) == configuredTypes.end())
                        {
                            applyTypeToEntry(diffEntry, newType);
                            activeQueryEntries.insert(diffEntry);
                        }
                    }
                }
            }
        }

        // 4. Apply active Rename & SubName overrides in RAM (CreatureTemplate + CreatureLocale)
        if (activeRenames)
        {
            auto applyRenameToEntry = [&](uint32 entry, RenameData const& ren)
            {
                if (entry == 0)
                    return;

                if (CreatureTemplate const* cInfo = sObjectMgr->GetCreatureTemplate(entry))
                {
                    ensureTemplateBackedUp(entry, cInfo);
                    CreatureTemplate* mutableInfo = const_cast<CreatureTemplate*>(cInfo);
                    if (!ren.Name.empty())
                        mutableInfo->Name = ren.Name;
                    if (ren.HasCustomSubName)
                        mutableInfo->SubName = ren.SubName;
                }

                if (CreatureLocale const* cl = sObjectMgr->GetCreatureLocale(entry))
                {
                    ensureLocaleBackedUp(entry, cl);
                    CreatureLocale* mutableLocale = const_cast<CreatureLocale*>(cl);

                    if (!ren.Name.empty())
                    {
                        for (std::string& locName : mutableLocale->Name)
                        {
                            if (!locName.empty())
                                locName = ren.Name;
                        }
                    }

                    if (ren.HasCustomSubName)
                    {
                        if (ren.SubName.empty())
                        {
                            for (std::string& locTitle : mutableLocale->Title)
                                locTitle.clear();
                        }
                        else
                        {
                            for (std::string& locTitle : mutableLocale->Title)
                            {
                                if (!locTitle.empty())
                                    locTitle = ren.SubName;
                            }
                        }
                    }
                }
            };

            for (auto const& kv : configuredRenames)
            {
                uint32 masterEntry = kv.first;
                applyRenameToEntry(masterEntry, kv.second);

                if (CreatureTemplate const* masterInfo = sObjectMgr->GetCreatureTemplate(masterEntry))
                {
                    for (uint32 diffEntry : masterInfo->DifficultyEntry)
                    {
                        if (diffEntry != 0 && configuredRenames.find(diffEntry) == configuredRenames.end())
                        {
                            applyRenameToEntry(diffEntry, kv.second);
                            activeQueryEntries.insert(diffEntry);
                        }
                    }
                }
            }
        }

        // 5. Strip native spell_school_immune_mask in RAM for eligible Vanilla & TBC templates
        if (stripImmunitiesActive && (vanillaStrip || tbcStrip))
        {
            auto&& templatesStore = sObjectMgr->GetCreatureTemplates();
            auto const* templatesPtr = [&]()
            {
                if constexpr (std::is_pointer_v<std::remove_reference_t<decltype(templatesStore)>>)
                    return templatesStore;
                else
                    return &templatesStore;
            }();

            if (templatesPtr)
            {
                for (auto const& kv : *templatesPtr)
                {
                    uint32 entry = kv.first;
                    CreatureTemplate const& tpl = kv.second;

                    uint32 nativeMask = GetTemplateSchoolImmuneMaskField(&tpl);
                    if (nativeMask == 0u)
                        continue;

                    uint32 targetMask = 0u;
                    bool affectNonBosses = false;
                    if (tpl.expansion == 0 && vanillaStrip)
                    {
                        targetMask = vanillaStripMask;
                        affectNonBosses = vanillaAffectNonBosses;
                    }
                    else if (tpl.expansion == 1 && tbcStrip)
                    {
                        targetMask = tbcStripMask;
                        affectNonBosses = tbcAffectNonBosses;
                    }

                    if (targetMask == 0u || (nativeMask & targetMask) == 0u)
                        continue;

                    // Preserve full invulnerability templates (mask 127) when Physical is not targeted
                    if (nativeMask == SPELL_SCHOOL_MASK_ALL && (targetMask & SPELL_SCHOOL_MASK_NORMAL) == 0u)
                        continue;

                    if (excludedElementalCreatures.count(entry) > 0)
                        continue;

                    if (tpl.type == CREATURE_TYPE_CRITTER || tpl.npcflag != 0 || ((tpl.flags_extra & 0x00008082) != 0))
                        continue;

                    if (FactionTemplateEntry const* ft = sFactionTemplateStore.LookupEntry(tpl.faction))
                    {
                        if ((ft->ourMask & 7) != 0 || (ft->friendlyMask & 7) != 0)
                            continue;
                    }

                    if (!affectNonBosses)
                    {
                        bool isBossTpl = (forceBossCreatures.count(entry) > 0) ||
                                         ((tpl.type_flags & 0x00000004) != 0) ||
                                         (tpl.rank == 2) ||
                                         (tpl.rank == 3) ||
                                         ((tpl.flags_extra & 0x00000001) != 0);
                        if (!isBossTpl)
                            continue;
                    }

                    EpicBossConfig::NativeSchoolMaskBackup.emplace(entry, nativeMask);
                    SetTemplateSchoolImmuneMaskField(const_cast<CreatureTemplate*>(&tpl), nativeMask & ~targetMask);
                }
            }
        }
    }

    {
        std::lock_guard<std::mutex> qLock(EpicBossConfig::QuerySyncMutex);
        for (uint32 entry : activeQueryEntries)
            EpicBossConfig::QueryModifiedEntries.insert(entry);
        for (uint32 entry : touchedEntries)
            EpicBossConfig::AllTouchedEntries.insert(entry);
        EpicBossConfig::PlayerSentQueryRevision.clear();
    }
}

// Sends a single entry's custom or reverted SMSG_CREATURE_QUERY_RESPONSE to one player
static void SendCreatureQueryOverrideToPlayer(Player* player, uint32 entry, uint64 currentRevision, bool forceSend)
{
    if (!player || !player->IsInWorld())
        return;

    WorldSession* session = player->GetSession();
    if (!session)
        return;

    CreatureTemplate const* ci = sObjectMgr->GetCreatureTemplate(entry);
    if (!ci)
        return;

    bool hasName = false, hasSubName = false, hasType = false;
    std::string customName, customSubName;
    uint32 customType = 0;
    ResolveEntryQueryOverrides(entry, hasName, customName, hasSubName, customSubName, hasType, customType);

    bool isOverridden = hasName || hasSubName || hasType;
    uint64 playerGuid = player->GetGUID().GetRawValue();
    bool shouldSend = false;

    {
        std::lock_guard<std::mutex> lock(EpicBossConfig::QuerySyncMutex);
        if (EpicBossConfig::PlayerSentQueryRevision.size() > 1000)
            EpicBossConfig::PlayerSentQueryRevision.clear();

        if (isOverridden)
        {
            EpicBossConfig::QueryModifiedEntries.insert(entry);
            auto& sentMap = EpicBossConfig::PlayerSentQueryRevision[playerGuid];
            auto it = sentMap.find(entry);
            if (forceSend || it == sentMap.end() || it->second != currentRevision)
            {
                sentMap[entry] = currentRevision;
                shouldSend = true;
            }
        }
        else if (EpicBossConfig::QueryModifiedEntries.count(entry) > 0)
        {
            auto& sentMap = EpicBossConfig::PlayerSentQueryRevision[playerGuid];
            auto it = sentMap.find(entry);
            if (forceSend || it == sentMap.end() || it->second != currentRevision)
            {
                sentMap[entry] = currentRevision;
                shouldSend = true;
            }
        }
    }

    if (!shouldSend)
        return;

    WorldPacket data = BuildCustomCreatureQueryPacket(
        ci,
        entry,
        customName,
        hasName,
        customSubName,
        hasSubName,
        hasType ? customType : ci->type,
        true,
        session->GetSessionDbLocaleIndex());
    session->SendPacket(&data);
}

// Sends all currently active (or recently reverted) Rename/CreatureType entries to a player
static void SyncAllActiveQueriesToPlayer(Player* player)
{
    if (!player || !player->IsInWorld())
        return;

    std::vector<uint32> entries;
    {
        std::lock_guard<std::mutex> lock(EpicBossConfig::QuerySyncMutex);
        entries.assign(EpicBossConfig::QueryModifiedEntries.begin(), EpicBossConfig::QueryModifiedEntries.end());
    }

    if (entries.empty())
        return;

    uint64 currentRevision = EpicBossConfig::ConfigRevision.load(std::memory_order_acquire);
    for (uint32 entry : entries)
        SendCreatureQueryOverrideToPlayer(player, entry, currentRevision, false);
}

// Sends an entry's query response to nearby players on the creature's map
static void SyncCreatureQueryToNearbyPlayers(Creature* creature, bool forceSend)
{
    if (!creature || !creature->IsInWorld())
        return;

    Map* map = creature->FindMap();
    if (!map)
        return;

    uint32 entry = creature->GetEntry();
    uint64 currentRevision = EpicBossConfig::ConfigRevision.load(std::memory_order_acquire);

    Map::PlayerList const& players = map->GetPlayers();
    for (Map::PlayerList::const_iterator itr = players.begin(); itr != players.end(); ++itr)
    {
        Player* player = itr->GetSource();
        if (player && player->IsInWorld() && creature->IsWithinDistInMap(player, 200.0f))
            SendCreatureQueryOverrideToPlayer(player, entry, currentRevision, forceSend);
    }
}

// Applies or reverts Appearance, Rename, CreatureType query sync, and BlockNativeAI purely in RAM.
// Must NEVER be called while holding ConfigMutex or RPStateMutex; safe to call from BasicEvent or OnCreatureAddWorld.
static void ApplyOrRevertCreatureRPState(Creature* creature, bool allowAISwapNow)
{
    if (!creature || !creature->IsInWorld() || creature->IsCritter())
        return;

    CreatureTemplate const* cInfo = creature->GetCreatureTemplate();
    if (!cInfo)
        return;

    uint64 guid = creature->GetGUID().GetRawValue();
    uint32 masterEntry = creature->GetEntry();
    uint32 templateEntry = cInfo->Entry;
    uint64 currentRevision = EpicBossConfig::ConfigRevision.load(std::memory_order_acquire);

    // 1. Snapshot all relevant config under ConfigMutex, then immediately release
    bool modEnable = false;
    bool hasAppearance = false;
    AppearanceData appData{};
    bool hasRename = false;
    RenameData renameData{};
    bool hasCreatureType = false;
    bool shouldBlockAI = false;
    bool hasActiveTransmogPhase = false;

    {
        std::shared_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        modEnable = EpicBossConfig::Enable;

        if (modEnable)
        {
            if (EpicBossConfig::AppearanceEnable)
            {
                auto itApp = FindBossEntry(EpicBossConfig::Appearances, creature);
                if (itApp != EpicBossConfig::Appearances.end())
                {
                    hasAppearance = true;
                    appData = itApp->second;
                }
            }

            if (EpicBossConfig::RenameEnable)
            {
                auto itRen = FindBossEntry(EpicBossConfig::Renames, creature);
                if (itRen != EpicBossConfig::Renames.end())
                {
                    hasRename = true;
                    renameData = itRen->second;
                }
            }

            if (EpicBossConfig::CreatureTypeEnable)
            {
                auto itType = FindBossEntry(EpicBossConfig::CreatureTypes, creature);
                if (itType != EpicBossConfig::CreatureTypes.end())
                    hasCreatureType = true;
            }

            if (EpicBossConfig::BlockNativeAIEnable)
            {
                shouldBlockAI = (EpicBossConfig::BlockNativeAICreatures.count(masterEntry) > 0) ||
                                (EpicBossConfig::BlockNativeAICreatures.count(templateEntry) > 0);
            }

            if (EpicBossConfig::TransmogEnable && creature->IsInCombat())
            {
                auto itTmog = FindBossEntry(EpicBossConfig::Transmogs, creature);
                if (itTmog != EpicBossConfig::Transmogs.end() &&
                    creature->GetHealthPct() <= itTmog->second.HealthPct)
                {
                    hasActiveTransmogPhase = true;
                }
            }
        }
    }

    // 2. Load or initialize the cached native baseline for this GUID
    EpicBossConfig::CreatureRPState state;
    bool hadCachedState = false;
    {
        std::shared_lock<std::shared_mutex> lock(EpicBossConfig::RPStateMutex);
        auto it = EpicBossConfig::RPStateCache.find(guid);
        if (it != EpicBossConfig::RPStateCache.end())
        {
            state = it->second;
            hadCachedState = true;
        }
    }

    bool needsAnyModification = hasAppearance || hasRename || hasCreatureType || shouldBlockAI;
    if (!needsAnyModification && !hadCachedState)
        return;

    if (!state.Initialized)
    {
        state.Initialized = true;
        state.OriginalNativeDisplayId = creature->GetNativeDisplayId();
        state.OriginalDisplayId = creature->GetDisplayId();
        state.OriginalScale = creature->GetFloatValue(OBJECT_FIELD_SCALE_X);
        state.OriginalName = creature->GetName();

        // If RAM template name was already overridden at startup, retrieve the true DB original name from backup
        {
            std::lock_guard<std::mutex> tplLock(EpicBossConfig::NativeTemplateMutex);
            auto itBackup = EpicBossConfig::NativeTemplateBackup.find(masterEntry);
            if (itBackup != EpicBossConfig::NativeTemplateBackup.end() && !itBackup->second.Name.empty())
                state.OriginalName = itBackup->second.Name;
        }

        for (uint32 i = 0; i < 3; ++i)
            state.OriginalVirtualItems[i] = creature->GetUInt32Value(UNIT_VIRTUAL_ITEM_SLOT_ID + i);
    }

    bool stateChanged = !hadCachedState;

    // 3. Constant Appearance Override (DisplayID + optional Scale + optional WeaponMode)
    if (hasAppearance)
    {
        uint32 targetDisplayId = 0;
        float resolvedScale = appData.Scale;

        if (appData.TargetID != 0)
        {
            if (appData.IsCreatureEntry)
            {
                if (CreatureTemplate const* srcTpl = sObjectMgr->GetCreatureTemplate(appData.TargetID))
                {
                    if (CreatureModel const* model = srcTpl->GetModelByIdx(0))
                    {
                        targetDisplayId = model->CreatureDisplayID;
                        if (resolvedScale <= 0.0f && model->DisplayScale > 0.0f)
                            resolvedScale = model->DisplayScale;
                    }
                }
            }
            else
            {
                targetDisplayId = appData.TargetID;
            }
        }

        if (targetDisplayId != 0)
        {
            if (creature->GetNativeDisplayId() != targetDisplayId)
                creature->SetNativeDisplayId(targetDisplayId);

            // Preserve active in-combat phase transmog if Transmog is currently overriding DisplayId
            if (!hasActiveTransmogPhase && creature->GetDisplayId() != targetDisplayId)
                creature->SetDisplayId(targetDisplayId);

            if (!state.AppearanceApplied)
            {
                state.AppearanceApplied = true;
                stateChanged = true;
            }
        }
        else if (state.AppearanceApplied)
        {
            if (state.OriginalNativeDisplayId != 0)
                creature->SetNativeDisplayId(state.OriginalNativeDisplayId);
            if (!hasActiveTransmogPhase && state.OriginalDisplayId != 0)
                creature->SetDisplayId(state.OriginalDisplayId);

            state.AppearanceApplied = false;
            stateChanged = true;
        }

        if (resolvedScale > 0.0f)
        {
            if (std::abs(creature->GetFloatValue(OBJECT_FIELD_SCALE_X) - resolvedScale) > 0.001f)
                creature->SetObjectScale(resolvedScale);

            if (!state.ScaleApplied)
            {
                state.ScaleApplied = true;
                stateChanged = true;
            }
        }
        else if (state.ScaleApplied)
        {
            creature->SetObjectScale(state.OriginalScale);
            state.ScaleApplied = false;
            stateChanged = true;
        }

        if (appData.WeaponMode != 0)
        {
            uint32 targetItems[3] = { 0, 0, 0 };

            if (appData.WeaponMode == 2 && appData.IsCreatureEntry && appData.TargetID > 0)
            {
                int8 equipId = 1;
                EquipmentInfo const* einfo = sObjectMgr->GetEquipmentInfo(appData.TargetID, equipId);
                if (!einfo)
                {
                    equipId = -1;
                    einfo = sObjectMgr->GetEquipmentInfo(appData.TargetID, equipId);
                }

                if (einfo)
                {
                    for (uint32 i = 0; i < 3; ++i)
                        targetItems[i] = einfo->ItemEntry[i];
                }
            }
            else if (appData.WeaponMode == 3)
            {
                for (uint32 i = 0; i < 3; ++i)
                    targetItems[i] = appData.CustomWeapons[i];
            }

            for (uint32 i = 0; i < 3; ++i)
            {
                if (creature->GetUInt32Value(UNIT_VIRTUAL_ITEM_SLOT_ID + i) != targetItems[i])
                    creature->SetUInt32Value(UNIT_VIRTUAL_ITEM_SLOT_ID + i, targetItems[i]);
            }

            if (!state.WeaponsModified)
            {
                state.WeaponsModified = true;
                stateChanged = true;
            }
        }
        else if (state.WeaponsModified)
        {
            for (uint32 i = 0; i < 3; ++i)
                creature->SetUInt32Value(UNIT_VIRTUAL_ITEM_SLOT_ID + i, state.OriginalVirtualItems[i]);

            state.WeaponsModified = false;
            stateChanged = true;
        }
    }
    else
    {
        if (state.AppearanceApplied)
        {
            if (state.OriginalNativeDisplayId != 0)
                creature->SetNativeDisplayId(state.OriginalNativeDisplayId);
            if (!hasActiveTransmogPhase && state.OriginalDisplayId != 0)
                creature->SetDisplayId(state.OriginalDisplayId);

            state.AppearanceApplied = false;
            stateChanged = true;
        }

        if (state.ScaleApplied)
        {
            creature->SetObjectScale(state.OriginalScale);
            state.ScaleApplied = false;
            stateChanged = true;
        }

        if (state.WeaponsModified)
        {
            for (uint32 i = 0; i < 3; ++i)
                creature->SetUInt32Value(UNIT_VIRTUAL_ITEM_SLOT_ID + i, state.OriginalVirtualItems[i]);

            state.WeaponsModified = false;
            stateChanged = true;
        }
    }

    // 4. Rename (Server-side WorldObject name + Client SMSG_CREATURE_QUERY_RESPONSE)
    if (hasRename && !renameData.Name.empty())
    {
        if (creature->GetName() != renameData.Name)
            creature->SetName(renameData.Name);

        if (!state.NameApplied)
        {
            state.NameApplied = true;
            stateChanged = true;
        }
    }
    else if (state.NameApplied)
    {
        if (!state.OriginalName.empty())
            creature->SetName(state.OriginalName);

        state.NameApplied = false;
        stateChanged = true;
    }

    // 5. Client Query Sync for Rename & CreatureType (and revert when removed/disabled)
    bool needsQuerySync = hasRename || hasCreatureType;
    if (needsQuerySync)
    {
        SyncCreatureQueryToNearbyPlayers(creature, state.LastSyncedRevision != currentRevision);
        if (!state.QueryOverridden)
        {
            state.QueryOverridden = true;
            stateChanged = true;
        }
    }
    else if (state.QueryOverridden)
    {
        SyncCreatureQueryToNearbyPlayers(creature, true);
        state.QueryOverridden = false;
        stateChanged = true;
    }

    // 6. Block Native AI (Spells + Native Texts/Sounds) -> Swap safely outside UpdateAI and out of combat
    if (shouldBlockAI != state.NativeAIBlocked)
    {
        auto performAISwap = [creature, guid, shouldBlockAI]()
        {
            if (!creature || !creature->IsInWorld() || !creature->IsAlive() || creature->IsInCombat())
                return;

            bool swapped = false;
            if (shouldBlockAI)
                swapped = creature->AIM_Initialize(new EpicBossBlankAI(creature));
            else
                swapped = creature->AIM_Initialize();

            if (swapped)
            {
                std::unique_lock<std::shared_mutex> lock(EpicBossConfig::RPStateMutex);
                auto it = EpicBossConfig::RPStateCache.find(guid);
                if (it != EpicBossConfig::RPStateCache.end())
                    it->second.NativeAIBlocked = shouldBlockAI;
            }
        };

        if (allowAISwapNow && !creature->IsInCombat())
        {
            performAISwap();
            if (shouldBlockAI != state.NativeAIBlocked)
            {
                std::shared_lock<std::shared_mutex> lock(EpicBossConfig::RPStateMutex);
                auto it = EpicBossConfig::RPStateCache.find(guid);
                if (it != EpicBossConfig::RPStateCache.end())
                    state.NativeAIBlocked = it->second.NativeAIBlocked;
                stateChanged = true;
            }
        }
        else if (!creature->IsInCombat())
        {
            creature->m_Events.AddEvent(new EpicBossCallbackEvent(performAISwap), creature->m_Events.CalculateTime(50));
        }
    }

    if (state.LastSyncedRevision != currentRevision)
    {
        state.LastSyncedRevision = currentRevision;
        stateChanged = true;
    }

    if (stateChanged)
    {
        std::unique_lock<std::shared_mutex> lock(EpicBossConfig::RPStateMutex);
        if (state.AppearanceApplied ||
            state.ScaleApplied ||
            state.WeaponsModified ||
            state.NameApplied ||
            state.NativeAIBlocked ||
            state.QueryOverridden ||
            needsAnyModification)
        {
            EpicBossConfig::RPStateCache[guid] = state;
        }
        else
        {
            EpicBossConfig::RPStateCache.erase(guid);
        }
    }
}

static void ApplyOrUpdateVanillaBossImmunities(Creature* creature, bool isInitialSpawn = false)
{
    if (!creature || !creature->IsInWorld() || creature->IsCritter())
        return;

    CreatureTemplate const* cInfo = creature->GetCreatureTemplate();
    if (!cInfo)
        return;

    uint64 guid = creature->GetGUID().GetRawValue();
    uint32 masterEntry = creature->GetEntry();
    uint32 templateEntry = cInfo->Entry;

    // Read true native DB school mask before acquiring ConfigMutex (NativeTemplateMutex stays a leaf lock)
    uint32 nativeSchoolMask = GetOriginalNativeSchoolImmuneMask(templateEntry, cInfo);
    if (nativeSchoolMask == 0u && masterEntry != templateEntry)
        nativeSchoolMask = GetOriginalNativeSchoolImmuneMask(masterEntry, sObjectMgr->GetCreatureTemplate(masterEntry));

    bool shouldHaveStun = false;
    bool shouldHaveSilenceInterrupt = false;
    bool shouldHaveCC = false;
    bool shouldHaveMovement = false;
    bool shouldHaveDisarm = false;
    uint8 targetStripMask = 0u;

    {
        std::shared_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);

        bool isTrigger = creature->IsTrigger() || ((cInfo->flags_extra & 0x00000080) != 0);
        bool isSummon = creature->IsSummon() || creature->IsPet() || creature->IsGuardian() || IsPlayerOwnedOrControlled(creature);
        bool isPlayerControlled = creature->IsPet() || creature->IsGuardian() || IsPlayerOwnedOrControlled(creature);
        bool isFriendly = IsFriendlyOrCityNPC(creature, cInfo);

        bool isForcedBoss = EpicBossConfig::ForceBossCreatures.count(masterEntry) > 0 ||
                            EpicBossConfig::ForceBossCreatures.count(templateEntry) > 0;
        bool isAnyBoss = isForcedBoss ||
                         creature->IsDungeonBoss() ||
                         ((cInfo->type_flags & 0x00000004) != 0) ||
                         (cInfo->rank == 2) ||
                         (cInfo->rank == 3) ||
                         creature->isWorldBoss();

        bool isEligibleVanillaBoss = EpicBossConfig::Enable &&
                                     EpicBossConfig::ImmunitiesEnable &&
                                     (cInfo->expansion == 0) &&
                                     isAnyBoss &&
                                     !isTrigger &&
                                     !isSummon &&
                                     !isFriendly;

        bool isExcludedAll = EpicBossConfig::ImmunityExcludedCreatures.count(masterEntry) > 0 ||
                             EpicBossConfig::ImmunityExcludedCreatures.count(templateEntry) > 0;

        bool isExcludedStun = isExcludedAll ||
                              EpicBossConfig::StunImmunityExcludedCreatures.count(masterEntry) > 0 ||
                              EpicBossConfig::StunImmunityExcludedCreatures.count(templateEntry) > 0;

        bool isExcludedSilenceInterrupt = isExcludedAll ||
                                          EpicBossConfig::SilenceInterruptExcludedCreatures.count(masterEntry) > 0 ||
                                          EpicBossConfig::SilenceInterruptExcludedCreatures.count(templateEntry) > 0;

        bool isExcludedCC = isExcludedAll ||
                            EpicBossConfig::CrowdControlExcludedCreatures.count(masterEntry) > 0 ||
                            EpicBossConfig::CrowdControlExcludedCreatures.count(templateEntry) > 0;

        bool isExcludedMovement = isExcludedAll ||
                                  EpicBossConfig::MovementExcludedCreatures.count(masterEntry) > 0 ||
                                  EpicBossConfig::MovementExcludedCreatures.count(templateEntry) > 0;

        bool isExcludedDisarm = isExcludedAll ||
                                EpicBossConfig::DisarmExcludedCreatures.count(masterEntry) > 0 ||
                                EpicBossConfig::DisarmExcludedCreatures.count(templateEntry) > 0;

        shouldHaveStun             = isEligibleVanillaBoss && EpicBossConfig::VanillaBossStunImmunity && !isExcludedStun;
        shouldHaveSilenceInterrupt = isEligibleVanillaBoss && EpicBossConfig::VanillaBossSilenceInterruptImmunity && !isExcludedSilenceInterrupt;
        shouldHaveCC               = isEligibleVanillaBoss && EpicBossConfig::VanillaBossCrowdControlImmunity && !isExcludedCC;
        shouldHaveMovement         = isEligibleVanillaBoss && EpicBossConfig::VanillaBossMovementImmunity && !isExcludedMovement;
        shouldHaveDisarm           = isEligibleVanillaBoss && EpicBossConfig::VanillaBossDisarmImmunity && !isExcludedDisarm;

        bool isExcludedElemental = EpicBossConfig::ElementalImmunityExcludedCreatures.count(masterEntry) > 0 ||
                                   EpicBossConfig::ElementalImmunityExcludedCreatures.count(templateEntry) > 0;

        bool expansionElementalEnabled = false;
        bool expansionAffectNonBosses = false;
        uint32 expansionSchoolMask = 0u;

        if (cInfo->expansion == 0)
        {
            expansionElementalEnabled = EpicBossConfig::VanillaRemoveElementalImmunities;
            expansionAffectNonBosses  = EpicBossConfig::VanillaRemoveElementalImmunitiesAffectNonBosses;
            expansionSchoolMask       = EpicBossConfig::VanillaElementalImmunitySchoolMask;
        }
        else if (cInfo->expansion == 1)
        {
            expansionElementalEnabled = EpicBossConfig::TBCRemoveElementalImmunities;
            expansionAffectNonBosses  = EpicBossConfig::TBCRemoveElementalImmunitiesAffectNonBosses;
            expansionSchoolMask       = EpicBossConfig::TBCElementalImmunitySchoolMask;
        }

        bool isEligibleForElementalStrip = EpicBossConfig::Enable &&
                                           EpicBossConfig::ImmunitiesEnable &&
                                           expansionElementalEnabled &&
                                           (isAnyBoss || expansionAffectNonBosses) &&
                                           !isExcludedElemental &&
                                           !isTrigger &&
                                           !isPlayerControlled &&
                                           !isFriendly;

        if (isEligibleForElementalStrip)
            targetStripMask = static_cast<uint8>(expansionSchoolMask & 0x7Fu);
    }

    EpicBossConfig::BossImmunityState state;
    {
        std::shared_lock<std::shared_mutex> lock(EpicBossConfig::ImmunityCacheMutex);
        auto it = EpicBossConfig::ImmunityCache.find(guid);
        if (it != EpicBossConfig::ImmunityCache.end())
            state = it->second;
    }

    bool stateChanged = false;

    // 1. Stun Immunity
    if (shouldHaveStun)
    {
        creature->ApplySpellImmune(0, IMMUNITY_MECHANIC, MECHANIC_STUN, true);
        creature->ApplySpellImmune(0, IMMUNITY_STATE, SPELL_AURA_MOD_STUN, true);
        if (!state.AppliedStunImmunity)
        {
            state.AppliedStunImmunity = true;
            stateChanged = true;
        }
    }
    else if (state.AppliedStunImmunity)
    {
        creature->ApplySpellImmune(0, IMMUNITY_MECHANIC, MECHANIC_STUN, false);
        creature->ApplySpellImmune(0, IMMUNITY_STATE, SPELL_AURA_MOD_STUN, false);
        state.AppliedStunImmunity = false;
        stateChanged = true;
    }

    // 2. Silence & Interrupt / Decast Immunity
    if (shouldHaveSilenceInterrupt)
    {
        creature->ApplySpellImmune(0, IMMUNITY_MECHANIC, MECHANIC_SILENCE, true);
        creature->ApplySpellImmune(0, IMMUNITY_MECHANIC, MECHANIC_INTERRUPT, true);
        creature->ApplySpellImmune(0, IMMUNITY_STATE, SPELL_AURA_MOD_SILENCE, true);
        creature->ApplySpellImmune(0, IMMUNITY_EFFECT, SPELL_EFFECT_INTERRUPT_CAST, true);
        if (!state.AppliedSilenceInterruptImmunity)
        {
            state.AppliedSilenceInterruptImmunity = true;
            stateChanged = true;
        }
    }
    else if (state.AppliedSilenceInterruptImmunity)
    {
        creature->ApplySpellImmune(0, IMMUNITY_MECHANIC, MECHANIC_SILENCE, false);
        creature->ApplySpellImmune(0, IMMUNITY_MECHANIC, MECHANIC_INTERRUPT, false);
        creature->ApplySpellImmune(0, IMMUNITY_STATE, SPELL_AURA_MOD_SILENCE, false);
        creature->ApplySpellImmune(0, IMMUNITY_EFFECT, SPELL_EFFECT_INTERRUPT_CAST, false);
        state.AppliedSilenceInterruptImmunity = false;
        stateChanged = true;
    }

    // 3. Hard Crowd Control Immunity
    static const Mechanics ccMechanics[] = {
        MECHANIC_CHARM, MECHANIC_DISORIENTED, MECHANIC_FEAR, MECHANIC_SLEEP,
        MECHANIC_POLYMORPH, MECHANIC_BANISH, MECHANIC_SHACKLE, MECHANIC_TURN,
        MECHANIC_HORROR, MECHANIC_FREEZE, MECHANIC_SAPPED
    };

    static const AuraType ccAuras[] = {
        SPELL_AURA_MOD_CHARM, SPELL_AURA_MOD_CONFUSE, SPELL_AURA_MOD_FEAR,
        SPELL_AURA_STRANGULATE, SPELL_AURA_TRANSFORM
    };

    if (shouldHaveCC)
    {
        for (Mechanics mech : ccMechanics)
            creature->ApplySpellImmune(0, IMMUNITY_MECHANIC, mech, true);
        for (AuraType aura : ccAuras)
            creature->ApplySpellImmune(0, IMMUNITY_STATE, aura, true);

        if (!state.AppliedCrowdControlImmunity)
        {
            state.AppliedCrowdControlImmunity = true;
            stateChanged = true;
        }
    }
    else if (state.AppliedCrowdControlImmunity)
    {
        for (Mechanics mech : ccMechanics)
            creature->ApplySpellImmune(0, IMMUNITY_MECHANIC, mech, false);
        for (AuraType aura : ccAuras)
            creature->ApplySpellImmune(0, IMMUNITY_STATE, aura, false);

        state.AppliedCrowdControlImmunity = false;
        stateChanged = true;
    }

    // 4. Movement / Anti-Kiting Immunity
    static const Mechanics moveMechanics[] = { MECHANIC_ROOT, MECHANIC_SNARE, MECHANIC_GRIP };
    static const AuraType moveAuras[] = { SPELL_AURA_MOD_ROOT, SPELL_AURA_MOD_DECREASE_SPEED };
    static const SpellEffects moveEffects[] = { SPELL_EFFECT_KNOCK_BACK, SPELL_EFFECT_KNOCK_BACK_DEST };

    if (shouldHaveMovement)
    {
        for (Mechanics mech : moveMechanics)
            creature->ApplySpellImmune(0, IMMUNITY_MECHANIC, mech, true);
        for (AuraType aura : moveAuras)
            creature->ApplySpellImmune(0, IMMUNITY_STATE, aura, true);
        for (SpellEffects eff : moveEffects)
            creature->ApplySpellImmune(0, IMMUNITY_EFFECT, eff, true);

        if (!state.AppliedMovementImmunity)
        {
            state.AppliedMovementImmunity = true;
            stateChanged = true;
        }
    }
    else if (state.AppliedMovementImmunity)
    {
        for (Mechanics mech : moveMechanics)
            creature->ApplySpellImmune(0, IMMUNITY_MECHANIC, mech, false);
        for (AuraType aura : moveAuras)
            creature->ApplySpellImmune(0, IMMUNITY_STATE, aura, false);
        for (SpellEffects eff : moveEffects)
            creature->ApplySpellImmune(0, IMMUNITY_EFFECT, eff, false);

        state.AppliedMovementImmunity = false;
        stateChanged = true;
    }

    // 5. Disarm Immunity
    static const AuraType disarmAuras[] = {
        SPELL_AURA_MOD_DISARM, SPELL_AURA_MOD_DISARM_OFFHAND, SPELL_AURA_MOD_DISARM_RANGED
    };

    if (shouldHaveDisarm)
    {
        creature->ApplySpellImmune(0, IMMUNITY_MECHANIC, MECHANIC_DISARM, true);
        for (AuraType aura : disarmAuras)
            creature->ApplySpellImmune(0, IMMUNITY_STATE, aura, true);

        if (!state.AppliedDisarmImmunity)
        {
            state.AppliedDisarmImmunity = true;
            stateChanged = true;
        }
    }
    else if (state.AppliedDisarmImmunity)
    {
        creature->ApplySpellImmune(0, IMMUNITY_MECHANIC, MECHANIC_DISARM, false);
        for (AuraType aura : disarmAuras)
            creature->ApplySpellImmune(0, IMMUNITY_STATE, aura, false);

        state.AppliedDisarmImmunity = false;
        stateChanged = true;
    }

    // 6. Neutralize Natural Vanilla & TBC Elemental School Immunities
    //    - Strips innate/permanent elemental immunities present at spawn or out of combat
    //    - Strictly preserves timed combat shields, externally cast shields, full invulnerabilities (mask 127),
    //      and mid-combat script-applied strat immunities
    constexpr uint32 placeholderSpellId = std::numeric_limits<uint32>::max();
    bool allowDirectMaskStrip = isInitialSpawn || !creature->IsInCombat();

    // 6a. Restore any previously stripped immunities/auras that no longer match targetStripMask (live .reload config)
    if (!state.RemovedInnateImmunityAuras.empty())
    {
        std::vector<uint32> remainingAuras;
        for (uint32 spellId : state.RemovedInnateImmunityAuras)
        {
            SpellInfo const* sInfo = sSpellMgr->GetSpellInfo(spellId);
            uint32 sMask = GetSpellImmunitySchoolMask(sInfo);
            bool stillShouldStrip = (targetStripMask != 0u) && (sMask != 0u) && ((sMask & targetStripMask) == sMask);

            if (stillShouldStrip)
            {
                remainingAuras.push_back(spellId);
            }
            else
            {
                if (sInfo && !creature->HasAura(spellId))
                    creature->AddAura(spellId, creature);
                stateChanged = true;
            }
        }
        state.RemovedInnateImmunityAuras = std::move(remainingAuras);
    }

    if (!state.StrippedSpellImmunities.empty())
    {
        std::vector<EpicBossConfig::StrippedImmunityEntry> remainingStripped;
        for (auto const& entry : state.StrippedSpellImmunities)
        {
            uint32 strippedBits = entry.SchoolMask & ~entry.KeptSchoolMask;
            bool stillShouldStrip = (targetStripMask != 0u) && (strippedBits != 0u) && ((strippedBits & targetStripMask) == strippedBits);

            if (stillShouldStrip)
            {
                remainingStripped.push_back(entry);
            }
            else
            {
                if (entry.KeptSchoolMask != 0u)
                    creature->ApplySpellImmune(entry.SpellId, entry.ImmunityType, entry.KeptSchoolMask, false);

                bool isAuraBased = (entry.SpellId != 0u && entry.SpellId != placeholderSpellId && sSpellMgr->GetSpellInfo(entry.SpellId) != nullptr);
                if (!isAuraBased || creature->HasAura(entry.SpellId))
                    creature->ApplySpellImmune(entry.SpellId, entry.ImmunityType, entry.SchoolMask, true);

                stateChanged = true;
            }
        }
        state.StrippedSpellImmunities = std::move(remainingStripped);
    }

    auto trackStrippedEntry = [&](EpicBossConfig::StrippedImmunityEntry const& entry)
    {
        for (auto const& existing : state.StrippedSpellImmunities)
        {
            if (existing.SpellId == entry.SpellId &&
                existing.ImmunityType == entry.ImmunityType &&
                existing.SchoolMask == entry.SchoolMask)
            {
                return;
            }
        }
        state.StrippedSpellImmunities.push_back(entry);
        stateChanged = true;
    };

    auto trackRemovedAura = [&](uint32 spellId)
    {
        if (std::find(state.RemovedInnateImmunityAuras.begin(), state.RemovedInnateImmunityAuras.end(), spellId) == state.RemovedInnateImmunityAuras.end())
        {
            state.RemovedInnateImmunityAuras.push_back(spellId);
            stateChanged = true;
        }
    };

    auto isEligibleInnateImmunityAura = [&](Aura const* aura, SpellInfo const* spellInfo, uint32 auraSchoolMask) -> bool
    {
        if (!aura || !spellInfo)
            return false;

        // Never touch timed combat buffs / shields (Divine Shield, Ice Block, temporary spell shields, etc.)
        if (!aura->IsPermanent())
            return false;

        // Never touch shields applied by another unit (e.g., Lady Vashj Shield Generators, crystals, players)
        ObjectGuid casterGuid = aura->GetCasterGUID();
        if (casterGuid && casterGuid != creature->GetGUID())
            return false;

        // Never touch full invulnerability (Physical + Magic) or schools excluded from SchoolMask
        if (auraSchoolMask == 0u || (auraSchoolMask & targetStripMask) != auraSchoolMask)
            return false;

        // Out of combat (or initial spawn): permanent self-applied pure school immunity or addon/passive aura is innate
        // Mid-combat: strictly restrict to addon or passive auras so combat-triggered strat buffs are never touched
        if (IsInCreatureAddonAuras(creature, spellInfo->Id) || spellInfo->IsPassive())
            return true;

        return allowDirectMaskStrip && IsPureSchoolImmunitySpell(spellInfo);
    };

    // 6b. Primary path: directly inspect m_spellImmune[IMMUNITY_SCHOOL] and [IMMUNITY_DAMAGE]
    //     Handles combined masks (e.g., Fire|Nature), exact spellIds, template immunities, and SmartAI/Reset immunities
    if (targetStripMask != 0u)
    {
        if constexpr (HasPublicSpellImmune<Unit>::value)
        {
            std::vector<uint32> aurasToRemove;
            std::vector<EpicBossConfig::StrippedImmunityEntry> entriesToStrip;

            auto scanImmunityBucket = [&](SpellImmunity immType)
            {
                auto entries = CollectSpellImmuneEntries(creature, immType);
                for (auto const& entry : entries)
                {
                    uint32 mask = entry.SchoolMask & 0x7Fu;
                    if (mask == 0u || (mask & targetStripMask) == 0u)
                        continue;

                    // Preserve full invulnerability (mask 127) when Physical is not targeted
                    if (mask == SPELL_SCHOOL_MASK_ALL && (targetStripMask & SPELL_SCHOOL_MASK_NORMAL) == 0u)
                        continue;

                    bool isTemplateOrDirect = (entry.SpellId == 0u || entry.SpellId == placeholderSpellId);
                    if (isTemplateOrDirect)
                    {
                        if (!allowDirectMaskStrip)
                            continue;

                        uint32 keptMask = mask & ~static_cast<uint32>(targetStripMask);
                        entriesToStrip.push_back({ entry.SpellId, immType, entry.SchoolMask, keptMask });
                        continue;
                    }

                    if (Aura const* aura = creature->GetAura(entry.SpellId))
                    {
                        SpellInfo const* spellInfo = aura->GetSpellInfo();
                        if (!isEligibleInnateImmunityAura(aura, spellInfo, mask))
                            continue;

                        if (IsPureSchoolImmunitySpell(spellInfo))
                        {
                            if (std::find(aurasToRemove.begin(), aurasToRemove.end(), entry.SpellId) == aurasToRemove.end())
                                aurasToRemove.push_back(entry.SpellId);
                        }
                        else
                        {
                            entriesToStrip.push_back({ entry.SpellId, immType, entry.SchoolMask, 0u });
                        }
                    }
                    else if (allowDirectMaskStrip)
                    {
                        uint32 keptMask = mask & ~static_cast<uint32>(targetStripMask);
                        entriesToStrip.push_back({ entry.SpellId, immType, entry.SchoolMask, keptMask });
                    }
                }
            };

            scanImmunityBucket(IMMUNITY_SCHOOL);
            scanImmunityBucket(IMMUNITY_DAMAGE);

            for (uint32 spellId : aurasToRemove)
            {
                creature->RemoveAurasDueToSpell(spellId);
                trackRemovedAura(spellId);
            }

            for (auto const& entry : entriesToStrip)
            {
                creature->ApplySpellImmune(entry.SpellId, entry.ImmunityType, entry.SchoolMask, false);
                if (entry.KeptSchoolMask != 0u)
                    creature->ApplySpellImmune(entry.SpellId, entry.ImmunityType, entry.KeptSchoolMask, true);
                trackStrippedEntry(entry);
            }
        }
        else
        {
            // Fallback path if m_spellImmune is non-public in this core build
            if (allowDirectMaskStrip)
            {
                if (nativeSchoolMask != 0u &&
                    (nativeSchoolMask & targetStripMask) != 0u &&
                    !(nativeSchoolMask == SPELL_SCHOOL_MASK_ALL && (targetStripMask & SPELL_SCHOOL_MASK_NORMAL) == 0u))
                {
                    creature->ApplySpellImmune(0, IMMUNITY_SCHOOL, nativeSchoolMask, false);
                    creature->ApplySpellImmune(0, IMMUNITY_DAMAGE, nativeSchoolMask, false);
                    creature->ApplySpellImmune(placeholderSpellId, IMMUNITY_SCHOOL, nativeSchoolMask, false);

                    uint32 keptNativeMask = nativeSchoolMask & ~static_cast<uint32>(targetStripMask);
                    if (keptNativeMask != 0u)
                    {
                        for (uint8 school = 0; school < MAX_SPELL_SCHOOL; ++school)
                        {
                            uint8 schoolBit = static_cast<uint8>(1u << school);
                            if ((keptNativeMask & schoolBit) != 0u)
                            {
                                creature->ApplySpellImmune(0, IMMUNITY_SCHOOL, schoolBit, false);
                                creature->ApplySpellImmune(0, IMMUNITY_SCHOOL, schoolBit, true);
                            }
                        }
                    }
                }

                if ((targetStripMask & SPELL_SCHOOL_MASK_MAGIC) == SPELL_SCHOOL_MASK_MAGIC)
                {
                    creature->ApplySpellImmune(0, IMMUNITY_SCHOOL, SPELL_SCHOOL_MASK_MAGIC, false);
                    creature->ApplySpellImmune(0, IMMUNITY_DAMAGE, SPELL_SCHOOL_MASK_MAGIC, false);
                }
            }

            uint8 newRemovedMask = 0u;
            for (uint8 school = 0; school < MAX_SPELL_SCHOOL; ++school)
            {
                uint8 schoolBit = static_cast<uint8>(1u << school);
                bool hasNativeSchool = (nativeSchoolMask & schoolBit) != 0u;

                if ((targetStripMask & schoolBit) != 0u && allowDirectMaskStrip)
                {
                    creature->ApplySpellImmune(0, IMMUNITY_SCHOOL, schoolBit, false);
                    creature->ApplySpellImmune(0, IMMUNITY_DAMAGE, schoolBit, false);
                    creature->ApplySpellImmune(placeholderSpellId, IMMUNITY_SCHOOL, schoolBit, false);

                    if (hasNativeSchool)
                        newRemovedMask |= schoolBit;
                }
                else if ((state.RemovedNaturalSchoolMask & schoolBit) != 0u && (targetStripMask & schoolBit) == 0u)
                {
                    if (hasNativeSchool)
                        creature->ApplySpellImmune(0, IMMUNITY_SCHOOL, schoolBit, true);
                }
                else if ((state.RemovedNaturalSchoolMask & schoolBit) != 0u)
                {
                    newRemovedMask |= schoolBit;
                }
            }

            if (newRemovedMask != state.RemovedNaturalSchoolMask)
            {
                state.RemovedNaturalSchoolMask = newRemovedMask;
                stateChanged = true;
            }
        }

        // 6c. Also scan active aura effects directly (covers both primary and fallback paths)
        std::vector<uint32> aurasToRemove;
        std::vector<EpicBossConfig::StrippedImmunityEntry> auraImmunitiesToStrip;

        auto inspectAuraType = [&](AuraType auraType, SpellImmunity immType)
        {
            Unit::AuraEffectList const& effects = creature->GetAuraEffectsByType(auraType);
            for (AuraEffect const* aurEff : effects)
            {
                if (!aurEff)
                    continue;

                Aura const* aura = aurEff->GetBase();
                SpellInfo const* spellInfo = aurEff->GetSpellInfo();
                uint32 auraSchoolMask = static_cast<uint32>(aurEff->GetMiscValue()) & 0x7Fu;

                if (!isEligibleInnateImmunityAura(aura, spellInfo, auraSchoolMask))
                    continue;

                if (IsPureSchoolImmunitySpell(spellInfo))
                {
                    if (std::find(aurasToRemove.begin(), aurasToRemove.end(), spellInfo->Id) == aurasToRemove.end())
                        aurasToRemove.push_back(spellInfo->Id);
                }
                else
                {
                    auraImmunitiesToStrip.push_back({ spellInfo->Id, immType, auraSchoolMask, 0u });
                }
            }
        };

        inspectAuraType(SPELL_AURA_SCHOOL_IMMUNITY, IMMUNITY_SCHOOL);
        inspectAuraType(SPELL_AURA_DAMAGE_IMMUNITY, IMMUNITY_DAMAGE);

        for (uint32 spellId : aurasToRemove)
        {
            creature->RemoveAurasDueToSpell(spellId);
            trackRemovedAura(spellId);
        }

        for (auto const& entry : auraImmunitiesToStrip)
        {
            creature->ApplySpellImmune(entry.SpellId, entry.ImmunityType, entry.SchoolMask, false);
            trackStrippedEntry(entry);
        }
    }
    else if (state.RemovedNaturalSchoolMask != 0u)
    {
        for (uint8 school = 0; school < MAX_SPELL_SCHOOL; ++school)
        {
            uint8 schoolBit = static_cast<uint8>(1u << school);
            if ((state.RemovedNaturalSchoolMask & schoolBit) != 0u && (nativeSchoolMask & schoolBit) != 0u)
                creature->ApplySpellImmune(0, IMMUNITY_SCHOOL, schoolBit, true);
        }
        state.RemovedNaturalSchoolMask = 0u;
        stateChanged = true;
    }

    if (stateChanged)
    {
        std::unique_lock<std::shared_mutex> lock(EpicBossConfig::ImmunityCacheMutex);
        if (state.AppliedStunImmunity ||
            state.AppliedSilenceInterruptImmunity ||
            state.AppliedCrowdControlImmunity ||
            state.AppliedMovementImmunity ||
            state.AppliedDisarmImmunity ||
            state.RemovedNaturalSchoolMask != 0 ||
            !state.RemovedInnateImmunityAuras.empty() ||
            !state.StrippedSpellImmunities.empty())
        {
            EpicBossConfig::ImmunityCache[guid] = std::move(state);
        }
        else
        {
            EpicBossConfig::ImmunityCache.erase(guid);
        }
    }
}

static Player* SelectRandomAlivePlayer(Creature* creature, float range)
{
    std::vector<Player*> validTargets;
    Map* map = creature->GetMap();
    if (!map)
        return nullptr;

    auto const& players = map->GetPlayers();
    for (auto itr = players.begin(); itr != players.end(); ++itr)
    {
        Player* player = itr->GetSource();
        if (player && player->IsAlive() && !player->IsGameMaster() &&
            player->IsInCombat() && creature->IsHostileTo(player) &&
            creature->IsWithinDistInMap(player, range) && creature->IsWithinLOSInMap(player))
        {
            validTargets.push_back(player);
        }
    }

    if (!validTargets.empty())
        return validTargets[urand(0, static_cast<uint32>(validTargets.size() - 1))];

    return nullptr;
}

//--------------------------------------------------------------------------------------------------
// Recursive Event: Live RP State Sync (Appearance, Rename, CreatureType, BlockNativeAI)
// Keeps configured creatures synced with .reload config and nearby players.
//--------------------------------------------------------------------------------------------------
class EpicBossRPSyncEvent : public BasicEvent
{
public:
    EpicBossRPSyncEvent(Creature* creature, uint64 guid) : _creature(creature), _guid(guid) { }

    bool Execute(uint64 /*e_time*/, uint32 /*p_time*/) override
    {
        if (!_creature || !_creature->IsInWorld())
        {
            Cleanup();
            return true;
        }

        if (_creature->IsAlive() && !_creature->isDead())
            ApplyOrRevertCreatureRPState(_creature, true);

        _creature->m_Events.AddEvent(new EpicBossRPSyncEvent(_creature, _guid), _creature->m_Events.CalculateTime(1000));
        return true;
    }

    void Abort(uint64) override
    {
        Cleanup();
    }

private:
    void Cleanup()
    {
        std::unique_lock<std::shared_mutex> lock(EpicBossConfig::RPStateMutex);
        EpicBossConfig::ActiveSyncCreatures.erase(_guid);
    }

    Creature* _creature;
    uint64 _guid;
};

static void EnsureRPSyncEventAttached(Creature* creature)
{
    if (!creature)
        return;

    uint64 guid = creature->GetGUID().GetRawValue();
    {
        std::unique_lock<std::shared_mutex> lock(EpicBossConfig::RPStateMutex);
        if (EpicBossConfig::ActiveSyncCreatures.count(guid) > 0)
            return;
        EpicBossConfig::ActiveSyncCreatures.insert(guid);
    }

    creature->m_Events.AddEvent(new EpicBossRPSyncEvent(creature, guid), creature->m_Events.CalculateTime(1000));
}

//--------------------------------------------------------------------------------------------------
// Recursive Event: Phase Transmog Check
//--------------------------------------------------------------------------------------------------
class EpicBossTransmogEvent : public BasicEvent
{
public:
    EpicBossTransmogEvent(Creature* creature) : _creature(creature) { }

    bool Execute(uint64 /*e_time*/, uint32 /*p_time*/) override
    {
        if (!_creature || !_creature->IsInWorld() || !_creature->IsAlive())
            return true;

        bool active = false;
        TransmogData data{};
        {
            std::shared_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
            if (EpicBossConfig::Enable && EpicBossConfig::TransmogEnable)
            {
                auto it = FindBossEntry(EpicBossConfig::Transmogs, _creature);
                if (it != EpicBossConfig::Transmogs.end())
                {
                    active = true;
                    data = it->second;
                }
            }
        }

        if (active)
        {
            if (_creature->IsInCombat() && _creature->GetHealthPct() <= data.HealthPct)
            {
                if (_creature->GetDisplayId() != data.NewDisplayID)
                {
                    _creature->SetDisplayId(data.NewDisplayID);
                    _creature->CastSpell(_creature, 24085, true);
                }
            }
            else if (!_creature->IsInCombat() && _creature->GetHealthPct() >= 99.0f)
            {
                if (_creature->GetDisplayId() != _creature->GetNativeDisplayId())
                    _creature->DeMorph();
            }
        }
        else if (!_creature->IsInCombat() && _creature->GetDisplayId() != _creature->GetNativeDisplayId())
        {
            _creature->DeMorph();
        }

        _creature->m_Events.AddEvent(new EpicBossTransmogEvent(_creature), _creature->m_Events.CalculateTime(1000));
        return true;
    }

private:
    Creature* _creature;
};

//--------------------------------------------------------------------------------------------------
// Recursive Event: Custom Spells & Animations Check (Non-Intrusive Post-Cast Cooldown Cycle)
//--------------------------------------------------------------------------------------------------
struct RuntimeTimerState
{
    uint32 CooldownRemainingMs = 0;
    bool TriggeredOnce = false;
};

class EpicBossSpellEvent : public BasicEvent
{
public:
    EpicBossSpellEvent(Creature* creature, const std::vector<RuntimeTimerState>& states)
        : _creature(creature), _states(states) { }

    bool Execute(uint64 /*e_time*/, uint32 /*p_time*/) override
    {
        if (!_creature || !_creature->IsInWorld() || !_creature->IsAlive())
            return true;

        bool active = false;
        std::vector<SpellData> spellList;
        {
            std::shared_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
            if (EpicBossConfig::Enable && EpicBossConfig::SpellsEnable)
            {
                auto it = FindBossEntry(EpicBossConfig::Spells, _creature);
                if (it != EpicBossConfig::Spells.end())
                {
                    active = true;
                    spellList = it->second;
                }
            }
        }

        if (!active || spellList.empty())
        {
            _creature->m_Events.AddEvent(new EpicBossSpellEvent(_creature, _states), _creature->m_Events.CalculateTime(1000));
            return true;
        }

        if (_states.size() != spellList.size())
            _states.assign(spellList.size(), RuntimeTimerState{});

        if (!_creature->IsInCombat())
        {
            for (size_t i = 0; i < spellList.size(); ++i)
            {
                _states[i].TriggeredOnce = false;
                _states[i].CooldownRemainingMs = (spellList[i].IntervalMs > 0) ? (spellList[i].IntervalMs / 2) : 0;
            }

            _creature->m_Events.AddEvent(new EpicBossSpellEvent(_creature, _states), _creature->m_Events.CalculateTime(1000));
            return true;
        }

        for (size_t i = 0; i < spellList.size(); ++i)
        {
            if (_states[i].CooldownRemainingMs > 1000)
                _states[i].CooldownRemainingMs -= 1000;
            else
                _states[i].CooldownRemainingMs = 0;
        }

        bool creatureBusy = _creature->HasUnitState(UNIT_STATE_CASTING) ||
                            _creature->IsNonMeleeSpellCast(false) ||
                            _creature->HasUnitState(UNIT_STATE_STUNNED | UNIT_STATE_CONFUSED | UNIT_STATE_FLEEING);

        if (!creatureBusy)
        {
            for (size_t i = 0; i < spellList.size(); ++i)
            {
                const SpellData& spell = spellList[i];
                RuntimeTimerState& state = _states[i];

                if (state.CooldownRemainingMs > 0)
                    continue;

                if (spell.IntervalMs == 0 && state.TriggeredOnce)
                    continue;

                if (_creature->GetHealthPct() > spell.HealthPct)
                    continue;

                SpellInfo const* spellInfo = sSpellMgr->GetSpellInfo(spell.SpellID);
                if (!spellInfo)
                    continue;

                Unit* target = nullptr;
                if (spell.TargetType == 0)
                {
                    target = _creature->GetVictim();
                }
                else if (spell.TargetType == 1)
                {
                    target = _creature;
                }
                else if (spell.TargetType == 2)
                {
                    target = SelectRandomAlivePlayer(_creature, 40.0f);
                    if (!target)
                        target = _creature->GetVictim();
                }

                if (target == _creature && !spellInfo->IsPositive())
                    target = _creature->GetVictim();

                if (!target || (target == _creature && !spellInfo->IsPositive()))
                    continue;

                SpellCastResult castResult = _creature->CastSpell(target, spell.SpellID, spell.Triggered);

                if (castResult == SPELL_CAST_OK)
                {
                    if (spell.EmoteID > 0)
                        _creature->HandleEmoteCommand(spell.EmoteID);

                    if (spell.IntervalMs == 0)
                        state.TriggeredOnce = true;
                    else
                        state.CooldownRemainingMs = spell.IntervalMs;

                    break;
                }
            }
        }

        _creature->m_Events.AddEvent(new EpicBossSpellEvent(_creature, _states), _creature->m_Events.CalculateTime(1000));
        return true;
    }

private:
    Creature* _creature;
    std::vector<RuntimeTimerState> _states;
};

//--------------------------------------------------------------------------------------------------
// Recursive Event: Boss Aggro / Threat Reset Check
//--------------------------------------------------------------------------------------------------
class EpicBossAggroResetEvent : public BasicEvent
{
public:
    EpicBossAggroResetEvent(Creature* creature, const std::vector<RuntimeTimerState>& states)
        : _creature(creature), _states(states) { }

    bool Execute(uint64 /*e_time*/, uint32 /*p_time*/) override
    {
        if (!_creature || !_creature->IsInWorld() || !_creature->IsAlive())
            return true;

        bool active = false;
        std::vector<AggroResetData> resetList;
        {
            std::shared_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
            if (EpicBossConfig::Enable && EpicBossConfig::AggroResetEnable)
            {
                auto it = FindBossEntry(EpicBossConfig::AggroResets, _creature);
                if (it != EpicBossConfig::AggroResets.end())
                {
                    active = true;
                    resetList = it->second;
                }
            }
        }

        if (!active || resetList.empty())
        {
            _creature->m_Events.AddEvent(new EpicBossAggroResetEvent(_creature, _states), _creature->m_Events.CalculateTime(1000));
            return true;
        }

        if (_states.size() != resetList.size())
            _states.assign(resetList.size(), RuntimeTimerState{});

        if (!_creature->IsInCombat())
        {
            for (size_t i = 0; i < resetList.size(); ++i)
            {
                _states[i].TriggeredOnce = false;
                _states[i].CooldownRemainingMs = resetList[i].IntervalMs;
            }

            _creature->m_Events.AddEvent(new EpicBossAggroResetEvent(_creature, _states), _creature->m_Events.CalculateTime(1000));
            return true;
        }

        for (size_t i = 0; i < resetList.size(); ++i)
        {
            const AggroResetData& data = resetList[i];
            RuntimeTimerState& state = _states[i];

            if (state.CooldownRemainingMs > 1000)
            {
                state.CooldownRemainingMs -= 1000;
                continue;
            }
            else
            {
                state.CooldownRemainingMs = 0;
            }

            if (data.IntervalMs == 0 && state.TriggeredOnce)
                continue;

            if (_creature->GetHealthPct() > data.HealthPct)
                continue;

            _creature->GetThreatMgr().ResetAllThreat();

            if (data.EmoteID > 0)
                _creature->HandleEmoteCommand(data.EmoteID);

            if (data.SwitchToRandom)
            {
                if (Player* randomPlayer = SelectRandomAlivePlayer(_creature, 40.0f))
                {
                    _creature->GetThreatMgr().AddThreat(randomPlayer, 1000.0f);
                    if (_creature->AI())
                        _creature->AI()->AttackStart(randomPlayer);
                }
            }

            if (data.IntervalMs == 0)
                state.TriggeredOnce = true;
            else
                state.CooldownRemainingMs = data.IntervalMs;
        }

        _creature->m_Events.AddEvent(new EpicBossAggroResetEvent(_creature, _states), _creature->m_Events.CalculateTime(1000));
        return true;
    }

private:
    Creature* _creature;
    std::vector<RuntimeTimerState> _states;
};

static void AttachConfiguredCombatEvents(Creature* creature)
{
    if (!creature)
        return;

    bool needTransmog = false;
    bool needSpells = false;
    size_t spellCount = 0;
    bool needAggroReset = false;
    size_t aggroCount = 0;
    bool needRPSync = false;

    {
        std::shared_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        if (!EpicBossConfig::Enable)
            return;

        uint32 masterEntry = creature->GetEntry();
        uint32 templateEntry = creature->GetCreatureTemplate() ? creature->GetCreatureTemplate()->Entry : masterEntry;

        if (EpicBossConfig::TransmogEnable && FindBossEntry(EpicBossConfig::Transmogs, creature) != EpicBossConfig::Transmogs.end())
            needTransmog = true;

        if (EpicBossConfig::SpellsEnable)
        {
            auto it = FindBossEntry(EpicBossConfig::Spells, creature);
            if (it != EpicBossConfig::Spells.end() && !it->second.empty())
            {
                needSpells = true;
                spellCount = it->second.size();
            }
        }

        if (EpicBossConfig::AggroResetEnable)
        {
            auto it = FindBossEntry(EpicBossConfig::AggroResets, creature);
            if (it != EpicBossConfig::AggroResets.end() && !it->second.empty())
            {
                needAggroReset = true;
                aggroCount = it->second.size();
            }
        }

        needRPSync =
            (EpicBossConfig::AppearanceEnable && FindBossEntry(EpicBossConfig::Appearances, creature) != EpicBossConfig::Appearances.end()) ||
            (EpicBossConfig::RenameEnable && FindBossEntry(EpicBossConfig::Renames, creature) != EpicBossConfig::Renames.end()) ||
            (EpicBossConfig::CreatureTypeEnable && FindBossEntry(EpicBossConfig::CreatureTypes, creature) != EpicBossConfig::CreatureTypes.end()) ||
            (EpicBossConfig::BlockNativeAIEnable &&
             (EpicBossConfig::BlockNativeAICreatures.count(masterEntry) > 0 ||
              EpicBossConfig::BlockNativeAICreatures.count(templateEntry) > 0));
    }

    if (needRPSync)
        EnsureRPSyncEventAttached(creature);

    if (!needTransmog && !needSpells && !needAggroReset)
        return;

    uint64 guid = creature->GetGUID().GetRawValue();
    {
        std::unique_lock<std::shared_mutex> lock(EpicBossConfig::ImmunityCacheMutex);
        if (EpicBossConfig::ActiveEventCreatures.count(guid) > 0)
            return;
        EpicBossConfig::ActiveEventCreatures.insert(guid);
    }

    if (needTransmog)
        creature->m_Events.AddEvent(new EpicBossTransmogEvent(creature), creature->m_Events.CalculateTime(1000));

    if (needSpells)
    {
        std::vector<RuntimeTimerState> initialStates(spellCount);
        creature->m_Events.AddEvent(new EpicBossSpellEvent(creature, initialStates), creature->m_Events.CalculateTime(1000));
    }

    if (needAggroReset)
    {
        std::vector<RuntimeTimerState> initialStates(aggroCount);
        creature->m_Events.AddEvent(new EpicBossAggroResetEvent(creature, initialStates), creature->m_Events.CalculateTime(1000));
    }
}

//--------------------------------------------------------------------------------------------------
// Recursive Player Event: Thread-Safe Live .reload config Sync for Nearby Spawned Creatures
//--------------------------------------------------------------------------------------------------
class EpicBossPlayerConfigSyncEvent : public BasicEvent
{
public:
    EpicBossPlayerConfigSyncEvent(Player* player, uint64 lastRevision)
        : _player(player), _lastRevision(lastRevision) { }

    bool Execute(uint64 /*e_time*/, uint32 /*p_time*/) override
    {
        if (!_player || !_player->IsInWorld())
            return true;

        uint64 currentRev = EpicBossConfig::ConfigRevision.load(std::memory_order_acquire);
        if (_lastRevision != currentRev)
        {
            _lastRevision = currentRev;

            // 1. Push updated/reverted creature query packets (Name, SubName, Type) to this player
            SyncAllActiveQueriesToPlayer(_player);

            // 2. Refresh already-spawned configured/reverted creatures within 150 yds on this player's map thread
            std::vector<uint32> entries;
            {
                std::lock_guard<std::mutex> lock(EpicBossConfig::QuerySyncMutex);
                entries.assign(EpicBossConfig::AllTouchedEntries.begin(), EpicBossConfig::AllTouchedEntries.end());
            }

            for (uint32 entry : entries)
            {
                std::list<Creature*> creatures;
                _player->GetCreatureListWithEntryInGrid(creatures, entry, 150.0f);
                for (Creature* creature : creatures)
                {
                    if (!creature || !creature->IsInWorld())
                        continue;

                    ApplyOrUpdateVanillaBossImmunities(creature, false);
                    ApplyOrRevertCreatureRPState(creature, true);
                    AttachConfiguredCombatEvents(creature);
                }
            }
        }

        _player->m_Events.AddEvent(new EpicBossPlayerConfigSyncEvent(_player, _lastRevision), _player->m_Events.CalculateTime(1000));
        return true;
    }

private:
    Player* _player;
    uint64 _lastRevision;
};

//--------------------------------------------------------------------------------------------------
// WorldScript: Configuration Loader & Startup Hook
//--------------------------------------------------------------------------------------------------
void Epic_Bosses_WorldScript::OnAfterConfigLoad(bool reload)
{
    size_t appCount = 0, renCount = 0, typeCount = 0, blockAICount = 0;
    bool modEnabled = false;

    {
        std::unique_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);

        EpicBossConfig::Enable            = sConfigMgr->GetOption<bool>("EpicBosses.Enable", true);
        EpicBossConfig::AurasEnable       = sConfigMgr->GetOption<bool>("EpicBosses.Auras.Enable", true);
        EpicBossConfig::SoundsEnable      = sConfigMgr->GetOption<bool>("EpicBosses.Sounds.Enable", true);
        EpicBossConfig::CameraShakeEnable = sConfigMgr->GetOption<bool>("EpicBosses.CameraShake.Enable", true);
        EpicBossConfig::TransmogEnable    = sConfigMgr->GetOption<bool>("EpicBosses.Transmog.Enable", true);
        EpicBossConfig::YellsEnable       = sConfigMgr->GetOption<bool>("EpicBosses.Yells.Enable", true);
        EpicBossConfig::WeatherEnable     = sConfigMgr->GetOption<bool>("EpicBosses.Weather.Enable", true);
        EpicBossConfig::SpellsEnable      = sConfigMgr->GetOption<bool>("EpicBosses.Spells.Enable", true);
        EpicBossConfig::AggroResetEnable  = sConfigMgr->GetOption<bool>("EpicBosses.AggroReset.Enable", true);

        // RP / Encounter Overhaul Systems
        EpicBossConfig::AppearanceEnable    = sConfigMgr->GetOption<bool>("EpicBosses.Appearance.Enable", true);
        EpicBossConfig::RenameEnable        = sConfigMgr->GetOption<bool>("EpicBosses.Rename.Enable", true);
        EpicBossConfig::CreatureTypeEnable  = sConfigMgr->GetOption<bool>("EpicBosses.CreatureType.Enable", true);
        EpicBossConfig::BlockNativeAIEnable = sConfigMgr->GetOption<bool>("EpicBosses.BlockNativeAI.Enable", true);

        // 9. Load Vanilla & TBC Boss Immunities Configuration
        EpicBossConfig::ImmunitiesEnable                    = sConfigMgr->GetOption<bool>("EpicBosses.Immunities.Enable", true);
        EpicBossConfig::VanillaBossStunImmunity             = sConfigMgr->GetOption<bool>("EpicBosses.Immunities.Vanilla.Stun", true);
        EpicBossConfig::VanillaBossSilenceInterruptImmunity = sConfigMgr->GetOption<bool>("EpicBosses.Immunities.Vanilla.SilenceInterrupt", true);
        EpicBossConfig::VanillaBossCrowdControlImmunity     = sConfigMgr->GetOption<bool>("EpicBosses.Immunities.Vanilla.CrowdControl", true);
        EpicBossConfig::VanillaBossMovementImmunity         = sConfigMgr->GetOption<bool>("EpicBosses.Immunities.Vanilla.Movement", true);
        EpicBossConfig::VanillaBossDisarmImmunity           = sConfigMgr->GetOption<bool>("EpicBosses.Immunities.Vanilla.Disarm", true);

        EpicBossConfig::VanillaRemoveElementalImmunities                = sConfigMgr->GetOption<bool>("EpicBosses.Immunities.Vanilla.RemoveElementalImmunities", true);
        EpicBossConfig::VanillaRemoveElementalImmunitiesAffectNonBosses = sConfigMgr->GetOption<bool>("EpicBosses.Immunities.Vanilla.RemoveElementalImmunities.AffectNonBosses", true);
        EpicBossConfig::VanillaElementalImmunitySchoolMask              = sConfigMgr->GetOption<uint32>("EpicBosses.Immunities.Vanilla.RemoveElementalImmunities.SchoolMask", SPELL_SCHOOL_MASK_MAGIC);

        EpicBossConfig::TBCRemoveElementalImmunities                = sConfigMgr->GetOption<bool>("EpicBosses.Immunities.TBC.RemoveElementalImmunities", true);
        EpicBossConfig::TBCRemoveElementalImmunitiesAffectNonBosses = sConfigMgr->GetOption<bool>("EpicBosses.Immunities.TBC.RemoveElementalImmunities.AffectNonBosses", true);
        EpicBossConfig::TBCElementalImmunitySchoolMask              = sConfigMgr->GetOption<uint32>("EpicBosses.Immunities.TBC.RemoveElementalImmunities.SchoolMask", SPELL_SCHOOL_MASK_MAGIC);

        EpicBossConfig::ForceBossCreatures = ParseUInt32Set(sConfigMgr->GetOption<std::string>(
            "EpicBosses.Immunities.ForceBossCreatures",
            "7023,7274,7359,7603,7604,7605,7606,7607,7608,7797,13233,13596,9025,9026,9031,9041,9042,9056,9033,11143,17307,17536"));

        EpicBossConfig::ImmunityExcludedCreatures = ParseUInt32Set(sConfigMgr->GetOption<std::string>(
            "EpicBosses.Immunities.ExcludedCreatures",
            "15543,3673,3669,3670,3671"));

        EpicBossConfig::StunImmunityExcludedCreatures = ParseUInt32Set(sConfigMgr->GetOption<std::string>(
            "EpicBosses.Immunities.ExcludedStunCreatures",
            "10440,1853,15516"));

        EpicBossConfig::SilenceInterruptExcludedCreatures = ParseUInt32Set(sConfigMgr->GetOption<std::string>(
            "EpicBosses.Immunities.ExcludedSilenceInterruptCreatures",
            "15990,15953,15954,16065,16064,16062,16063,15263,15516,15341,15340,14517,14507,14510,14509,11380,12018,11988,12118,11518,4831,4832,7800,3977,3976,6487,4543,8929,9019,9017,9056,10811,10997,10438,10436,1853,10508,10503,10506,11486,11489,11492,9236,9736,7358,7271,7272,5721,5710,4275"));

        EpicBossConfig::CrowdControlExcludedCreatures = ParseUInt32Set(sConfigMgr->GetOption<std::string>(
            "EpicBosses.Immunities.ExcludedCrowdControlCreatures",
            "15299"));

        EpicBossConfig::MovementExcludedCreatures = ParseUInt32Set(sConfigMgr->GetOption<std::string>(
            "EpicBosses.Immunities.ExcludedMovementCreatures",
            "15932,11583,15339,10363"));

        EpicBossConfig::DisarmExcludedCreatures = ParseUInt32Set(sConfigMgr->GetOption<std::string>(
            "EpicBosses.Immunities.ExcludedDisarmCreatures",
            "3975,9568,12017,10429,10363,10808,15516,11382"));

        EpicBossConfig::ElementalImmunityExcludedCreatures = ParseUInt32Set(sConfigMgr->GetOption<std::string>(
            "EpicBosses.Immunities.ExcludedElementalImmunityCreatures",
            "15275"));

        EpicBossConfig::Auras.clear();
        EpicBossConfig::Sounds.clear();
        EpicBossConfig::CameraShakes.clear();
        EpicBossConfig::Transmogs.clear();
        EpicBossConfig::Yells.clear();
        EpicBossConfig::Weathers.clear();
        EpicBossConfig::Spells.clear();
        EpicBossConfig::AggroResets.clear();
        EpicBossConfig::Appearances.clear();
        EpicBossConfig::Renames.clear();
        EpicBossConfig::CreatureTypes.clear();
        EpicBossConfig::BlockNativeAICreatures.clear();

        // 1. Parse Auras
        {
            std::string str = sConfigMgr->GetOption<std::string>("EpicBosses.Auras", "");
            std::stringstream ss(str);
            std::string item;
            while (std::getline(ss, item, ','))
            {
                std::stringstream itemStream(TrimString(item));
                uint32 entry = 0, spellId = 0;
                if (itemStream >> entry >> spellId)
                    EpicBossConfig::Auras[entry] = spellId;
            }
        }

        // 2. Parse Sounds
        {
            std::string str = sConfigMgr->GetOption<std::string>("EpicBosses.Sounds", "");
            std::stringstream ss(str);
            std::string item;
            while (std::getline(ss, item, ','))
            {
                std::stringstream itemStream(TrimString(item));
                uint32 entry = 0, soundId = 0;
                if (itemStream >> entry >> soundId)
                    EpicBossConfig::Sounds[entry] = soundId;
            }
        }

        // 3. Parse Camera Shake
        {
            std::string str = sConfigMgr->GetOption<std::string>("EpicBosses.CameraShake", "");
            std::stringstream ss(str);
            std::string item;
            while (std::getline(ss, item, ','))
            {
                std::stringstream itemStream(TrimString(item));
                uint32 entry = 0, shakeId = 0;
                if (itemStream >> entry >> shakeId)
                    EpicBossConfig::CameraShakes[entry] = shakeId;
            }
        }

        // 4. Parse Transmog
        {
            std::string str = sConfigMgr->GetOption<std::string>("EpicBosses.Transmog", "");
            std::stringstream ss(str);
            std::string item;
            while (std::getline(ss, item, ','))
            {
                std::stringstream itemStream(TrimString(item));
                uint32 entry = 0, displayId = 0;
                float healthPct = 0.0f;
                if (itemStream >> entry >> healthPct >> displayId)
                    EpicBossConfig::Transmogs[entry] = TransmogData{ healthPct, displayId };
            }
        }

        // 5. Parse Yells
        {
            std::string str = sConfigMgr->GetOption<std::string>("EpicBosses.Yells", "");
            std::stringstream ss(str);
            std::string item;
            while (std::getline(ss, item, ','))
            {
                std::string trimmed = TrimString(item);
                size_t pipePos = trimmed.find('|');
                if (pipePos != std::string::npos)
                {
                    try
                    {
                        uint32 entry = static_cast<uint32>(std::stoul(TrimString(trimmed.substr(0, pipePos))));
                        std::string text = TrimString(trimmed.substr(pipePos + 1));
                        if (entry > 0 && !text.empty())
                            EpicBossConfig::Yells[entry] = text;
                    }
                    catch (...) {}
                }
            }
        }

        // 6. Parse Weather
        {
            std::string str = sConfigMgr->GetOption<std::string>("EpicBosses.Weather", "");
            std::stringstream ss(str);
            std::string item;
            while (std::getline(ss, item, ','))
            {
                std::stringstream itemStream(TrimString(item));
                uint32 entry = 0, type = 0;
                float grade = 0.0f;
                if (itemStream >> entry >> type >> grade)
                    EpicBossConfig::Weathers[entry] = EpicBossWeatherData{ type, grade };
            }
        }

        // 7. Parse Custom Boss Spells & Animations
        {
            std::string str = sConfigMgr->GetOption<std::string>("EpicBosses.Spells", "");
            std::stringstream ss(str);
            std::string item;
            while (std::getline(ss, item, ','))
            {
                std::stringstream itemStream(TrimString(item));
                uint32 entry = 0, spellId = 0, intervalMs = 0, targetType = 0, emoteId = 0, triggeredInt = 1;
                float healthPct = 100.0f;
                if (itemStream >> entry >> spellId >> intervalMs >> healthPct >> targetType >> emoteId >> triggeredInt)
                {
                    SpellData data;
                    data.SpellID    = spellId;
                    data.IntervalMs = intervalMs;
                    data.HealthPct  = healthPct;
                    data.TargetType = targetType;
                    data.EmoteID    = emoteId;
                    data.Triggered  = (triggeredInt != 0);

                    EpicBossConfig::Spells[entry].push_back(data);
                }
            }
        }

        // 8. Parse Boss Aggro / Threat Reset
        {
            std::string str = sConfigMgr->GetOption<std::string>("EpicBosses.AggroReset", "");
            std::stringstream ss(str);
            std::string item;
            while (std::getline(ss, item, ','))
            {
                std::stringstream itemStream(TrimString(item));
                uint32 entry = 0, intervalMs = 0, switchRandomInt = 1, emoteId = 0;
                float healthPct = 100.0f;
                if (itemStream >> entry >> intervalMs >> healthPct >> switchRandomInt >> emoteId)
                {
                    AggroResetData data;
                    data.IntervalMs     = intervalMs;
                    data.HealthPct      = healthPct;
                    data.SwitchToRandom = (switchRandomInt != 0);
                    data.EmoteID        = emoteId;

                    EpicBossConfig::AggroResets[entry].push_back(data);
                }
            }
        }

        // 10. Parse Constant Appearance Overrides
        // Format: "CreatureID TargetModel [Scale] [WeaponMode] [MainHandID OffHandID RangedID], ..."
        {
            std::string str = sConfigMgr->GetOption<std::string>("EpicBosses.Appearance", "");
            std::stringstream ss(str);
            std::string item;
            while (std::getline(ss, item, ','))
            {
                std::stringstream itemStream(TrimString(item));
                uint32 entry = 0;
                std::string targetToken;
                if (itemStream >> entry >> targetToken)
                {
                    if (entry == 0 || targetToken.empty())
                        continue;

                    AppearanceData data;
                    try
                    {
                        if (targetToken[0] == 'e' || targetToken[0] == 'E')
                        {
                            data.IsCreatureEntry = true;
                            data.TargetID = static_cast<uint32>(std::stoul(targetToken.substr(1)));
                        }
                        else
                        {
                            data.IsCreatureEntry = false;
                            data.TargetID = static_cast<uint32>(std::stoul(targetToken));
                        }
                    }
                    catch (...)
                    {
                        continue;
                    }

                    float scale = 0.0f;
                    uint32 weaponModeInt = 0;
                    if (itemStream >> scale)
                    {
                        data.Scale = scale;
                        if (itemStream >> weaponModeInt)
                        {
                            data.WeaponMode = static_cast<uint8>(weaponModeInt <= 3 ? weaponModeInt : 0);
                            if (data.WeaponMode == 3)
                            {
                                itemStream >> data.CustomWeapons[0];
                                itemStream >> data.CustomWeapons[1];
                                itemStream >> data.CustomWeapons[2];
                            }
                        }
                    }

                    if (data.TargetID > 0 || data.Scale > 0.0f || data.WeaponMode > 0)
                        EpicBossConfig::Appearances[entry] = data;
                }
            }
        }

        // 11. Parse Creature Rename & Optional Title Overrides
        // Format: "CreatureID|NewName" or "CreatureID|NewName|NewTitle"
        {
            std::string str = sConfigMgr->GetOption<std::string>("EpicBosses.Rename", "");
            std::stringstream ss(str);
            std::string item;
            while (std::getline(ss, item, ','))
            {
                std::string trimmed = TrimString(item);
                size_t firstPipe = trimmed.find('|');
                if (firstPipe == std::string::npos)
                    continue;

                try
                {
                    uint32 entry = static_cast<uint32>(std::stoul(TrimString(trimmed.substr(0, firstPipe))));
                    if (entry == 0)
                        continue;

                    std::string rest = trimmed.substr(firstPipe + 1);
                    size_t secondPipe = rest.find('|');

                    RenameData data;
                    if (secondPipe != std::string::npos)
                    {
                        data.Name = TrimString(rest.substr(0, secondPipe));
                        data.SubName = TrimString(rest.substr(secondPipe + 1));
                        data.HasCustomSubName = true;
                    }
                    else
                    {
                        data.Name = TrimString(rest);
                        data.HasCustomSubName = false;
                    }

                    if (!data.Name.empty() || data.HasCustomSubName)
                        EpicBossConfig::Renames[entry] = data;
                }
                catch (...) {}
            }
        }

        // 12. Parse Creature Classification / Type Overrides (CreatureType.dbc 1..13)
        // Format: "CreatureID TypeID, ..."
        {
            std::string str = sConfigMgr->GetOption<std::string>("EpicBosses.CreatureType", "");
            std::stringstream ss(str);
            std::string item;
            while (std::getline(ss, item, ','))
            {
                std::stringstream itemStream(TrimString(item));
                uint32 entry = 0, typeId = 0;
                if (itemStream >> entry >> typeId)
                {
                    if (entry > 0 && typeId >= 1 && typeId <= 13)
                        EpicBossConfig::CreatureTypes[entry] = typeId;
                }
            }
        }

        // 13. Parse Native AI Block List (Blocks native spells, abilities, yells, and scripted texts)
        EpicBossConfig::BlockNativeAICreatures = ParseUInt32Set(
            sConfigMgr->GetOption<std::string>("EpicBosses.BlockNativeAI", ""));

        modEnabled   = EpicBossConfig::Enable;
        appCount     = EpicBossConfig::Appearances.size();
        renCount     = EpicBossConfig::Renames.size();
        typeCount    = EpicBossConfig::CreatureTypes.size();
        blockAICount = EpicBossConfig::BlockNativeAICreatures.size();
    }

    if (reload)
        ApplyOrRevertRAMCreatureTemplateOverrides();

    EpicBossConfig::ConfigRevision.fetch_add(1, std::memory_order_release);

    LOG_INFO("module", "[EpicBosses] Config loaded (reload={}): Enable={}, Appearances={}, Renames={}, CreatureTypes={}, BlockNativeAI={}",
        reload, modEnabled, appCount, renCount, typeCount, blockAICount);
}

void Epic_Bosses_WorldScript::OnStartup()
{
    EpicBossConfig::WorldStarted.store(true, std::memory_order_release);
    ApplyOrRevertRAMCreatureTemplateOverrides();
}

//--------------------------------------------------------------------------------------------------
// CreatureScript: Spawn & Despawn Hooks
//--------------------------------------------------------------------------------------------------
void Epic_Bosses_CreatureScript::OnCreatureAddWorld(Creature* creature)
{
    if (!creature)
        return;

    ApplyOrUpdateVanillaBossImmunities(creature, true);
    ApplyOrRevertCreatureRPState(creature, false);

    // Re-check once 200ms after spawn in case LoadCreaturesAddon(), InitializeAI(), or Reset()
    // applies an innate elemental immunity right after AddToWorld.
    if (!creature->IsCritter() && !creature->IsPet() && !creature->IsGuardian() && !IsPlayerOwnedOrControlled(creature))
    {
        if (CreatureTemplate const* cInfo = creature->GetCreatureTemplate())
        {
            if ((cInfo->expansion == 0 || cInfo->expansion == 1) && !IsFriendlyOrCityNPC(creature, cInfo))
            {
                bool shouldRecheck = false;
                {
                    std::shared_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
                    if (EpicBossConfig::Enable && EpicBossConfig::ImmunitiesEnable)
                    {
                        shouldRecheck = (cInfo->expansion == 0 && EpicBossConfig::VanillaRemoveElementalImmunities) ||
                                        (cInfo->expansion == 1 && EpicBossConfig::TBCRemoveElementalImmunities);
                    }
                }

                if (shouldRecheck)
                {
                    bool isSummonedAdd = creature->IsSummon();
                    creature->m_Events.AddEvent(new EpicBossCallbackEvent(
                        [creature, isSummonedAdd]()
                        {
                            if (!creature || !creature->IsInWorld() || !creature->IsAlive())
                                return;

                            // For regular spawns, only strip if still out of combat; for boss-summoned adds, allow initial spawn strip
                            if (isSummonedAdd || !creature->IsInCombat())
                                ApplyOrUpdateVanillaBossImmunities(creature, true);
                        }
                    ), creature->m_Events.CalculateTime(200));
                }
            }
        }
    }

    uint32 spawnAuraSpellId = 0;
    {
        std::shared_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        if (!EpicBossConfig::Enable)
            return;

        if (EpicBossConfig::AurasEnable)
        {
            auto it = FindBossEntry(EpicBossConfig::Auras, creature);
            if (it != EpicBossConfig::Auras.end())
                spawnAuraSpellId = it->second;
        }
    }

    if (spawnAuraSpellId != 0 && !creature->HasAura(spawnAuraSpellId))
        creature->CastSpell(creature, spawnAuraSpellId, true);

    AttachConfiguredCombatEvents(creature);
}

void Epic_Bosses_CreatureScript::OnCreatureRemoveWorld(Creature* creature)
{
    if (!creature)
        return;

    uint64 guid = creature->GetGUID().GetRawValue();
    {
        std::unique_lock<std::shared_mutex> lock(EpicBossConfig::ImmunityCacheMutex);
        EpicBossConfig::ImmunityCache.erase(guid);
        EpicBossConfig::ActiveEventCreatures.erase(guid);
    }
    {
        std::unique_lock<std::shared_mutex> lock(EpicBossConfig::RPStateMutex);
        EpicBossConfig::RPStateCache.erase(guid);
        EpicBossConfig::ActiveSyncCreatures.erase(guid);
    }
}

//--------------------------------------------------------------------------------------------------
// UnitScript: Combat Engagement Hooks
//--------------------------------------------------------------------------------------------------
void Epic_Bosses_UnitScript::OnUnitEnterCombat(Unit* unit, Unit* /*victim*/)
{
    if (!unit)
        return;

    Creature* creature = unit->ToCreature();
    if (!creature)
        return;

    ApplyOrUpdateVanillaBossImmunities(creature, false);
    ApplyOrRevertCreatureRPState(creature, false);
    AttachConfiguredCombatEvents(creature);

    uint32 auraSpellId = 0;
    uint32 soundId = 0;
    std::string yellText;
    bool hasShake = false;
    uint32 shakeId = 0;
    bool hasWeather = false;
    EpicBossWeatherData weatherData{};

    {
        std::shared_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        if (!EpicBossConfig::Enable)
            return;

        if (EpicBossConfig::AurasEnable)
        {
            auto itAura = FindBossEntry(EpicBossConfig::Auras, creature);
            if (itAura != EpicBossConfig::Auras.end())
                auraSpellId = itAura->second;
        }

        if (EpicBossConfig::SoundsEnable)
        {
            auto it = FindBossEntry(EpicBossConfig::Sounds, creature);
            if (it != EpicBossConfig::Sounds.end())
                soundId = it->second;
        }

        if (EpicBossConfig::YellsEnable)
        {
            auto it = FindBossEntry(EpicBossConfig::Yells, creature);
            if (it != EpicBossConfig::Yells.end())
                yellText = it->second;
        }

        if (EpicBossConfig::CameraShakeEnable)
        {
            auto itShake = FindBossEntry(EpicBossConfig::CameraShakes, creature);
            if (itShake != EpicBossConfig::CameraShakes.end())
            {
                hasShake = true;
                shakeId = itShake->second;
            }
        }

        if (EpicBossConfig::WeatherEnable)
        {
            auto itWeather = FindBossEntry(EpicBossConfig::Weathers, creature);
            if (itWeather != EpicBossConfig::Weathers.end())
            {
                hasWeather = true;
                weatherData = itWeather->second;
            }
        }
    }

    if (auraSpellId != 0 && !creature->HasAura(auraSpellId))
        creature->CastSpell(creature, auraSpellId, true);

    if (soundId != 0)
        creature->PlayDirectSound(soundId);

    if (!yellText.empty())
        creature->Yell(yellText, LANG_UNIVERSAL);

    if (hasShake || hasWeather)
    {
        if (Map* map = creature->GetMap())
        {
            auto const& players = map->GetPlayers();
            for (auto itr = players.begin(); itr != players.end(); ++itr)
            {
                Player* player = itr->GetSource();
                if (!player || !player->GetSession() || !creature->IsWithinDistInMap(player, 100.0f))
                    continue;

                if (hasShake)
                {
                    WorldPacket data(SMSG_CAMERA_SHAKE, 8);
                    data << uint32(shakeId);
                    data << uint32(0);
                    player->GetSession()->SendPacket(&data);
                }

                if (hasWeather)
                {
                    WorldPacket data(SMSG_WEATHER, 9);
                    data << uint32(weatherData.Type);
                    data << float(weatherData.Grade);
                    data << uint8(0);
                    player->GetSession()->SendPacket(&data);
                }
            }
        }
    }
}

//--------------------------------------------------------------------------------------------------
// PlayerScript: Client Query Cache & Live .reload config Synchronization
//--------------------------------------------------------------------------------------------------
void Epic_Bosses_PlayerScript::OnPlayerLogin(Player* player)
{
    if (!player)
        return;

    {
        std::lock_guard<std::mutex> lock(EpicBossConfig::QuerySyncMutex);
        EpicBossConfig::PlayerSentQueryRevision.erase(player->GetGUID().GetRawValue());
    }

    // Passing 0 triggers an initial sync 1s after login, then automatically reacts to every .reload config
    player->m_Events.AddEvent(new EpicBossPlayerConfigSyncEvent(player, 0), player->m_Events.CalculateTime(1000));
}

void Epic_Bosses_PlayerScript::OnPlayerMapChanged(Player* player)
{
    if (!player)
        return;

    {
        std::lock_guard<std::mutex> lock(EpicBossConfig::QuerySyncMutex);
        EpicBossConfig::PlayerSentQueryRevision.erase(player->GetGUID().GetRawValue());
    }

    player->m_Events.AddEvent(new EpicBossCallbackEvent(
        [player]()
        {
            if (player && player->IsInWorld())
                SyncAllActiveQueriesToPlayer(player);
        }
    ), player->m_Events.CalculateTime(1000));
}

void AddSC_mod_epic_bosses()
{
    new Epic_Bosses_WorldScript();
    new Epic_Bosses_CreatureScript();
    new Epic_Bosses_UnitScript();
    new Epic_Bosses_PlayerScript();
}
