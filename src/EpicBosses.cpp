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
#include "Cell.h"
#include "CellImpl.h"
#include "WorldPacket.h"
#include "WorldSession.h"
#include "ObjectMgr.h"
#include "ObjectAccessor.h"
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
#include <cctype>
#include <ctime>
#include <chrono>
#include <iomanip>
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

    // Atmosphere FX: WeatherVibe-inspired Smooth Weather & Dual-Layer Camera Shake
    uint32 WeatherFadeInSec    = 6;    // 0..30s smooth stepped ramp-in
    uint32 WeatherFadeOutSec   = 8;    // 0..30s smooth stepped fade-out on death/evade/despawn
    uint32 WeatherSteps        = 5;    // 1..12 transition steps
    uint32 WeatherIntensityPct = 100;  // 20..150% grade scale (clamped 0.0001..0.9999)
    uint32 WeatherRadius       = 120;  // 40..250 yd player radius

    uint32 ShakeIntensityPct   = 100;  // 10..300% amplitude scale
    uint32 ShakeDurationMs     = 1200; // 300..5000 ms shake duration
    uint32 ShakePulses         = 2;    // 1..5 native SMSG_CAMERA_SHAKE pulses (350ms spacing)
    uint32 ShakeEvents         = 3;    // Bitmask: 1=Aggro, 2=Transmog/Phase, 4=Death
    bool   ShakeAllBosses      = false;// Auto-apply epic shake on all Dungeon/Raid/World bosses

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
        uint32 AppliedAuraSpellId = 0;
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

    //==============================================================================================
    // Dungeon & Raid Affixes + Companion Addon Sync (Prefix "EBS", Zero Packets to Playerbots)
    //==============================================================================================

    enum EpicAffixBit : uint8
    {
        AFFIX_NONE       = 0,
        AFFIX_FORTIFIED  = 1 << 0, // 1
        AFFIX_TYRANNICAL = 1 << 1, // 2
        AFFIX_RAGING     = 1 << 2, // 4
        AFFIX_BOLSTERING = 1 << 3, // 8
        AFFIX_VAMPIRIC   = 1 << 4, // 16
        AFFIX_NECROTIC   = 1 << 5, // 32
        AFFIX_SANGUINE   = 1 << 6, // 64
        AFFIX_VOLCANIC   = 1 << 7  // 128
    };

    struct NecroticState
    {
        uint8 Stacks = 0;
        uint64 ExpireMs = 0;
    };

    constexpr char const* ADDON_PREFIX = "EBS";
    bool AddonSync = true;
    std::mutex AddonMutex;
    std::unordered_map<uint64, ObjectGuid> AddonSubscribers;

    // Affixes configuration (protected by ConfigMutex)
    bool AffixesEnable = false;
    bool AffixAffectDungeons = true;
    bool AffixAffectRaids = true;
    bool AffixAffectOverworld = false;
    uint32 AffixRotationMode = 1; // 0 = Fixed, 1 = Per-Instance, 2 = Daily, 3 = Weekly
    uint32 AffixCount = 2;
    bool AffixAnnounceOnEnter = true;
    uint8 AffixPoolMask = 0xFF;
    uint8 AffixFixedMask = AFFIX_FORTIFIED | AFFIX_RAGING;
    std::set<uint32> AffixExcludedMaps;

    // Affix tuning values (protected by ConfigMutex)
    uint32 AffixFortifiedDmgPct = 20;
    uint32 AffixFortifiedRedPct = 15;
    uint32 AffixTyrannicalDmgPct = 20;
    uint32 AffixTyrannicalRedPct = 20;
    uint32 AffixRagingHpPct = 30;
    uint32 AffixRagingDmgPct = 35;
    uint32 AffixBolsteringRadius = 30;
    uint32 AffixBolsteringDmgPct = 12;
    uint32 AffixBolsteringRedPct = 8;
    uint32 AffixBolsteringMaxStacks = 5;
    uint32 AffixVampiricHealPct = 25;
    uint32 AffixVampiricCapPct = 5;
    uint32 AffixNecroticPctPerStack = 3;
    uint32 AffixNecroticMaxStacks = 15;
    uint32 AffixNecroticDurationSec = 8;
    uint32 AffixSanguineRadius = 10;
    uint32 AffixSanguineHealPct = 10;
    uint32 AffixSanguineDmgPct = 6;
    uint32 AffixVolcanicIntervalSec = 10;
    uint32 AffixVolcanicDmgPct = 10;

    // Affix runtime state (leaf lock, NEVER nested with ConfigMutex)
    std::mutex AffixRuntimeMutex;
    std::unordered_map<uint32, uint8> InstanceAffixOverrides;
    std::unordered_map<uint32, uint8> InstanceAffixRolled;
    std::unordered_map<uint32, uint64> InstanceVolcanicNextMs;
    std::unordered_map<uint64, uint8> CreatureBolsteringStacks;
    std::unordered_set<uint64> CreatureRagingAnnounced;
    std::unordered_map<uint64, NecroticState> PlayerNecroticStates;

    struct PlayerWeatherState
    {
        bool Active = false;
        bool FadingOut = false;
        uint32 Generation = 0;
        uint32 RawType = 0;
        float CurrentGrade = 0.0f;
        float TargetGrade = 0.0f;
        uint32 StepIndex = 0;
        uint32 TotalSteps = 5;
        uint32 StepIntervalMs = 1200;
        uint64 SourceBossGuid = 0;
    };

    std::unordered_map<uint64, PlayerWeatherState> PlayerWeatherStates;
    std::unordered_set<uint64> ActiveWeatherBosses;
}

// Forward declarations for Atmosphere FX, Level-Scaled Auras & Bot Filtering
static bool IsLikelyBotPlayer(Player const* player);
static bool IsCreatureBossForEpicBosses(Creature const* creature, CreatureTemplate const* cInfo);
static uint32 ResolveLevelScaledSpellId(uint32 spellId, uint8 level);
static void StartPlayerWeatherFadeIn(Player* player, uint32 rawType, float rawGrade, uint64 sourceBossGuid);
static void StartPlayerWeatherFadeOut(Player* player, uint64 sourceBossGuid = 0);
static void FadeOutBossWeatherForNearby(Map* map, uint64 bossGuid);
static void TriggerPlayerCameraShake(Player* player, uint32 rawShakeId, uint8 eventBit, float eventMult = 1.0f);
static void TriggerBossCameraShakeForNearby(Creature* source, Map* map, uint32 rawShakeId, bool isBoss, uint8 eventBit, float eventMult = 1.0f);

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
    if (!player || !player->IsInWorld() || IsLikelyBotPlayer(player))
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
    uint32 desiredAuraSpell = 0u;

    {
        std::shared_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        modEnable = EpicBossConfig::Enable;

        if (modEnable)
        {
            if (EpicBossConfig::AurasEnable)
            {
                auto itAura = FindBossEntry(EpicBossConfig::Auras, creature);
                if (itAura != EpicBossConfig::Auras.end() && itAura->second > 0u)
                    desiredAuraSpell = ResolveLevelScaledSpellId(itAura->second, creature->GetLevel());
            }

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

    bool needsAnyModification = hasAppearance || hasRename || hasCreatureType || shouldBlockAI || (desiredAuraSpell > 0u);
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

    // 7. Cosmetic Aura Live Apply / Revert
    if (desiredAuraSpell > 0u)
    {
        if (state.AppliedAuraSpellId > 0u && state.AppliedAuraSpellId != desiredAuraSpell)
            creature->RemoveAurasDueToSpell(state.AppliedAuraSpellId);
        if (!creature->HasAura(desiredAuraSpell))
            creature->CastSpell(creature, desiredAuraSpell, true);
        if (state.AppliedAuraSpellId != desiredAuraSpell)
        {
            state.AppliedAuraSpellId = desiredAuraSpell;
            stateChanged = true;
        }
    }
    else if (state.AppliedAuraSpellId > 0u)
    {
        creature->RemoveAurasDueToSpell(state.AppliedAuraSpellId);
        state.AppliedAuraSpellId = 0u;
        stateChanged = true;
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
            state.AppliedAuraSpellId > 0u ||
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
                    uint32 shakeId = 0u;
                    {
                        std::shared_lock<std::shared_mutex> cfgLock(EpicBossConfig::ConfigMutex);
                        auto itS = FindBossEntry(EpicBossConfig::CameraShakes, _creature);
                        if (itS != EpicBossConfig::CameraShakes.end())
                            shakeId = itS->second;
                    }
                    bool isBoss = IsCreatureBossForEpicBosses(_creature, _creature->GetCreatureTemplate());
                    TriggerBossCameraShakeForNearby(_creature, _creature->FindMap(), shakeId, isBoss, 2u, 1.15f);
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

                uint32 resolvedSpellId = ResolveLevelScaledSpellId(spell.SpellID, _creature->GetLevel());
                SpellInfo const* spellInfo = sSpellMgr->GetSpellInfo(resolvedSpellId);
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

                SpellCastResult castResult = _creature->CastSpell(target, resolvedSpellId, spell.Triggered);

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

//==================================================================================================
// Dungeon & Raid Affixes Engine + Companion Addon Sync (Prefix "EBS", Zero Bot Packets)
//==================================================================================================

static uint64 GetSteadyNowMs()
{
    return static_cast<uint64>(
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count());
}

static std::string ToLowerCopy(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

template <typename T, typename = void>
struct HasSessionIsHeadless : std::false_type {};
template <typename T>
struct HasSessionIsHeadless<T, std::void_t<decltype(std::declval<T*>()->IsHeadless())>> : std::true_type {};

template <typename T, typename = void>
struct HasSessionIsBot : std::false_type {};
template <typename T>
struct HasSessionIsBot<T, std::void_t<decltype(std::declval<T*>()->IsBot())>> : std::true_type {};

template <typename SessionT>
static bool IsBotSessionSafe(SessionT* session)
{
    if constexpr (HasSessionIsHeadless<SessionT>::value)
        if (session->IsHeadless())
            return true;
    if constexpr (HasSessionIsBot<SessionT>::value)
        if (session->IsBot())
            return true;
    return false;
}

static bool IsLikelyBotPlayer(Player const* player)
{
    if (!player)
        return true;
    WorldSession* session = const_cast<WorldSession*>(player->GetSession());
    if (!session)
        return true;
    if (IsBotSessionSafe(session))
        return true;
    std::string const& addr = session->GetRemoteAddress();
    if (addr.empty() || addr == "0.0.0.0" || addr == "<none>" || addr == "none" || addr == "<bot>" || addr == "Bot")
        return true;
    return false;
}

static uint32 ResolveLevelScaledSpellId(uint32 spellId, uint8 level)
{
    if (spellId == 467u)
    {
        if (level >= 74u) return 53307u;
        if (level >= 64u) return 26992u;
        if (level >= 54u) return 9910u;
        if (level >= 44u) return 9756u;
        if (level >= 34u) return 8914u;
        if (level >= 24u) return 1075u;
        if (level >= 14u) return 782u;
        return 467u;
    }
    if (spellId == 324u)
    {
        if (level >= 80u) return 49281u;
        if (level >= 75u) return 49280u;
        if (level >= 70u) return 25472u;
        if (level >= 63u) return 25469u;
        if (level >= 56u) return 10432u;
        if (level >= 48u) return 10431u;
        if (level >= 40u) return 8134u;
        if (level >= 32u) return 945u;
        if (level >= 24u) return 905u;
        if (level >= 16u) return 325u;
        return 324u;
    }
    return spellId;
}

static void GetMapEnv(Map const* map, bool& isDungeon, bool& isRaid, bool& isBattleground)
{
    isDungeon = false;
    isRaid = false;
    isBattleground = false;
    if (!map)
        return;

    if (map->IsBattlegroundOrArena())
    {
        isBattleground = true;
        return;
    }

    uint32 mapId = map->GetId();
    isRaid = map->IsRaid() && (mapId != 229);
    isDungeon = !isRaid && (map->IsDungeon() || mapId == 229);
}

static uint8 ParseAffixNameToBit(std::string const& token)
{
    std::string k = ToLowerCopy(TrimString(token));
    if (k == "fortified" || k == "fort" || k == "1")   return EpicBossConfig::AFFIX_FORTIFIED;
    if (k == "tyrannical" || k == "tyr" || k == "2")   return EpicBossConfig::AFFIX_TYRANNICAL;
    if (k == "raging" || k == "rage" || k == "3")      return EpicBossConfig::AFFIX_RAGING;
    if (k == "bolstering" || k == "bolst" || k == "4") return EpicBossConfig::AFFIX_BOLSTERING;
    if (k == "vampiric" || k == "vamp" || k == "5")    return EpicBossConfig::AFFIX_VAMPIRIC;
    if (k == "necrotic" || k == "necr" || k == "6")    return EpicBossConfig::AFFIX_NECROTIC;
    if (k == "sanguine" || k == "sang" || k == "7")    return EpicBossConfig::AFFIX_SANGUINE;
    if (k == "volcanic" || k == "volc" || k == "8")    return EpicBossConfig::AFFIX_VOLCANIC;
    return EpicBossConfig::AFFIX_NONE;
}

static uint8 ParseAffixListToMask(std::string const& str)
{
    std::string low = ToLowerCopy(TrimString(str));
    if (low.empty() || low == "none" || low == "off" || low == "0")
        return EpicBossConfig::AFFIX_NONE;
    if (low == "all")
        return 0xFF;

    uint8 mask = 0;
    std::stringstream ss(str);
    std::string item;
    while (std::getline(ss, item, ','))
    {
        std::stringstream ss2(item);
        std::string sub;
        while (ss2 >> sub)
            mask |= ParseAffixNameToBit(sub);
    }
    return mask;
}

static std::string FormatAffixMaskNames(uint8 mask)
{
    if (mask == 0)
        return "None";

    static const std::pair<uint8, char const*> names[] = {
        { EpicBossConfig::AFFIX_FORTIFIED,  "Fortified"  },
        { EpicBossConfig::AFFIX_TYRANNICAL, "Tyrannical" },
        { EpicBossConfig::AFFIX_RAGING,     "Raging"     },
        { EpicBossConfig::AFFIX_BOLSTERING, "Bolstering" },
        { EpicBossConfig::AFFIX_VAMPIRIC,   "Vampiric"   },
        { EpicBossConfig::AFFIX_NECROTIC,   "Necrotic"   },
        { EpicBossConfig::AFFIX_SANGUINE,   "Sanguine"   },
        { EpicBossConfig::AFFIX_VOLCANIC,   "Volcanic"   },
    };

    std::string out;
    for (auto const& kv : names)
    {
        if ((mask & kv.first) != 0)
        {
            if (!out.empty()) out += ", ";
            out += kv.second;
        }
    }
    return out.empty() ? "None" : out;
}

static uint8 RollAffixesFromPool(uint8 poolMask, uint32 count, uint64 seed)
{
    if (poolMask == 0 || count == 0)
        return 0;

    std::vector<uint8> bits;
    for (uint8 i = 0; i < 8; ++i)
    {
        uint8 b = static_cast<uint8>(1u << i);
        if ((poolMask & b) != 0)
            bits.push_back(b);
    }

    if (bits.empty())
        return 0;

    auto nextRand = [&](uint32 maxExcl) -> uint32
    {
        if (maxExcl <= 1) return 0;
        if (seed == 0)
            return urand(0, maxExcl - 1);
        seed ^= seed >> 12;
        seed ^= seed << 25;
        seed ^= seed >> 27;
        uint64 r = seed * 2685821657736338717ULL;
        return static_cast<uint32>(r % maxExcl);
    };

    for (size_t i = bits.size(); i > 1; --i)
    {
        size_t j = nextRand(static_cast<uint32>(i));
        std::swap(bits[i - 1], bits[j]);
    }

    uint8 result = 0;
    uint32 picked = 0;
    for (uint8 b : bits)
    {
        if (picked >= count)
            break;
        if (b == EpicBossConfig::AFFIX_FORTIFIED && (result & EpicBossConfig::AFFIX_TYRANNICAL) != 0)
            continue;
        if (b == EpicBossConfig::AFFIX_TYRANNICAL && (result & EpicBossConfig::AFFIX_FORTIFIED) != 0)
            continue;
        result |= b;
        ++picked;
    }

    if (picked < count)
    {
        for (uint8 b : bits)
        {
            if (picked >= count) break;
            if ((result & b) == 0) { result |= b; ++picked; }
        }
    }

    return result;
}

static uint8 ResolveMapAffixMask(
    Map const* map,
    bool& outActiveHere,
    bool& outIsExcluded,
    bool& outIsCustomOverride,
    std::string& outSourceLabel)
{
    outActiveHere = false;
    outIsExcluded = false;
    outIsCustomOverride = false;
    outSourceLabel = "None";

    if (!map)
        return 0;

    bool isDun = false, isRaid = false, isBG = false;
    GetMapEnv(map, isDun, isRaid, isBG);
    if (isBG)
        return 0;

    uint32 mapId = map->GetId();
    uint32 instId = map->GetInstanceId();

    bool modOn = false, afxOn = false, affDun = true, affRaid = true, affOW = false;
    uint32 rotMode = 1, afxCount = 2;
    uint8 poolMask = 0xFF, fixedMask = 0;

    {
        std::shared_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        modOn         = EpicBossConfig::Enable;
        afxOn         = EpicBossConfig::AffixesEnable;
        affDun        = EpicBossConfig::AffixAffectDungeons;
        affRaid       = EpicBossConfig::AffixAffectRaids;
        affOW         = EpicBossConfig::AffixAffectOverworld;
        rotMode       = EpicBossConfig::AffixRotationMode;
        afxCount      = EpicBossConfig::AffixCount;
        poolMask      = EpicBossConfig::AffixPoolMask;
        fixedMask     = EpicBossConfig::AffixFixedMask;
        outIsExcluded = (EpicBossConfig::AffixExcludedMaps.count(mapId) > 0);
    }

    if (!modOn || !afxOn || outIsExcluded)
        return 0;

    bool isOW = !isDun && !isRaid;
    if ((isDun && !affDun) || (isRaid && !affRaid) || (isOW && !affOW))
        return 0;

    outActiveHere = true;

    {
        std::lock_guard<std::mutex> lock(EpicBossConfig::AffixRuntimeMutex);
        auto itOv = EpicBossConfig::InstanceAffixOverrides.find(instId);
        if (itOv != EpicBossConfig::InstanceAffixOverrides.end())
        {
            outIsCustomOverride = true;
            outSourceLabel = "Custom";
            return itOv->second;
        }
    }

    if (rotMode == 0)
    {
        outSourceLabel = "Fixed";
        return fixedMask;
    }
    if (rotMode == 2)
    {
        uint64 daySeed = static_cast<uint64>(std::time(nullptr) / 86400) * 0x9E3779B97F4A7C15ULL + 1337ULL;
        outSourceLabel = "Daily";
        return RollAffixesFromPool(poolMask, afxCount, daySeed);
    }
    if (rotMode == 3)
    {
        uint64 weekSeed = static_cast<uint64>(std::time(nullptr) / 604800) * 0xBF58476D1CE4E5B9ULL + 7331ULL;
        outSourceLabel = "Weekly";
        return RollAffixesFromPool(poolMask, afxCount, weekSeed);
    }

    if (instId == 0)
    {
        if (fixedMask != 0)
        {
            outSourceLabel = "Fixed";
            return fixedMask;
        }
        uint64 daySeed = static_cast<uint64>(std::time(nullptr) / 86400) * 0x9E3779B97F4A7C15ULL + 1337ULL;
        outSourceLabel = "Daily";
        return RollAffixesFromPool(poolMask, afxCount, daySeed);
    }

    outSourceLabel = "Per-Instance";
    std::lock_guard<std::mutex> lock(EpicBossConfig::AffixRuntimeMutex);
    auto itRolled = EpicBossConfig::InstanceAffixRolled.find(instId);
    if (itRolled != EpicBossConfig::InstanceAffixRolled.end())
        return itRolled->second;

    if (EpicBossConfig::InstanceAffixRolled.size() > 2000)
        EpicBossConfig::InstanceAffixRolled.clear();

    uint8 rolled = RollAffixesFromPool(poolMask, afxCount, 0);
    EpicBossConfig::InstanceAffixRolled[instId] = rolled;
    return rolled;
}

static bool IsCreatureBossForEpicBosses(Creature const* creature, CreatureTemplate const* cInfo)
{
    if (!creature || !cInfo)
        return false;

    uint32 masterEntry = creature->GetEntry();
    uint32 tplEntry = cInfo->Entry;
    bool isForced = false;
    {
        std::shared_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        isForced = (EpicBossConfig::ForceBossCreatures.count(masterEntry) > 0) ||
                   (EpicBossConfig::ForceBossCreatures.count(tplEntry) > 0);
    }

    return isForced ||
           creature->IsDungeonBoss() ||
           ((cInfo->type_flags & 0x00000004) != 0) ||
           (cInfo->rank == 2) ||
           (cInfo->rank == 3) ||
           creature->isWorldBoss();
}

static bool IsAffixEligibleCreature(Creature const* creature, CreatureTemplate const* cInfo)
{
    if (!creature || !cInfo || !creature->IsInWorld() || creature->IsCritter())
        return false;
    if (creature->IsTrigger() || ((cInfo->flags_extra & 0x00000080) != 0))
        return false;
    if (creature->IsPet() || creature->IsGuardian() || IsPlayerOwnedOrControlled(creature))
        return false;
    if (IsFriendlyOrCityNPC(creature, cInfo))
        return false;
    return true;
}

static bool IsAddonSubscriber(Player const* player)
{
    if (!player)
        return false;
    std::lock_guard<std::mutex> lock(EpicBossConfig::AddonMutex);
    return EpicBossConfig::AddonSubscribers.count(player->GetGUID().GetRawValue()) > 0;
}

static void SendAddonPacket(Player* player, std::string const& payload)
{
    if (!player || !player->IsInWorld() || !player->GetSession() || IsLikelyBotPlayer(player))
        return;

    std::string fullMsg = std::string(EpicBossConfig::ADDON_PREFIX) + "\t" + payload;
    WorldPacket data(SMSG_MESSAGECHAT, 32 + fullMsg.size());
    data << uint8(CHAT_MSG_WHISPER);
    data << int32(LANG_ADDON);
    data << player->GetGUID();
    data << uint32(0);
    data << player->GetGUID();
    data << uint32(fullMsg.size() + 1);
    data << fullMsg;
    data << uint8(0);
    player->SendDirectMessage(&data);
}

static void SendAddonEventToast(Player* player, std::string const& title, std::string const& body)
{
    if (!player || !IsAddonSubscriber(player))
        return;
    bool syncOn = true;
    {
        std::shared_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        syncOn = EpicBossConfig::AddonSync;
    }
    if (!syncOn)
        return;
    SendAddonPacket(player, "EVENT|" + title + "|" + body);
}

static void SendAddonStateSync(Player* player)
{
    if (!player || !IsAddonSubscriber(player))
        return;

    std::ostringstream ossState, ossAfxCfg, ossAfxVal, ossFxCfg;
    bool isAdmin = player->GetSession() && player->GetSession()->GetSecurity() >= SEC_ADMINISTRATOR;

    {
        std::shared_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        if (!EpicBossConfig::AddonSync)
            return;

        ossState << "STATE|"
            << (EpicBossConfig::Enable ? 1 : 0) << "|"
            << (EpicBossConfig::AurasEnable ? 1 : 0) << "|"
            << (EpicBossConfig::SoundsEnable ? 1 : 0) << "|"
            << (EpicBossConfig::CameraShakeEnable ? 1 : 0) << "|"
            << (EpicBossConfig::TransmogEnable ? 1 : 0) << "|"
            << (EpicBossConfig::YellsEnable ? 1 : 0) << "|"
            << (EpicBossConfig::WeatherEnable ? 1 : 0) << "|"
            << (EpicBossConfig::SpellsEnable ? 1 : 0) << "|"
            << (EpicBossConfig::AggroResetEnable ? 1 : 0) << "|"
            << (EpicBossConfig::AppearanceEnable ? 1 : 0) << "|"
            << (EpicBossConfig::RenameEnable ? 1 : 0) << "|"
            << (EpicBossConfig::CreatureTypeEnable ? 1 : 0) << "|"
            << (EpicBossConfig::BlockNativeAIEnable ? 1 : 0) << "|"
            << (EpicBossConfig::ImmunitiesEnable ? 1 : 0) << "|"
            << (EpicBossConfig::VanillaBossStunImmunity ? 1 : 0) << "|"
            << (EpicBossConfig::VanillaBossSilenceInterruptImmunity ? 1 : 0) << "|"
            << (EpicBossConfig::VanillaBossCrowdControlImmunity ? 1 : 0) << "|"
            << (EpicBossConfig::VanillaBossMovementImmunity ? 1 : 0) << "|"
            << (EpicBossConfig::VanillaBossDisarmImmunity ? 1 : 0) << "|"
            << (EpicBossConfig::VanillaRemoveElementalImmunities ? 1 : 0) << "|"
            << (EpicBossConfig::VanillaRemoveElementalImmunitiesAffectNonBosses ? 1 : 0) << "|"
            << EpicBossConfig::VanillaElementalImmunitySchoolMask << "|"
            << (EpicBossConfig::TBCRemoveElementalImmunities ? 1 : 0) << "|"
            << (EpicBossConfig::TBCRemoveElementalImmunitiesAffectNonBosses ? 1 : 0) << "|"
            << EpicBossConfig::TBCElementalImmunitySchoolMask << "|"
            << (isAdmin ? 1 : 0);

        ossAfxCfg << "AFXCFG|"
            << (EpicBossConfig::AffixesEnable ? 1 : 0) << "|"
            << (EpicBossConfig::AffixAffectDungeons ? 1 : 0) << "|"
            << (EpicBossConfig::AffixAffectRaids ? 1 : 0) << "|"
            << (EpicBossConfig::AffixAffectOverworld ? 1 : 0) << "|"
            << EpicBossConfig::AffixRotationMode << "|"
            << EpicBossConfig::AffixCount << "|"
            << (EpicBossConfig::AffixAnnounceOnEnter ? 1 : 0) << "|"
            << static_cast<uint32>(EpicBossConfig::AffixPoolMask) << "|"
            << static_cast<uint32>(EpicBossConfig::AffixFixedMask);

        ossAfxVal << "AFXVAL|"
            << EpicBossConfig::AffixFortifiedDmgPct << "|" << EpicBossConfig::AffixFortifiedRedPct << "|"
            << EpicBossConfig::AffixTyrannicalDmgPct << "|" << EpicBossConfig::AffixTyrannicalRedPct << "|"
            << EpicBossConfig::AffixRagingHpPct << "|" << EpicBossConfig::AffixRagingDmgPct << "|"
            << EpicBossConfig::AffixBolsteringRadius << "|" << EpicBossConfig::AffixBolsteringDmgPct << "|"
            << EpicBossConfig::AffixBolsteringRedPct << "|" << EpicBossConfig::AffixBolsteringMaxStacks << "|"
            << EpicBossConfig::AffixVampiricHealPct << "|" << EpicBossConfig::AffixVampiricCapPct << "|"
            << EpicBossConfig::AffixNecroticPctPerStack << "|" << EpicBossConfig::AffixNecroticMaxStacks << "|"
            << EpicBossConfig::AffixNecroticDurationSec << "|"
            << EpicBossConfig::AffixSanguineRadius << "|" << EpicBossConfig::AffixSanguineHealPct << "|"
            << EpicBossConfig::AffixSanguineDmgPct << "|"
            << EpicBossConfig::AffixVolcanicIntervalSec << "|" << EpicBossConfig::AffixVolcanicDmgPct;

        ossFxCfg << "FXCFG|"
            << (EpicBossConfig::WeatherEnable ? 1 : 0) << "|"
            << EpicBossConfig::WeatherFadeInSec << "|"
            << EpicBossConfig::WeatherFadeOutSec << "|"
            << EpicBossConfig::WeatherSteps << "|"
            << EpicBossConfig::WeatherIntensityPct << "|"
            << EpicBossConfig::WeatherRadius << "|"
            << (EpicBossConfig::CameraShakeEnable ? 1 : 0) << "|"
            << EpicBossConfig::ShakeIntensityPct << "|"
            << EpicBossConfig::ShakeDurationMs << "|"
            << EpicBossConfig::ShakePulses << "|"
            << EpicBossConfig::ShakeEvents << "|"
            << (EpicBossConfig::ShakeAllBosses ? 1 : 0);
    }

    SendAddonPacket(player, ossState.str());
    SendAddonPacket(player, ossAfxCfg.str());
    SendAddonPacket(player, ossAfxVal.str());
    SendAddonPacket(player, ossFxCfg.str());
}

static void SendAddonEnvSync(Player* player)
{
    if (!player || !IsAddonSubscriber(player))
        return;

    Map const* map = player->FindMap();
    if (!map)
        return;

    {
        std::shared_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        if (!EpicBossConfig::AddonSync)
            return;
    }

    bool isDun = false, isRaid = false, isBG = false;
    GetMapEnv(map, isDun, isRaid, isBG);
    uint8 envType = isBG ? 3 : (isRaid ? 2 : (isDun ? 1 : 0));

    bool activeHere = false, isExcluded = false, isCustom = false;
    std::string sourceLabel;
    uint8 activeMask = ResolveMapAffixMask(map, activeHere, isExcluded, isCustom, sourceLabel);

    std::ostringstream oss;
    oss << "ENV|" << map->GetId() << "|" << static_cast<uint32>(map->GetSpawnMode())
        << "|" << static_cast<uint32>(envType) << "|" << (isExcluded ? 1 : 0)
        << "|" << (activeHere ? 1 : 0) << "|" << static_cast<uint32>(activeMask)
        << "|" << (isCustom ? 1 : 0) << "|" << sourceLabel;
    SendAddonPacket(player, oss.str());
}

static void SendAddonTargetSync(Player* player, Creature* creature)
{
    if (!player || !IsAddonSubscriber(player))
        return;

    {
        std::shared_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        if (!EpicBossConfig::AddonSync)
            return;
    }

    if (!creature || !creature->IsInWorld() || !creature->FindMap())
    {
        SendAddonPacket(player, "TARGET|NONE");
        return;
    }

    CreatureTemplate const* cInfo = creature->GetCreatureTemplate();
    if (!cInfo)
    {
        SendAddonPacket(player, "TARGET|NONE");
        return;
    }

    uint64 guid = creature->GetGUID().GetRawValue();
    uint32 masterEntry = creature->GetEntry();
    uint32 diffEntry = cInfo->Entry;
    bool isBoss = IsCreatureBossForEpicBosses(creature, cInfo);

    uint32 immMask = 0;
    uint32 strippedMask = 0;
    {
        std::shared_lock<std::shared_mutex> lock(EpicBossConfig::ImmunityCacheMutex);
        auto it = EpicBossConfig::ImmunityCache.find(guid);
        if (it != EpicBossConfig::ImmunityCache.end())
        {
            if (it->second.AppliedStunImmunity)             immMask |= 1;
            if (it->second.AppliedSilenceInterruptImmunity) immMask |= 2;
            if (it->second.AppliedCrowdControlImmunity)     immMask |= 4;
            if (it->second.AppliedMovementImmunity)         immMask |= 8;
            if (it->second.AppliedDisarmImmunity)           immMask |= 16;
            strippedMask |= it->second.RemovedNaturalSchoolMask;
            for (auto const& e : it->second.StrippedSpellImmunities)
                strippedMask |= (e.SchoolMask & ~e.KeptSchoolMask);
        }
    }

    {
        std::lock_guard<std::mutex> tplLock(EpicBossConfig::NativeTemplateMutex);
        auto itOrig = EpicBossConfig::NativeSchoolMaskBackup.find(diffEntry);
        if (itOrig != EpicBossConfig::NativeSchoolMaskBackup.end())
            strippedMask |= (itOrig->second & ~GetTemplateSchoolImmuneMaskField(cInfo));
    }

    uint32 featFlags = 0;
    uint32 spellCount = 0;
    uint32 aggroCount = 0;
    uint32 ragHp = 30;
    uint32 fxAuraId = 0, fxWType = 0, fxShakeId = 0, fxSoundId = 0, fxTmogDisp = 0, fxWepMode = 0;
    float  fxWGrade = 0.0f, fxTmogHp = 0.0f;
    bool   fxForceBoss = false, fxExclImm = false, fxExclElem = false;
    {
        std::shared_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        { auto it = FindBossEntry(EpicBossConfig::Auras, creature); if (it != EpicBossConfig::Auras.end()) { fxAuraId = it->second; if (EpicBossConfig::AurasEnable) featFlags |= 1; } }
        { auto it = FindBossEntry(EpicBossConfig::Sounds, creature); if (it != EpicBossConfig::Sounds.end()) { fxSoundId = it->second; if (EpicBossConfig::SoundsEnable) featFlags |= 2; } }
        { auto it = FindBossEntry(EpicBossConfig::CameraShakes, creature); if (it != EpicBossConfig::CameraShakes.end()) { fxShakeId = it->second; if (EpicBossConfig::CameraShakeEnable) featFlags |= 4; } }
        { auto it = FindBossEntry(EpicBossConfig::Transmogs, creature); if (it != EpicBossConfig::Transmogs.end()) { fxTmogHp = it->second.HealthPct; fxTmogDisp = it->second.NewDisplayID; if (EpicBossConfig::TransmogEnable) featFlags |= 8; } }
        if (EpicBossConfig::YellsEnable && FindBossEntry(EpicBossConfig::Yells, creature) != EpicBossConfig::Yells.end()) featFlags |= 16;
        { auto it = FindBossEntry(EpicBossConfig::Weathers, creature); if (it != EpicBossConfig::Weathers.end()) { fxWType = it->second.Type; fxWGrade = it->second.Grade; if (EpicBossConfig::WeatherEnable) featFlags |= 32; } }
        if (EpicBossConfig::SpellsEnable)
        {
            auto itSp = FindBossEntry(EpicBossConfig::Spells, creature);
            if (itSp != EpicBossConfig::Spells.end() && !itSp->second.empty())
            {
                featFlags |= 64;
                spellCount = static_cast<uint32>(itSp->second.size());
            }
        }
        if (EpicBossConfig::AggroResetEnable)
        {
            auto itAg = FindBossEntry(EpicBossConfig::AggroResets, creature);
            if (itAg != EpicBossConfig::AggroResets.end() && !itAg->second.empty())
            {
                featFlags |= 128;
                aggroCount = static_cast<uint32>(itAg->second.size());
            }
        }
        { auto it = FindBossEntry(EpicBossConfig::Appearances, creature); if (it != EpicBossConfig::Appearances.end()) { fxWepMode = it->second.WeaponMode; if (EpicBossConfig::AppearanceEnable) featFlags |= 256; } }
        if (EpicBossConfig::RenameEnable && FindBossEntry(EpicBossConfig::Renames, creature) != EpicBossConfig::Renames.end()) featFlags |= 512;
        if (EpicBossConfig::CreatureTypeEnable && FindBossEntry(EpicBossConfig::CreatureTypes, creature) != EpicBossConfig::CreatureTypes.end()) featFlags |= 1024;
        if (EpicBossConfig::BlockNativeAIEnable &&
            (EpicBossConfig::BlockNativeAICreatures.count(masterEntry) > 0 || EpicBossConfig::BlockNativeAICreatures.count(diffEntry) > 0))
            featFlags |= 2048;
        ragHp       = EpicBossConfig::AffixRagingHpPct;
        fxForceBoss = (EpicBossConfig::ForceBossCreatures.count(masterEntry) > 0 || EpicBossConfig::ForceBossCreatures.count(diffEntry) > 0);
        fxExclImm   = (EpicBossConfig::ImmunityExcludedCreatures.count(masterEntry) > 0 || EpicBossConfig::ImmunityExcludedCreatures.count(diffEntry) > 0);
        fxExclElem  = (EpicBossConfig::ElementalImmunityExcludedCreatures.count(masterEntry) > 0 || EpicBossConfig::ElementalImmunityExcludedCreatures.count(diffEntry) > 0);
    }

    uint8 bolStacks = 0;
    {
        std::lock_guard<std::mutex> lock(EpicBossConfig::AffixRuntimeMutex);
        auto itB = EpicBossConfig::CreatureBolsteringStacks.find(guid);
        if (itB != EpicBossConfig::CreatureBolsteringStacks.end())
            bolStacks = itB->second;
    }

    bool afxActive = false, afxExcl = false, afxCust = false;
    std::string afxSrc;
    uint8 activeMask = ResolveMapAffixMask(creature->FindMap(), afxActive, afxExcl, afxCust, afxSrc);
    bool isRaging = afxActive && ((activeMask & EpicBossConfig::AFFIX_RAGING) != 0) &&
                    creature->IsInCombat() && creature->GetHealthPct() <= static_cast<float>(ragHp);

    std::string safeName = creature->GetName();
    for (char& ch : safeName)
        if (ch == '|' || ch == '\t' || ch == '\r' || ch == '\n')
            ch = ' ';
    if (safeName.size() > 48u)
        safeName.resize(48u);

    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2)
        << "TGT|" << masterEntry << "|" << diffEntry << "|" << static_cast<uint32>(cInfo->expansion)
        << "|" << (isBoss ? 1 : 0) << "|" << immMask << "|" << strippedMask
        << "|" << featFlags << "|" << spellCount << "|" << aggroCount
        << "|" << static_cast<uint32>(bolStacks) << "|" << (isRaging ? 1 : 0)
        << "|" << creature->GetFloatValue(OBJECT_FIELD_SCALE_X) << "|" << static_cast<uint32>(cInfo->type)
        << "|" << safeName;
    SendAddonPacket(player, oss.str());

    std::ostringstream ossFx;
    ossFx << std::fixed << std::setprecision(2)
          << "TGTFX|" << fxAuraId << "|" << fxWType << "|" << fxWGrade
          << "|" << fxShakeId << "|" << fxSoundId << "|" << fxTmogHp
          << "|" << fxTmogDisp << "|" << fxWepMode
          << "|" << (fxForceBoss ? 1 : 0) << "|" << (fxExclImm ? 1 : 0) << "|" << (fxExclElem ? 1 : 0);
    SendAddonPacket(player, ossFx.str());
}

//==================================================================================================
// Atmosphere FX: WeatherVibe-Inspired Smooth Weather & Dual-Layer Camera Shake
//==================================================================================================

static uint32 ResolveWeatherStateForIntensity(uint32 rawType, float grade)
{
    if (rawType == 1u)
        return (grade <= 0.35f) ? 3u : ((grade <= 0.70f) ? 4u : 5u);
    if (rawType == 2u)
        return (grade <= 0.35f) ? 6u : ((grade <= 0.70f) ? 7u : 8u);
    if (rawType == 3u)
        return (grade <= 0.35f) ? 22u : ((grade <= 0.70f) ? 41u : 42u);
    if (rawType == 4u || rawType == 5u)
        return (grade <= 0.35f) ? 3u : ((grade <= 0.70f) ? 4u : rawType);
    if (rawType == 6u || rawType == 7u || rawType == 8u)
        return (grade <= 0.35f) ? 6u : ((grade <= 0.70f) ? 7u : rawType);
    if (rawType == 22u || rawType == 41u || rawType == 42u)
        return (grade <= 0.35f) ? 22u : ((grade <= 0.70f) ? 41u : rawType);
    return rawType;
}

static void SendSmoothWeatherPacket(Player* player, uint32 state, float grade)
{
    if (!player || !player->IsInWorld() || !player->GetSession() || IsLikelyBotPlayer(player))
        return;
    float g = (state == 0u) ? 0.0f : std::clamp(grade, 0.0001f, 0.9999f);
    WorldPacket data(SMSG_WEATHER, 9);
    data << uint32(state) << float(g) << uint8(0);
    player->GetSession()->SendPacket(&data);
}

static void SchedulePlayerWeatherStep(Player* player, uint32 generation, uint32 delayMs)
{
    if (!player || !player->IsInWorld() || IsLikelyBotPlayer(player))
        return;
    uint64 pGuid = player->GetGUID().GetRawValue();
    player->m_Events.AddEvent(new EpicBossCallbackEvent(
        [player, pGuid, generation]()
        {
            if (!player || !player->IsInWorld())
                return;

            uint32 stateToSend = 0u;
            float gradeToSend = 0.0f;
            bool scheduleNext = false;
            uint32 nextDelayMs = 1000u;

            {
                std::lock_guard<std::mutex> lock(EpicBossConfig::AffixRuntimeMutex);
                auto it = EpicBossConfig::PlayerWeatherStates.find(pGuid);
                if (it == EpicBossConfig::PlayerWeatherStates.end() || it->second.Generation != generation)
                    return;

                auto& ws = it->second;
                ++ws.StepIndex;
                float t = (ws.TotalSteps > 0u)
                    ? std::clamp(static_cast<float>(ws.StepIndex) / static_cast<float>(ws.TotalSteps), 0.0f, 1.0f)
                    : 1.0f;

                if (!ws.FadingOut)
                {
                    float nextG = 0.08f + (ws.TargetGrade - 0.08f) * t;
                    ws.CurrentGrade = std::clamp(nextG, 0.0001f, 0.9999f);
                    stateToSend     = ResolveWeatherStateForIntensity(ws.RawType, ws.CurrentGrade);
                    gradeToSend     = ws.CurrentGrade;
                    if (ws.StepIndex < ws.TotalSteps)
                    {
                        scheduleNext = true;
                        nextDelayMs  = ws.StepIntervalMs;
                    }
                }
                else
                {
                    if (ws.StepIndex >= ws.TotalSteps)
                    {
                        stateToSend = 0u;
                        gradeToSend = 0.0f;
                        ws.Active = false;
                        ws.FadingOut = false;
                        ws.CurrentGrade = 0.0f;
                        ws.SourceBossGuid = 0;
                    }
                    else
                    {
                        float nextG = ws.TargetGrade * (1.0f - t);
                        ws.CurrentGrade = std::clamp(nextG, 0.0001f, 0.9999f);
                        stateToSend     = ResolveWeatherStateForIntensity(ws.RawType, ws.CurrentGrade);
                        gradeToSend     = ws.CurrentGrade;
                        scheduleNext    = true;
                        nextDelayMs     = ws.StepIntervalMs;
                    }
                }
            }

            SendSmoothWeatherPacket(player, stateToSend, gradeToSend);
            if (scheduleNext)
                SchedulePlayerWeatherStep(player, generation, nextDelayMs);
        }
    ), player->m_Events.CalculateTime(std::max<uint32>(50u, delayMs)));
}

static void StartPlayerWeatherFadeIn(Player* player, uint32 rawType, float rawGrade, uint64 sourceBossGuid)
{
    if (!player || !player->IsInWorld() || IsLikelyBotPlayer(player) || rawType == 0u)
        return;

    bool wEnable = true;
    uint32 fadeInSec = 6u, steps = 5u, intensPct = 100u;
    {
        std::shared_lock<std::shared_mutex> cfgLock(EpicBossConfig::ConfigMutex);
        wEnable   = EpicBossConfig::Enable && EpicBossConfig::WeatherEnable;
        fadeInSec = EpicBossConfig::WeatherFadeInSec;
        steps     = std::clamp<uint32>(EpicBossConfig::WeatherSteps, 1u, 12u);
        intensPct = std::clamp<uint32>(EpicBossConfig::WeatherIntensityPct, 20u, 150u);
    }
    if (!wEnable)
        return;

    float scaledGrade = std::clamp((rawGrade > 0.01f ? rawGrade : 0.75f) * (static_cast<float>(intensPct) / 100.0f), 0.12f, 0.9999f);
    uint64 pGuid = player->GetGUID().GetRawValue();
    uint32 gen = 0u;
    uint32 stepMs = (fadeInSec > 0u && steps > 1u) ? std::max<uint32>(250u, (fadeInSec * 1000u) / steps) : 0u;

    {
        std::lock_guard<std::mutex> lock(EpicBossConfig::AffixRuntimeMutex);
        auto& ws = EpicBossConfig::PlayerWeatherStates[pGuid];
        gen = ++ws.Generation;
        ws.Active         = true;
        ws.FadingOut      = false;
        ws.RawType        = rawType;
        ws.TargetGrade    = scaledGrade;
        ws.SourceBossGuid = sourceBossGuid;
        if (stepMs == 0u)
        {
            ws.CurrentGrade = scaledGrade;
            ws.StepIndex    = 1u;
            ws.TotalSteps   = 1u;
        }
        else
        {
            ws.CurrentGrade   = std::min(scaledGrade, 0.12f);
            ws.StepIndex      = 0u;
            ws.TotalSteps     = steps;
            ws.StepIntervalMs = stepMs;
        }
    }

    if (stepMs == 0u)
    {
        SendSmoothWeatherPacket(player, ResolveWeatherStateForIntensity(rawType, scaledGrade), scaledGrade);
    }
    else
    {
        float initG = std::min(scaledGrade, 0.12f);
        SendSmoothWeatherPacket(player, ResolveWeatherStateForIntensity(rawType, initG), initG);
        SchedulePlayerWeatherStep(player, gen, stepMs);
    }
}

static void StartPlayerWeatherFadeOut(Player* player, uint64 sourceBossGuid)
{
    if (!player || !player->IsInWorld() || IsLikelyBotPlayer(player))
        return;

    uint32 fadeOutSec = 8u, steps = 5u;
    {
        std::shared_lock<std::shared_mutex> cfgLock(EpicBossConfig::ConfigMutex);
        fadeOutSec = EpicBossConfig::WeatherFadeOutSec;
        steps      = std::clamp<uint32>(EpicBossConfig::WeatherSteps, 1u, 12u);
    }

    uint64 pGuid = player->GetGUID().GetRawValue();
    uint32 gen = 0u;
    uint32 stepMs = (fadeOutSec > 0u && steps > 1u) ? std::max<uint32>(250u, (fadeOutSec * 1000u) / steps) : 0u;
    bool shouldRun = false;

    {
        std::lock_guard<std::mutex> lock(EpicBossConfig::AffixRuntimeMutex);
        auto it = EpicBossConfig::PlayerWeatherStates.find(pGuid);
        if (it == EpicBossConfig::PlayerWeatherStates.end() || !it->second.Active)
            return;
        if (sourceBossGuid != 0 && it->second.SourceBossGuid != 0 && it->second.SourceBossGuid != sourceBossGuid)
            return;
        if (it->second.FadingOut)
            return;

        auto& ws = it->second;
        gen = ++ws.Generation;
        ws.FadingOut = true;
        ws.TargetGrade = std::max(0.10f, ws.CurrentGrade);
        ws.StepIndex = 0u;
        ws.TotalSteps = (stepMs == 0u) ? 1u : (steps + 1u);
        ws.StepIntervalMs = stepMs;
        if (stepMs == 0u)
        {
            ws.Active = false;
            ws.FadingOut = false;
            ws.CurrentGrade = 0.0f;
            ws.SourceBossGuid = 0;
        }
        shouldRun = true;
    }

    if (!shouldRun)
        return;

    if (stepMs == 0u)
        SendSmoothWeatherPacket(player, 0u, 0.0f);
    else
        SchedulePlayerWeatherStep(player, gen, stepMs);
}

static void FadeOutBossWeatherForNearby(Map* map, uint64 bossGuid)
{
    if (!map || bossGuid == 0)
        return;
    auto const& players = map->GetPlayers();
    for (auto itr = players.begin(); itr != players.end(); ++itr)
        if (Player* p = itr->GetSource())
            if (p->IsInWorld() && !IsLikelyBotPlayer(p))
                StartPlayerWeatherFadeOut(p, bossGuid);
}

class EpicBossWeatherMonitorEvent : public BasicEvent
{
public:
    EpicBossWeatherMonitorEvent(Creature* creature, uint64 guid) : _creature(creature), _guid(guid) { }

    bool Execute(uint64, uint32) override
    {
        if (!_creature || !_creature->IsInWorld() || !_creature->IsAlive() || !_creature->IsInCombat())
        {
            bool hadWeather = false;
            {
                std::lock_guard<std::mutex> lock(EpicBossConfig::AffixRuntimeMutex);
                hadWeather = (EpicBossConfig::ActiveWeatherBosses.erase(_guid) > 0);
            }
            if (hadWeather && _creature && _creature->FindMap())
                FadeOutBossWeatherForNearby(_creature->FindMap(), _guid);
            return true;
        }
        _creature->m_Events.AddEvent(new EpicBossWeatherMonitorEvent(_creature, _guid), _creature->m_Events.CalculateTime(1000));
        return true;
    }

private:
    Creature* _creature;
    uint64 _guid;
};

static void TriggerPlayerCameraShake(Player* player, uint32 rawShakeId, uint8 eventBit, float eventMult)
{
    if (!player || !player->IsInWorld() || !player->GetSession() || IsLikelyBotPlayer(player))
        return;

    bool sEnable = true;
    uint32 intensPct = 100u, durMs = 1200u, pulses = 2u;
    {
        std::shared_lock<std::shared_mutex> cfgLock(EpicBossConfig::ConfigMutex);
        sEnable   = EpicBossConfig::Enable && EpicBossConfig::CameraShakeEnable;
        intensPct = std::clamp<uint32>(EpicBossConfig::ShakeIntensityPct, 10u, 300u);
        durMs     = std::clamp<uint32>(EpicBossConfig::ShakeDurationMs, 300u, 5000u);
        pulses    = std::clamp<uint32>(EpicBossConfig::ShakePulses, 1u, 5u);
    }
    if (!sEnable)
        return;

    uint32 dbcId = (rawShakeId > 0u) ? rawShakeId : 65u;
    float baseAmp = (rawShakeId >= 65u) ? 12.0f : ((rawShakeId >= 60u) ? 9.5f : 8.0f);
    float finalAmp = std::clamp(baseAmp * (static_cast<float>(intensPct) / 100.0f) * eventMult, 2.5f, 36.0f);
    uint32 finalDur = std::clamp<uint32>(static_cast<uint32>(std::round(static_cast<float>(durMs) * std::clamp(eventMult, 0.7f, 1.35f))), 300u, 5000u);

    auto sendNativeShake = [](Player* target, uint32 sid)
    {
        if (!target || !target->IsInWorld() || !target->GetSession())
            return;
        WorldPacket data(SMSG_CAMERA_SHAKE, 8);
        data << uint32(sid) << uint32(0);
        target->GetSession()->SendPacket(&data);
    };
    sendNativeShake(player, dbcId);
    for (uint32 i = 1u; i < pulses; ++i)
    {
        uint32 delay = i * 350u;
        player->m_Events.AddEvent(new EpicBossCallbackEvent([player, dbcId, sendNativeShake]()
        {
            sendNativeShake(player, dbcId);
        }), player->m_Events.CalculateTime(delay));
    }

    if (IsAddonSubscriber(player))
    {
        std::ostringstream oss;
        oss << "SHAKE|" << std::fixed << std::setprecision(1) << finalAmp
            << "|" << finalDur << "|28|" << static_cast<uint32>(eventBit);
        SendAddonPacket(player, oss.str());
    }
}

static void TriggerBossCameraShakeForNearby(Creature* source, Map* map, uint32 rawShakeId, bool isBoss, uint8 eventBit, float eventMult)
{
    if (!source || !map || !source->IsInWorld())
        return;

    bool sEnable = true, allBosses = false;
    uint32 eventsMask = 3u;
    {
        std::shared_lock<std::shared_mutex> cfgLock(EpicBossConfig::ConfigMutex);
        sEnable    = EpicBossConfig::Enable && EpicBossConfig::CameraShakeEnable;
        eventsMask = EpicBossConfig::ShakeEvents;
        allBosses  = EpicBossConfig::ShakeAllBosses;
    }
    if (!sEnable || ((eventsMask & eventBit) == 0u))
        return;

    uint32 effShakeId = rawShakeId;
    if (effShakeId == 0u)
    {
        if (allBosses && isBoss)
            effShakeId = 65u;
        else
            return;
    }

    auto const& players = map->GetPlayers();
    for (auto itr = players.begin(); itr != players.end(); ++itr)
    {
        Player* p = itr->GetSource();
        if (!p || !p->IsInWorld() || !p->GetSession() || IsLikelyBotPlayer(p))
            continue;
        if (!source->IsWithinDistInMap(p, 100.0f))
            continue;
        TriggerPlayerCameraShake(p, effShakeId, eventBit, eventMult);
    }
}

static void BroadcastAddonStateToAll()
{
    std::vector<ObjectGuid> subs;
    {
        std::lock_guard<std::mutex> lock(EpicBossConfig::AddonMutex);
        if (EpicBossConfig::AddonSubscribers.empty())
            return;
        subs.reserve(EpicBossConfig::AddonSubscribers.size());
        for (auto const& kv : EpicBossConfig::AddonSubscribers)
            subs.push_back(kv.second);
    }

    for (ObjectGuid const& guid : subs)
    {
        if (Player* p = ObjectAccessor::FindPlayer(guid))
        {
            if (p->IsInWorld())
            {
                SendAddonStateSync(p);
                SendAddonEnvSync(p);
            }
        }
    }
}

static void RegisterAddonSubscriber(Player* player, Creature* selectedCreature, bool targetOnly)
{
    if (!player || IsLikelyBotPlayer(player))
        return;

    {
        std::lock_guard<std::mutex> lock(EpicBossConfig::AddonMutex);
        EpicBossConfig::AddonSubscribers[player->GetGUID().GetRawValue()] = player->GetGUID();
    }

    if (targetOnly)
    {
        SendAddonTargetSync(player, selectedCreature);
        return;
    }

    SendAddonStateSync(player);
    SendAddonEnvSync(player);
    if (selectedCreature)
        SendAddonTargetSync(player, selectedCreature);
}

static float ComputeAffixOutDamageMult(Creature* attacker, uint8 activeMask, bool isBoss)
{
    uint32 fortDmg = 20, tyrDmg = 20, ragHp = 30, ragDmg = 35, bolDmg = 12;
    {
        std::shared_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        fortDmg = EpicBossConfig::AffixFortifiedDmgPct;
        tyrDmg  = EpicBossConfig::AffixTyrannicalDmgPct;
        ragHp   = EpicBossConfig::AffixRagingHpPct;
        ragDmg  = EpicBossConfig::AffixRagingDmgPct;
        bolDmg  = EpicBossConfig::AffixBolsteringDmgPct;
    }

    float mult = 1.0f;
    if (!isBoss && (activeMask & EpicBossConfig::AFFIX_FORTIFIED) != 0)
        mult *= (1.0f + static_cast<float>(fortDmg) / 100.0f);

    if (isBoss && (activeMask & EpicBossConfig::AFFIX_TYRANNICAL) != 0)
        mult *= (1.0f + static_cast<float>(tyrDmg) / 100.0f);

    if ((activeMask & EpicBossConfig::AFFIX_RAGING) != 0 && attacker->GetHealthPct() <= static_cast<float>(ragHp))
    {
        mult *= (1.0f + static_cast<float>(ragDmg) / 100.0f);

        uint64 guid = attacker->GetGUID().GetRawValue();
        bool newlyRaging = false;
        {
            std::lock_guard<std::mutex> lock(EpicBossConfig::AffixRuntimeMutex);
            if (EpicBossConfig::CreatureRagingAnnounced.insert(guid).second)
                newlyRaging = true;
        }
        if (newlyRaging)
        {
            attacker->HandleEmoteCommand(15); // EMOTE_ONESHOT_ROAR
            if (Map* map = attacker->FindMap())
            {
                auto const& players = map->GetPlayers();
                for (auto itr = players.begin(); itr != players.end(); ++itr)
                {
                    if (Player* p = itr->GetSource())
                        if (p->IsInWorld() && attacker->IsWithinDistInMap(p, 60.0f))
                            SendAddonEventToast(p, "Raging!", attacker->GetName() + " is enraged!");
                }
            }
        }
    }

    if ((activeMask & EpicBossConfig::AFFIX_BOLSTERING) != 0)
    {
        uint8 stacks = 0;
        {
            std::lock_guard<std::mutex> lock(EpicBossConfig::AffixRuntimeMutex);
            auto it = EpicBossConfig::CreatureBolsteringStacks.find(attacker->GetGUID().GetRawValue());
            if (it != EpicBossConfig::CreatureBolsteringStacks.end())
                stacks = it->second;
        }
        if (stacks > 0)
            mult *= (1.0f + (static_cast<float>(bolDmg) * static_cast<float>(stacks)) / 100.0f);
    }

    return mult;
}

static float ComputeAffixInDamageMult(Creature* victim, uint8 activeMask, bool isBoss)
{
    uint32 fortRed = 15, tyrRed = 20, bolRed = 8;
    {
        std::shared_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        fortRed = EpicBossConfig::AffixFortifiedRedPct;
        tyrRed  = EpicBossConfig::AffixTyrannicalRedPct;
        bolRed  = EpicBossConfig::AffixBolsteringRedPct;
    }

    float mult = 1.0f;
    if (!isBoss && (activeMask & EpicBossConfig::AFFIX_FORTIFIED) != 0)
        mult *= std::max(0.10f, 1.0f - static_cast<float>(fortRed) / 100.0f);

    if (isBoss && (activeMask & EpicBossConfig::AFFIX_TYRANNICAL) != 0)
        mult *= std::max(0.10f, 1.0f - static_cast<float>(tyrRed) / 100.0f);

    if ((activeMask & EpicBossConfig::AFFIX_BOLSTERING) != 0)
    {
        uint8 stacks = 0;
        {
            std::lock_guard<std::mutex> lock(EpicBossConfig::AffixRuntimeMutex);
            auto it = EpicBossConfig::CreatureBolsteringStacks.find(victim->GetGUID().GetRawValue());
            if (it != EpicBossConfig::CreatureBolsteringStacks.end())
                stacks = it->second;
        }
        if (stacks > 0)
            mult *= std::max(0.15f, 1.0f - (static_cast<float>(bolRed) * static_cast<float>(stacks)) / 100.0f);
    }

    return mult;
}

static void ApplyVampiricLifesteal(Creature* attacker, uint32 dealtDamage, uint8 activeMask)
{
    if (!attacker || dealtDamage == 0 || (activeMask & EpicBossConfig::AFFIX_VAMPIRIC) == 0)
        return;
    if (!attacker->IsAlive() || attacker->GetHealth() >= attacker->GetMaxHealth())
        return;

    uint32 healPct = 25, capPct = 5;
    {
        std::shared_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        healPct = EpicBossConfig::AffixVampiricHealPct;
        capPct  = EpicBossConfig::AffixVampiricCapPct;
    }

    if (healPct == 0)
        return;

    uint32 rawHeal = static_cast<uint32>(static_cast<double>(dealtDamage) * (static_cast<double>(healPct) / 100.0));
    uint32 maxPerHit = std::max<uint32>(1u, static_cast<uint32>(static_cast<double>(attacker->GetMaxHealth()) * (static_cast<double>(capPct) / 100.0)));
    uint32 finalHeal = std::min(rawHeal, maxPerHit);
    if (finalHeal > 0)
        attacker->ModifyHealth(static_cast<int32>(finalHeal));
}

static void ApplyNecroticHit(Unit* victim, uint8 activeMask)
{
    if (!victim || (activeMask & EpicBossConfig::AFFIX_NECROTIC) == 0)
        return;
    if (!victim->IsPlayer() && !IsPlayerOwnedOrControlled(victim))
        return;

    uint32 maxStacks = 15, durSec = 8;
    {
        std::shared_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        maxStacks = EpicBossConfig::AffixNecroticMaxStacks;
        durSec    = EpicBossConfig::AffixNecroticDurationSec;
    }

    if (maxStacks == 0 || durSec == 0)
        return;

    uint64 nowMs = GetSteadyNowMs();
    uint64 guid = victim->GetGUID().GetRawValue();
    uint8 newStacks = 1;

    {
        std::lock_guard<std::mutex> lock(EpicBossConfig::AffixRuntimeMutex);
        auto& st = EpicBossConfig::PlayerNecroticStates[guid];
        if (st.ExpireMs > nowMs)
            st.Stacks = static_cast<uint8>(std::min<uint32>(maxStacks, static_cast<uint32>(st.Stacks) + 1u));
        else
            st.Stacks = 1;
        st.ExpireMs = nowMs + static_cast<uint64>(durSec) * 1000ULL;
        newStacks = st.Stacks;
    }

    if (Player* p = victim->ToPlayer())
    {
        if (IsAddonSubscriber(p))
            SendAddonPacket(p, "NEC|" + std::to_string(newStacks) + "|" + std::to_string(durSec));
    }
}

static void TickInstanceVolcanicAffix(Player* driverPlayer)
{
    if (!driverPlayer || !driverPlayer->IsInWorld() || !driverPlayer->IsAlive() || !driverPlayer->IsInCombat())
        return;

    Map* map = driverPlayer->FindMap();
    if (!map)
        return;

    bool afxActive = false, afxExcl = false, afxCust = false;
    std::string afxSrc;
    uint8 activeMask = ResolveMapAffixMask(map, afxActive, afxExcl, afxCust, afxSrc);
    if (!afxActive || (activeMask & EpicBossConfig::AFFIX_VOLCANIC) == 0)
        return;

    uint32 intervalSec = 10, dmgPct = 10;
    {
        std::shared_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        intervalSec = std::max<uint32>(3u, EpicBossConfig::AffixVolcanicIntervalSec);
        dmgPct      = std::clamp<uint32>(EpicBossConfig::AffixVolcanicDmgPct, 1u, 50u);
    }

    uint32 instKey = map->GetInstanceId();
    uint64 nowMs = GetSteadyNowMs();
    bool shouldFire = false;

    {
        std::lock_guard<std::mutex> lock(EpicBossConfig::AffixRuntimeMutex);
        uint64& nextMs = EpicBossConfig::InstanceVolcanicNextMs[instKey];
        if (nextMs == 0)
        {
            nextMs = nowMs + static_cast<uint64>(intervalSec) * 1000ULL;
        }
        else if (nowMs >= nextMs)
        {
            nextMs = nowMs + static_cast<uint64>(intervalSec) * 1000ULL;
            shouldFire = true;
        }
    }

    if (!shouldFire)
        return;

    std::vector<Player*> rangedTargets;
    std::vector<Player*> allCombatTargets;
    auto const& players = map->GetPlayers();
    for (auto itr = players.begin(); itr != players.end(); ++itr)
    {
        Player* p = itr->GetSource();
        if (!p || !p->IsInWorld() || !p->IsAlive() || p->IsGameMaster() || !p->IsInCombat())
            continue;
        if (instKey == 0 && !driverPlayer->IsWithinDistInMap(p, 80.0f))
            continue;

        allCombatTargets.push_back(p);
        Unit* att = p->getAttackerForHelper();
        if (!att || !p->IsWithinDistInMap(att, 8.0f))
            rangedTargets.push_back(p);
    }

    std::vector<Player*>& pool = !rangedTargets.empty() ? rangedTargets : allCombatTargets;
    if (pool.empty())
        return;

    Player* victim = pool[urand(0, static_cast<uint32>(pool.size() - 1))];
    Unit* dmgSource = victim->getAttackerForHelper();

    if (!dmgSource || dmgSource == victim)
        dmgSource = victim;

    uint32 dmg = std::max<uint32>(1u, static_cast<uint32>(static_cast<double>(victim->GetMaxHealth()) * (static_cast<double>(dmgPct) / 100.0)));
    Unit::DealDamage(dmgSource, victim, dmg, nullptr, DIRECT_DAMAGE, SPELL_SCHOOL_MASK_FIRE, nullptr, false);
    victim->CastSpell(victim, 24085, true);
    SendAddonEventToast(victim, "Volcanic Eruption!", "-" + std::to_string(dmg) + " Fire damage (" + std::to_string(dmgPct) + "% HP)");
}

//--------------------------------------------------------------------------------------------------
// Recursive Player Event: Thread-Safe Live .reload config Sync + Volcanic Affix Tick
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

        TickInstanceVolcanicAffix(_player);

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

        EpicBossConfig::WeatherFadeInSec    = std::min<uint32>(30u,   sConfigMgr->GetOption<uint32>("EpicBosses.Weather.FadeInSec", 6u));
        EpicBossConfig::WeatherFadeOutSec   = std::min<uint32>(30u,   sConfigMgr->GetOption<uint32>("EpicBosses.Weather.FadeOutSec", 8u));
        EpicBossConfig::WeatherSteps        = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("EpicBosses.Weather.Steps", 5u), 1u, 12u);
        EpicBossConfig::WeatherIntensityPct = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("EpicBosses.Weather.IntensityPct", 100u), 20u, 150u);
        EpicBossConfig::WeatherRadius       = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("EpicBosses.Weather.Radius", 120u), 40u, 250u);

        EpicBossConfig::ShakeIntensityPct   = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("EpicBosses.CameraShake.IntensityPct", 100u), 10u, 300u);
        EpicBossConfig::ShakeDurationMs     = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("EpicBosses.CameraShake.DurationMs", 1200u), 300u, 5000u);
        EpicBossConfig::ShakePulses         = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("EpicBosses.CameraShake.Pulses", 2u), 1u, 5u);
        EpicBossConfig::ShakeEvents         = std::min<uint32>(7u,    sConfigMgr->GetOption<uint32>("EpicBosses.CameraShake.Events", 3u));
        EpicBossConfig::ShakeAllBosses      = sConfigMgr->GetOption<bool>("EpicBosses.CameraShake.AllBosses", false);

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

        // 14. Companion Addon Sync & Dungeon/Raid Affixes
        EpicBossConfig::AddonSync                = sConfigMgr->GetOption<bool>("EpicBosses.AddonSync", true);
        EpicBossConfig::AffixesEnable            = sConfigMgr->GetOption<bool>("EpicBosses.Affixes.Enable", false);
        EpicBossConfig::AffixAffectDungeons      = sConfigMgr->GetOption<bool>("EpicBosses.Affixes.AffectDungeons", true);
        EpicBossConfig::AffixAffectRaids         = sConfigMgr->GetOption<bool>("EpicBosses.Affixes.AffectRaids", true);
        EpicBossConfig::AffixAffectOverworld     = sConfigMgr->GetOption<bool>("EpicBosses.Affixes.AffectOverworld", false);
        EpicBossConfig::AffixRotationMode        = std::min<uint32>(3u, sConfigMgr->GetOption<uint32>("EpicBosses.Affixes.RotationMode", 1u));
        EpicBossConfig::AffixCount               = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("EpicBosses.Affixes.Count", 2u), 1u, 4u);
        EpicBossConfig::AffixAnnounceOnEnter     = sConfigMgr->GetOption<bool>("EpicBosses.Affixes.AnnounceOnEnter", true);
        EpicBossConfig::AffixPoolMask            = ParseAffixListToMask(sConfigMgr->GetOption<std::string>("EpicBosses.Affixes.Pool", "all"));
        EpicBossConfig::AffixFixedMask           = ParseAffixListToMask(sConfigMgr->GetOption<std::string>("EpicBosses.Affixes.FixedList", "fortified,raging"));
        EpicBossConfig::AffixExcludedMaps        = ParseUInt32Set(sConfigMgr->GetOption<std::string>("EpicBosses.Affixes.ExcludedMaps", ""));

        EpicBossConfig::AffixFortifiedDmgPct     = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("EpicBosses.Affixes.Fortified.DmgPct", 20u), 0u, 200u);
        EpicBossConfig::AffixFortifiedRedPct     = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("EpicBosses.Affixes.Fortified.RedPct", 15u), 0u, 80u);
        EpicBossConfig::AffixTyrannicalDmgPct    = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("EpicBosses.Affixes.Tyrannical.DmgPct", 20u), 0u, 200u);
        EpicBossConfig::AffixTyrannicalRedPct    = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("EpicBosses.Affixes.Tyrannical.RedPct", 20u), 0u, 80u);
        EpicBossConfig::AffixRagingHpPct         = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("EpicBosses.Affixes.Raging.HpPct", 30u), 5u, 95u);
        EpicBossConfig::AffixRagingDmgPct        = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("EpicBosses.Affixes.Raging.DmgPct", 35u), 0u, 200u);
        EpicBossConfig::AffixBolsteringRadius    = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("EpicBosses.Affixes.Bolstering.Radius", 30u), 5u, 100u);
        EpicBossConfig::AffixBolsteringDmgPct    = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("EpicBosses.Affixes.Bolstering.DmgPct", 12u), 0u, 100u);
        EpicBossConfig::AffixBolsteringRedPct    = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("EpicBosses.Affixes.Bolstering.RedPct", 8u), 0u, 50u);
        EpicBossConfig::AffixBolsteringMaxStacks = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("EpicBosses.Affixes.Bolstering.MaxStacks", 5u), 1u, 20u);
        EpicBossConfig::AffixVampiricHealPct     = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("EpicBosses.Affixes.Vampiric.HealPct", 25u), 0u, 200u);
        EpicBossConfig::AffixVampiricCapPct      = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("EpicBosses.Affixes.Vampiric.CapPct", 5u), 1u, 50u);
        EpicBossConfig::AffixNecroticPctPerStack = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("EpicBosses.Affixes.Necrotic.PctPerStack", 3u), 1u, 25u);
        EpicBossConfig::AffixNecroticMaxStacks   = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("EpicBosses.Affixes.Necrotic.MaxStacks", 15u), 1u, 50u);
        EpicBossConfig::AffixNecroticDurationSec = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("EpicBosses.Affixes.Necrotic.DurationSec", 8u), 2u, 30u);
        EpicBossConfig::AffixSanguineRadius      = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("EpicBosses.Affixes.Sanguine.Radius", 10u), 3u, 40u);
        EpicBossConfig::AffixSanguineHealPct     = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("EpicBosses.Affixes.Sanguine.HealPct", 10u), 0u, 50u);
        EpicBossConfig::AffixSanguineDmgPct      = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("EpicBosses.Affixes.Sanguine.DmgPct", 6u), 0u, 50u);
        EpicBossConfig::AffixVolcanicIntervalSec = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("EpicBosses.Affixes.Volcanic.IntervalSec", 10u), 3u, 60u);
        EpicBossConfig::AffixVolcanicDmgPct      = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("EpicBosses.Affixes.Volcanic.DmgPct", 10u), 1u, 50u);

        modEnabled   = EpicBossConfig::Enable;
        appCount     = EpicBossConfig::Appearances.size();
        renCount     = EpicBossConfig::Renames.size();
        typeCount    = EpicBossConfig::CreatureTypes.size();
        blockAICount = EpicBossConfig::BlockNativeAICreatures.size();
    }

    if (reload)
    {
        ApplyOrRevertRAMCreatureTemplateOverrides();
        {
            std::lock_guard<std::mutex> lock(EpicBossConfig::AffixRuntimeMutex);
            EpicBossConfig::InstanceAffixOverrides.clear();
            EpicBossConfig::InstanceAffixRolled.clear();
        }
    }

    EpicBossConfig::ConfigRevision.fetch_add(1, std::memory_order_release);
    if (reload)
        BroadcastAddonStateToAll();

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

    if (spawnAuraSpellId != 0)
    {
        uint32 resolvedAura = ResolveLevelScaledSpellId(spawnAuraSpellId, creature->GetLevel());
        if (!creature->HasAura(resolvedAura))
            creature->CastSpell(creature, resolvedAura, true);
    }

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
    bool hadActiveWeather = false;
    {
        std::lock_guard<std::mutex> lock(EpicBossConfig::AffixRuntimeMutex);
        EpicBossConfig::CreatureBolsteringStacks.erase(guid);
        EpicBossConfig::CreatureRagingAnnounced.erase(guid);
        hadActiveWeather = (EpicBossConfig::ActiveWeatherBosses.erase(guid) > 0);
    }
    if (hadActiveWeather && creature->FindMap())
        FadeOutBossWeatherForNearby(creature->FindMap(), guid);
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

    if (auraSpellId != 0)
    {
        uint32 resolvedAura = ResolveLevelScaledSpellId(auraSpellId, creature->GetLevel());
        if (!creature->HasAura(resolvedAura))
            creature->CastSpell(creature, resolvedAura, true);
    }

    if (soundId != 0)
        creature->PlayDirectSound(soundId);

    if (!yellText.empty())
        creature->Yell(yellText, LANG_UNIVERSAL);

    if (Map* map = creature->FindMap())
    {
        bool isBoss = IsCreatureBossForEpicBosses(creature, creature->GetCreatureTemplate());
        TriggerBossCameraShakeForNearby(creature, map, hasShake ? shakeId : 0u, isBoss, 1u, 1.0f);

        if (hasWeather && weatherData.Type > 0u)
        {
            uint64 bossGuid = creature->GetGUID().GetRawValue();
            float wRadius = 120.0f;
            {
                std::shared_lock<std::shared_mutex> cfgLock(EpicBossConfig::ConfigMutex);
                wRadius = static_cast<float>(EpicBossConfig::WeatherRadius);
            }
            bool insertedMonitor = false;
            {
                std::lock_guard<std::mutex> lock(EpicBossConfig::AffixRuntimeMutex);
                insertedMonitor = EpicBossConfig::ActiveWeatherBosses.insert(bossGuid).second;
            }
            if (insertedMonitor)
                creature->m_Events.AddEvent(new EpicBossWeatherMonitorEvent(creature, bossGuid), creature->m_Events.CalculateTime(1000));

            auto const& players = map->GetPlayers();
            for (auto itr = players.begin(); itr != players.end(); ++itr)
            {
                Player* player = itr->GetSource();
                if (!player || !player->GetSession() || IsLikelyBotPlayer(player) || !creature->IsWithinDistInMap(player, wRadius))
                    continue;
                StartPlayerWeatherFadeIn(player, weatherData.Type, weatherData.Grade, bossGuid);
            }
        }
    }
}

void Epic_Bosses_UnitScript::OnUnitDeath(Unit* unit, Unit* /*killer*/)
{
    if (!unit)
        return;

    Creature* deadCreature = unit->ToCreature();
    if (!deadCreature || !deadCreature->IsInWorld())
        return;

    uint64 deadGuid = deadCreature->GetGUID().GetRawValue();
    bool hadActiveWeather = false;
    {
        std::lock_guard<std::mutex> lock(EpicBossConfig::AffixRuntimeMutex);
        EpicBossConfig::CreatureBolsteringStacks.erase(deadGuid);
        EpicBossConfig::CreatureRagingAnnounced.erase(deadGuid);
        hadActiveWeather = (EpicBossConfig::ActiveWeatherBosses.erase(deadGuid) > 0);
    }

    CreatureTemplate const* cInfo = deadCreature->GetCreatureTemplate();
    if (Map* deadMap = deadCreature->FindMap())
    {
        if (hadActiveWeather)
            FadeOutBossWeatherForNearby(deadMap, deadGuid);

        uint32 deathShakeId = 0u;
        {
            std::shared_lock<std::shared_mutex> cfgLock(EpicBossConfig::ConfigMutex);
            auto itS = FindBossEntry(EpicBossConfig::CameraShakes, deadCreature);
            if (itS != EpicBossConfig::CameraShakes.end())
                deathShakeId = itS->second;
        }
        bool isBossDead = IsCreatureBossForEpicBosses(deadCreature, cInfo);
        TriggerBossCameraShakeForNearby(deadCreature, deadMap, deathShakeId, isBossDead, 4u, 0.85f);
    }
    if (!IsAffixEligibleCreature(deadCreature, cInfo))
        return;

    if (IsCreatureBossForEpicBosses(deadCreature, cInfo))
        return;

    Map* map = deadCreature->FindMap();
    if (!map)
        return;

    bool afxActive = false, afxExcl = false, afxCust = false;
    std::string afxSrc;
    uint8 activeMask = ResolveMapAffixMask(map, afxActive, afxExcl, afxCust, afxSrc);
    if (!afxActive || ((activeMask & (EpicBossConfig::AFFIX_BOLSTERING | EpicBossConfig::AFFIX_SANGUINE)) == 0))
        return;

    uint32 bolRad = 30, bolMax = 5, sangRad = 10, sangHeal = 10, sangDmg = 6;
    {
        std::shared_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        bolRad   = EpicBossConfig::AffixBolsteringRadius;
        bolMax   = EpicBossConfig::AffixBolsteringMaxStacks;
        sangRad  = EpicBossConfig::AffixSanguineRadius;
        sangHeal = EpicBossConfig::AffixSanguineHealPct;
        sangDmg  = EpicBossConfig::AffixSanguineDmgPct;
    }

    if ((activeMask & EpicBossConfig::AFFIX_BOLSTERING) != 0 && bolRad > 0 && bolMax > 0)
    {
        std::list<Creature*> allies;
        Acore::AnyUnitInObjectRangeCheck check(deadCreature, static_cast<float>(bolRad));
        Acore::CreatureListSearcher<Acore::AnyUnitInObjectRangeCheck> searcher(deadCreature, allies, check);
        Cell::VisitObjects(deadCreature, searcher, static_cast<float>(bolRad));

        for (Creature* ally : allies)
        {
            if (!ally || ally == deadCreature || !ally->IsAlive() || ally->isDead() || !ally->IsInCombat())
                continue;
            CreatureTemplate const* aInfo = ally->GetCreatureTemplate();
            if (!IsAffixEligibleCreature(ally, aInfo) || IsCreatureBossForEpicBosses(ally, aInfo))
                continue;

            std::lock_guard<std::mutex> lock(EpicBossConfig::AffixRuntimeMutex);
            uint8& stk = EpicBossConfig::CreatureBolsteringStacks[ally->GetGUID().GetRawValue()];
            if (stk < bolMax)
                ++stk;
        }
    }

    if ((activeMask & EpicBossConfig::AFFIX_SANGUINE) != 0 && sangRad > 0)
    {
        if (sangHeal > 0)
        {
            std::list<Creature*> allies;
            Acore::AnyUnitInObjectRangeCheck check(deadCreature, static_cast<float>(sangRad));
            Acore::CreatureListSearcher<Acore::AnyUnitInObjectRangeCheck> searcher(deadCreature, allies, check);
            Cell::VisitObjects(deadCreature, searcher, static_cast<float>(sangRad));

            for (Creature* ally : allies)
            {
                if (!ally || ally == deadCreature || !ally->IsAlive() || ally->isDead() || !ally->IsInCombat())
                    continue;
                CreatureTemplate const* aInfo = ally->GetCreatureTemplate();
                if (!IsAffixEligibleCreature(ally, aInfo))
                    continue;
                uint32 healAmt = std::max<uint32>(1u, static_cast<uint32>(static_cast<double>(ally->GetMaxHealth()) * (static_cast<double>(sangHeal) / 100.0)));
                ally->ModifyHealth(static_cast<int32>(healAmt));
            }
        }

        if (sangDmg > 0)
        {
            auto const& players = map->GetPlayers();
            for (auto itr = players.begin(); itr != players.end(); ++itr)
            {
                Player* p = itr->GetSource();
                if (!p || !p->IsInWorld() || !p->IsAlive() || p->IsGameMaster())
                    continue;
                if (!deadCreature->IsWithinDistInMap(p, static_cast<float>(sangRad)))
                    continue;
                uint32 dmg = std::max<uint32>(1u, static_cast<uint32>(static_cast<double>(p->GetMaxHealth()) * (static_cast<double>(sangDmg) / 100.0)));
                Unit::DealDamage(deadCreature, p, dmg, nullptr, DIRECT_DAMAGE, SPELL_SCHOOL_MASK_SHADOW, nullptr, false);
            }
        }
    }
}

void Epic_Bosses_UnitScript::ModifyMeleeDamage(Unit* target, Unit* attacker, uint32& damage)
{
    if (!target || !attacker || damage == 0)
        return;

    Map const* map = attacker->FindMap();
    if (!map)
        return;

    bool afxActive = false, afxExcl = false, afxCust = false;
    std::string afxSrc;
    uint8 activeMask = ResolveMapAffixMask(map, afxActive, afxExcl, afxCust, afxSrc);
    if (!afxActive || activeMask == 0)
        return;

    if (Creature* cAtt = attacker->ToCreature())
    {
        CreatureTemplate const* cInfo = cAtt->GetCreatureTemplate();
        if (IsAffixEligibleCreature(cAtt, cInfo))
        {
            bool isBoss = IsCreatureBossForEpicBosses(cAtt, cInfo);
            float mult = ComputeAffixOutDamageMult(cAtt, activeMask, isBoss);
            if (std::abs(mult - 1.0f) > 0.001f)
                damage = std::max<uint32>(1u, static_cast<uint32>(static_cast<double>(damage) * static_cast<double>(mult)));

            ApplyVampiricLifesteal(cAtt, damage, activeMask);
            ApplyNecroticHit(target, activeMask);
        }
    }

    if (Creature* cVic = target->ToCreature())
    {
        CreatureTemplate const* cInfo = cVic->GetCreatureTemplate();
        if (IsAffixEligibleCreature(cVic, cInfo))
        {
            bool isBoss = IsCreatureBossForEpicBosses(cVic, cInfo);
            float mult = ComputeAffixInDamageMult(cVic, activeMask, isBoss);
            if (std::abs(mult - 1.0f) > 0.001f)
                damage = std::max<uint32>(1u, static_cast<uint32>(static_cast<double>(damage) * static_cast<double>(mult)));
        }
    }
}

void Epic_Bosses_UnitScript::ModifySpellDamageTaken(Unit* target, Unit* attacker, int32& damage, SpellInfo const* /*spellInfo*/)
{
    if (!target || !attacker || damage <= 0)
        return;

    Map const* map = target->FindMap();
    if (!map)
        return;

    bool afxActive = false, afxExcl = false, afxCust = false;
    std::string afxSrc;
    uint8 activeMask = ResolveMapAffixMask(map, afxActive, afxExcl, afxCust, afxSrc);
    if (!afxActive || activeMask == 0)
        return;

    if (Creature* cAtt = attacker->ToCreature())
    {
        CreatureTemplate const* cInfo = cAtt->GetCreatureTemplate();
        if (IsAffixEligibleCreature(cAtt, cInfo))
        {
            bool isBoss = IsCreatureBossForEpicBosses(cAtt, cInfo);
            float mult = ComputeAffixOutDamageMult(cAtt, activeMask, isBoss);
            if (std::abs(mult - 1.0f) > 0.001f)
                damage = std::max<int32>(1, static_cast<int32>(static_cast<double>(damage) * static_cast<double>(mult)));

            ApplyVampiricLifesteal(cAtt, static_cast<uint32>(damage), activeMask);
        }
    }

    if (Creature* cVic = target->ToCreature())
    {
        CreatureTemplate const* cInfo = cVic->GetCreatureTemplate();
        if (IsAffixEligibleCreature(cVic, cInfo))
        {
            bool isBoss = IsCreatureBossForEpicBosses(cVic, cInfo);
            float mult = ComputeAffixInDamageMult(cVic, activeMask, isBoss);
            if (std::abs(mult - 1.0f) > 0.001f)
                damage = std::max<int32>(1, static_cast<int32>(static_cast<double>(damage) * static_cast<double>(mult)));
        }
    }
}

void Epic_Bosses_UnitScript::ModifyPeriodicDamageAurasTick(Unit* target, Unit* attacker, uint32& damage, SpellInfo const* /*spellInfo*/)
{
    if (!target || !attacker || damage == 0)
        return;

    Map const* map = target->FindMap();
    if (!map)
        return;

    bool afxActive = false, afxExcl = false, afxCust = false;
    std::string afxSrc;
    uint8 activeMask = ResolveMapAffixMask(map, afxActive, afxExcl, afxCust, afxSrc);
    if (!afxActive || activeMask == 0)
        return;

    if (Creature* cAtt = attacker->ToCreature())
    {
        CreatureTemplate const* cInfo = cAtt->GetCreatureTemplate();
        if (IsAffixEligibleCreature(cAtt, cInfo))
        {
            bool isBoss = IsCreatureBossForEpicBosses(cAtt, cInfo);
            float mult = ComputeAffixOutDamageMult(cAtt, activeMask, isBoss);
            if (std::abs(mult - 1.0f) > 0.001f)
                damage = std::max<uint32>(1u, static_cast<uint32>(static_cast<double>(damage) * static_cast<double>(mult)));
        }
    }

    if (Creature* cVic = target->ToCreature())
    {
        CreatureTemplate const* cInfo = cVic->GetCreatureTemplate();
        if (IsAffixEligibleCreature(cVic, cInfo))
        {
            bool isBoss = IsCreatureBossForEpicBosses(cVic, cInfo);
            float mult = ComputeAffixInDamageMult(cVic, activeMask, isBoss);
            if (std::abs(mult - 1.0f) > 0.001f)
                damage = std::max<uint32>(1u, static_cast<uint32>(static_cast<double>(damage) * static_cast<double>(mult)));
        }
    }
}

void Epic_Bosses_UnitScript::ModifyHealReceived(Unit* target, Unit* /*healer*/, uint32& addhealth, SpellInfo const* /*spellInfo*/)
{
    if (!target || addhealth == 0 || !target->IsInCombat())
        return;
    if (!target->IsPlayer() && !IsPlayerOwnedOrControlled(target))
        return;

    uint64 guid = target->GetGUID().GetRawValue();
    uint64 nowMs = GetSteadyNowMs();
    uint8 stacks = 0;

    {
        std::lock_guard<std::mutex> lock(EpicBossConfig::AffixRuntimeMutex);
        auto it = EpicBossConfig::PlayerNecroticStates.find(guid);
        if (it == EpicBossConfig::PlayerNecroticStates.end())
            return;
        if (it->second.ExpireMs <= nowMs)
        {
            EpicBossConfig::PlayerNecroticStates.erase(it);
            return;
        }
        stacks = it->second.Stacks;
    }

    if (stacks == 0)
        return;

    uint32 pctPerStack = 3;
    {
        std::shared_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        if (!EpicBossConfig::Enable || !EpicBossConfig::AffixesEnable)
            return;
        pctPerStack = EpicBossConfig::AffixNecroticPctPerStack;
    }

    uint32 totalRedPct = std::min<uint32>(90u, static_cast<uint32>(stacks) * pctPerStack);
    float mult = 1.0f - static_cast<float>(totalRedPct) / 100.0f;
    addhealth = std::max<uint32>(1u, static_cast<uint32>(static_cast<double>(addhealth) * static_cast<double>(mult)));
}

//--------------------------------------------------------------------------------------------------
// PlayerScript: Client Query Cache, Addon Sync & Instance Affix Entry Announcements
//--------------------------------------------------------------------------------------------------
void Epic_Bosses_PlayerScript::OnPlayerLogin(Player* player)
{
    if (!player)
        return;

    {
        std::lock_guard<std::mutex> lock(EpicBossConfig::QuerySyncMutex);
        EpicBossConfig::PlayerSentQueryRevision.erase(player->GetGUID().GetRawValue());
    }

    player->m_Events.AddEvent(new EpicBossPlayerConfigSyncEvent(player, 0), player->m_Events.CalculateTime(1000));
}

void Epic_Bosses_PlayerScript::OnPlayerLogout(Player* player)
{
    if (!player)
        return;

    uint64 guid = player->GetGUID().GetRawValue();
    {
        std::lock_guard<std::mutex> lock(EpicBossConfig::QuerySyncMutex);
        EpicBossConfig::PlayerSentQueryRevision.erase(guid);
    }
    {
        std::lock_guard<std::mutex> lock(EpicBossConfig::AddonMutex);
        EpicBossConfig::AddonSubscribers.erase(guid);
    }
    {
        std::lock_guard<std::mutex> lock(EpicBossConfig::AffixRuntimeMutex);
        EpicBossConfig::PlayerNecroticStates.erase(guid);
        EpicBossConfig::PlayerWeatherStates.erase(guid);
    }
}

void Epic_Bosses_PlayerScript::OnPlayerMapChanged(Player* player)
{
    if (!player)
        return;

    {
        std::lock_guard<std::mutex> lock(EpicBossConfig::QuerySyncMutex);
        EpicBossConfig::PlayerSentQueryRevision.erase(player->GetGUID().GetRawValue());
    }
    {
        std::lock_guard<std::mutex> lock(EpicBossConfig::AffixRuntimeMutex);
        EpicBossConfig::PlayerWeatherStates.erase(player->GetGUID().GetRawValue());
    }

    if (IsAddonSubscriber(player))
        SendAddonEnvSync(player);

    bool announce = false;
    {
        std::shared_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        announce = EpicBossConfig::Enable && EpicBossConfig::AffixesEnable && EpicBossConfig::AffixAnnounceOnEnter;
    }

    if (announce && !IsLikelyBotPlayer(player) && player->FindMap())
    {
        Map const* map = player->FindMap();
        bool isDun = false, isRaid = false, isBG = false;
        GetMapEnv(map, isDun, isRaid, isBG);
        if (isDun || isRaid)
        {
            bool act = false, excl = false, cust = false;
            std::string src;
            uint8 mask = ResolveMapAffixMask(map, act, excl, cust, src);
            if (act && mask != 0 && player->GetSession())
                ChatHandler(player->GetSession()).PSendSysMessage("|cffff8833[Epic Bosses]|r Active Instance Affixes ({}): {}", src, FormatAffixMaskNames(mask));
        }
    }

    player->m_Events.AddEvent(new EpicBossCallbackEvent(
        [player]()
        {
            if (player && player->IsInWorld())
                SyncAllActiveQueriesToPlayer(player);
        }
    ), player->m_Events.CalculateTime(1000));
}

//==================================================================================================
// CommandScript: .epicbosses (info, status, sync, toggle, set, affix, target)
//==================================================================================================

Acore::ChatCommands::ChatCommandTable epic_bosses_commandscript::GetCommands() const
{
    using namespace Acore::ChatCommands;

    static ChatCommandTable affixCommandTable =
    {
        { "list",   HandleAffixListCommand,   SEC_PLAYER,        Console::No },
        { "set",    HandleAffixSetCommand,    SEC_ADMINISTRATOR, Console::No },
        { "toggle", HandleAffixToggleCommand, SEC_ADMINISTRATOR, Console::No },
        { "reroll", HandleAffixRerollCommand, SEC_ADMINISTRATOR, Console::No },
        { "clear",  HandleAffixClearCommand,  SEC_ADMINISTRATOR, Console::No }
    };

    static ChatCommandTable targetCommandTable =
    {
        { "aura",       HandleTargetAuraCommand,       SEC_ADMINISTRATOR, Console::No },
        { "appearance", HandleTargetAppearanceCommand, SEC_ADMINISTRATOR, Console::No },
        { "rename",     HandleTargetRenameCommand,     SEC_ADMINISTRATOR, Console::No },
        { "type",       HandleTargetTypeCommand,       SEC_ADMINISTRATOR, Console::No },
        { "blockai",    HandleTargetBlockAICommand,    SEC_ADMINISTRATOR, Console::No },
        { "weather",    HandleTargetWeatherCommand,    SEC_ADMINISTRATOR, Console::No },
        { "shake",      HandleTargetShakeCommand,      SEC_ADMINISTRATOR, Console::No },
        { "sound",      HandleTargetSoundCommand,      SEC_ADMINISTRATOR, Console::No },
        { "yell",       HandleTargetYellCommand,       SEC_ADMINISTRATOR, Console::No },
        { "transmog",    HandleTargetTransmogCommand,    SEC_ADMINISTRATOR, Console::No },
        { "weapons",     HandleTargetWeaponsCommand,     SEC_ADMINISTRATOR, Console::No },
        { "spell",       HandleTargetSpellCommand,       SEC_ADMINISTRATOR, Console::No },
        { "aggroreset",  HandleTargetAggroResetCommand,  SEC_ADMINISTRATOR, Console::No },
        { "forceboss",   HandleTargetForceBossCommand,   SEC_ADMINISTRATOR, Console::No },
        { "excludeimm",  HandleTargetExcludeImmCommand,  SEC_ADMINISTRATOR, Console::No },
        { "excludeelem", HandleTargetExcludeElemCommand, SEC_ADMINISTRATOR, Console::No },
        { "clear",       HandleTargetClearCommand,       SEC_ADMINISTRATOR, Console::No }
    };

    static ChatCommandTable rootTable =
    {
        { "info",   HandleInfoCommand,   SEC_PLAYER,        Console::No },
        { "status", HandleStatusCommand, SEC_PLAYER,        Console::No },
        { "sync",   HandleSyncCommand,   SEC_PLAYER,        Console::No },
        { "toggle", HandleToggleCommand, SEC_ADMINISTRATOR, Console::No },
        { "set",    HandleSetCommand,    SEC_ADMINISTRATOR, Console::No },
        { "affix",  affixCommandTable },
        { "target", targetCommandTable }
    };

    static ChatCommandTable commandTable = { { "epicbosses", rootTable } };
    return commandTable;
}

bool epic_bosses_commandscript::HandleInfoCommand(ChatHandler* handler)
{
    Player* player = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr;

    bool modOn, afxOn, afxDun, afxRaid, afxOW, immOn, vElem, tElem;
    uint32 rotMode, afxCount, vMask, tMask;
    size_t nAuras, nSpells, nApp, nRen, nTypes, nBlockAI;
    {
        std::shared_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        modOn    = EpicBossConfig::Enable;
        afxOn    = EpicBossConfig::AffixesEnable;
        afxDun   = EpicBossConfig::AffixAffectDungeons;
        afxRaid  = EpicBossConfig::AffixAffectRaids;
        afxOW    = EpicBossConfig::AffixAffectOverworld;
        rotMode  = EpicBossConfig::AffixRotationMode;
        afxCount = EpicBossConfig::AffixCount;
        immOn    = EpicBossConfig::ImmunitiesEnable;
        vElem    = EpicBossConfig::VanillaRemoveElementalImmunities;
        vMask    = EpicBossConfig::VanillaElementalImmunitySchoolMask;
        tElem    = EpicBossConfig::TBCRemoveElementalImmunities;
        tMask    = EpicBossConfig::TBCElementalImmunitySchoolMask;
        nAuras   = EpicBossConfig::Auras.size();
        nSpells  = EpicBossConfig::Spells.size();
        nApp     = EpicBossConfig::Appearances.size();
        nRen     = EpicBossConfig::Renames.size();
        nTypes   = EpicBossConfig::CreatureTypes.size();
        nBlockAI = EpicBossConfig::BlockNativeAICreatures.size();
    }

    char const* rotStr = (rotMode == 0) ? "Fixed" : ((rotMode == 1) ? "Per-Instance" : ((rotMode == 2) ? "Daily" : "Weekly"));

    handler->PSendSysMessage("--- Epic Bosses Module Info ---");
    handler->PSendSysMessage("Status: {} | Immunities: {} | V.ElemStrip: {} (Mask {}) | T.ElemStrip: {} (Mask {})",
        modOn ? "ENABLED" : "DISABLED", immOn ? "ON" : "OFF",
        vElem ? "ON" : "OFF", vMask, tElem ? "ON" : "OFF", tMask);
    handler->PSendSysMessage("Affixes -> {} | Mode: {} ({}) | Dun: {} | Raid: {} | OW: {}",
        afxOn ? "ON" : "OFF", rotStr, afxCount,
        afxDun ? "YES" : "NO", afxRaid ? "YES" : "NO", afxOW ? "YES" : "NO");

    if (player && player->FindMap())
    {
        bool act = false, excl = false, cust = false;
        std::string src;
        uint8 mask = ResolveMapAffixMask(player->FindMap(), act, excl, cust, src);
        handler->PSendSysMessage("Current Zone Affixes -> {} [{}]",
            act ? FormatAffixMaskNames(mask) : (excl ? "Excluded Map" : "Inactive Here"), src);
    }

    bool wOn = true, shOn = true, shAll = false;
    uint32 wIn = 6, wOut = 8, shPct = 100, shEv = 3;
    {
        std::shared_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        wOn = EpicBossConfig::WeatherEnable; wIn = EpicBossConfig::WeatherFadeInSec; wOut = EpicBossConfig::WeatherFadeOutSec;
        shOn = EpicBossConfig::CameraShakeEnable; shPct = EpicBossConfig::ShakeIntensityPct; shEv = EpicBossConfig::ShakeEvents; shAll = EpicBossConfig::ShakeAllBosses;
    }
    handler->PSendSysMessage("Atmosphere -> Weather: {} (In {}s / Out {}s) | CamShake: {} ({}%, Events {}, AllBosses: {})",
        wOn ? "ON" : "OFF", wIn, wOut, shOn ? "ON" : "OFF", shPct, shEv, shAll ? "YES" : "NO");
    handler->PSendSysMessage("Configured Entries -> Auras: {} | Spells: {} | Appearances: {} | Renames: {} | Types: {} | BlockAI: {}",
        nAuras, nSpells, nApp, nRen, nTypes, nBlockAI);
    return true;
}

bool epic_bosses_commandscript::HandleStatusCommand(ChatHandler* handler)
{
    Creature* creature = handler->getSelectedCreature();
    if (!creature)
    {
        handler->PSendSysMessage("You must select a creature.");
        return false;
    }

    CreatureTemplate const* cInfo = creature->GetCreatureTemplate();
    if (!cInfo)
        return false;

    uint64 guid = creature->GetGUID().GetRawValue();
    bool isBoss = IsCreatureBossForEpicBosses(creature, cInfo);

    uint8 bolStacks = 0;
    {
        std::lock_guard<std::mutex> lock(EpicBossConfig::AffixRuntimeMutex);
        auto it = EpicBossConfig::CreatureBolsteringStacks.find(guid);
        if (it != EpicBossConfig::CreatureBolsteringStacks.end())
            bolStacks = it->second;
    }

    bool act = false, excl = false, cust = false;
    std::string src;
    uint8 mask = ResolveMapAffixMask(creature->FindMap(), act, excl, cust, src);

    handler->PSendSysMessage("--- Epic Bosses Target Status ---");
    handler->PSendSysMessage("Name: {} (Entry: {} | DiffEntry: {} | Exp: {} | Boss: {} | Type: {})",
        creature->GetName(), creature->GetEntry(), cInfo->Entry,
        static_cast<uint32>(cInfo->expansion), isBoss ? "YES" : "NO", static_cast<uint32>(cInfo->type));
    handler->PSendSysMessage("Zone Affixes: {} [{}] | Bolstering Stacks: {}",
        act ? FormatAffixMaskNames(mask) : "Inactive", src, static_cast<uint32>(bolStacks));

    if (Player* caller = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr)
        if (IsAddonSubscriber(caller))
            SendAddonTargetSync(caller, creature);
    return true;
}

bool epic_bosses_commandscript::HandleSyncCommand(ChatHandler* handler, Optional<std::string> subArg)
{
    Player* player = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr;
    if (!player)
        return true;

    bool targetOnly = subArg && (ToLowerCopy(*subArg) == "target");
    Creature* selected = handler->getSelectedCreature();
    RegisterAddonSubscriber(player, selected, targetOnly);
    return true;
}

bool epic_bosses_commandscript::HandleToggleCommand(ChatHandler* handler)
{
    bool newState = false;
    {
        std::unique_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        EpicBossConfig::Enable = !EpicBossConfig::Enable;
        newState = EpicBossConfig::Enable;
    }

    ApplyOrRevertRAMCreatureTemplateOverrides();
    EpicBossConfig::ConfigRevision.fetch_add(1, std::memory_order_release);
    BroadcastAddonStateToAll();
    handler->PSendSysMessage("Epic Bosses is now: {}", newState ? "ENABLED" : "DISABLED");
    return true;
}

bool epic_bosses_commandscript::HandleSetCommand(ChatHandler* handler, Optional<std::string> keyArg, Optional<std::string> valArg)
{
    if (!keyArg)
    {
        handler->PSendSysMessage("Usage: .epicbosses set <key> [value]");
        handler->PSendSysMessage("Subsystems: auras, sounds, shake, transmog, yells, weather, spells, aggroreset, appearance, rename, creaturetype, blockai");
        handler->PSendSysMessage("Atmosphere FX: weatherin, weatherout, weathersteps, weatherpct, weatherrad, shakepct, shakedur, shakepulses, shakeevents, shakeallbosses, testshake [pct], testweather [1|2|3|86|0]");
        handler->PSendSysMessage("Immunities: immunities, vstun, vsilence, vcc, vmove, vdisarm, velem, velemnonboss, velemmask, telem, telemnonboss, telemmask");
        handler->PSendSysMessage("Affixes: affixes, affixdungeons, affixraids, affixoverworld, affixannounce, affixrotation (0-3), affixcount (1-4), affixpool <list|all|none>, affixfixed <list|none>");
        handler->PSendSysMessage("Affix Values: fortdmg, fortred, tyrdmg, tyrred, raghp, ragdmg, bolrad, boldmg, bolred, bolmax, vamppct, vampcap, necpct, necmax, necdur, sangrad, sangheal, sangdmg, volsec, voldmg");
        return true;
    }

    std::string key = ToLowerCopy(TrimString(*keyArg));
    std::string valStr = valArg ? TrimString(*valArg) : "";
    std::string valLower = ToLowerCopy(valStr);

    if (key == "testshake")
    {
        Player* p = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr;
        if (!p) return false;
        float mult = 1.0f;
        if (!valStr.empty()) { try { mult = std::clamp(std::stof(valStr) / 100.0f, 0.2f, 3.0f); } catch (...) {} }
        TriggerPlayerCameraShake(p, 65u, 1u, mult);
        handler->PSendSysMessage("|cffff8833[Epic Bosses]|r Triggered test Camera Shake (x{:.2f}).", mult);
        return true;
    }
    if (key == "testweather")
    {
        Player* p = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr;
        if (!p) return false;
        uint32 wType = 1u;
        if (!valStr.empty())
        {
            if (valLower == "clear" || valLower == "off" || valLower == "0") wType = 0u;
            else if (valLower == "rain") wType = 1u;
            else if (valLower == "snow") wType = 2u;
            else if (valLower == "sand" || valLower == "sandstorm") wType = 3u;
            else if (valLower == "thunder" || valLower == "thunders") wType = 86u;
            else { try { wType = static_cast<uint32>(std::stoul(valStr)); } catch (...) { wType = 1u; } }
        }
        if (wType == 0u)
        {
            StartPlayerWeatherFadeOut(p, 0);
            handler->PSendSysMessage("|cffff8833[Epic Bosses]|r Smoothly fading weather back to clear sky...");
        }
        else
        {
            StartPlayerWeatherFadeIn(p, wType, 0.85f, 0);
            handler->PSendSysMessage("|cffff8833[Epic Bosses]|r Smoothly fading in test weather type {} (use '.epicbosses set testweather 0' to fade out).", wType);
        }
        return true;
    }

    auto parseBool = [&](bool current, bool& outVal) -> bool
    {
        if (valLower.empty() || valLower == "toggle") { outVal = !current; return true; }
        if (valLower == "1" || valLower == "on" || valLower == "true" || valLower == "yes") { outVal = true; return true; }
        if (valLower == "0" || valLower == "off" || valLower == "false" || valLower == "no") { outVal = false; return true; }
        return false;
    };

    auto parseUInt = [&](uint32 minV, uint32 maxV, uint32& outVal) -> bool
    {
        if (valStr.empty()) return false;
        try
        {
            unsigned long parsed = std::stoul(valStr);
            outVal = std::clamp<uint32>(static_cast<uint32>(parsed), minV, maxV);
            return true;
        }
        catch (...) { return false; }
    };

    bool needsTemplateRefresh = false;
    bool needsRevisionBump = false;
    std::string msg;

    {
        std::unique_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);

        auto toggleBool = [&](bool& field, char const* label, bool bumpRev, bool tplRefresh) -> bool
        {
            bool b = false;
            if (!parseBool(field, b)) { handler->PSendSysMessage("Expected on/off/toggle."); return false; }
            field = b;
            needsRevisionBump = bumpRev;
            needsTemplateRefresh = tplRefresh;
            msg = std::string(label) + " is now " + (b ? "ON" : "OFF");
            return true;
        };

        auto setUInt = [&](uint32& field, uint32 minV, uint32 maxV, char const* label, bool bumpRev, bool tplRefresh) -> bool
        {
            uint32 v = field;
            if (!parseUInt(minV, maxV, v)) { handler->PSendSysMessage("Invalid value (expected {}-{}).", minV, maxV); return false; }
            field = v;
            needsRevisionBump = bumpRev;
            needsTemplateRefresh = tplRefresh;
            msg = std::string(label) + " set to " + std::to_string(v);
            return true;
        };

        struct BoolOpt { char const* Key; bool* Field; char const* Label; bool BumpRev; bool TplRefresh; };
        struct UIntOpt { char const* Key; uint32* Field; uint32 MinV; uint32 MaxV; char const* Label; bool BumpRev; bool TplRefresh; };

        static const BoolOpt boolOpts[] = {
            { "auras",          &EpicBossConfig::AurasEnable,                                   "Auras",                             true,  false },
            { "sounds",         &EpicBossConfig::SoundsEnable,                                  "Sounds",                            false, false },
            { "shake",          &EpicBossConfig::CameraShakeEnable,                             "CameraShake",                       false, false },
            { "shakeallbosses", &EpicBossConfig::ShakeAllBosses,                                "CameraShake.AllBosses",             false, false },
            { "transmog",       &EpicBossConfig::TransmogEnable,                                "Transmog",                          false, false },
            { "yells",          &EpicBossConfig::YellsEnable,                                   "Yells",                             false, false },
            { "weather",        &EpicBossConfig::WeatherEnable,                                 "Weather",                           false, false },
            { "spells",         &EpicBossConfig::SpellsEnable,                                  "Spells",                            true,  false },
            { "aggroreset",     &EpicBossConfig::AggroResetEnable,                              "AggroReset",                        true,  false },
            { "appearance",     &EpicBossConfig::AppearanceEnable,                              "Appearance",                        true,  false },
            { "rename",         &EpicBossConfig::RenameEnable,                                  "Rename",                            true,  true  },
            { "creaturetype",   &EpicBossConfig::CreatureTypeEnable,                            "CreatureType",                      true,  true  },
            { "blockai",        &EpicBossConfig::BlockNativeAIEnable,                           "BlockNativeAI",                     true,  false },
            { "immunities",     &EpicBossConfig::ImmunitiesEnable,                              "Immunities",                        true,  true  },
            { "vstun",          &EpicBossConfig::VanillaBossStunImmunity,                       "Vanilla.Stun",                      true,  false },
            { "vsilence",       &EpicBossConfig::VanillaBossSilenceInterruptImmunity,           "Vanilla.SilenceInterrupt",          true,  false },
            { "vcc",            &EpicBossConfig::VanillaBossCrowdControlImmunity,               "Vanilla.CrowdControl",              true,  false },
            { "vmove",          &EpicBossConfig::VanillaBossMovementImmunity,                   "Vanilla.Movement",                  true,  false },
            { "vdisarm",        &EpicBossConfig::VanillaBossDisarmImmunity,                     "Vanilla.Disarm",                    true,  false },
            { "velem",          &EpicBossConfig::VanillaRemoveElementalImmunities,              "Vanilla.RemoveElementalImmunities", true,  true  },
            { "velemnonboss",   &EpicBossConfig::VanillaRemoveElementalImmunitiesAffectNonBosses,"Vanilla.Elem.AffectNonBosses",     true,  true  },
            { "telem",          &EpicBossConfig::TBCRemoveElementalImmunities,                  "TBC.RemoveElementalImmunities",     true,  true  },
            { "telemnonboss",   &EpicBossConfig::TBCRemoveElementalImmunitiesAffectNonBosses,   "TBC.Elem.AffectNonBosses",          true,  true  },
            { "affixes",        &EpicBossConfig::AffixesEnable,                                 "Affixes.Enable",                    false, false },
            { "affixdungeons",  &EpicBossConfig::AffixAffectDungeons,                           "Affixes.AffectDungeons",            false, false },
            { "affixraids",     &EpicBossConfig::AffixAffectRaids,                              "Affixes.AffectRaids",               false, false },
            { "affixoverworld", &EpicBossConfig::AffixAffectOverworld,                          "Affixes.AffectOverworld",           false, false },
            { "affixannounce",  &EpicBossConfig::AffixAnnounceOnEnter,                          "Affixes.AnnounceOnEnter",           false, false },
        };

        static const UIntOpt uintOpts[] = {
            { "weatherin",      &EpicBossConfig::WeatherFadeInSec,                  0u,   30u,   "Weather.FadeInSec",        false, false },
            { "weatherout",     &EpicBossConfig::WeatherFadeOutSec,                 0u,   30u,   "Weather.FadeOutSec",       false, false },
            { "weathersteps",   &EpicBossConfig::WeatherSteps,                      1u,   12u,   "Weather.Steps",            false, false },
            { "weatherpct",     &EpicBossConfig::WeatherIntensityPct,               20u,  150u,  "Weather.IntensityPct",     false, false },
            { "weatherrad",     &EpicBossConfig::WeatherRadius,                     40u,  250u,  "Weather.Radius",           false, false },
            { "shakepct",       &EpicBossConfig::ShakeIntensityPct,                 10u,  300u,  "CameraShake.IntensityPct", false, false },
            { "shakedur",       &EpicBossConfig::ShakeDurationMs,                   300u, 5000u, "CameraShake.DurationMs",   false, false },
            { "shakepulses",    &EpicBossConfig::ShakePulses,                       1u,   5u,    "CameraShake.Pulses",       false, false },
            { "shakeevents",    &EpicBossConfig::ShakeEvents,                       0u,   7u,    "CameraShake.Events",       false, false },
            { "velemmask",      &EpicBossConfig::VanillaElementalImmunitySchoolMask,0u,   127u,  "Vanilla.Elem.SchoolMask",  true,  true  },
            { "telemmask",      &EpicBossConfig::TBCElementalImmunitySchoolMask,    0u,   127u,  "TBC.Elem.SchoolMask",      true,  true  },
            { "affixrotation",  &EpicBossConfig::AffixRotationMode,                 0u,   3u,    "Affixes.RotationMode",     false, false },
            { "affixcount",     &EpicBossConfig::AffixCount,                        1u,   4u,    "Affixes.Count",            false, false },
            { "fortdmg",        &EpicBossConfig::AffixFortifiedDmgPct,              0u,   200u,  "Fortified.DmgPct",         false, false },
            { "fortred",        &EpicBossConfig::AffixFortifiedRedPct,              0u,   80u,   "Fortified.RedPct",         false, false },
            { "tyrdmg",         &EpicBossConfig::AffixTyrannicalDmgPct,             0u,   200u,  "Tyrannical.DmgPct",        false, false },
            { "tyrred",         &EpicBossConfig::AffixTyrannicalRedPct,             0u,   80u,   "Tyrannical.RedPct",        false, false },
            { "raghp",          &EpicBossConfig::AffixRagingHpPct,                  5u,   95u,   "Raging.HpPct",             false, false },
            { "ragdmg",         &EpicBossConfig::AffixRagingDmgPct,                 0u,   200u,  "Raging.DmgPct",            false, false },
            { "bolrad",         &EpicBossConfig::AffixBolsteringRadius,             5u,   100u,  "Bolstering.Radius",        false, false },
            { "boldmg",         &EpicBossConfig::AffixBolsteringDmgPct,             0u,   100u,  "Bolstering.DmgPct",        false, false },
            { "bolred",         &EpicBossConfig::AffixBolsteringRedPct,             0u,   50u,   "Bolstering.RedPct",        false, false },
            { "bolmax",         &EpicBossConfig::AffixBolsteringMaxStacks,          1u,   20u,   "Bolstering.MaxStacks",     false, false },
            { "vamppct",        &EpicBossConfig::AffixVampiricHealPct,              0u,   200u,  "Vampiric.HealPct",         false, false },
            { "vampcap",        &EpicBossConfig::AffixVampiricCapPct,               1u,   50u,   "Vampiric.CapPct",          false, false },
            { "necpct",         &EpicBossConfig::AffixNecroticPctPerStack,          1u,   25u,   "Necrotic.PctPerStack",     false, false },
            { "necmax",         &EpicBossConfig::AffixNecroticMaxStacks,            1u,   50u,   "Necrotic.MaxStacks",       false, false },
            { "necdur",         &EpicBossConfig::AffixNecroticDurationSec,          2u,   30u,   "Necrotic.DurationSec",     false, false },
            { "sangrad",        &EpicBossConfig::AffixSanguineRadius,               3u,   40u,   "Sanguine.Radius",          false, false },
            { "sangheal",       &EpicBossConfig::AffixSanguineHealPct,              0u,   50u,   "Sanguine.HealPct",         false, false },
            { "sangdmg",        &EpicBossConfig::AffixSanguineDmgPct,               0u,   50u,   "Sanguine.DmgPct",          false, false },
            { "volsec",         &EpicBossConfig::AffixVolcanicIntervalSec,          3u,   60u,   "Volcanic.IntervalSec",     false, false },
            { "voldmg",         &EpicBossConfig::AffixVolcanicDmgPct,               1u,   50u,   "Volcanic.DmgPct",          false, false },
        };

        bool handled = false;
        bool ok = false;
        for (auto const& o : boolOpts)
        {
            if (key == o.Key) { ok = toggleBool(*o.Field, o.Label, o.BumpRev, o.TplRefresh); handled = true; break; }
        }
        if (!handled)
        {
            for (auto const& o : uintOpts)
            {
                if (key == o.Key) { ok = setUInt(*o.Field, o.MinV, o.MaxV, o.Label, o.BumpRev, o.TplRefresh); handled = true; break; }
            }
        }
        if (!handled && key == "affixpool")
        {
            if (valStr.empty()) { handler->PSendSysMessage("Usage: .epicbosses set affixpool <all|none|fortified,tyrannical,raging,bolstering,vampiric,necrotic,sanguine,volcanic>"); return false; }
            EpicBossConfig::AffixPoolMask = ParseAffixListToMask(valStr);
            msg = "Affixes.Pool set to " + FormatAffixMaskNames(EpicBossConfig::AffixPoolMask);
            ok = true; handled = true;
        }
        if (!handled && key == "affixfixed")
        {
            if (valStr.empty()) { handler->PSendSysMessage("Usage: .epicbosses set affixfixed <none|fortified,raging,...>"); return false; }
            EpicBossConfig::AffixFixedMask = ParseAffixListToMask(valStr);
            msg = "Affixes.FixedList set to " + FormatAffixMaskNames(EpicBossConfig::AffixFixedMask);
            ok = true; handled = true;
        }
        if (!handled && key == "affixexcludemap")
        {
            Player* p = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr;
            uint32 mapId = 0u;
            if (!valStr.empty()) { try { mapId = static_cast<uint32>(std::stoul(valStr)); } catch (...) { mapId = 0u; } }
            else if (p && p->FindMap()) mapId = p->FindMap()->GetId();
            if (mapId == 0u && (!p || !p->FindMap())) { handler->PSendSysMessage("Could not determine Map ID."); return false; }
            bool nowExcluded = false;
            if (EpicBossConfig::AffixExcludedMaps.count(mapId) > 0)
                EpicBossConfig::AffixExcludedMaps.erase(mapId);
            else
            {
                EpicBossConfig::AffixExcludedMaps.insert(mapId);
                nowExcluded = true;
            }
            msg = "Map " + std::to_string(mapId) + (nowExcluded ? " excluded from Affixes" : " re-enabled for Affixes");
            ok = true; handled = true;
        }
        if (!handled)
        {
            handler->PSendSysMessage("Unknown setting '{}'. Run '.epicbosses set' to list all keys.", key);
            return false;
        }
        if (!ok)
            return false;
    }

    if (needsTemplateRefresh)
        ApplyOrRevertRAMCreatureTemplateOverrides();
    if (needsRevisionBump)
        EpicBossConfig::ConfigRevision.fetch_add(1, std::memory_order_release);

    handler->PSendSysMessage("Epic Bosses: {}", msg);
    BroadcastAddonStateToAll();
    return true;
}

bool epic_bosses_commandscript::HandleAffixListCommand(ChatHandler* handler)
{
    Player* player = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr;
    handler->PSendSysMessage("--- Epic Bosses Affixes ---");
    handler->PSendSysMessage("Available: fortified, tyrannical, raging, bolstering, vampiric, necrotic, sanguine, volcanic");
    if (player && player->FindMap())
    {
        bool act = false, excl = false, cust = false;
        std::string src;
        uint8 mask = ResolveMapAffixMask(player->FindMap(), act, excl, cust, src);
        handler->PSendSysMessage("Active Here: {} [{}]", act ? FormatAffixMaskNames(mask) : "Inactive", src);
    }
    return true;
}

bool epic_bosses_commandscript::HandleAffixSetCommand(ChatHandler* handler, Optional<Acore::ChatCommands::Tail> listArg)
{
    Player* player = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr;
    if (!player || !player->FindMap())
        return false;

    if (!listArg)
    {
        handler->PSendSysMessage("Usage: .epicbosses affix set <affix1,affix2,...|none|all>");
        return true;
    }

    uint8 mask = ParseAffixListToMask(std::string(*listArg));
    uint32 instId = player->FindMap()->GetInstanceId();

    {
        std::lock_guard<std::mutex> lock(EpicBossConfig::AffixRuntimeMutex);
        EpicBossConfig::InstanceAffixOverrides[instId] = mask;
    }

    if (mask != 0)
    {
        std::unique_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        if (!EpicBossConfig::AffixesEnable)
            EpicBossConfig::AffixesEnable = true;
    }

    handler->PSendSysMessage("Epic Bosses: Active affixes here set to: {}", FormatAffixMaskNames(mask));
    BroadcastAddonStateToAll();
    return true;
}

bool epic_bosses_commandscript::HandleAffixToggleCommand(ChatHandler* handler, Optional<std::string> affixArg)
{
    Player* player = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr;
    if (!player || !player->FindMap())
        return false;

    if (!affixArg)
    {
        handler->PSendSysMessage("Usage: .epicbosses affix toggle <fortified|tyrannical|raging|bolstering|vampiric|necrotic|sanguine|volcanic>");
        return true;
    }

    uint8 bit = ParseAffixNameToBit(*affixArg);
    if (bit == 0)
    {
        handler->PSendSysMessage("Unknown affix '{}'.", *affixArg);
        return false;
    }

    Map const* map = player->FindMap();
    uint32 instId = map->GetInstanceId();

    bool act = false, excl = false, cust = false;
    std::string src;
    uint8 currentMask = ResolveMapAffixMask(map, act, excl, cust, src);

    if (!act)
    {
        uint8 newFixed = 0;
        {
            std::unique_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
            EpicBossConfig::AffixFixedMask ^= bit;
            newFixed = EpicBossConfig::AffixFixedMask;
        }
        handler->PSendSysMessage("Epic Bosses: Fixed affix list is now: {}", FormatAffixMaskNames(newFixed));
        BroadcastAddonStateToAll();
        return true;
    }

    uint8 newMask = currentMask ^ bit;
    {
        std::lock_guard<std::mutex> lock(EpicBossConfig::AffixRuntimeMutex);
        EpicBossConfig::InstanceAffixOverrides[instId] = newMask;
    }

    handler->PSendSysMessage("Epic Bosses: Active affixes here: {}", FormatAffixMaskNames(newMask));
    BroadcastAddonStateToAll();
    return true;
}

bool epic_bosses_commandscript::HandleAffixRerollCommand(ChatHandler* handler, Optional<uint32> countArg)
{
    Player* player = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr;
    if (!player || !player->FindMap())
        return false;

    uint8 poolMask = 0xFF;
    uint32 count = 2;
    {
        std::shared_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        poolMask = EpicBossConfig::AffixPoolMask;
        count = countArg ? std::clamp<uint32>(*countArg, 1u, 4u) : EpicBossConfig::AffixCount;
    }

    uint8 rolled = RollAffixesFromPool(poolMask, count, 0);
    uint32 instId = player->FindMap()->GetInstanceId();
    {
        std::lock_guard<std::mutex> lock(EpicBossConfig::AffixRuntimeMutex);
        EpicBossConfig::InstanceAffixOverrides[instId] = rolled;
    }

    handler->PSendSysMessage("Epic Bosses: Rerolled affixes here -> {}", FormatAffixMaskNames(rolled));
    BroadcastAddonStateToAll();
    return true;
}

bool epic_bosses_commandscript::HandleAffixClearCommand(ChatHandler* handler)
{
    Player* player = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr;
    if (!player || !player->FindMap())
        return false;

    uint32 instId = player->FindMap()->GetInstanceId();
    {
        std::lock_guard<std::mutex> lock(EpicBossConfig::AffixRuntimeMutex);
        EpicBossConfig::InstanceAffixOverrides.erase(instId);
        EpicBossConfig::InstanceAffixRolled.erase(instId);
    }

    handler->PSendSysMessage("Epic Bosses: Cleared custom affix override for this zone/instance.");
    BroadcastAddonStateToAll();
    return true;
}

bool epic_bosses_commandscript::HandleTargetAuraCommand(ChatHandler* handler, Optional<uint32> spellIdArg)
{
    Creature* creature = handler->getSelectedCreature();
    if (!creature) { handler->PSendSysMessage("Select a creature first."); return false; }

    uint32 entry = creature->GetEntry();
    uint32 newSpell = spellIdArg ? *spellIdArg : 0u;
    uint32 oldSpell = 0u;

    {
        std::unique_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        auto it = EpicBossConfig::Auras.find(entry);
        if (it != EpicBossConfig::Auras.end())
            oldSpell = it->second;

        if (newSpell > 0)
        {
            EpicBossConfig::AurasEnable = true;
            EpicBossConfig::Auras[entry] = newSpell;
        }
        else
        {
            EpicBossConfig::Auras.erase(entry);
        }
    }

    if (oldSpell > 0)
    {
        creature->RemoveAurasDueToSpell(oldSpell);
        creature->RemoveAurasDueToSpell(ResolveLevelScaledSpellId(oldSpell, creature->GetLevel()));
    }
    if (newSpell > 0)
    {
        uint32 resolvedNew = ResolveLevelScaledSpellId(newSpell, creature->GetLevel());
        if (!creature->HasAura(resolvedNew))
            creature->CastSpell(creature, resolvedNew, true);
    }

    EpicBossConfig::ConfigRevision.fetch_add(1, std::memory_order_release);
    handler->PSendSysMessage("Epic Bosses: Entry {} cosmetic aura {}.", entry, newSpell > 0 ? ("set to " + std::to_string(newSpell)) : "cleared");
    if (Player* p = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr)
    {
        SendAddonStateSync(p);
        SendAddonTargetSync(p, creature);
    }
    return true;
}

bool epic_bosses_commandscript::HandleTargetAppearanceCommand(ChatHandler* handler, Optional<std::string> modelArg, Optional<float> scaleArg, Optional<uint32> weaponModeArg)
{
    Creature* creature = handler->getSelectedCreature();
    if (!creature) { handler->PSendSysMessage("Select a creature first."); return false; }

    uint32 entry = creature->GetEntry();
    if (!modelArg || ToLowerCopy(TrimString(*modelArg)) == "clear" || ToLowerCopy(TrimString(*modelArg)) == "reset")
    {
        {
            std::unique_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
            EpicBossConfig::Appearances.erase(entry);
        }
        EpicBossConfig::ConfigRevision.fetch_add(1, std::memory_order_release);
        ApplyOrRevertCreatureRPState(creature, true);
        handler->PSendSysMessage("Epic Bosses: Cleared live appearance override on Entry {}.", entry);
    }
    else
    {
        std::string tok = TrimString(*modelArg);
        AppearanceData data;
        try
        {
            if (tok[0] == 'e' || tok[0] == 'E')
            {
                data.IsCreatureEntry = true;
                data.TargetID = static_cast<uint32>(std::stoul(tok.substr(1)));
            }
            else
            {
                data.IsCreatureEntry = false;
                data.TargetID = static_cast<uint32>(std::stoul(tok));
            }
        }
        catch (...)
        {
            handler->PSendSysMessage("Invalid model token '{}'. Use DisplayID, eEntryID, 0, or clear.", tok);
            return false;
        }
        data.Scale = scaleArg ? std::clamp(*scaleArg, 0.0f, 15.0f) : 0.0f;
        data.WeaponMode = weaponModeArg ? static_cast<uint8>(std::min<uint32>(*weaponModeArg, 2u)) : 0u;

        {
            std::unique_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
            EpicBossConfig::AppearanceEnable = true;
            EpicBossConfig::Appearances[entry] = data;
        }
        EpicBossConfig::ConfigRevision.fetch_add(1, std::memory_order_release);
        ApplyOrRevertCreatureRPState(creature, true);
        EnsureRPSyncEventAttached(creature);
        handler->PSendSysMessage("Epic Bosses: Updated live appearance on Entry {} (Target={}, Scale={:.2f}).", entry, tok, data.Scale);
    }

    if (Player* p = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr)
    {
        SendAddonStateSync(p);
        SendAddonTargetSync(p, creature);
    }
    return true;
}

bool epic_bosses_commandscript::HandleTargetRenameCommand(ChatHandler* handler, Optional<Acore::ChatCommands::Tail> textArg)
{
    Creature* creature = handler->getSelectedCreature();
    if (!creature) { handler->PSendSysMessage("Select a creature first."); return false; }

    uint32 entry = creature->GetEntry();
    std::string raw = textArg ? TrimString(std::string(*textArg)) : "";
    std::string low = ToLowerCopy(raw);

    if (raw.empty() || low == "clear" || low == "reset")
    {
        {
            std::unique_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
            EpicBossConfig::Renames.erase(entry);
        }
        ApplyOrRevertRAMCreatureTemplateOverrides();
        EpicBossConfig::ConfigRevision.fetch_add(1, std::memory_order_release);
        ApplyOrRevertCreatureRPState(creature, true);
        handler->PSendSysMessage("Epic Bosses: Restored original name on Entry {}.", entry);
    }
    else
    {
        RenameData data;
        size_t pipe = raw.find('|');
        if (pipe != std::string::npos)
        {
            data.Name = TrimString(raw.substr(0, pipe));
            data.SubName = TrimString(raw.substr(pipe + 1));
            data.HasCustomSubName = true;
        }
        else
        {
            data.Name = raw;
            data.HasCustomSubName = false;
        }

        {
            std::unique_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
            EpicBossConfig::RenameEnable = true;
            EpicBossConfig::Renames[entry] = data;
        }
        ApplyOrRevertRAMCreatureTemplateOverrides();
        EpicBossConfig::ConfigRevision.fetch_add(1, std::memory_order_release);
        ApplyOrRevertCreatureRPState(creature, true);
        EnsureRPSyncEventAttached(creature);
        handler->PSendSysMessage("Epic Bosses: Renamed Entry {} in RAM to '{}'.", entry, data.Name);
    }

    if (Player* p = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr)
    {
        SendAddonStateSync(p);
        SendAddonTargetSync(p, creature);
    }
    return true;
}

bool epic_bosses_commandscript::HandleTargetTypeCommand(ChatHandler* handler, Optional<uint32> typeIdArg)
{
    Creature* creature = handler->getSelectedCreature();
    if (!creature) { handler->PSendSysMessage("Select a creature first."); return false; }

    uint32 entry = creature->GetEntry();
    uint32 typeId = typeIdArg ? *typeIdArg : 0u;

    {
        std::unique_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        if (typeId >= 1u && typeId <= 13u)
        {
            EpicBossConfig::CreatureTypeEnable = true;
            EpicBossConfig::CreatureTypes[entry] = typeId;
        }
        else
        {
            EpicBossConfig::CreatureTypes.erase(entry);
        }
    }

    ApplyOrRevertRAMCreatureTemplateOverrides();
    EpicBossConfig::ConfigRevision.fetch_add(1, std::memory_order_release);
    ApplyOrRevertCreatureRPState(creature, true);
    EnsureRPSyncEventAttached(creature);
    handler->PSendSysMessage("Epic Bosses: Entry {} CreatureType {}.", entry, (typeId >= 1 && typeId <= 13) ? ("set to " + std::to_string(typeId)) : "restored");

    if (Player* p = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr)
    {
        SendAddonStateSync(p);
        SendAddonTargetSync(p, creature);
    }
    return true;
}

bool epic_bosses_commandscript::HandleTargetBlockAICommand(ChatHandler* handler, Optional<std::string> stateArg)
{
    Creature* creature = handler->getSelectedCreature();
    if (!creature) { handler->PSendSysMessage("Select a creature first."); return false; }

    uint32 entry = creature->GetEntry();
    bool newState = false;
    {
        std::unique_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        bool cur = (EpicBossConfig::BlockNativeAICreatures.count(entry) > 0);
        if (stateArg)
        {
            std::string a = ToLowerCopy(TrimString(*stateArg));
            newState = (a == "1" || a == "on" || a == "true");
        }
        else
        {
            newState = !cur;
        }

        if (newState)
        {
            EpicBossConfig::BlockNativeAIEnable = true;
            EpicBossConfig::BlockNativeAICreatures.insert(entry);
        }
        else
        {
            EpicBossConfig::BlockNativeAICreatures.erase(entry);
        }
    }

    EpicBossConfig::ConfigRevision.fetch_add(1, std::memory_order_release);
    ApplyOrRevertCreatureRPState(creature, true);
    EnsureRPSyncEventAttached(creature);
    handler->PSendSysMessage("Epic Bosses: BlockNativeAI for Entry {} is now {} (takes effect out of combat).", entry, newState ? "ON" : "OFF");

    if (Player* p = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr)
    {
        SendAddonStateSync(p);
        SendAddonTargetSync(p, creature);
    }
    return true;
}

bool epic_bosses_commandscript::HandleTargetWeatherCommand(ChatHandler* handler, Optional<uint32> typeArg, Optional<float> gradeArg)
{
    Creature* creature = handler->getSelectedCreature();
    if (!creature) { handler->PSendSysMessage("Select a creature first."); return false; }

    uint32 entry = creature->GetEntry();
    uint32 wType = typeArg ? *typeArg : 0u;
    float wGrade = gradeArg ? std::clamp(*gradeArg, 0.1f, 1.0f) : 0.85f;

    {
        std::unique_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        if (wType > 0u)
        {
            EpicBossConfig::WeatherEnable = true;
            EpicBossConfig::Weathers[entry] = EpicBossWeatherData{ wType, wGrade };
        }
        else
        {
            EpicBossConfig::Weathers.erase(entry);
        }
    }

    EpicBossConfig::ConfigRevision.fetch_add(1, std::memory_order_release);
    handler->PSendSysMessage("Epic Bosses: Entry {} weather {}.", entry, wType > 0u ? ("set to type " + std::to_string(wType)) : "cleared");
    if (Player* p = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr)
    {
        if (wType > 0u) StartPlayerWeatherFadeIn(p, wType, wGrade, 0);
        else StartPlayerWeatherFadeOut(p, 0);
        SendAddonStateSync(p);
        SendAddonTargetSync(p, creature);
    }
    return true;
}

bool epic_bosses_commandscript::HandleTargetShakeCommand(ChatHandler* handler, Optional<uint32> shakeIdArg)
{
    Creature* creature = handler->getSelectedCreature();
    if (!creature) { handler->PSendSysMessage("Select a creature first."); return false; }

    uint32 entry = creature->GetEntry();
    uint32 shakeId = shakeIdArg ? std::min<uint32>(*shakeIdArg, 65u) : 0u;
    {
        std::unique_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        if (shakeId > 0u)
        {
            EpicBossConfig::CameraShakeEnable = true;
            EpicBossConfig::CameraShakes[entry] = shakeId;
        }
        else
        {
            EpicBossConfig::CameraShakes.erase(entry);
        }
    }

    EpicBossConfig::ConfigRevision.fetch_add(1, std::memory_order_release);
    handler->PSendSysMessage("Epic Bosses: Entry {} camera shake {}.", entry, shakeId > 0u ? ("set to " + std::to_string(shakeId)) : "cleared");
    if (Player* p = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr)
    {
        if (shakeId > 0u) TriggerPlayerCameraShake(p, shakeId, 1u, 1.0f);
        SendAddonStateSync(p);
        SendAddonTargetSync(p, creature);
    }
    return true;
}

bool epic_bosses_commandscript::HandleTargetSoundCommand(ChatHandler* handler, Optional<uint32> soundIdArg)
{
    Creature* creature = handler->getSelectedCreature();
    if (!creature) { handler->PSendSysMessage("Select a creature first."); return false; }

    uint32 entry = creature->GetEntry();
    uint32 soundId = soundIdArg ? *soundIdArg : 0u;
    {
        std::unique_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        if (soundId > 0u)
        {
            EpicBossConfig::SoundsEnable = true;
            EpicBossConfig::Sounds[entry] = soundId;
        }
        else
        {
            EpicBossConfig::Sounds.erase(entry);
        }
    }

    if (soundId > 0u)
        creature->PlayDirectSound(soundId);

    EpicBossConfig::ConfigRevision.fetch_add(1, std::memory_order_release);
    handler->PSendSysMessage("Epic Bosses: Entry {} aggro sound {}.", entry, soundId > 0u ? ("set to " + std::to_string(soundId)) : "cleared");
    if (Player* p = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr)
    {
        SendAddonStateSync(p);
        SendAddonTargetSync(p, creature);
    }
    return true;
}

bool epic_bosses_commandscript::HandleTargetYellCommand(ChatHandler* handler, Optional<Acore::ChatCommands::Tail> textArg)
{
    Creature* creature = handler->getSelectedCreature();
    if (!creature) { handler->PSendSysMessage("Select a creature first."); return false; }

    uint32 entry = creature->GetEntry();
    std::string raw = textArg ? TrimString(std::string(*textArg)) : "";
    std::string low = ToLowerCopy(raw);
    {
        std::unique_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        if (raw.empty() || low == "clear" || low == "reset")
        {
            EpicBossConfig::Yells.erase(entry);
        }
        else
        {
            EpicBossConfig::YellsEnable = true;
            EpicBossConfig::Yells[entry] = raw;
        }
    }

    EpicBossConfig::ConfigRevision.fetch_add(1, std::memory_order_release);
    handler->PSendSysMessage("Epic Bosses: Entry {} aggro yell {}.", entry, (raw.empty() || low == "clear" || low == "reset") ? "cleared" : "updated");
    if (Player* p = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr)
    {
        SendAddonStateSync(p);
        SendAddonTargetSync(p, creature);
    }
    return true;
}

bool epic_bosses_commandscript::HandleTargetTransmogCommand(ChatHandler* handler, Optional<float> hpPctArg, Optional<uint32> displayIdArg)
{
    Creature* creature = handler->getSelectedCreature();
    if (!creature) { handler->PSendSysMessage("Select a creature first."); return false; }

    uint32 entry = creature->GetEntry();
    float hpPct = hpPctArg ? std::clamp(*hpPctArg, 0.0f, 100.0f) : 0.0f;
    uint32 dispId = displayIdArg ? *displayIdArg : 0u;

    {
        std::unique_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        if (hpPct > 0.0f && dispId > 0u)
        {
            EpicBossConfig::TransmogEnable = true;
            EpicBossConfig::Transmogs[entry] = TransmogData{ hpPct, dispId };
        }
        else
        {
            EpicBossConfig::Transmogs.erase(entry);
        }
    }

    EpicBossConfig::ConfigRevision.fetch_add(1, std::memory_order_release);
    AttachConfiguredCombatEvents(creature);
    handler->PSendSysMessage("Epic Bosses: Entry {} phase transmog {}.", entry, (hpPct > 0.0f && dispId > 0u) ? ("set to " + std::to_string(dispId)) : "cleared");
    if (Player* p = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr)
    {
        SendAddonStateSync(p);
        SendAddonTargetSync(p, creature);
    }
    return true;
}

bool epic_bosses_commandscript::HandleTargetWeaponsCommand(ChatHandler* handler, Optional<uint32> mainHandArg, Optional<uint32> offHandArg, Optional<uint32> rangedArg)
{
    Creature* creature = handler->getSelectedCreature();
    if (!creature) { handler->PSendSysMessage("Select a creature first."); return false; }

    uint32 entry = creature->GetEntry();
    uint32 mh = mainHandArg ? *mainHandArg : 0u;
    uint32 oh = offHandArg ? *offHandArg : 0u;
    uint32 rg = rangedArg ? *rangedArg : 0u;

    {
        std::unique_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        EpicBossConfig::AppearanceEnable = true;
        AppearanceData& data = EpicBossConfig::Appearances[entry];
        if (mh == 0u && oh == 0u && rg == 0u)
        {
            data.WeaponMode = 0u;
            data.CustomWeapons[0] = 0u; data.CustomWeapons[1] = 0u; data.CustomWeapons[2] = 0u;
        }
        else
        {
            data.WeaponMode = 3u;
            data.CustomWeapons[0] = mh; data.CustomWeapons[1] = oh; data.CustomWeapons[2] = rg;
        }
    }

    EpicBossConfig::ConfigRevision.fetch_add(1, std::memory_order_release);
    ApplyOrRevertCreatureRPState(creature, true);
    EnsureRPSyncEventAttached(creature);
    handler->PSendSysMessage("Epic Bosses: Entry {} custom weapons updated (MH={}, OH={}, Ranged={}).", entry, mh, oh, rg);
    if (Player* p = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr)
    {
        SendAddonStateSync(p);
        SendAddonTargetSync(p, creature);
    }
    return true;
}

bool epic_bosses_commandscript::HandleTargetSpellCommand(ChatHandler* handler, Optional<std::string> spellOrClearArg, Optional<uint32> intervalMsArg, Optional<float> healthPctArg, Optional<uint32> targetTypeArg, Optional<uint32> emoteIdArg)
{
    Creature* creature = handler->getSelectedCreature();
    if (!creature) { handler->PSendSysMessage("Select a creature first."); return false; }

    uint32 entry = creature->GetEntry();
    std::string raw = spellOrClearArg ? ToLowerCopy(TrimString(*spellOrClearArg)) : "";
    if (raw.empty() || raw == "clear" || raw == "reset" || raw == "0")
    {
        {
            std::unique_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
            EpicBossConfig::Spells.erase(entry);
        }
        EpicBossConfig::ConfigRevision.fetch_add(1, std::memory_order_release);
        handler->PSendSysMessage("Epic Bosses: Cleared all live custom spells on Entry {}.", entry);
    }
    else
    {
        uint32 spellId = 0u;
        try { spellId = static_cast<uint32>(std::stoul(raw)); } catch (...) { spellId = 0u; }
        if (spellId == 0u || !sSpellMgr->GetSpellInfo(ResolveLevelScaledSpellId(spellId, creature->GetLevel())))
        {
            handler->PSendSysMessage("Invalid Spell ID '{}'.", raw);
            return false;
        }
        SpellData sd;
        sd.SpellID    = spellId;
        sd.IntervalMs = intervalMsArg ? std::min<uint32>(*intervalMsArg, 120000u) : 12000u;
        sd.HealthPct  = healthPctArg ? std::clamp(*healthPctArg, 1.0f, 100.0f) : 100.0f;
        sd.TargetType = targetTypeArg ? std::min<uint32>(*targetTypeArg, 2u) : 0u;
        sd.EmoteID    = emoteIdArg ? *emoteIdArg : 0u;
        sd.Triggered  = true;
        {
            std::unique_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
            EpicBossConfig::SpellsEnable = true;
            EpicBossConfig::Spells[entry].push_back(sd);
        }
        EpicBossConfig::ConfigRevision.fetch_add(1, std::memory_order_release);
        AttachConfiguredCombatEvents(creature);
        handler->PSendSysMessage("Epic Bosses: Added custom spell {} ({}ms, <= {:.0f}% HP) on Entry {}.", spellId, sd.IntervalMs, sd.HealthPct, entry);
    }

    if (Player* p = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr)
    {
        SendAddonStateSync(p);
        SendAddonTargetSync(p, creature);
    }
    return true;
}

bool epic_bosses_commandscript::HandleTargetAggroResetCommand(ChatHandler* handler, Optional<std::string> intervalOrClearArg, Optional<float> healthPctArg, Optional<uint32> switchRandomArg, Optional<uint32> emoteIdArg)
{
    Creature* creature = handler->getSelectedCreature();
    if (!creature) { handler->PSendSysMessage("Select a creature first."); return false; }

    uint32 entry = creature->GetEntry();
    std::string raw = intervalOrClearArg ? ToLowerCopy(TrimString(*intervalOrClearArg)) : "";
    if (raw.empty() || raw == "clear" || raw == "reset")
    {
        {
            std::unique_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
            EpicBossConfig::AggroResets.erase(entry);
        }
        EpicBossConfig::ConfigRevision.fetch_add(1, std::memory_order_release);
        handler->PSendSysMessage("Epic Bosses: Cleared all live threat resets on Entry {}.", entry);
    }
    else
    {
        uint32 intervalMs = 20000u;
        try { intervalMs = std::min<uint32>(static_cast<uint32>(std::stoul(raw)), 180000u); } catch (...) { handler->PSendSysMessage("Invalid interval ms '{}'.", raw); return false; }
        AggroResetData ad;
        ad.IntervalMs     = intervalMs;
        ad.HealthPct      = healthPctArg ? std::clamp(*healthPctArg, 1.0f, 100.0f) : 100.0f;
        ad.SwitchToRandom = switchRandomArg ? (*switchRandomArg != 0u) : true;
        ad.EmoteID        = emoteIdArg ? *emoteIdArg : 15u;
        {
            std::unique_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
            EpicBossConfig::AggroResetEnable = true;
            EpicBossConfig::AggroResets[entry].push_back(ad);
        }
        EpicBossConfig::ConfigRevision.fetch_add(1, std::memory_order_release);
        AttachConfiguredCombatEvents(creature);
        handler->PSendSysMessage("Epic Bosses: Added threat reset ({}ms, <= {:.0f}% HP, Switch={}) on Entry {}.", ad.IntervalMs, ad.HealthPct, ad.SwitchToRandom ? "YES" : "NO", entry);
    }

    if (Player* p = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr)
    {
        SendAddonStateSync(p);
        SendAddonTargetSync(p, creature);
    }
    return true;
}

bool epic_bosses_commandscript::HandleTargetForceBossCommand(ChatHandler* handler, Optional<std::string> stateArg)
{
    Creature* creature = handler->getSelectedCreature();
    if (!creature) { handler->PSendSysMessage("Select a creature first."); return false; }
    uint32 entry = creature->GetEntry();
    bool newState = false;
    {
        std::unique_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        bool cur = (EpicBossConfig::ForceBossCreatures.count(entry) > 0);
        newState = stateArg ? (ToLowerCopy(TrimString(*stateArg)) == "1" || ToLowerCopy(TrimString(*stateArg)) == "on") : !cur;
        if (newState) EpicBossConfig::ForceBossCreatures.insert(entry);
        else EpicBossConfig::ForceBossCreatures.erase(entry);
    }
    ApplyOrRevertRAMCreatureTemplateOverrides();
    EpicBossConfig::ConfigRevision.fetch_add(1, std::memory_order_release);
    ApplyOrUpdateVanillaBossImmunities(creature, false);
    handler->PSendSysMessage("Epic Bosses: ForceBoss status on Entry {} is now {}.", entry, newState ? "ON" : "OFF");
    if (Player* p = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr)
        SendAddonTargetSync(p, creature);
    return true;
}

bool epic_bosses_commandscript::HandleTargetExcludeImmCommand(ChatHandler* handler, Optional<std::string> stateArg)
{
    Creature* creature = handler->getSelectedCreature();
    if (!creature) { handler->PSendSysMessage("Select a creature first."); return false; }
    uint32 entry = creature->GetEntry();
    bool newState = false;
    {
        std::unique_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        bool cur = (EpicBossConfig::ImmunityExcludedCreatures.count(entry) > 0);
        newState = stateArg ? (ToLowerCopy(TrimString(*stateArg)) == "1" || ToLowerCopy(TrimString(*stateArg)) == "on") : !cur;
        if (newState) EpicBossConfig::ImmunityExcludedCreatures.insert(entry);
        else EpicBossConfig::ImmunityExcludedCreatures.erase(entry);
    }
    EpicBossConfig::ConfigRevision.fetch_add(1, std::memory_order_release);
    ApplyOrUpdateVanillaBossImmunities(creature, false);
    handler->PSendSysMessage("Epic Bosses: Exclude CC Immunities on Entry {} is now {}.", entry, newState ? "ON" : "OFF");
    if (Player* p = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr)
        SendAddonTargetSync(p, creature);
    return true;
}

bool epic_bosses_commandscript::HandleTargetExcludeElemCommand(ChatHandler* handler, Optional<std::string> stateArg)
{
    Creature* creature = handler->getSelectedCreature();
    if (!creature) { handler->PSendSysMessage("Select a creature first."); return false; }
    uint32 entry = creature->GetEntry();
    bool newState = false;
    {
        std::unique_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        bool cur = (EpicBossConfig::ElementalImmunityExcludedCreatures.count(entry) > 0);
        newState = stateArg ? (ToLowerCopy(TrimString(*stateArg)) == "1" || ToLowerCopy(TrimString(*stateArg)) == "on") : !cur;
        if (newState) EpicBossConfig::ElementalImmunityExcludedCreatures.insert(entry);
        else EpicBossConfig::ElementalImmunityExcludedCreatures.erase(entry);
    }
    ApplyOrRevertRAMCreatureTemplateOverrides();
    EpicBossConfig::ConfigRevision.fetch_add(1, std::memory_order_release);
    ApplyOrUpdateVanillaBossImmunities(creature, false);
    handler->PSendSysMessage("Epic Bosses: Exclude Elemental Strip on Entry {} is now {}.", entry, newState ? "ON" : "OFF");
    if (Player* p = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr)
        SendAddonTargetSync(p, creature);
    return true;
}

bool epic_bosses_commandscript::HandleTargetClearCommand(ChatHandler* handler)
{
    Creature* creature = handler->getSelectedCreature();
    if (!creature) { handler->PSendSysMessage("Select a creature first."); return false; }

    uint32 entry = creature->GetEntry();
    uint32 oldAura = 0u;
    {
        std::unique_lock<std::shared_mutex> configLock(EpicBossConfig::ConfigMutex);
        auto itA = EpicBossConfig::Auras.find(entry);
        if (itA != EpicBossConfig::Auras.end())
        {
            oldAura = itA->second;
            EpicBossConfig::Auras.erase(itA);
        }
        EpicBossConfig::Appearances.erase(entry);
        EpicBossConfig::Renames.erase(entry);
        EpicBossConfig::CreatureTypes.erase(entry);
        EpicBossConfig::BlockNativeAICreatures.erase(entry);
        EpicBossConfig::Weathers.erase(entry);
        EpicBossConfig::CameraShakes.erase(entry);
        EpicBossConfig::Sounds.erase(entry);
        EpicBossConfig::Yells.erase(entry);
        EpicBossConfig::Transmogs.erase(entry);
        EpicBossConfig::Spells.erase(entry);
        EpicBossConfig::AggroResets.erase(entry);
    }

    if (oldAura > 0)
    {
        creature->RemoveAurasDueToSpell(oldAura);
        creature->RemoveAurasDueToSpell(ResolveLevelScaledSpellId(oldAura, creature->GetLevel()));
    }

    ApplyOrRevertRAMCreatureTemplateOverrides();
    EpicBossConfig::ConfigRevision.fetch_add(1, std::memory_order_release);
    ApplyOrRevertCreatureRPState(creature, true);
    handler->PSendSysMessage("Epic Bosses: Cleared all live RP & FX overrides on Entry {}.", entry);

    if (Player* p = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr)
    {
        SendAddonStateSync(p);
        SendAddonTargetSync(p, creature);
    }
    return true;
}

void AddSC_mod_epic_bosses()
{
    new Epic_Bosses_WorldScript();
    new Epic_Bosses_CreatureScript();
    new Epic_Bosses_UnitScript();
    new Epic_Bosses_PlayerScript();
    new epic_bosses_commandscript();
}
