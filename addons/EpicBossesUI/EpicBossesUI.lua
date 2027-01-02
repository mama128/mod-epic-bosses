--------------------------------------------------------------------------------
-- EpicBossesUI (WoW 3.3.5a Companion Addon for mod-epic-bosses v2.1.0)
-- Zero MPQ / Zero SQL - Real-time sync via CHAT_MSG_ADDON (prefix "EBS")
--------------------------------------------------------------------------------

local ADDON_NAME   = "EpicBossesUI"
local ADDON_PREFIX = "EBS"

local ENV_LABELS = {
    [0] = "Overworld",
    [1] = "Dungeon",
    [2] = "Raid",
    [3] = "Battleground / Arena",
}

local ROT_LABELS = {
    [0] = "Fixed",
    [1] = "Per-Instance",
    [2] = "Daily",
    [3] = "Weekly",
}

local EXP_LABELS = {
    [0] = "Vanilla",
    [1] = "TBC",
    [2] = "WotLK",
}

local CREATURE_TYPES = {
    { id = 1,  name = "Beast" },
    { id = 2,  name = "Dragonkin" },
    { id = 3,  name = "Demon" },
    { id = 4,  name = "Elemental" },
    { id = 5,  name = "Giant" },
    { id = 6,  name = "Undead" },
    { id = 7,  name = "Humanoid" },
    { id = 8,  name = "Critter" },
    { id = 9,  name = "Mechanical" },
    { id = 10, name = "Not Specified" },
    { id = 11, name = "Totem" },
    { id = 12, name = "Non-Combat" },
    { id = 13, name = "Gas Cloud" },
}

local SCHOOL_DEFS = {
    { bit = 1,  name = "Physical", color = "|cffdddddd" },
    { bit = 2,  name = "Holy",     color = "|cffffffaa" },
    { bit = 4,  name = "Fire",     color = "|cffff6622" },
    { bit = 8,  name = "Nature",   color = "|cff66ee44" },
    { bit = 16, name = "Frost",    color = "|cff66ccff" },
    { bit = 32, name = "Shadow",   color = "|cffcc66ff" },
    { bit = 64, name = "Arcane",   color = "|cffff77dd" },
}

local WEAPON_MODES = {
    [0] = "Keep Original",
    [1] = "Hide All",
    [2] = "Copy eEntry",
}

local WEATHER_CHOICES = {
    { id = 0,  name = "Off" },
    { id = 1,  name = "Rain" },
    { id = 2,  name = "Snow" },
    { id = 3,  name = "Sandstorm" },
    { id = 86, name = "Thunders" },
}

local AFFIX_DEFS = {
    { bit = 1,   key = "fortified",  name = "Fortified",  color = "|cff66ccff", short = "Fortified",  desc = "Non-boss enemies deal +%d%% damage and take -%d%% damage." },
    { bit = 2,   key = "tyrannical", name = "Tyrannical", color = "|cffff5555", short = "Tyrannical", desc = "Bosses deal +%d%% damage and take -%d%% damage." },
    { bit = 4,   key = "raging",     name = "Raging",     color = "|cffff8833", short = "Raging",     desc = "Enemies below %d%% health roar and deal +%d%% damage." },
    { bit = 8,   key = "bolstering", name = "Bolstering", color = "|cffffd700", short = "Bolstering", desc = "Non-boss deaths empower allies (%d yd): +%d%% damage, -%d%% taken (max %d stacks)." },
    { bit = 16,  key = "vampiric",   name = "Vampiric",   color = "|cffff44aa", short = "Vampiric",   desc = "Enemies heal for %d%% of damage dealt (capped at %d%% max health per hit)." },
    { bit = 32,  key = "necrotic",   name = "Necrotic",   color = "|cff88ee44", short = "Necrotic",   desc = "Enemy melee stacks -%d%% healing received (max %d stacks, %d seconds)." },
    { bit = 64,  key = "sanguine",   name = "Sanguine",   color = "|cffee3366", short = "Sanguine",   desc = "Non-boss deaths pulse %d yd: heal enemies %d%% health, deal %d%% health Shadow." },
    { bit = 128, key = "volcanic",   name = "Volcanic",   color = "|cffff6622", short = "Volcanic",   desc = "Every %d seconds in combat, erupts under a player for %d%% health Fire." },
}

local DEFAULT_DB = {
    showMinimap       = true,
    minimapAngle      = 165,
    showHUD           = false,
    lockHUD           = false,
    autoTargetSync    = true,
    showUnitTooltip   = true,
    showAffixBanner   = true,
    showEventToasts   = true,
    playSounds        = true,
    enableScreenShake = true,
    shakeStrengthPct  = 100,
    hudPoint          = { "TOPRIGHT", "UIParent", "TOPRIGHT", -220, -408 },
    panelPoint        = { "CENTER",   "UIParent", "CENTER",   0,    0    },
}

local EB = {
    synced  = false,
    isAdmin = false,
    state = {
        enable      = true,
        auras       = true,
        sounds      = true,
        shake       = true,
        transmog    = true,
        yells       = true,
        weather     = true,
        spells      = false,
        aggro       = false,
        appear      = false,
        rename      = false,
        ctype       = false,
        blockai     = true,
        immOn       = true,
        vStun       = true,
        vSil        = true,
        vCC         = true,
        vMove       = true,
        vDisarm     = true,
        vElem       = true,
        vElemNonB   = true,
        vElemMask   = 126,
        tElem       = true,
        tElemNonB   = true,
        tElemMask   = 126,
    },
    fxCfg = {
        weatherOn      = true,
        weatherInSec   = 6,
        weatherOutSec  = 8,
        weatherSteps   = 5,
        weatherPct     = 100,
        weatherRad     = 120,
        shakeOn        = true,
        shakePct       = 100,
        shakeDurMs     = 1200,
        shakePulses    = 2,
        shakeEvents    = 3,
        shakeAllBosses = false,
    },
    afxCfg = {
        enable    = false,
        affDun    = true,
        affRaid   = true,
        affOW     = false,
        rotMode   = 1,
        count     = 2,
        announce  = true,
        poolMask  = 255,
        fixedMask = 5,
    },
    afxVal = {
        fortDmg  = 20, fortRed  = 15,
        tyrDmg   = 20, tyrRed   = 20,
        ragHp    = 30, ragDmg   = 35,
        bolRad   = 30, bolDmg   = 12, bolRed = 8, bolMax = 5,
        vampPct  = 25, vampCap  = 5,
        necPct   = 3,  necMax   = 15, necDur = 8,
        sangRad  = 10, sangHeal = 10, sangDmg = 6,
        volSec   = 10, volDmg   = 10,
    },
    env = {
        mapId          = 0,
        diff           = 0,
        envType        = 0,
        isExcluded     = false,
        afxActiveHere  = false,
        activeMask     = 0,
        isCustomInst   = false,
        sourceLabel    = "None",
        necStacks      = 0,
        necExpireAt    = 0,
    },
    target = {
        valid        = false,
        entry        = 0,
        diffEntry    = 0,
        exp          = 0,
        isBoss       = false,
        immMask      = 0,
        strippedMask = 0,
        featFlags    = 0,
        spellCount   = 0,
        aggroCount   = 0,
        bolStacks    = 0,
        isRaging     = false,
        scale        = 1.0,
        ctype        = 0,
        name         = "",
        fxAuraId     = 0,
        fxWType      = 0,
        fxWGrade     = 0.85,
        fxShakeId    = 0,
        fxSoundId    = 0,
        fxTmogHp     = 0,
        fxTmogDisp   = 0,
        fxWepMode    = 0,
        fxForceBoss  = false,
        fxExclImm    = false,
        fxExclElem   = false,
    },
    lastBannerKey  = "",
    lastTargetGuid = "",
    demoMode       = false,
    poolEditMode   = 0, -- 0 = Random Rotation Pool, 1 = Fixed List
    rpTypeIdx      = 3,
    rpWepMode      = 0,
    rpWeatherIdx   = 2,
}

local UI = {}

--------------------------------------------------------------------------------
-- Utility helpers (WoW 3.3.5a Lua 5.1 safe)
--------------------------------------------------------------------------------

local function HasBit(mask, bitVal)
    mask = math.floor(tonumber(mask) or 0)
    return (math.floor(mask / bitVal) % 2) == 1
end

local function PrintMsg(msg)
    DEFAULT_CHAT_FRAME:AddMessage("|cffff8833[Epic Bosses]|r " .. tostring(msg))
end

local function SafePlaySound(soundName)
    if EpicBossesUIDB and EpicBossesUIDB.playSounds and soundName then
        pcall(PlaySound, soundName)
    end
end

local function SendServerCmd(cmd)
    if not cmd or cmd == "" then return end
    SendChatMessage(cmd, "SAY")
end

local function BuildAffixTokenList(mask)
    mask = math.floor(tonumber(mask) or 0)
    if mask <= 0 then return "none" end
    if mask >= 255 then return "all" end
    local toks = {}
    for _, def in ipairs(AFFIX_DEFS) do
        if HasBit(mask, def.bit) then table.insert(toks, def.key) end
    end
    if #toks == 0 then return "none" end
    if #toks == #AFFIX_DEFS then return "all" end
    return table.concat(toks, ",")
end

local function ParseInputNumber(editBox, minVal, maxVal, isInt)
    local raw = (editBox and editBox:GetText()) or ""
    raw = string.gsub(raw, ",", ".")
    raw = string.gsub(raw, "^%s*(.-)%s*$", "%1")
    local num = tonumber(raw)
    if not num then return nil end
    if isInt then num = math.floor(num + 0.5) end
    if minVal and num < minVal then num = minVal end
    if maxVal and num > maxVal then num = maxVal end
    return num
end

local function SyncEditBoxText(eb, text)
    if eb and not eb:HasFocus() then
        eb:SetText(tostring(text))
    end
end

local function CreateNumericBox(parent, name, width, maxLetters, onSubmit)
    local eb = CreateFrame("EditBox", name, parent, "InputBoxTemplate")
    eb:SetSize(width, 20)
    eb:SetAutoFocus(false)
    eb:SetMaxLetters(maxLetters or 6)
    eb:SetScript("OnEscapePressed", function(self) self:ClearFocus() end)
    eb:SetScript("OnEnterPressed", function(self)
        self:ClearFocus()
        if onSubmit then onSubmit(self) end
    end)
    return eb
end

local function ApplyBackdrop(frame, bgAlpha, borderR, borderG, borderB)
    frame:SetBackdrop({
        bgFile   = "Interface\\DialogFrame\\UI-DialogBox-Background",
        edgeFile = "Interface\\Tooltips\\UI-Tooltip-Border",
        tile     = true,
        tileSize = 16,
        edgeSize = 14,
        insets   = { left = 3, right = 3, top = 3, bottom = 3 },
    })
    frame:SetBackdropColor(0.08, 0.06, 0.07, bgAlpha or 0.92)
    frame:SetBackdropBorderColor(borderR or 0.90, borderG or 0.45, borderB or 0.20, 0.92)
end

local function FormatToggleBtn(btn, label, isOn)
    if not btn then return end
    if isOn then
        btn:SetText(label .. ": |cff40ff80ON|r")
    else
        btn:SetText(label .. ": |cff999999OFF|r")
    end
end

local function GetAffixDesc(def)
    local v = EB.afxVal
    local k = def.key
    if k == "fortified"      then return string.format(def.desc, v.fortDmg, v.fortRed)
    elseif k == "tyrannical" then return string.format(def.desc, v.tyrDmg, v.tyrRed)
    elseif k == "raging"     then return string.format(def.desc, v.ragHp, v.ragDmg)
    elseif k == "bolstering" then return string.format(def.desc, v.bolRad, v.bolDmg, v.bolRed, v.bolMax)
    elseif k == "vampiric"   then return string.format(def.desc, v.vampPct, v.vampCap)
    elseif k == "necrotic"   then return string.format(def.desc, v.necPct, v.necMax, v.necDur)
    elseif k == "sanguine"   then return string.format(def.desc, v.sangRad, v.sangHeal, v.sangDmg)
    elseif k == "volcanic"   then return string.format(def.desc, v.volSec, v.volDmg)
    end
    return ""
end

local function FormatAffixMaskList(mask)
    local parts = {}
    for _, def in ipairs(AFFIX_DEFS) do
        if HasBit(mask, def.bit) then
            table.insert(parts, def.color .. def.name .. "|r")
        end
    end
    if #parts == 0 then return "|cff888888None|r" end
    return table.concat(parts, ", ")
end

local function FormatSchoolMask(mask)
    if not mask or mask == 0 then return "None (0)" end
    if mask == 126 then return "All Magic (126)" end
    if mask == 127 then return "All Schools (127)" end
    local p = {}
    for _, s in ipairs(SCHOOL_DEFS) do
        if HasBit(mask, s.bit) then table.insert(p, s.name) end
    end
    return table.concat(p, ", ") .. " (" .. tostring(mask) .. ")"
end

local function GetCreatureTypeName(typeId)
    for _, ct in ipairs(CREATURE_TYPES) do
        if ct.id == typeId then return ct.name end
    end
    return "Type " .. tostring(typeId or 0)
end

-- Forward declarations
local RefreshPanelUI
local RefreshStatusHUD
local RefreshBlizzOptionsPanel
local ShowAffixBanner
local ShowEventToast
local UpdateMinimapPosition
local SelectTab

--------------------------------------------------------------------------------
-- 0. Smooth Damped WorldFrame Camera Shake Engine (DirectX 9 Clamping Safe)
--------------------------------------------------------------------------------

local shakeFrame = CreateFrame("Frame", "EBS_CameraShakeDriver", UIParent)
shakeFrame:Hide()
local shakeState = { active = false, startAt = 0, duration = 1.2, amp = 12, freq = 30, seed = 0 }

local function ResetWorldFrameShake()
    shakeState.active = false
    shakeFrame:Hide()
    pcall(function()
        WorldFrame:SetUserPlaced(false)
        WorldFrame:ClearAllPoints()
        WorldFrame:SetAllPoints()
    end)
end

local function StartClientCameraShake(ampPx, durationMs, freqHz)
    local db = EpicBossesUIDB
    if db and db.enableScreenShake == false then return end
    local mult = ((db and tonumber(db.shakeStrengthPct)) or 100) / 100.0
    if mult <= 0.05 then return end
    local effAmp  = math.min(40, math.max(2.0, (tonumber(ampPx) or 12) * mult))
    local effDur  = math.min(5.0, math.max(0.25, (tonumber(durationMs) or 1200) / 1000.0))
    local effFreq = math.min(60, math.max(12, tonumber(freqHz) or 30))
    shakeState.active   = true
    shakeState.startAt  = GetTime()
    shakeState.duration = effDur
    shakeState.amp      = effAmp
    shakeState.freq     = effFreq
    shakeState.seed     = math.random() * 6.28318
    pcall(function() WorldFrame:SetUserPlaced(false) end)
    shakeFrame:Show()
end

shakeFrame:SetScript("OnUpdate", function()
    if not shakeState.active then
        ResetWorldFrameShake()
        return
    end
    local elapsed = GetTime() - shakeState.startAt
    if elapsed >= shakeState.duration then
        ResetWorldFrameShake()
        return
    end
    local progress = elapsed / shakeState.duration
    local env = (1.0 - progress) ^ 1.5
    local a = shakeState.amp * env
    local w = shakeState.freq
    local ph = shakeState.seed
    local dx = (math.sin(elapsed * w + ph) * 0.72 + (math.random() * 2 - 1) * 0.28) * a
    local dy = (math.cos(elapsed * w * 1.31 + ph * 1.7) * 0.72 + (math.random() * 2 - 1) * 0.28) * a
    local left   = a + dx
    local right  = -a + dx
    local top    = -a + dy
    local bottom = a + dy
    local ok = pcall(function()
        WorldFrame:ClearAllPoints()
        WorldFrame:SetPoint("TOPLEFT", left, top)
        WorldFrame:SetPoint("BOTTOMRIGHT", right, bottom)
    end)
    if not ok then
        ResetWorldFrameShake()
    end
end)

--------------------------------------------------------------------------------
-- 1. Movable Compact Floating Affix & Boss HUD
--------------------------------------------------------------------------------

local statusHUD = CreateFrame("Frame", "EBS_StatusHUD", UIParent)
statusHUD:SetSize(276, 118)
statusHUD:SetPoint("TOPRIGHT", UIParent, "TOPRIGHT", -220, -408)
statusHUD:SetFrameStrata("MEDIUM")
statusHUD:SetClampedToScreen(true)
statusHUD:EnableMouse(true)
statusHUD:SetMovable(true)
statusHUD:RegisterForDrag("LeftButton")
ApplyBackdrop(statusHUD, 0.90, 0.92, 0.48, 0.20)
statusHUD:Hide()

statusHUD:SetScript("OnDragStart", function(self)
    if EpicBossesUIDB and EpicBossesUIDB.lockHUD then return end
    self:StartMoving()
end)

statusHUD:SetScript("OnDragStop", function(self)
    self:StopMovingOrSizing()
    local pt, _, relPt, x, y = self:GetPoint()
    if EpicBossesUIDB then
        EpicBossesUIDB.hudPoint = { pt, "UIParent", relPt, math.floor(x + 0.5), math.floor(y + 0.5) }
    end
end)

do
    UI.hudHeader = statusHUD:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    UI.hudHeader:SetPoint("TOPLEFT", 10, -8)
    UI.hudHeader:SetPoint("TOPRIGHT", -24, -8)
    UI.hudHeader:SetJustifyH("LEFT")
    UI.hudHeader:SetText("|cffff8833Epic Bosses|r")

    local hudCloseBtn = CreateFrame("Button", nil, statusHUD, "UIPanelCloseButton")
    hudCloseBtn:SetSize(20, 20)
    hudCloseBtn:SetPoint("TOPRIGHT", -2, -2)
    hudCloseBtn:SetScript("OnClick", function()
        EB.demoMode = false
        if EpicBossesUIDB then EpicBossesUIDB.showHUD = false end
        statusHUD:Hide()
        if RefreshPanelUI then RefreshPanelUI() end
        if RefreshBlizzOptionsPanel then RefreshBlizzOptionsPanel() end
    end)

    UI.hudLine1 = statusHUD:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    UI.hudLine1:SetPoint("TOPLEFT", 10, -27)
    UI.hudLine1:SetPoint("TOPRIGHT", -10, -27)
    UI.hudLine1:SetJustifyH("LEFT")

    UI.hudLine2 = statusHUD:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    UI.hudLine2:SetPoint("TOPLEFT", 10, -43)
    UI.hudLine2:SetPoint("TOPRIGHT", -10, -43)
    UI.hudLine2:SetJustifyH("LEFT")

    UI.hudLine3 = statusHUD:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    UI.hudLine3:SetPoint("TOPLEFT", 10, -59)
    UI.hudLine3:SetPoint("TOPRIGHT", -10, -59)
    UI.hudLine3:SetJustifyH("LEFT")

    UI.hudLine4 = statusHUD:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall")
    UI.hudLine4:SetPoint("TOPLEFT", 10, -75)
    UI.hudLine4:SetPoint("TOPRIGHT", -10, -75)
    UI.hudLine4:SetJustifyH("LEFT")

    UI.hudPanelBtn = CreateFrame("Button", nil, statusHUD, "UIPanelButtonTemplate")
    UI.hudPanelBtn:SetSize(58, 19)
    UI.hudPanelBtn:SetPoint("BOTTOMLEFT", 8, 7)
    UI.hudPanelBtn:SetText("Panel")

    local hudRerollBtn = CreateFrame("Button", nil, statusHUD, "UIPanelButtonTemplate")
    hudRerollBtn:SetSize(60, 19)
    hudRerollBtn:SetPoint("LEFT", UI.hudPanelBtn, "RIGHT", 4, 0)
    hudRerollBtn:SetText("Reroll")
    hudRerollBtn:SetScript("OnClick", function() SendServerCmd(".epicbosses affix reroll") end)

    local hudClearBtn = CreateFrame("Button", nil, statusHUD, "UIPanelButtonTemplate")
    hudClearBtn:SetSize(74, 19)
    hudClearBtn:SetPoint("LEFT", hudRerollBtn, "RIGHT", 4, 0)
    hudClearBtn:SetText("No Affixes")
    hudClearBtn:SetScript("OnClick", function() SendServerCmd(".epicbosses affix set none") end)

    local hudFxBtn = CreateFrame("Button", nil, statusHUD, "UIPanelButtonTemplate")
    hudFxBtn:SetSize(56, 19)
    hudFxBtn:SetPoint("LEFT", hudClearBtn, "RIGHT", 4, 0)
    hudFxBtn:SetText("Studio")
    hudFxBtn:SetScript("OnClick", function() SelectTab(6); EBS_MainPanel:Show() end)
end

RefreshStatusHUD = function()
    if not (EpicBossesUIDB and EpicBossesUIDB.showHUD) and not EB.demoMode then
        statusHUD:Hide()
        return
    end

    statusHUD:Show()

    local stateTag = EB.state.enable and "|cff40ff80ON|r" or "|cffff4444OFF|r"
    if EB.state.enable then
        statusHUD:SetBackdropBorderColor(0.92, 0.48, 0.20, 0.92)
    else
        statusHUD:SetBackdropBorderColor(0.75, 0.25, 0.25, 0.92)
    end
    UI.hudHeader:SetText("|cffff8833Epic Bosses:|r " .. stateTag .. (EB.demoMode and " |cffffd700(Preview)|r" or ""))

    local e = EB.env
    local zone = GetRealZoneText() or ("Map #" .. tostring(e.mapId))
    local envName = ENV_LABELS[e.envType] or "World"
    UI.hudLine1:SetText(string.format("%s |cffcccccc(%s)|r", zone, envName))

    if EB.demoMode and e.activeMask == 0 then
        UI.hudLine2:SetText("Affixes: |cffff5555Tyrannical|r, |cffff8833Raging|r")
    elseif e.afxActiveHere and e.activeMask > 0 then
        UI.hudLine2:SetText("Affixes: " .. FormatAffixMaskList(e.activeMask))
    elseif not EB.afxCfg.enable then
        UI.hudLine2:SetText("|cff888888Affixes: Disabled|r")
    else
        UI.hudLine2:SetText("|cff888888Affixes: Inactive here|r")
    end

    local now = GetTime()
    if e.necStacks > 0 and e.necExpireAt > now then
        local rem = math.max(0, e.necExpireAt - now)
        local red = math.min(90, e.necStacks * (EB.afxVal.necPct or 3))
        UI.hudLine3:SetText(string.format("|cff88ee44Necrotic: %d stacks (-%d%% heal, %.0fs)|r", e.necStacks, red, rem))
    else
        UI.hudLine3:SetText(string.format("Rotation: |cff66eeff%s|r (%d) | Weather: %s",
            ROT_LABELS[EB.afxCfg.rotMode] or "Per-Instance", EB.afxCfg.count or 2,
            EB.fxCfg.weatherOn and "|cff66eeffON|r" or "|cff888888OFF|r"))
    end

    local t = EB.target
    if t.valid and UnitExists("target") then
        local extras = {}
        if t.isRaging then table.insert(extras, "|cffff6622RAGING|r") end
        if t.bolStacks > 0 then table.insert(extras, "|cffffd700Bolstering x" .. tostring(t.bolStacks) .. "|r") end
        if t.isBoss then table.insert(extras, "|cffff5555Boss|r") end
        if #extras == 0 then table.insert(extras, "Entry " .. tostring(t.entry)) end
        UI.hudLine4:SetText("|cffffffffTarget:|r " .. table.concat(extras, " | "))
    else
        UI.hudLine4:SetText(string.format("|cffaaaaaaVanilla Strip: %s | TBC Strip: %s|r",
            EB.state.vElem and "ON" or "OFF", EB.state.tElem and "ON" or "OFF"))
    end
end

--------------------------------------------------------------------------------
-- 2. Instance Affix Entry Banner & Combat Event Toast
--------------------------------------------------------------------------------

local affixBanner = CreateFrame("Frame", "EBS_AffixBanner", UIParent)
affixBanner:SetSize(430, 52)
affixBanner:SetPoint("TOP", UIParent, "TOP", 0, -118)
affixBanner:SetFrameStrata("MEDIUM")
ApplyBackdrop(affixBanner, 0.92, 0.95, 0.45, 0.15)
affixBanner:Hide()

UI.bannerTitle = affixBanner:CreateFontString(nil, "OVERLAY", "GameFontNormal")
UI.bannerTitle:SetPoint("TOP", 0, -7)

UI.bannerSub = affixBanner:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
UI.bannerSub:SetPoint("BOTTOM", 0, 8)

affixBanner.hideAt = 0

ShowAffixBanner = function(forceDemo)
    if not forceDemo and (not EpicBossesUIDB or not EpicBossesUIDB.showAffixBanner) then return end
    local e = EB.env
    local mask = forceDemo and 13 or e.activeMask
    if not forceDemo and (not e.afxActiveHere or mask == 0) then return end

    local zone = GetRealZoneText() or ("Map #" .. tostring(e.mapId))
    UI.bannerTitle:SetText("|cffff8833[Epic Bosses — Instance Affixes]|r " .. zone)
    UI.bannerSub:SetText(FormatAffixMaskList(mask) .. "  |cffaaaaaa(" .. (e.sourceLabel or "Active") .. ")|r")

    affixBanner.hideAt = GetTime() + 6.5
    affixBanner:SetAlpha(1.0)
    affixBanner:Show()
    SafePlaySound("RaidWarning")
end

local eventToast = CreateFrame("Button", "EBS_EventToast", UIParent)
eventToast:SetSize(316, 44)
eventToast:SetPoint("TOP", UIParent, "TOP", 0, -178)
eventToast:SetFrameStrata("HIGH")
eventToast:EnableMouse(true)
ApplyBackdrop(eventToast, 0.94, 0.95, 0.35, 0.20)
eventToast:Hide()

do
    local etIcon = eventToast:CreateTexture(nil, "ARTWORK")
    etIcon:SetSize(28, 28)
    etIcon:SetPoint("LEFT", 8, 0)
    etIcon:SetTexture("Interface\\Icons\\Spell_Fire_FelFlameRing")

    UI.etTitle = eventToast:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall")
    UI.etTitle:SetPoint("TOPLEFT", etIcon, "TOPRIGHT", 8, -2)
    UI.etTitle:SetText("|cffff8833Epic Bosses|r")

    UI.etBody = eventToast:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    UI.etBody:SetPoint("BOTTOMLEFT", etIcon, "BOTTOMRIGHT", 8, 2)
    UI.etBody:SetText("")
end

eventToast.hideAt = 0
eventToast:SetScript("OnClick", function(self) self:Hide() end)

ShowEventToast = function(title, body)
    if not EpicBossesUIDB or not EpicBossesUIDB.showEventToasts then return end
    UI.etTitle:SetText("|cffff8833" .. tostring(title or "Epic Bosses") .. "|r")
    UI.etBody:SetText(tostring(body or ""))
    eventToast.hideAt = GetTime() + 4.5
    eventToast:SetAlpha(1.0)
    eventToast:Show()
end

--------------------------------------------------------------------------------
-- 3. Main Control Panel (540 x 560 | 7 Full-Name Tabs, Zero Overflow)
--------------------------------------------------------------------------------

local panel = CreateFrame("Frame", "EBS_MainPanel", UIParent)
panel:SetSize(540, 560)
panel:SetPoint("CENTER", UIParent, "CENTER", 0, 0)
panel:SetFrameStrata("DIALOG")
panel:SetClampedToScreen(true)
panel:EnableMouse(true)
panel:SetMovable(true)
panel:RegisterForDrag("LeftButton")
ApplyBackdrop(panel, 0.95, 0.90, 0.45, 0.20)
panel:Hide()
tinsert(UISpecialFrames, "EBS_MainPanel")

panel:SetScript("OnDragStart", function(self) self:StartMoving() end)
panel:SetScript("OnDragStop", function(self)
    self:StopMovingOrSizing()
    local pt, _, relPt, x, y = self:GetPoint()
    if EpicBossesUIDB then
        EpicBossesUIDB.panelPoint = { pt, "UIParent", relPt, math.floor(x + 0.5), math.floor(y + 0.5) }
    end
end)

do
    local panelTitle = panel:CreateFontString(nil, "OVERLAY", "GameFontNormalLarge")
    panelTitle:SetPoint("TOPLEFT", 14, -12)
    panelTitle:SetText("|cffff8833Epic Bosses Control Panel|r  |cff888888v2.1.0|r")

    UI.panelSyncLabel = panel:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    UI.panelSyncLabel:SetPoint("TOPRIGHT", -34, -15)
    UI.panelSyncLabel:SetText("|cffffaa00Syncing...|r")

    local panelCloseBtn = CreateFrame("Button", nil, panel, "UIPanelCloseButton")
    panelCloseBtn:SetPoint("TOPRIGHT", -4, -4)
end

local activeTab   = 1
local tabContents = {}
local tabButtons  = {}

SelectTab = function(idx)
    activeTab = idx
    for i = 1, 7 do
        if tabContents[i] then
            if i == idx then tabContents[i]:Show() else tabContents[i]:Hide() end
        end
        if tabButtons[i] then
            if i == idx then tabButtons[i]:Disable() else tabButtons[i]:Enable() end
        end
    end
    if RefreshPanelUI then RefreshPanelUI() end
end

do
    local tabNames = { "Affixes", "Tuning", "Systems", "Immunities", "Target RP", "FX Studio", "Options" }
    for i = 1, 7 do
        local tb = CreateFrame("Button", nil, panel, "UIPanelButtonTemplate")
        tb:SetSize(71, 22)
        tb:SetPoint("TOPLEFT", 10 + (i - 1) * 75, -36)
        tb:SetText(tabNames[i])
        tb:SetScript("OnClick", function() SelectTab(i) end)
        tabButtons[i] = tb

        local content = CreateFrame("Frame", nil, panel)
        content:SetPoint("TOPLEFT", 12, -64)
        content:SetPoint("BOTTOMRIGHT", -12, 12)
        content:Hide()
        tabContents[i] = content
    end
end

UI.hudPanelBtn:SetScript("OnClick", function()
    if panel:IsShown() then
        panel:Hide()
    else
        RefreshPanelUI()
        SelectTab(activeTab)
        panel:Show()
    end
end)

--- TAB 1: Affixes (Active Zone Controls + Rotation Pool / Fixed List + Scope) ---
do
    local tab1 = tabContents[1]

    local ovBox = CreateFrame("Frame", nil, tab1)
    ovBox:SetPoint("TOPLEFT", 2, -2)
    ovBox:SetPoint("TOPRIGHT", -2, -2)
    ovBox:SetHeight(74)
    ApplyBackdrop(ovBox, 0.72, 0.85, 0.45, 0.20)

    local ovKeys = { "ovLine1", "ovLine2", "ovLine3", "ovLine4" }
    for idx, k in ipairs(ovKeys) do
        local fs = ovBox:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
        fs:SetPoint("TOPLEFT", 8, -7 - (idx - 1) * 16)
        fs:SetPoint("TOPRIGHT", -8, -7 - (idx - 1) * 16)
        fs:SetJustifyH("LEFT")
        UI[k] = fs
    end

    local afxHdr = tab1:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    afxHdr:SetPoint("TOPLEFT", 4, -82)
    afxHdr:SetText("Active Instance Affixes (Click to Toggle Here | Hover for Mechanics)")

    UI.afxBtns = {}
    for idx, def in ipairs(AFFIX_DEFS) do
        local col = (idx - 1) % 2
        local row = math.floor((idx - 1) / 2)
        local b = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
        b:SetSize(250, 23)
        b:SetPoint("TOPLEFT", 4 + col * 258, -99 - row * 26)
        b:SetText(def.name)
        b:SetScript("OnClick", function() SendServerCmd(".epicbosses affix toggle " .. def.key) end)
        b:SetScript("OnEnter", function(self)
            GameTooltip:SetOwner(self, "ANCHOR_RIGHT")
            GameTooltip:AddLine(def.color .. def.name .. "|r")
            GameTooltip:AddLine(GetAffixDesc(def), 0.9, 0.9, 0.9, true)
            GameTooltip:AddLine(" ")
            GameTooltip:AddLine("|cff00ff00Click:|r Toggle this affix live in current zone or instance", 0.75, 0.75, 0.75)
            GameTooltip:Show()
        end)
        b:SetScript("OnLeave", function() GameTooltip:Hide() end)
        UI.afxBtns[idx] = b
    end

    local btnReroll = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    btnReroll:SetSize(124, 21)
    btnReroll:SetPoint("TOPLEFT", 4, -206)
    btnReroll:SetText("Reroll Affixes")
    btnReroll:SetScript("OnClick", function() SendServerCmd(".epicbosses affix reroll") end)

    local btnAfxNone = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    btnAfxNone:SetSize(124, 21)
    btnAfxNone:SetPoint("LEFT", btnReroll, "RIGHT", 4, 0)
    btnAfxNone:SetText("Disable Here")
    btnAfxNone:SetScript("OnClick", function() SendServerCmd(".epicbosses affix set none") end)

    local btnAfxClear = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    btnAfxClear:SetSize(124, 21)
    btnAfxClear:SetPoint("LEFT", btnAfxNone, "RIGHT", 4, 0)
    btnAfxClear:SetText("Reset Override")
    btnAfxClear:SetScript("OnClick", function() SendServerCmd(".epicbosses affix clear") end)

    UI.btnExclMap = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    UI.btnExclMap:SetSize(124, 21)
    UI.btnExclMap:SetPoint("LEFT", btnAfxClear, "RIGHT", 4, 0)
    UI.btnExclMap:SetText("Exclude Map")
    UI.btnExclMap:SetScript("OnClick", function() SendServerCmd(".epicbosses set affixexcludemap") end)
    UI.btnExclMap:SetScript("OnEnter", function(self)
        GameTooltip:SetOwner(self, "ANCHOR_TOP")
        GameTooltip:AddLine("Exclude Current Map from Affixes", 1, 0.85, 0.2)
        GameTooltip:AddLine("Toggles your current Map ID inside Affixes.ExcludedMaps in RAM.", 1, 1, 1, true)
        GameTooltip:Show()
    end)
    UI.btnExclMap:SetScript("OnLeave", function() GameTooltip:Hide() end)

    -- Quick Archetype Presets
    local preHdr = tab1:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall")
    preHdr:SetPoint("TOPLEFT", 4, -233)
    preHdr:SetText("Quick Affix Presets (Applies Live to Current Zone or Instance)")

    local afxPresets = {
        { lbl = "Boss Rush",     cmd = "tyrannical,raging",             desc = "Tyrannical + Raging" },
        { lbl = "Trash Chaos",   cmd = "fortified,bolstering,sanguine", desc = "Fortified + Bolstering + Sanguine" },
        { lbl = "Healer Test",   cmd = "necrotic,vampiric,volcanic",    desc = "Necrotic + Vampiric + Volcanic" },
        { lbl = "All 8 Affixes", cmd = "all",                           desc = "Enables all 8 affixes simultaneously" },
    }
    for i, ap in ipairs(afxPresets) do
        local pb = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
        pb:SetSize(124, 20)
        pb:SetPoint("TOPLEFT", 4 + (i - 1) * 128, -248)
        pb:SetText(ap.lbl)
        pb:SetScript("OnClick", function() SendServerCmd(".epicbosses affix set " .. ap.cmd) end)
        pb:SetScript("OnEnter", function(self)
            GameTooltip:SetOwner(self, "ANCHOR_TOP")
            GameTooltip:AddLine(ap.lbl, 1, 0.85, 0.2)
            GameTooltip:AddLine(ap.desc, 1, 1, 1, true)
            GameTooltip:Show()
        end)
        pb:SetScript("OnLeave", function() GameTooltip:Hide() end)
    end

    -- Rotation Pool & Fixed List Configurator Box
    local poolBox = CreateFrame("Frame", nil, tab1)
    poolBox:SetPoint("TOPLEFT", 2, -274)
    poolBox:SetPoint("TOPRIGHT", -2, -274)
    poolBox:SetHeight(86)
    ApplyBackdrop(poolBox, 0.72, 0.45, 0.45, 0.85)

    UI.btnPoolMode = CreateFrame("Button", nil, poolBox, "UIPanelButtonTemplate")
    UI.btnPoolMode:SetSize(172, 20)
    UI.btnPoolMode:SetPoint("TOPLEFT", 8, -7)
    UI.btnPoolMode:SetScript("OnClick", function()
        EB.poolEditMode = (EB.poolEditMode == 0) and 1 or 0
        RefreshPanelUI()
    end)

    local bPoolAll = CreateFrame("Button", nil, poolBox, "UIPanelButtonTemplate")
    bPoolAll:SetSize(96, 20)
    bPoolAll:SetPoint("LEFT", UI.btnPoolMode, "RIGHT", 6, 0)
    bPoolAll:SetText("Enable All")
    bPoolAll:SetScript("OnClick", function()
        if EB.poolEditMode == 0 then
            SendServerCmd(".epicbosses set affixpool all")
        else
            SendServerCmd(".epicbosses set affixfixed all")
        end
    end)

    local bPoolNone = CreateFrame("Button", nil, poolBox, "UIPanelButtonTemplate")
    bPoolNone:SetSize(84, 20)
    bPoolNone:SetPoint("LEFT", bPoolAll, "RIGHT", 6, 0)
    bPoolNone:SetText("Clear All")
    bPoolNone:SetScript("OnClick", function()
        if EB.poolEditMode == 0 then
            SendServerCmd(".epicbosses set affixpool none")
        else
            SendServerCmd(".epicbosses set affixfixed none")
        end
    end)

    UI.poolCountLbl = poolBox:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    UI.poolCountLbl:SetPoint("TOPRIGHT", -10, -11)
    UI.poolCountLbl:SetJustifyH("RIGHT")

    UI.poolBtns = {}
    for idx, def in ipairs(AFFIX_DEFS) do
        local col = (idx - 1) % 4
        local row = math.floor((idx - 1) / 4)
        local pb = CreateFrame("Button", nil, poolBox, "UIPanelButtonTemplate")
        pb:SetSize(118, 21)
        pb:SetPoint("TOPLEFT", 10 + col * 124, -33 - row * 24)
        pb:SetScript("OnClick", function()
            local curMask = (EB.poolEditMode == 0) and (EB.afxCfg.poolMask or 255) or (EB.afxCfg.fixedMask or 0)
            local nxtMask = HasBit(curMask, def.bit) and (curMask - def.bit) or (curMask + def.bit)
            local cmdKey  = (EB.poolEditMode == 0) and "affixpool" or "affixfixed"
            SendServerCmd(".epicbosses set " .. cmdKey .. " " .. BuildAffixTokenList(nxtMask))
        end)
        UI.poolBtns[idx] = pb
    end

    -- Engine Scope, Rotation & Quick Controls
    local cfgHdr = tab1:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    cfgHdr:SetPoint("TOPLEFT", 4, -367)
    cfgHdr:SetText("Affix Engine Scope, Rotation & Global Actions")

    UI.btnAfxMaster = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    UI.btnAfxMaster:SetSize(164, 22)
    UI.btnAfxMaster:SetPoint("TOPLEFT", 4, -385)
    UI.btnAfxMaster:SetScript("OnClick", function() SendServerCmd(".epicbosses set affixes") end)

    UI.btnAfxRot = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    UI.btnAfxRot:SetSize(178, 22)
    UI.btnAfxRot:SetPoint("LEFT", UI.btnAfxMaster, "RIGHT", 6, 0)
    UI.btnAfxRot:SetScript("OnClick", function()
        local nxt = ((EB.afxCfg.rotMode or 1) + 1) % 4
        SendServerCmd(".epicbosses set affixrotation " .. tostring(nxt))
    end)

    UI.btnAfxCount = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    UI.btnAfxCount:SetSize(154, 22)
    UI.btnAfxCount:SetPoint("LEFT", UI.btnAfxRot, "RIGHT", 6, 0)
    UI.btnAfxCount:SetScript("OnClick", function()
        local nxt = ((EB.afxCfg.count or 2) % 4) + 1
        SendServerCmd(".epicbosses set affixcount " .. tostring(nxt))
    end)

    UI.btnAfxDun = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    UI.btnAfxDun:SetSize(124, 22)
    UI.btnAfxDun:SetPoint("TOPLEFT", 4, -412)
    UI.btnAfxDun:SetScript("OnClick", function() SendServerCmd(".epicbosses set affixdungeons") end)

    UI.btnAfxRaid = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    UI.btnAfxRaid:SetSize(124, 22)
    UI.btnAfxRaid:SetPoint("LEFT", UI.btnAfxDun, "RIGHT", 4, 0)
    UI.btnAfxRaid:SetScript("OnClick", function() SendServerCmd(".epicbosses set affixraids") end)

    UI.btnAfxOW = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    UI.btnAfxOW:SetSize(124, 22)
    UI.btnAfxOW:SetPoint("LEFT", UI.btnAfxRaid, "RIGHT", 4, 0)
    UI.btnAfxOW:SetScript("OnClick", function() SendServerCmd(".epicbosses set affixoverworld") end)

    UI.btnAfxAnn = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    UI.btnAfxAnn:SetSize(124, 22)
    UI.btnAfxAnn:SetPoint("LEFT", UI.btnAfxOW, "RIGHT", 4, 0)
    UI.btnAfxAnn:SetScript("OnClick", function() SendServerCmd(".epicbosses set affixannounce") end)

    UI.btnModToggle1 = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    UI.btnModToggle1:SetSize(124, 22)
    UI.btnModToggle1:SetPoint("TOPLEFT", 4, -440)
    UI.btnModToggle1:SetScript("OnClick", function() SendServerCmd(".epicbosses toggle") end)

    local btnShowHUD = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    btnShowHUD:SetSize(124, 22)
    btnShowHUD:SetPoint("LEFT", UI.btnModToggle1, "RIGHT", 4, 0)
    btnShowHUD:SetText("Toggle HUD")
    btnShowHUD:SetScript("OnClick", function()
        if EpicBossesUIDB then EpicBossesUIDB.showHUD = not EpicBossesUIDB.showHUD end
        RefreshStatusHUD()
        RefreshPanelUI()
    end)

    local btnInfo = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    btnInfo:SetSize(124, 22)
    btnInfo:SetPoint("LEFT", btnShowHUD, "RIGHT", 4, 0)
    btnInfo:SetText("Print Info")
    btnInfo:SetScript("OnClick", function() SendServerCmd(".epicbosses info") end)

    local btnReload = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    btnReload:SetSize(124, 22)
    btnReload:SetPoint("LEFT", btnInfo, "RIGHT", 4, 0)
    btnReload:SetText("Reload Config")
    btnReload:SetScript("OnClick", function() SendServerCmd(".reload config") end)
end

--- TAB 2: Affix Tuning (Full Clear Parameter Labels, Alternating Rows, Zero Overflow) ---
do
    local tab2 = tabContents[2]

    local tHdr = tab2:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    tHdr:SetPoint("TOPLEFT", 4, -2)
    tHdr:SetText("Live Affix Parameters (Press Enter or Click Apply — RAM Only)")

    UI.tuneBoxes = {}

    local function AddParamPair(rowIdx, yOff, rowLabel, p1Label, p1Key, p1Cmd, p1Min, p1Max, p2Label, p2Key, p2Cmd, p2Min, p2Max)
        local strip = tab2:CreateTexture(nil, "BACKGROUND")
        strip:SetPoint("TOPLEFT", 2, yOff + 5)
        strip:SetPoint("TOPRIGHT", -2, yOff + 5)
        strip:SetHeight(24)
        if (rowIdx % 2) == 0 then
            strip:SetTexture(0.18, 0.13, 0.12, 0.34)
        else
            strip:SetTexture(0.10, 0.08, 0.08, 0.18)
        end

        local rLbl = tab2:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall")
        rLbl:SetPoint("TOPLEFT", 8, yOff)
        rLbl:SetWidth(94)
        rLbl:SetJustifyH("LEFT")
        rLbl:SetText(rowLabel)

        local l1 = tab2:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
        l1:SetPoint("TOPLEFT", 104, yOff)
        l1:SetWidth(104)
        l1:SetJustifyH("LEFT")
        l1:SetText(p1Label)

        local function Submit1()
            local v = ParseInputNumber(UI.tuneBoxes[p1Key], p1Min, p1Max, true)
            if v ~= nil then SendServerCmd(".epicbosses set " .. p1Cmd .. " " .. tostring(v)) end
        end

        local eb1 = CreateNumericBox(tab2, "EBS_Tune_" .. p1Key, 42, 3, Submit1)
        eb1:SetPoint("TOPLEFT", 210, yOff + 4)
        UI.tuneBoxes[p1Key] = eb1

        local b1 = CreateFrame("Button", nil, tab2, "UIPanelButtonTemplate")
        b1:SetSize(44, 18)
        b1:SetPoint("LEFT", eb1, "RIGHT", 4, 0)
        b1:SetText("Apply")
        b1:SetScript("OnClick", Submit1)

        if p2Label then
            local l2 = tab2:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
            l2:SetPoint("TOPLEFT", 310, yOff)
            l2:SetWidth(104)
            l2:SetJustifyH("LEFT")
            l2:SetText(p2Label)

            local function Submit2()
                local v = ParseInputNumber(UI.tuneBoxes[p2Key], p2Min, p2Max, true)
                if v ~= nil then SendServerCmd(".epicbosses set " .. p2Cmd .. " " .. tostring(v)) end
            end

            local eb2 = CreateNumericBox(tab2, "EBS_Tune_" .. p2Key, 42, 3, Submit2)
            eb2:SetPoint("TOPLEFT", 416, yOff + 4)
            UI.tuneBoxes[p2Key] = eb2

            local b2 = CreateFrame("Button", nil, tab2, "UIPanelButtonTemplate")
            b2:SetSize(44, 18)
            b2:SetPoint("LEFT", eb2, "RIGHT", 4, 0)
            b2:SetText("Apply")
            b2:SetScript("OnClick", Submit2)
        end
    end

    AddParamPair(1,  -28,  "|cff66ccffFortified|r",   "Damage (%):",        "fortDmg",  "fortdmg",  0, 200, "Reduction (%):",    "fortRed",  "fortred",  0, 80)
    AddParamPair(2,  -56,  "|cffff5555Tyrannical|r",  "Damage (%):",        "tyrDmg",   "tyrdmg",   0, 200, "Reduction (%):",    "tyrRed",   "tyrred",   0, 80)
    AddParamPair(3,  -84,  "|cffff8833Raging|r",      "Trigger HP (%):",    "ragHp",    "raghp",    5, 95,  "Bonus Damage (%):", "ragDmg",   "ragdmg",   0, 200)
    AddParamPair(4,  -112, "|cffffd700Bolstering|r",  "Radius (yards):",    "bolRad",   "bolrad",   5, 100, "Maximum Stacks:",   "bolMax",   "bolmax",   1, 20)
    AddParamPair(5,  -140, "|cffffd700Bolstering|r",  "Damage / Stack:",    "bolDmg",   "boldmg",   0, 100, "Reduction / Stack:","bolRed",   "bolred",   0, 50)
    AddParamPair(6,  -168, "|cffff44aaVampiric|r",    "Heal (% Damage):",   "vampPct",  "vamppct",  0, 200, "Max Cap (% HP):",   "vampCap",  "vampcap",  1, 50)
    AddParamPair(7,  -196, "|cff88ee44Necrotic|r",    "Heal Red / Stack:",  "necPct",   "necpct",   1, 25,  "Maximum Stacks:",   "necMax",   "necmax",   1, 50)
    AddParamPair(8,  -224, "|cff88ee44Necrotic|r",    "Duration (sec):",    "necDur",   "necdur",   2, 30,  nil,                 nil,        nil,        0, 0)
    AddParamPair(9,  -252, "|cffee3366Sanguine|r",    "Radius (yards):",    "sangRad",  "sangrad",  3, 40,  "Enemy Heal (%):",   "sangHeal", "sangheal", 0, 50)
    AddParamPair(10, -280, "|cffee3366Sanguine|r",    "Player Damage (%):", "sangDmg",  "sangdmg",  0, 50,  nil,                 nil,        nil,        0, 0)
    AddParamPair(11, -308, "|cffff6622Volcanic|r",    "Interval (sec):",    "volSec",   "volsec",   3, 60,  "Fire Damage (%):",  "volDmg",   "voldmg",   1, 50)

    local foot = tab2:CreateFontString(nil, "OVERLAY", "GameFontDisableSmall")
    foot:SetPoint("TOPLEFT", 4, -356)
    foot:SetWidth(356)
    foot:SetJustifyH("LEFT")
    foot:SetText("All parameter changes apply live in server RAM without modifying mod_epic_bosses.conf. Click 'Restore .conf' anytime to revert.")

    local btnRestore = CreateFrame("Button", nil, tab2, "UIPanelButtonTemplate")
    btnRestore:SetSize(134, 22)
    btnRestore:SetPoint("TOPRIGHT", -4, -356)
    btnRestore:SetText("Restore .conf")
    btnRestore:SetScript("OnClick", function() SendServerCmd(".reload config") end)
end

--- TAB 3: Subsystems (All 12 Immersion & RP Subsystems — Full Readable Names) ---
do
    local tab3 = tabContents[3]

    local sysHdr = tab3:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    sysHdr:SetPoint("TOPLEFT", 4, -2)
    sysHdr:SetText("Encounter Immersion & RP Subsystems (Hover Any Button for Details)")

    local sysDefs = {
        { uiKey = "sysAuras",    label = "Cosmetic Auras",  cmd = "auras",        tip = "Applies visual auras on spawn and aggro (auto-scales Thorns 467 and Lightning Shield 324; cleanly reversible)." },
        { uiKey = "sysSounds",   label = "Aggro Sounds",    cmd = "sounds",       tip = "Plays configured aggro roars and voice lines when bosses enter combat." },
        { uiKey = "sysShake",    label = "Camera Shake",    cmd = "shake",        tip = "Dual-Layer Boss Camera Shake (configure intensity, pulses and events in the FX Studio tab)." },
        { uiKey = "sysTransmog", label = "Phase Transmog",  cmd = "transmog",     tip = "Transforms boss models at configured HP percentage thresholds during combat." },
        { uiKey = "sysYells",    label = "Aggro Yells",     cmd = "yells",        tip = "Broadcasts custom red boss yell lines when combat starts." },
        { uiKey = "sysWeather",  label = "Boss Weather",    cmd = "weather",      tip = "WeatherVibe-style smooth weather ramp-in on aggro and fade-out on boss death or evade." },
        { uiKey = "sysSpells",   label = "Custom Spells",   cmd = "spells",       tip = "Non-intrusive post-cast custom combat spell cycles and synchronized emotes." },
        { uiKey = "sysAggro",    label = "Threat Resets",   cmd = "aggroreset",   tip = "Periodic or phase-triggered boss threat wipes with optional random target switching." },
        { uiKey = "sysAppear",   label = "Appearance Swap", cmd = "appearance",   tip = "RAM-only permanent 3D model, scale, and visual weapon overrides." },
        { uiKey = "sysRename",   label = "Creature Rename", cmd = "rename",       tip = "RAM-only Name and Title overrides pushed live to client tooltips and nameplates." },
        { uiKey = "sysCtype",    label = "Creature Type",   cmd = "creaturetype", tip = "RAM-only CreatureType.dbc overrides (Demon, Undead, Dragonkin, etc.)." },
        { uiKey = "sysBlockAI",  label = "Block Native AI", cmd = "blockai",      tip = "Replaces native C++ or SmartAI with clean melee-only BlankAI on listed entries." },
    }

    for idx, def in ipairs(sysDefs) do
        local col = (idx - 1) % 3
        local row = math.floor((idx - 1) / 3)
        local b = CreateFrame("Button", nil, tab3, "UIPanelButtonTemplate")
        b:SetSize(166, 26)
        b:SetPoint("TOPLEFT", 4 + col * 172, -24 - row * 31)
        b:SetScript("OnClick", function() SendServerCmd(".epicbosses set " .. def.cmd) end)
        b:SetScript("OnEnter", function(self)
            GameTooltip:SetOwner(self, "ANCHOR_TOP")
            GameTooltip:AddLine(def.label, 1, 0.85, 0.2)
            GameTooltip:AddLine(def.tip, 1, 1, 1, true)
            GameTooltip:Show()
        end)
        b:SetScript("OnLeave", function() GameTooltip:Hide() end)
        UI[def.uiKey] = b
    end

    -- Master Control & Quick Navigation Card
    local ctrlBox = CreateFrame("Frame", nil, tab3)
    ctrlBox:SetPoint("TOPLEFT", 2, -162)
    ctrlBox:SetPoint("TOPRIGHT", -2, -162)
    ctrlBox:SetHeight(148)
    ApplyBackdrop(ctrlBox, 0.72, 0.85, 0.45, 0.20)

    local cHdr = ctrlBox:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    cHdr:SetPoint("TOPLEFT", 10, -10)
    cHdr:SetText("Master Module Controls & Shortcuts")

    UI.sysSummaryLine1 = ctrlBox:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    UI.sysSummaryLine1:SetPoint("TOPLEFT", 10, -32)
    UI.sysSummaryLine1:SetPoint("TOPRIGHT", -10, -32)
    UI.sysSummaryLine1:SetJustifyH("LEFT")

    UI.sysSummaryLine2 = ctrlBox:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    UI.sysSummaryLine2:SetPoint("TOPLEFT", 10, -50)
    UI.sysSummaryLine2:SetPoint("TOPRIGHT", -10, -50)
    UI.sysSummaryLine2:SetJustifyH("LEFT")

    UI.btnModToggle3 = CreateFrame("Button", nil, ctrlBox, "UIPanelButtonTemplate")
    UI.btnModToggle3:SetSize(160, 24)
    UI.btnModToggle3:SetPoint("TOPLEFT", 10, -76)
    UI.btnModToggle3:SetScript("OnClick", function() SendServerCmd(".epicbosses toggle") end)

    local bGoImm = CreateFrame("Button", nil, ctrlBox, "UIPanelButtonTemplate")
    bGoImm:SetSize(160, 24)
    bGoImm:SetPoint("LEFT", UI.btnModToggle3, "RIGHT", 6, 0)
    bGoImm:SetText("Open Immunities Tab")
    bGoImm:SetScript("OnClick", function() SelectTab(4) end)

    local bGoFX = CreateFrame("Button", nil, ctrlBox, "UIPanelButtonTemplate")
    bGoFX:SetSize(160, 24)
    bGoFX:SetPoint("LEFT", bGoImm, "RIGHT", 6, 0)
    bGoFX:SetText("Open FX Studio Tab")
    bGoFX:SetScript("OnClick", function() SelectTab(6) end)

    local bGoTgt = CreateFrame("Button", nil, ctrlBox, "UIPanelButtonTemplate")
    bGoTgt:SetSize(160, 24)
    bGoTgt:SetPoint("TOPLEFT", 10, -108)
    bGoTgt:SetText("Open Target RP Editor")
    bGoTgt:SetScript("OnClick", function() SendServerCmd(".epicbosses sync target"); SelectTab(5) end)

    local bSyncNow = CreateFrame("Button", nil, ctrlBox, "UIPanelButtonTemplate")
    bSyncNow:SetSize(160, 24)
    bSyncNow:SetPoint("LEFT", bGoTgt, "RIGHT", 6, 0)
    bSyncNow:SetText("Resync Server State")
    bSyncNow:SetScript("OnClick", function() SendServerCmd(".epicbosses sync") end)

    local bSysRestore = CreateFrame("Button", nil, ctrlBox, "UIPanelButtonTemplate")
    bSysRestore:SetSize(160, 24)
    bSysRestore:SetPoint("LEFT", bSyncNow, "RIGHT", 6, 0)
    bSysRestore:SetText("Restore .conf Defaults")
    bSysRestore:SetScript("OnClick", function() SendServerCmd(".reload config") end)

    local sysTip = tab3:CreateFontString(nil, "OVERLAY", "GameFontDisableSmall")
    sysTip:SetPoint("TOPLEFT", 4, -326)
    sysTip:SetWidth(506)
    sysTip:SetJustifyH("LEFT")
    sysTip:SetText("All subsystems operate 100% in server RAM with zero database writes. Toggling off any feature cleanly restores affected creatures within 1 second (or out of combat for AI swaps).")
end

--- TAB 4: Immunities (Dedicated Tab + Interactive 7-School Strip Checkboxes + Target Overrides) ---
do
    local tab4 = tabContents[4]

    local immHdr = tab4:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    immHdr:SetPoint("TOPLEFT", 4, -2)
    immHdr:SetText("Vanilla Boss Crowd Control Standardization (TBC / WotLK Level)")

    local immDefs = {
        { uiKey = "immMaster", label = "Immunities Master",  cmd = "immunities", tip = "Master toggle for all boss CC immunities and Vanilla/TBC elemental strip." },
        { uiKey = "immStun",   label = "Stun Immunity",      cmd = "vstun",      tip = "Blocks stuns on Vanilla bosses (respects ExcludedStunCreatures)." },
        { uiKey = "immSil",    label = "Silence & Kick",     cmd = "vsilence",   tip = "Blocks silences and interrupts (respects ExcludedSilenceInterruptCreatures)." },
        { uiKey = "immCC",     label = "Hard Crowd Control", cmd = "vcc",        tip = "Blocks Fear, Polymorph, Charm, Freeze, Sleep, etc. (Viscidus remains freezable)." },
        { uiKey = "immMove",   label = "Movement & Kiting",  cmd = "vmove",      tip = "Blocks Roots, Snares, Death Grip and Knockbacks (kited bosses excluded)." },
        { uiKey = "immDisarm", label = "Disarm Immunity",    cmd = "vdisarm",    tip = "Blocks Main-Hand, Off-Hand and Ranged Disarms (Herod, Broodlord, etc. excluded)." },
    }

    for idx, def in ipairs(immDefs) do
        local col = (idx - 1) % 3
        local row = math.floor((idx - 1) / 3)
        local b = CreateFrame("Button", nil, tab4, "UIPanelButtonTemplate")
        b:SetSize(166, 23)
        b:SetPoint("TOPLEFT", 4 + col * 172, -20 - row * 27)
        b:SetScript("OnClick", function() SendServerCmd(".epicbosses set " .. def.cmd) end)
        b:SetScript("OnEnter", function(self)
            GameTooltip:SetOwner(self, "ANCHOR_TOP")
            GameTooltip:AddLine(def.label, 1, 0.85, 0.2)
            GameTooltip:AddLine(def.tip, 1, 1, 1, true)
            GameTooltip:Show()
        end)
        b:SetScript("OnLeave", function() GameTooltip:Hide() end)
        UI[def.uiKey] = b
    end

    -- Helper to build an interactive Elemental School Strip card (Vanilla & TBC)
    local function BuildElementalCard(yTop, title, toggleKey, toggleCmd, nonBossKey, nonBossCmd, maskField, maskCmd, schoolBtnsKey, maskBoxKey, maskReadoutKey)
        local box = CreateFrame("Frame", nil, tab4)
        box:SetPoint("TOPLEFT", 2, yTop)
        box:SetPoint("TOPRIGHT", -2, yTop)
        box:SetHeight(110)
        ApplyBackdrop(box, 0.72, 0.35, 0.60, 0.85)

        local hdr = box:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall")
        hdr:SetPoint("TOPLEFT", 10, -7)
        hdr:SetText(title)

        local readout = box:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
        readout:SetPoint("TOPRIGHT", -10, -7)
        readout:SetJustifyH("RIGHT")
        UI[maskReadoutKey] = readout

        local bEn = CreateFrame("Button", nil, box, "UIPanelButtonTemplate")
        bEn:SetSize(196, 21)
        bEn:SetPoint("TOPLEFT", 10, -24)
        bEn:SetScript("OnClick", function() SendServerCmd(".epicbosses set " .. toggleCmd) end)
        UI[toggleKey] = bEn

        local bNB = CreateFrame("Button", nil, box, "UIPanelButtonTemplate")
        bNB:SetSize(196, 21)
        bNB:SetPoint("LEFT", bEn, "RIGHT", 8, 0)
        bNB:SetScript("OnClick", function() SendServerCmd(".epicbosses set " .. nonBossCmd) end)
        UI[nonBossKey] = bNB

        -- 7 Clickable Spell School Buttons (Physical, Holy, Fire, Nature, Frost, Shadow, Arcane)
        UI[schoolBtnsKey] = {}
        for i, sc in ipairs(SCHOOL_DEFS) do
            local sb = CreateFrame("Button", nil, box, "UIPanelButtonTemplate")
            sb:SetSize(66, 21)
            sb:SetPoint("TOPLEFT", 10 + (i - 1) * 71, -50)
            sb:SetText(sc.name)
            sb:SetScript("OnClick", function()
                local cur = EB.state[maskField] or 126
                local nxt = HasBit(cur, sc.bit) and (cur - sc.bit) or (cur + sc.bit)
                SendServerCmd(".epicbosses set " .. maskCmd .. " " .. tostring(nxt))
            end)
            UI[schoolBtnsKey][sc.bit] = { btn = sb, def = sc }
        end

        -- Presets + Manual Mask Input
        local b126 = CreateFrame("Button", nil, box, "UIPanelButtonTemplate")
        b126:SetSize(116, 20)
        b126:SetPoint("TOPLEFT", 10, -78)
        b126:SetText("All Magic (126)")
        b126:SetScript("OnClick", function() SendServerCmd(".epicbosses set " .. maskCmd .. " 126") end)

        local b127 = CreateFrame("Button", nil, box, "UIPanelButtonTemplate")
        b127:SetSize(118, 20)
        b127:SetPoint("LEFT", b126, "RIGHT", 6, 0)
        b127:SetText("All Schools (127)")
        b127:SetScript("OnClick", function() SendServerCmd(".epicbosses set " .. maskCmd .. " 127") end)

        local b0 = CreateFrame("Button", nil, box, "UIPanelButtonTemplate")
        b0:SetSize(74, 20)
        b0:SetPoint("LEFT", b127, "RIGHT", 6, 0)
        b0:SetText("Clear (0)")
        b0:SetScript("OnClick", function() SendServerCmd(".epicbosses set " .. maskCmd .. " 0") end)

        local mLbl = box:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
        mLbl:SetPoint("LEFT", b0, "RIGHT", 14, 0)
        mLbl:SetText("Mask:")

        local function SubmitM()
            local v = ParseInputNumber(UI[maskBoxKey], 0, 127, true)
            if v ~= nil then SendServerCmd(".epicbosses set " .. maskCmd .. " " .. tostring(v)) end
        end
        local eb = CreateNumericBox(box, "EBS_" .. maskBoxKey, 42, 3, SubmitM)
        eb:SetPoint("LEFT", mLbl, "RIGHT", 6, 0)
        UI[maskBoxKey] = eb

        local bSet = CreateFrame("Button", nil, box, "UIPanelButtonTemplate")
        bSet:SetSize(48, 19)
        bSet:SetPoint("LEFT", eb, "RIGHT", 4, 0)
        bSet:SetText("Apply")
        bSet:SetScript("OnClick", SubmitM)
    end

    BuildElementalCard(-80,  "Vanilla Elemental Immunity Strip (Expansion 0)", "btnVElem", "velem", "btnVElemNonB", "velemnonboss", "vElemMask", "velemmask", "vSchoolBtns", "vMaskBox", "vMaskReadout")
    BuildElementalCard(-198, "TBC Elemental Immunity Strip (Expansion 1)",     "btnTElem", "telem", "btnTElemNonB", "telemnonboss", "tElemMask", "telemmask", "tSchoolBtns", "tMaskBox", "tMaskReadout")

    -- Selected Target Live Immunity Overrides
    local tiBox = CreateFrame("Frame", nil, tab4)
    tiBox:SetPoint("TOPLEFT", 2, -316)
    tiBox:SetPoint("TOPRIGHT", -2, -316)
    tiBox:SetHeight(82)
    ApplyBackdrop(tiBox, 0.72, 0.85, 0.55, 0.20)

    local tiHdr = tiBox:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall")
    tiHdr:SetPoint("TOPLEFT", 10, -8)
    tiHdr:SetText("Selected Target Immunity Overrides (Live RAM by Creature Entry)")

    UI.immTargetLine = tiBox:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    UI.immTargetLine:SetPoint("TOPLEFT", 10, -26)
    UI.immTargetLine:SetPoint("TOPRIGHT", -10, -26)
    UI.immTargetLine:SetJustifyH("LEFT")

    UI.btnTgtForceBoss = CreateFrame("Button", nil, tiBox, "UIPanelButtonTemplate")
    UI.btnTgtForceBoss:SetSize(158, 22)
    UI.btnTgtForceBoss:SetPoint("TOPLEFT", 10, -48)
    UI.btnTgtForceBoss:SetScript("OnClick", function() SendServerCmd(".epicbosses target forceboss") end)

    UI.btnTgtExclImm = CreateFrame("Button", nil, tiBox, "UIPanelButtonTemplate")
    UI.btnTgtExclImm:SetSize(160, 22)
    UI.btnTgtExclImm:SetPoint("LEFT", UI.btnTgtForceBoss, "RIGHT", 6, 0)
    UI.btnTgtExclImm:SetScript("OnClick", function() SendServerCmd(".epicbosses target excludeimm") end)

    UI.btnTgtExclElem = CreateFrame("Button", nil, tiBox, "UIPanelButtonTemplate")
    UI.btnTgtExclElem:SetSize(162, 22)
    UI.btnTgtExclElem:SetPoint("LEFT", UI.btnTgtExclImm, "RIGHT", 6, 0)
    UI.btnTgtExclElem:SetScript("OnClick", function() SendServerCmd(".epicbosses target excludeelem") end)

    local bImmInspect = CreateFrame("Button", nil, tab4, "UIPanelButtonTemplate")
    bImmInspect:SetSize(180, 22)
    bImmInspect:SetPoint("TOPLEFT", 4, -412)
    bImmInspect:SetText("Inspect Selected Target")
    bImmInspect:SetScript("OnClick", function() SendServerCmd(".epicbosses sync target") end)

    local bImmRestore = CreateFrame("Button", nil, tab4, "UIPanelButtonTemplate")
    bImmRestore:SetSize(140, 22)
    bImmRestore:SetPoint("TOPRIGHT", -4, -412)
    bImmRestore:SetText("Restore .conf")
    bImmRestore:SetScript("OnClick", function() SendServerCmd(".reload config") end)
end

--- TAB 5: Target RP & Combat Editor (Inspector + Full Live RAM RP/FX/Spells/Weapons/Threat) ---
do
    local tab5 = tabContents[5]

    local tgtHdr = tab5:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    tgtHdr:SetPoint("TOPLEFT", 4, -2)
    tgtHdr:SetText("Live Target Inspector")

    local btnInspect = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    btnInspect:SetSize(118, 18)
    btnInspect:SetPoint("TOPRIGHT", -108, 0)
    btnInspect:SetText("Inspect Target")
    btnInspect:SetScript("OnClick", function() SendServerCmd(".epicbosses sync target") end)

    local btnChatStatus = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    btnChatStatus:SetSize(98, 18)
    btnChatStatus:SetPoint("TOPRIGHT", -4, 0)
    btnChatStatus:SetText("Print Status")
    btnChatStatus:SetScript("OnClick", function() SendServerCmd(".epicbosses status") end)

    local tgtBox = CreateFrame("Frame", nil, tab5)
    tgtBox:SetPoint("TOPLEFT", 2, -20)
    tgtBox:SetPoint("TOPRIGHT", -2, -20)
    tgtBox:SetHeight(106)
    ApplyBackdrop(tgtBox, 0.72, 0.75, 0.45, 0.25)

    UI.tgtLines = {}
    for i = 1, 6 do
        local fs = tgtBox:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
        fs:SetPoint("TOPLEFT", 8, -7 - (i - 1) * 16)
        fs:SetPoint("TOPRIGHT", -8, -7 - (i - 1) * 16)
        fs:SetJustifyH("LEFT")
        UI.tgtLines[i] = fs
    end

    local rpHdr = tab5:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    rpHdr:SetPoint("TOPLEFT", 4, -132)
    rpHdr:SetText("Live RAM RP, FX & Combat Editor (Selected Creature Entry)")

    -- Row 1: Cosmetic Aura + Block Native AI
    local auLbl = tab5:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    auLbl:SetPoint("TOPLEFT", 4, -153)
    auLbl:SetText("Aura Spell ID:")

    local function SubmitAura()
        local id = ParseInputNumber(UI.rpAuraBox, 0, 999999, true)
        if id ~= nil then SendServerCmd(".epicbosses target aura " .. tostring(id)) end
    end
    UI.rpAuraBox = CreateNumericBox(tab5, "EBS_RpAuraBox", 62, 6, SubmitAura)
    UI.rpAuraBox:SetPoint("TOPLEFT", 90, -149)

    local btnAuSet = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    btnAuSet:SetSize(54, 19)
    btnAuSet:SetPoint("LEFT", UI.rpAuraBox, "RIGHT", 4, 0)
    btnAuSet:SetText("Apply")
    btnAuSet:SetScript("OnClick", SubmitAura)

    local btnAuClr = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    btnAuClr:SetSize(50, 19)
    btnAuClr:SetPoint("LEFT", btnAuSet, "RIGHT", 4, 0)
    btnAuClr:SetText("Clear")
    btnAuClr:SetScript("OnClick", function() SendServerCmd(".epicbosses target aura 0") end)

    UI.btnRpBlockAI = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    UI.btnRpBlockAI:SetSize(156, 19)
    UI.btnRpBlockAI:SetPoint("TOPRIGHT", -4, -149)
    UI.btnRpBlockAI:SetText("Block Native AI: OFF")
    UI.btnRpBlockAI:SetScript("OnClick", function() SendServerCmd(".epicbosses target blockai") end)

    -- Quick Aura Pills (7 x 68px, step 73 -> 510px)
    local auraPresets = {
        { lbl = "Fire",   id = 46231 },
        { lbl = "Frost",  id = 12544 },
        { lbl = "Shadow", id = 16567 },
        { lbl = "Toxic",  id = 22577 },
        { lbl = "Arcane", id = 45512 },
        { lbl = "Storm",  id = 324   },
        { lbl = "Thorns", id = 467   },
    }
    for i, ap in ipairs(auraPresets) do
        local ab = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
        ab:SetSize(68, 18)
        ab:SetPoint("TOPLEFT", 4 + (i - 1) * 73, -174)
        ab:SetText(ap.lbl)
        ab:SetScript("OnClick", function() SendServerCmd(".epicbosses target aura " .. tostring(ap.id)) end)
    end

    -- Row 2: Appearance (Model / eEntry + Scale + Weapon Mode)
    local apLbl = tab5:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    apLbl:SetPoint("TOPLEFT", 4, -201)
    apLbl:SetText("Model / eID:")

    UI.rpModelBox = CreateFrame("EditBox", "EBS_RpModelBox", tab5, "InputBoxTemplate")
    UI.rpModelBox:SetSize(66, 20)
    UI.rpModelBox:SetPoint("TOPLEFT", 82, -197)
    UI.rpModelBox:SetAutoFocus(false)
    UI.rpModelBox:SetMaxLetters(10)
    UI.rpModelBox:SetScript("OnEscapePressed", function(self) self:ClearFocus() end)

    local scLbl = tab5:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    scLbl:SetPoint("LEFT", UI.rpModelBox, "RIGHT", 6, 0)
    scLbl:SetText("Scale:")

    UI.rpScaleBox = CreateNumericBox(tab5, "EBS_RpScaleBox", 38, 4)
    UI.rpScaleBox:SetPoint("LEFT", scLbl, "RIGHT", 4, 0)
    UI.rpScaleBox:SetText("0.0")

    UI.btnRpWepMode = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    UI.btnRpWepMode:SetSize(134, 19)
    UI.btnRpWepMode:SetPoint("LEFT", UI.rpScaleBox, "RIGHT", 6, 0)
    UI.btnRpWepMode:SetText("Weapons: Keep Original")
    UI.btnRpWepMode:SetScript("OnClick", function(self)
        EB.rpWepMode = ((EB.rpWepMode or 0) + 1) % 3
        self:SetText("Weapons: " .. (WEAPON_MODES[EB.rpWepMode] or "Keep Original"))
    end)

    local btnApSet = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    btnApSet:SetSize(52, 19)
    btnApSet:SetPoint("LEFT", UI.btnRpWepMode, "RIGHT", 4, 0)
    btnApSet:SetText("Apply")
    btnApSet:SetScript("OnClick", function()
        local tok = string.gsub(UI.rpModelBox:GetText() or "", "^%s*(.-)%s*$", "%1")
        local sc = ParseInputNumber(UI.rpScaleBox, 0.0, 15.0, false) or 0.0
        if tok == "" then tok = "0" end
        SendServerCmd(string.format(".epicbosses target appearance %s %.2f %d", tok, sc, EB.rpWepMode or 0))
    end)

    local btnApClr = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    btnApClr:SetSize(48, 19)
    btnApClr:SetPoint("LEFT", btnApSet, "RIGHT", 3, 0)
    btnApClr:SetText("Clear")
    btnApClr:SetScript("OnClick", function() SendServerCmd(".epicbosses target appearance clear") end)

    -- Row 3: Custom Weapons by Item ID (WeaponMode 3)
    local cwLbl = tab5:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    cwLbl:SetPoint("TOPLEFT", 4, -227)
    cwLbl:SetText("Main-Hand:")

    UI.rpMhBox = CreateNumericBox(tab5, "EBS_RpMhBox", 54, 6)
    UI.rpMhBox:SetPoint("TOPLEFT", 76, -223)
    UI.rpMhBox:SetText("0")

    local ohLbl = tab5:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    ohLbl:SetPoint("LEFT", UI.rpMhBox, "RIGHT", 8, 0)
    ohLbl:SetText("Off-Hand:")

    UI.rpOhBox = CreateNumericBox(tab5, "EBS_RpOhBox", 54, 6)
    UI.rpOhBox:SetPoint("LEFT", ohLbl, "RIGHT", 6, 0)
    UI.rpOhBox:SetText("0")

    local rgLbl = tab5:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    rgLbl:SetPoint("LEFT", UI.rpOhBox, "RIGHT", 8, 0)
    rgLbl:SetText("Ranged:")

    UI.rpRgBox = CreateNumericBox(tab5, "EBS_RpRgBox", 54, 6)
    UI.rpRgBox:SetPoint("LEFT", rgLbl, "RIGHT", 6, 0)
    UI.rpRgBox:SetText("0")

    local btnEquipWep = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    btnEquipWep:SetSize(98, 19)
    btnEquipWep:SetPoint("LEFT", UI.rpRgBox, "RIGHT", 8, 0)
    btnEquipWep:SetText("Equip Items")
    btnEquipWep:SetScript("OnClick", function()
        local mh = ParseInputNumber(UI.rpMhBox, 0, 999999, true) or 0
        local oh = ParseInputNumber(UI.rpOhBox, 0, 999999, true) or 0
        local rg = ParseInputNumber(UI.rpRgBox, 0, 999999, true) or 0
        SendServerCmd(string.format(".epicbosses target weapons %d %d %d", mh, oh, rg))
    end)

    -- Row 4: Rename (Name | Title)
    local rnLbl = tab5:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    rnLbl:SetPoint("TOPLEFT", 4, -253)
    rnLbl:SetText("Name | Title:")

    UI.rpRenameBox = CreateFrame("EditBox", "EBS_RpRenameBox", tab5, "InputBoxTemplate")
    UI.rpRenameBox:SetSize(294, 20)
    UI.rpRenameBox:SetPoint("TOPLEFT", 86, -249)
    UI.rpRenameBox:SetAutoFocus(false)
    UI.rpRenameBox:SetMaxLetters(48)
    UI.rpRenameBox:SetScript("OnEscapePressed", function(self) self:ClearFocus() end)

    local btnRnSet = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    btnRnSet:SetSize(68, 19)
    btnRnSet:SetPoint("LEFT", UI.rpRenameBox, "RIGHT", 6, 0)
    btnRnSet:SetText("Rename")
    btnRnSet:SetScript("OnClick", function()
        local nm = string.gsub(UI.rpRenameBox:GetText() or "", "^%s*(.-)%s*$", "%1")
        if nm ~= "" then SendServerCmd(".epicbosses target rename " .. nm) end
    end)

    local btnRnClr = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    btnRnClr:SetSize(54, 19)
    btnRnClr:SetPoint("LEFT", btnRnSet, "RIGHT", 4, 0)
    btnRnClr:SetText("Clear")
    btnRnClr:SetScript("OnClick", function() SendServerCmd(".epicbosses target rename clear") end)

    -- Row 5: Creature Type + Target Weather
    local ctLbl = tab5:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    ctLbl:SetPoint("TOPLEFT", 4, -279)
    ctLbl:SetText("Type:")

    UI.btnRpTypePick = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    UI.btnRpTypePick:SetSize(118, 19)
    UI.btnRpTypePick:SetPoint("TOPLEFT", 46, -275)
    UI.btnRpTypePick:SetText("Demon (3)")
    UI.btnRpTypePick:SetScript("OnClick", function(self)
        EB.rpTypeIdx = (EB.rpTypeIdx % #CREATURE_TYPES) + 1
        local ct = CREATURE_TYPES[EB.rpTypeIdx]
        self:SetText(ct.name .. " (" .. tostring(ct.id) .. ")")
    end)

    local btnCtSet = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    btnCtSet:SetSize(48, 19)
    btnCtSet:SetPoint("LEFT", UI.btnRpTypePick, "RIGHT", 4, 0)
    btnCtSet:SetText("Apply")
    btnCtSet:SetScript("OnClick", function()
        local ct = CREATURE_TYPES[EB.rpTypeIdx]
        SendServerCmd(".epicbosses target type " .. tostring(ct.id))
    end)

    local wLbl = tab5:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    wLbl:SetPoint("TOPLEFT", 226, -279)
    wLbl:SetText("Weather:")

    UI.btnRpWeatherPick = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    UI.btnRpWeatherPick:SetSize(102, 19)
    UI.btnRpWeatherPick:SetPoint("TOPLEFT", 286, -275)
    UI.btnRpWeatherPick:SetText("Rain")
    UI.btnRpWeatherPick:SetScript("OnClick", function(self)
        EB.rpWeatherIdx = (EB.rpWeatherIdx % #WEATHER_CHOICES) + 1
        self:SetText(WEATHER_CHOICES[EB.rpWeatherIdx].name)
    end)

    local btnWSet = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    btnWSet:SetSize(52, 19)
    btnWSet:SetPoint("LEFT", UI.btnRpWeatherPick, "RIGHT", 4, 0)
    btnWSet:SetText("Apply")
    btnWSet:SetScript("OnClick", function()
        local wc = WEATHER_CHOICES[EB.rpWeatherIdx]
        SendServerCmd(string.format(".epicbosses target weather %d 0.85", wc.id))
    end)

    local btnWClr = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    btnWClr:SetSize(48, 19)
    btnWClr:SetPoint("LEFT", btnWSet, "RIGHT", 4, 0)
    btnWClr:SetText("Clear")
    btnWClr:SetScript("OnClick", function() SendServerCmd(".epicbosses target weather 0") end)

    -- Row 6: Target Camera Shake + Aggro Sound
    local shLbl = tab5:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    shLbl:SetPoint("TOPLEFT", 4, -305)
    shLbl:SetText("Shake ID:")

    local function SubmitTgtShake()
        local v = ParseInputNumber(UI.rpShakeBox, 0, 65, true)
        if v ~= nil then SendServerCmd(".epicbosses target shake " .. tostring(v)) end
    end
    UI.rpShakeBox = CreateNumericBox(tab5, "EBS_RpShakeBox", 40, 2, SubmitTgtShake)
    UI.rpShakeBox:SetPoint("TOPLEFT", 68, -301)
    UI.rpShakeBox:SetText("65")

    local btnShSet = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    btnShSet:SetSize(48, 19)
    btnShSet:SetPoint("LEFT", UI.rpShakeBox, "RIGHT", 4, 0)
    btnShSet:SetText("Apply")
    btnShSet:SetScript("OnClick", SubmitTgtShake)

    local btnShOff = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    btnShOff:SetSize(44, 19)
    btnShOff:SetPoint("LEFT", btnShSet, "RIGHT", 3, 0)
    btnShOff:SetText("Clear")
    btnShOff:SetScript("OnClick", function() SendServerCmd(".epicbosses target shake 0") end)

    local sndLbl = tab5:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    sndLbl:SetPoint("TOPLEFT", 220, -305)
    sndLbl:SetText("Sound ID:")

    local function SubmitTgtSound()
        local v = ParseInputNumber(UI.rpSoundBox, 0, 999999, true)
        if v ~= nil then SendServerCmd(".epicbosses target sound " .. tostring(v)) end
    end
    UI.rpSoundBox = CreateNumericBox(tab5, "EBS_RpSoundBox", 62, 6, SubmitTgtSound)
    UI.rpSoundBox:SetPoint("TOPLEFT", 286, -301)

    local btnSndSet = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    btnSndSet:SetSize(82, 19)
    btnSndSet:SetPoint("LEFT", UI.rpSoundBox, "RIGHT", 4, 0)
    btnSndSet:SetText("Play & Set")
    btnSndSet:SetScript("OnClick", SubmitTgtSound)

    local btnSndOff = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    btnSndOff:SetSize(48, 19)
    btnSndOff:SetPoint("LEFT", btnSndSet, "RIGHT", 4, 0)
    btnSndOff:SetText("Clear")
    btnSndOff:SetScript("OnClick", function() SendServerCmd(".epicbosses target sound 0") end)

    -- Row 7: Phase Transmog (HP% + DisplayID)
    local tmLbl = tab5:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    tmLbl:SetPoint("TOPLEFT", 4, -331)
    tmLbl:SetText("Phase Transmog HP %:")

    UI.rpTmogHpBox = CreateNumericBox(tab5, "EBS_RpTmogHpBox", 40, 3)
    UI.rpTmogHpBox:SetPoint("TOPLEFT", 144, -327)
    UI.rpTmogHpBox:SetText("50")

    local tdLbl = tab5:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    tdLbl:SetPoint("LEFT", UI.rpTmogHpBox, "RIGHT", 10, 0)
    tdLbl:SetText("Display ID:")

    UI.rpTmogDispBox = CreateNumericBox(tab5, "EBS_RpTmogDispBox", 66, 6)
    UI.rpTmogDispBox:SetPoint("LEFT", tdLbl, "RIGHT", 6, 0)

    local btnTmSet = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    btnTmSet:SetSize(58, 19)
    btnTmSet:SetPoint("LEFT", UI.rpTmogDispBox, "RIGHT", 6, 0)
    btnTmSet:SetText("Apply")
    btnTmSet:SetScript("OnClick", function()
        local hp = ParseInputNumber(UI.rpTmogHpBox, 1, 100, false) or 50
        local disp = ParseInputNumber(UI.rpTmogDispBox, 0, 999999, true) or 0
        SendServerCmd(string.format(".epicbosses target transmog %.0f %d", hp, disp))
    end)

    local btnTmOff = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    btnTmOff:SetSize(52, 19)
    btnTmOff:SetPoint("LEFT", btnTmSet, "RIGHT", 4, 0)
    btnTmOff:SetText("Clear")
    btnTmOff:SetScript("OnClick", function() SendServerCmd(".epicbosses target transmog 0 0") end)

    -- Row 8: Aggro Yell
    local ylLbl = tab5:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    ylLbl:SetPoint("TOPLEFT", 4, -357)
    ylLbl:SetText("Aggro Yell:")

    UI.rpYellBox = CreateFrame("EditBox", "EBS_RpYellBox", tab5, "InputBoxTemplate")
    UI.rpYellBox:SetSize(298, 20)
    UI.rpYellBox:SetPoint("TOPLEFT", 82, -353)
    UI.rpYellBox:SetAutoFocus(false)
    UI.rpYellBox:SetMaxLetters(90)
    UI.rpYellBox:SetScript("OnEscapePressed", function(self) self:ClearFocus() end)

    local btnYlSet = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    btnYlSet:SetSize(68, 19)
    btnYlSet:SetPoint("LEFT", UI.rpYellBox, "RIGHT", 6, 0)
    btnYlSet:SetText("Set Yell")
    btnYlSet:SetScript("OnClick", function()
        local txt = string.gsub(UI.rpYellBox:GetText() or "", "^%s*(.-)%s*$", "%1")
        if txt ~= "" then SendServerCmd(".epicbosses target yell " .. txt) end
    end)

    local btnYlClr = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    btnYlClr:SetSize(54, 19)
    btnYlClr:SetPoint("LEFT", btnYlSet, "RIGHT", 4, 0)
    btnYlClr:SetText("Clear")
    btnYlClr:SetScript("OnClick", function() SendServerCmd(".epicbosses target yell clear") end)

    -- Row 9: Custom Combat Spell (Add / Clear)
    local spLbl = tab5:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    spLbl:SetPoint("TOPLEFT", 4, -383)
    spLbl:SetText("Spell ID:")

    UI.rpSpellIdBox = CreateNumericBox(tab5, "EBS_RpSpellIdBox", 58, 6)
    UI.rpSpellIdBox:SetPoint("TOPLEFT", 64, -379)

    local spCdLbl = tab5:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    spCdLbl:SetPoint("LEFT", UI.rpSpellIdBox, "RIGHT", 6, 0)
    spCdLbl:SetText("Interval (ms):")

    UI.rpSpellCdBox = CreateNumericBox(tab5, "EBS_RpSpellCdBox", 52, 6)
    UI.rpSpellCdBox:SetPoint("LEFT", spCdLbl, "RIGHT", 5, 0)
    UI.rpSpellCdBox:SetText("12000")

    local spHpLbl = tab5:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    spHpLbl:SetPoint("LEFT", UI.rpSpellCdBox, "RIGHT", 6, 0)
    spHpLbl:SetText("HP %:")

    UI.rpSpellHpBox = CreateNumericBox(tab5, "EBS_RpSpellHpBox", 36, 3)
    UI.rpSpellHpBox:SetPoint("LEFT", spHpLbl, "RIGHT", 4, 0)
    UI.rpSpellHpBox:SetText("100")

    local btnSpAdd = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    btnSpAdd:SetSize(74, 19)
    btnSpAdd:SetPoint("LEFT", UI.rpSpellHpBox, "RIGHT", 6, 0)
    btnSpAdd:SetText("Add Spell")
    btnSpAdd:SetScript("OnClick", function()
        local sid = ParseInputNumber(UI.rpSpellIdBox, 1, 999999, true)
        local cd  = ParseInputNumber(UI.rpSpellCdBox, 0, 120000, true) or 12000
        local hp  = ParseInputNumber(UI.rpSpellHpBox, 1, 100, false) or 100
        if sid then SendServerCmd(string.format(".epicbosses target spell %d %d %.0f 0 54", sid, cd, hp)) end
    end)

    local btnSpClr = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    btnSpClr:SetSize(86, 19)
    btnSpClr:SetPoint("LEFT", btnSpAdd, "RIGHT", 4, 0)
    btnSpClr:SetText("Clear Spells")
    btnSpClr:SetScript("OnClick", function() SendServerCmd(".epicbosses target spell clear") end)

    -- Row 10: Threat Reset (Add / Clear)
    local arLbl = tab5:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    arLbl:SetPoint("TOPLEFT", 4, -409)
    arLbl:SetText("Threat Reset (ms):")

    UI.rpAggroCdBox = CreateNumericBox(tab5, "EBS_RpAggroCdBox", 54, 6)
    UI.rpAggroCdBox:SetPoint("TOPLEFT", 118, -405)
    UI.rpAggroCdBox:SetText("20000")

    local arHpLbl = tab5:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    arHpLbl:SetPoint("LEFT", UI.rpAggroCdBox, "RIGHT", 8, 0)
    arHpLbl:SetText("Below HP %:")

    UI.rpAggroHpBox = CreateNumericBox(tab5, "EBS_RpAggroHpBox", 38, 3)
    UI.rpAggroHpBox:SetPoint("LEFT", arHpLbl, "RIGHT", 5, 0)
    UI.rpAggroHpBox:SetText("100")

    local btnArAdd = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    btnArAdd:SetSize(88, 19)
    btnArAdd:SetPoint("LEFT", UI.rpAggroHpBox, "RIGHT", 8, 0)
    btnArAdd:SetText("Add Reset")
    btnArAdd:SetScript("OnClick", function()
        local cd = ParseInputNumber(UI.rpAggroCdBox, 0, 180000, true) or 20000
        local hp = ParseInputNumber(UI.rpAggroHpBox, 1, 100, false) or 100
        SendServerCmd(string.format(".epicbosses target aggroreset %d %.0f 1 15", cd, hp))
    end)

    local btnArClr = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    btnArClr:SetSize(96, 19)
    btnArClr:SetPoint("LEFT", btnArAdd, "RIGHT", 6, 0)
    btnArClr:SetText("Clear Resets")
    btnArClr:SetScript("OnClick", function() SendServerCmd(".epicbosses target aggroreset clear") end)

    -- Row 11: Clear All / Restore
    local btnClearAllRP = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    btnClearAllRP:SetSize(250, 22)
    btnClearAllRP:SetPoint("TOPLEFT", 4, -440)
    btnClearAllRP:SetText("Clear All Live Overrides on Target")
    btnClearAllRP:SetScript("OnClick", function() SendServerCmd(".epicbosses target clear") end)

    local btnTgtReload = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    btnTgtReload:SetSize(250, 22)
    btnTgtReload:SetPoint("LEFT", btnClearAllRP, "RIGHT", 8, 0)
    btnTgtReload:SetText("Restore All from .conf")
    btnTgtReload:SetScript("OnClick", function() SendServerCmd(".reload config") end)
end

--- TAB 6: FX Studio (Smooth Weather & Dual-Layer Camera Shake — Spacious & Zero Overflow) ---
do
    local tabFX = tabContents[6]

    local fxHdr = tabFX:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    fxHdr:SetPoint("TOPLEFT", 4, -2)
    fxHdr:SetText("Atmosphere FX Studio — Smooth Weather & Dual-Layer Camera Shake")

    -- Smooth Weather Server Box (512 x 142)
    local wBox = CreateFrame("Frame", nil, tabFX)
    wBox:SetPoint("TOPLEFT", 2, -22)
    wBox:SetPoint("TOPRIGHT", -2, -22)
    wBox:SetHeight(142)
    ApplyBackdrop(wBox, 0.72, 0.25, 0.65, 0.90)

    local wHdr = wBox:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall")
    wHdr:SetPoint("TOPLEFT", 10, -7)
    wHdr:SetText("Smooth Boss Weather (WeatherVibe-Style Stepped Fade-In & Fade-Out)")

    UI.fxWeatherBtn = CreateFrame("Button", nil, wBox, "UIPanelButtonTemplate")
    UI.fxWeatherBtn:SetSize(160, 21)
    UI.fxWeatherBtn:SetPoint("TOPLEFT", 10, -25)
    UI.fxWeatherBtn:SetScript("OnClick", function() SendServerCmd(".epicbosses set weather") end)

    local testWeatherIdx = 0
    local testWeatherList = {
        { id = 1,  name = "Rain" },
        { id = 2,  name = "Snow" },
        { id = 3,  name = "Sandstorm" },
        { id = 86, name = "Thunders" },
        { id = 0,  name = "Fade Out (Clear)" },
    }
    local bTestWeather = CreateFrame("Button", nil, wBox, "UIPanelButtonTemplate")
    bTestWeather:SetSize(192, 21)
    bTestWeather:SetPoint("LEFT", UI.fxWeatherBtn, "RIGHT", 8, 0)
    bTestWeather:SetText("|cff66eeffTest Weather Cycle|r")
    bTestWeather:SetScript("OnClick", function()
        testWeatherIdx = (testWeatherIdx % #testWeatherList) + 1
        local w = testWeatherList[testWeatherIdx]
        SendServerCmd(".epicbosses set testweather " .. tostring(w.id))
        bTestWeather:SetText("|cff66eeffTest: " .. w.name .. "|r")
    end)
    bTestWeather:SetScript("OnEnter", function(self)
        GameTooltip:SetOwner(self, "ANCHOR_TOP")
        GameTooltip:AddLine("Test Smooth Weather Cycle", 0.4, 0.9, 1.0)
        GameTooltip:AddLine("Cycles Rain -> Snow -> Sandstorm -> Thunders -> Fade Out using your live Fade In, Fade Out and Steps settings. Works even with ActivateWeather = 1.", 1, 1, 1, true)
        GameTooltip:Show()
    end)
    bTestWeather:SetScript("OnLeave", function() GameTooltip:Hide() end)

    local bClearW = CreateFrame("Button", nil, wBox, "UIPanelButtonTemplate")
    bClearW:SetSize(124, 21)
    bClearW:SetPoint("LEFT", bTestWeather, "RIGHT", 8, 0)
    bClearW:SetText("Clear Sky")
    bClearW:SetScript("OnClick", function() SendServerCmd(".epicbosses set testweather 0") end)

    UI.fxBoxes = {}
    local function AddFxNum(parent, xLbl, yOff, lbl, boxX, boxW, cfgKey, cmd, minV, maxV)
        local fs = parent:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
        fs:SetPoint("TOPLEFT", xLbl, yOff)
        fs:SetText(lbl)
        local function Sub()
            local v = ParseInputNumber(UI.fxBoxes[cfgKey], minV, maxV, true)
            if v ~= nil then
                EB.fxCfg[cfgKey] = v
                SendServerCmd(".epicbosses set " .. cmd .. " " .. tostring(v))
            end
        end
        local eb = CreateNumericBox(parent, "EBS_Fx_" .. cfgKey, boxW, 5, Sub)
        eb:SetPoint("TOPLEFT", boxX, yOff + 4)
        UI.fxBoxes[cfgKey] = eb
        local btn = CreateFrame("Button", nil, parent, "UIPanelButtonTemplate")
        btn:SetSize(48, 18)
        btn:SetPoint("LEFT", eb, "RIGHT", 4, 0)
        btn:SetText("Apply")
        btn:SetScript("OnClick", Sub)
    end

    AddFxNum(wBox, 10,  -58,  "Fade In (seconds):",    136, 44, "weatherInSec",  "weatherin",    0,  30)
    AddFxNum(wBox, 260, -58,  "Fade Out (seconds):",   390, 44, "weatherOutSec", "weatherout",   0,  30)
    AddFxNum(wBox, 10,  -86,  "Transition Steps:",     136, 44, "weatherSteps",  "weathersteps", 1,  12)
    AddFxNum(wBox, 260, -86,  "Intensity (%):",        390, 44, "weatherPct",    "weatherpct",   20, 150)
    AddFxNum(wBox, 10,  -114, "Player Radius (yd):",   136, 44, "weatherRad",    "weatherrad",   40, 250)

    -- Dual-Layer Camera Shake Box (512 x 204)
    local sBox = CreateFrame("Frame", nil, tabFX)
    sBox:SetPoint("TOPLEFT", 2, -172)
    sBox:SetPoint("TOPRIGHT", -2, -172)
    sBox:SetHeight(204)
    ApplyBackdrop(sBox, 0.72, 0.90, 0.45, 0.20)

    local sHdr = sBox:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall")
    sHdr:SetPoint("TOPLEFT", 10, -7)
    sHdr:SetText("Dual-Layer Boss Camera Shake (Native SMSG + Addon WorldFrame)")

    UI.fxShakeBtn = CreateFrame("Button", nil, sBox, "UIPanelButtonTemplate")
    UI.fxShakeBtn:SetSize(160, 21)
    UI.fxShakeBtn:SetPoint("TOPLEFT", 10, -25)
    UI.fxShakeBtn:SetScript("OnClick", function() SendServerCmd(".epicbosses set shake") end)

    UI.fxAllBossBtn = CreateFrame("Button", nil, sBox, "UIPanelButtonTemplate")
    UI.fxAllBossBtn:SetSize(204, 21)
    UI.fxAllBossBtn:SetPoint("LEFT", UI.fxShakeBtn, "RIGHT", 8, 0)
    UI.fxAllBossBtn:SetScript("OnClick", function() SendServerCmd(".epicbosses set shakeallbosses") end)
    UI.fxAllBossBtn:SetScript("OnEnter", function(self)
        GameTooltip:SetOwner(self, "ANCHOR_TOP")
        GameTooltip:AddLine("All Bosses Auto-Shake", 1, 0.85, 0.2)
        GameTooltip:AddLine("When ON, automatically applies an epic Camera Shake to EVERY Dungeon, Raid and World Boss even if not listed in EpicBosses.CameraShake.", 1, 1, 1, true)
        GameTooltip:Show()
    end)
    UI.fxAllBossBtn:SetScript("OnLeave", function() GameTooltip:Hide() end)

    local bTestShake = CreateFrame("Button", nil, sBox, "UIPanelButtonTemplate")
    bTestShake:SetSize(112, 21)
    bTestShake:SetPoint("LEFT", UI.fxAllBossBtn, "RIGHT", 8, 0)
    bTestShake:SetText("|cffffaa33Test Shake|r")
    bTestShake:SetScript("OnClick", function()
        if EB.synced then
            SendServerCmd(".epicbosses set testshake")
        else
            StartClientCameraShake(12.0, 1200, 30)
        end
    end)

    AddFxNum(sBox, 10,  -58,  "Server Strength (%):",  146, 46, "shakePct",    "shakepct",    10,  300)
    AddFxNum(sBox, 260, -58,  "Duration (ms):",        382, 52, "shakeDurMs",  "shakedur",    300, 5000)
    AddFxNum(sBox, 10,  -86,  "Native Pulses (1-5):",  146, 46, "shakePulses", "shakepulses", 1,   5)

    local evLbl = sBox:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    evLbl:SetPoint("TOPLEFT", 10, -118)
    evLbl:SetText("Trigger Events:")

    UI.fxEvBtns = {}
    local evDefs = {
        { bit = 1, lbl = "On Aggro",         w = 112 },
        { bit = 2, lbl = "Phase / Transmog", w = 136 },
        { bit = 4, lbl = "On Boss Death",    w = 124 },
    }
    local evX = 114
    for _, ed in ipairs(evDefs) do
        local eb = CreateFrame("Button", nil, sBox, "UIPanelButtonTemplate")
        eb:SetSize(ed.w, 21)
        eb:SetPoint("TOPLEFT", evX, -114)
        eb:SetScript("OnClick", function()
            local cur = EB.fxCfg.shakeEvents or 3
            local nxt = HasBit(cur, ed.bit) and (cur - ed.bit) or (cur + ed.bit)
            EB.fxCfg.shakeEvents = nxt
            SendServerCmd(".epicbosses set shakeevents " .. tostring(nxt))
            if RefreshPanelUI then RefreshPanelUI() end
        end)
        UI.fxEvBtns[ed.bit] = { btn = eb, lbl = ed.lbl }
        evX = evX + ed.w + 8
    end

    UI.fxClientCB = CreateFrame("CheckButton", nil, sBox, "UICheckButtonTemplate")
    UI.fxClientCB:SetSize(22, 22)
    UI.fxClientCB:SetPoint("TOPLEFT", 8, -144)
    local fxCbTxt = UI.fxClientCB:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    fxCbTxt:SetPoint("LEFT", UI.fxClientCB, "RIGHT", 4, 0)
    fxCbTxt:SetText("Enable Client WorldFrame Camera Shake (DirectX 9 Safe)")
    UI.fxClientCB:SetScript("OnClick", function(self)
        local val = self:GetChecked() and true or false
        if EpicBossesUIDB then EpicBossesUIDB.enableScreenShake = val end
        if not val then ResetWorldFrameShake() end
        if RefreshPanelUI then RefreshPanelUI() end
        if RefreshBlizzOptionsPanel then RefreshBlizzOptionsPanel() end
    end)

    local csLbl = sBox:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    csLbl:SetPoint("TOPLEFT", 10, -174)
    csLbl:SetText("Client Shake Strength (25-250%):")

    local function SubClientShake()
        local v = ParseInputNumber(UI.clientShakeBox, 25, 250, true)
        if v ~= nil and EpicBossesUIDB then
            EpicBossesUIDB.shakeStrengthPct = v
            PrintMsg("Client Camera Shake strength set to " .. tostring(v) .. "%.")
        end
    end
    UI.clientShakeBox = CreateNumericBox(sBox, "EBS_ClientShakeBox", 48, 3, SubClientShake)
    UI.clientShakeBox:SetPoint("TOPLEFT", 214, -170)

    local bSetCS = CreateFrame("Button", nil, sBox, "UIPanelButtonTemplate")
    bSetCS:SetSize(52, 18)
    bSetCS:SetPoint("LEFT", UI.clientShakeBox, "RIGHT", 4, 0)
    bSetCS:SetText("Apply")
    bSetCS:SetScript("OnClick", SubClientShake)

    local fxFoot = tabFX:CreateFontString(nil, "OVERLAY", "GameFontDisableSmall")
    fxFoot:SetPoint("TOPLEFT", 4, -390)
    fxFoot:SetWidth(356)
    fxFoot:SetJustifyH("LEFT")
    fxFoot:SetText("Smooth weather automatically fades back to clear sky on boss death, evade, or despawn. Compatible with ActivateWeather = 1 and mod-weather-vibe.")

    local bFxRestore = CreateFrame("Button", nil, tabFX, "UIPanelButtonTemplate")
    bFxRestore:SetSize(134, 22)
    bFxRestore:SetPoint("TOPRIGHT", -4, -390)
    bFxRestore:SetText("Restore .conf")
    bFxRestore:SetScript("OnClick", function() SendServerCmd(".reload config") end)
end

--- TAB 7: Options ---
do
    local tab7 = tabContents[7]

    local optHdr = tab7:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    optHdr:SetPoint("TOPLEFT", 4, -2)
    optHdr:SetText("Display & Addon Options")

    local function CreateOptCB(yOff, label, dbKey, onToggle)
        local cb = CreateFrame("CheckButton", nil, tab7, "UICheckButtonTemplate")
        cb:SetSize(22, 22)
        cb:SetPoint("TOPLEFT", 2, yOff)
        local txt = cb:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
        txt:SetPoint("LEFT", cb, "RIGHT", 4, 0)
        txt:SetText(label)
        cb.dbKey = dbKey
        cb:SetScript("OnClick", function(self)
            local val = self:GetChecked() and true or false
            if EpicBossesUIDB then EpicBossesUIDB[dbKey] = val end
            if onToggle then onToggle(val) end
            if UI.blizzPanel and UI.blizzPanel:IsShown() and RefreshBlizzOptionsPanel then
                RefreshBlizzOptionsPanel()
            end
        end)
        return cb
    end

    UI.optCBs = {
        CreateOptCB(-24,  "Show Floating Affix & Boss HUD", "showHUD", function() RefreshStatusHUD() end),
        CreateOptCB(-48,  "Lock Floating HUD position", "lockHUD"),
        CreateOptCB(-72,  "Auto-inspect targeted creatures in real time", "autoTargetSync"),
        CreateOptCB(-96,  "Show affix and EpicBosses details on creature tooltips", "showUnitTooltip"),
        CreateOptCB(-120, "Show Instance Affix Banner upon entering dungeons or raids", "showAffixBanner"),
        CreateOptCB(-144, "Show combat affix alerts (Raging / Volcanic eruptions)", "showEventToasts"),
        CreateOptCB(-168, "Play subtle sound on banners and alerts", "playSounds"),
        CreateOptCB(-192, "Enable Boss Camera Shake visual effect (Client)", "enableScreenShake", function(val)
            if not val then ResetWorldFrameShake() end
            if RefreshPanelUI then RefreshPanelUI() end
        end),
        CreateOptCB(-216, "Show Minimap button", "showMinimap", function(val)
            if EBS_MinimapButton then
                if val then EBS_MinimapButton:Show() else EBS_MinimapButton:Hide() end
            end
        end),
    }

    UI.btnDemo = CreateFrame("Button", nil, tab7, "UIPanelButtonTemplate")
    UI.btnDemo:SetSize(250, 24)
    UI.btnDemo:SetPoint("TOPLEFT", 4, -254)
    UI.btnDemo:SetText("Preview HUD, Banner & Camera Shake")
    UI.btnDemo:SetScript("OnClick", function()
        EB.demoMode = not EB.demoMode
        RefreshStatusHUD()
        if EB.demoMode then
            ShowAffixBanner(true)
            ShowEventToast("Volcanic Eruption!", "Preview combat affix alert")
            StartClientCameraShake(12.0, 1200, 30)
        end
    end)

    UI.btnResetPos = CreateFrame("Button", nil, tab7, "UIPanelButtonTemplate")
    UI.btnResetPos:SetSize(250, 24)
    UI.btnResetPos:SetPoint("LEFT", UI.btnDemo, "RIGHT", 8, 0)
    UI.btnResetPos:SetText("Reset All Window Positions")
    UI.btnResetPos:SetScript("OnClick", function()
        ResetWorldFrameShake()
        statusHUD:ClearAllPoints()
        statusHUD:SetPoint("TOPRIGHT", UIParent, "TOPRIGHT", -220, -408)
        panel:ClearAllPoints()
        panel:SetPoint("CENTER", UIParent, "CENTER", 0, 0)
        if EpicBossesUIDB then
            EpicBossesUIDB.hudPoint   = { "TOPRIGHT", "UIParent", "TOPRIGHT", -220, -408 }
            EpicBossesUIDB.panelPoint = { "CENTER",   "UIParent", "CENTER",   0,    0    }
        end
        PrintMsg("Window positions reset.")
    end)

    local cmdHint = tab7:CreateFontString(nil, "OVERLAY", "GameFontDisableSmall")
    cmdHint:SetPoint("TOPLEFT", 4, -294)
    cmdHint:SetWidth(506)
    cmdHint:SetJustifyH("LEFT")
    cmdHint:SetText("Slash commands: /eboss (or /epicbosses) | tuning | systems | immunities | target | fx | options | testshake | testweather [1|2|3|86|0] | hud | reroll | sync | demo | minimap")
end

RefreshPanelUI = function()
    if EB.synced then
        UI.panelSyncLabel:SetText("|cff40ff80Synced|r" .. (EB.isAdmin and " |cffffd700(Admin)|r" or ""))
    else
        UI.panelSyncLabel:SetText("|cffffaa00Waiting sync...|r")
    end

    local s  = EB.state
    local ac = EB.afxCfg
    local av = EB.afxVal
    local fx = EB.fxCfg
    local e  = EB.env

    -- Tab 1: Affixes
    local zone = GetRealZoneText() or ("Map #" .. tostring(e.mapId))
    UI.ovLine1:SetText(string.format("Module: %s  |  Affixes: %s  |  Immunities: %s  |  Weather: %s  |  Shake: %s",
        s.enable and "|cff40ff80ON|r" or "|cffff4444OFF|r",
        ac.enable and "|cff40ff80ON|r" or "|cff888888OFF|r",
        s.immOn and "|cff40ff80ON|r" or "|cff888888OFF|r",
        fx.weatherOn and "|cff66eeffON|r" or "|cff888888OFF|r",
        fx.shakeOn and "|cffffaa33ON|r" or "|cff888888OFF|r"))
    UI.ovLine2:SetText(string.format("Zone: |cffffffff%s|r (%s)  |  Affixes Active Here: %s",
        zone, ENV_LABELS[e.envType] or "World",
        e.isExcluded and "|cffff5555Excluded Map|r" or (e.afxActiveHere and "|cff40ff80YES|r" or "|cff888888NO|r")))
    UI.ovLine3:SetText("Active Affixes: " .. FormatAffixMaskList(e.activeMask))
    UI.ovLine4:SetText(string.format("Source: |cff66eeff%s|r  |  Rotation: %s (%d affix%s)",
        e.sourceLabel or "None", ROT_LABELS[ac.rotMode] or "Per-Instance", ac.count or 2, (ac.count == 1) and "" or "es"))

    local displayMask = e.afxActiveHere and e.activeMask or ac.fixedMask
    for idx, def in ipairs(AFFIX_DEFS) do
        local isOn = HasBit(displayMask, def.bit)
        if isOn then
            UI.afxBtns[idx]:SetText(def.color .. def.name .. "|r |cff40ff80[ON]|r")
        else
            UI.afxBtns[idx]:SetText("|cffaaaaaa" .. def.name .. "|r |cff666666[OFF]|r")
        end
    end

    if UI.btnExclMap then
        UI.btnExclMap:SetText(e.isExcluded and "|cff40ff80Unexclude Map|r" or "Exclude Map")
    end

    -- Pool / Fixed List editor
    local editMask = (EB.poolEditMode == 0) and (ac.poolMask or 255) or (ac.fixedMask or 0)
    if UI.btnPoolMode then
        UI.btnPoolMode:SetText(EB.poolEditMode == 0 and "Editing: |cff66eeffRandom Pool|r" or "Editing: |cffffaa33Fixed List|r")
    end
    local cntSelected = 0
    for idx, def in ipairs(AFFIX_DEFS) do
        local on = HasBit(editMask, def.bit)
        if on then cntSelected = cntSelected + 1 end
        if UI.poolBtns and UI.poolBtns[idx] then
            if on then
                UI.poolBtns[idx]:SetText(def.color .. def.name .. "|r")
            else
                UI.poolBtns[idx]:SetText("|cff666666" .. def.name .. "|r")
            end
        end
    end
    if UI.poolCountLbl then
        UI.poolCountLbl:SetText(string.format("|cffccccccSelected: %d / 8|r", cntSelected))
    end

    FormatToggleBtn(UI.btnAfxMaster,  "Affixes",   ac.enable)
    UI.btnAfxRot:SetText("Rotation: |cff66eeff" .. (ROT_LABELS[ac.rotMode] or "Per-Instance") .. "|r")
    UI.btnAfxCount:SetText("Affix Count: |cffffd700" .. tostring(ac.count or 2) .. "|r")
    FormatToggleBtn(UI.btnAfxDun,     "Dungeons",  ac.affDun)
    FormatToggleBtn(UI.btnAfxRaid,    "Raids",     ac.affRaid)
    FormatToggleBtn(UI.btnAfxOW,      "Overworld", ac.affOW)
    FormatToggleBtn(UI.btnAfxAnn,     "Announce",  ac.announce)
    FormatToggleBtn(UI.btnModToggle1, "Module",    s.enable)

    -- Tab 2: Tuning
    for k, eb in pairs(UI.tuneBoxes) do
        SyncEditBoxText(eb, tostring(av[k] or 0))
    end

    -- Tab 3: Subsystems
    FormatToggleBtn(UI.sysAuras,      "Cosmetic Auras",  s.auras)
    FormatToggleBtn(UI.sysSounds,     "Aggro Sounds",    s.sounds)
    FormatToggleBtn(UI.sysShake,      "Camera Shake",    s.shake)
    FormatToggleBtn(UI.sysTransmog,   "Phase Transmog",  s.transmog)
    FormatToggleBtn(UI.sysYells,      "Aggro Yells",     s.yells)
    FormatToggleBtn(UI.sysWeather,    "Boss Weather",    s.weather)
    FormatToggleBtn(UI.sysSpells,     "Custom Spells",   s.spells)
    FormatToggleBtn(UI.sysAggro,      "Threat Resets",   s.aggro)
    FormatToggleBtn(UI.sysAppear,     "Appearance Swap", s.appear)
    FormatToggleBtn(UI.sysRename,     "Creature Rename", s.rename)
    FormatToggleBtn(UI.sysCtype,      "Creature Type",   s.ctype)
    FormatToggleBtn(UI.sysBlockAI,    "Block Native AI", s.blockai)
    FormatToggleBtn(UI.btnModToggle3, "Module",          s.enable)

    if UI.sysSummaryLine1 then
        UI.sysSummaryLine1:SetText(string.format("Status: %s  |  Immunities: %s  |  Vanilla Strip: %s  |  TBC Strip: %s",
            s.enable and "|cff40ff80ENABLED|r" or "|cffff4444DISABLED|r",
            s.immOn and "|cff40ff80ON|r" or "|cff888888OFF|r",
            s.vElem and "|cff40ff80ON|r" or "|cff888888OFF|r",
            s.tElem and "|cff40ff80ON|r" or "|cff888888OFF|r"))
    end
    if UI.sysSummaryLine2 then
        UI.sysSummaryLine2:SetText(string.format("Atmosphere FX: Weather %s (In %ds / Out %ds)  |  Camera Shake %s (%d%%, All Bosses: %s)",
            fx.weatherOn and "|cff66eeffON|r" or "|cff888888OFF|r", fx.weatherInSec or 6, fx.weatherOutSec or 8,
            fx.shakeOn and "|cffffaa33ON|r" or "|cff888888OFF|r", fx.shakePct or 100,
            fx.shakeAllBosses and "YES" or "NO"))
    end

    -- Tab 4: Immunities
    FormatToggleBtn(UI.immMaster, "Immunities",        s.immOn)
    FormatToggleBtn(UI.immStun,   "Stun Immunity",     s.vStun)
    FormatToggleBtn(UI.immSil,    "Silence & Kick",    s.vSil)
    FormatToggleBtn(UI.immCC,     "Hard CC",           s.vCC)
    FormatToggleBtn(UI.immMove,   "Movement & Kiting", s.vMove)
    FormatToggleBtn(UI.immDisarm, "Disarm Immunity",   s.vDisarm)

    FormatToggleBtn(UI.btnVElem,     "Vanilla Strip",      s.vElem)
    FormatToggleBtn(UI.btnVElemNonB, "Include Non-Bosses", s.vElemNonB)
    FormatToggleBtn(UI.btnTElem,     "TBC Strip",          s.tElem)
    FormatToggleBtn(UI.btnTElemNonB, "Include Non-Bosses", s.tElemNonB)
    SyncEditBoxText(UI.vMaskBox, tostring(s.vElemMask or 126))
    SyncEditBoxText(UI.tMaskBox, tostring(s.tElemMask or 126))
    if UI.vMaskReadout then UI.vMaskReadout:SetText("Active: |cff66ccff" .. FormatSchoolMask(s.vElemMask) .. "|r") end
    if UI.tMaskReadout then UI.tMaskReadout:SetText("Active: |cff66ccff" .. FormatSchoolMask(s.tElemMask) .. "|r") end

    if UI.vSchoolBtns then
        for bitVal, entry in pairs(UI.vSchoolBtns) do
            if HasBit(s.vElemMask, bitVal) then entry.btn:SetText(entry.def.color .. entry.def.name .. "|r")
            else entry.btn:SetText("|cff666666" .. entry.def.name .. "|r") end
        end
    end
    if UI.tSchoolBtns then
        for bitVal, entry in pairs(UI.tSchoolBtns) do
            if HasBit(s.tElemMask, bitVal) then entry.btn:SetText(entry.def.color .. entry.def.name .. "|r")
            else entry.btn:SetText("|cff666666" .. entry.def.name .. "|r") end
        end
    end

    local t = EB.target
    if UI.immTargetLine then
        if t.valid then
            UI.immTargetLine:SetText(string.format("Selected: |cffffffff%s|r (Entry %d | %s | %s)",
                t.name, t.entry, EXP_LABELS[t.exp] or "WotLK", t.isBoss and "|cffff5555Boss|r" or "Non-Boss"))
        else
            UI.immTargetLine:SetText("|cff888888Select any creature to toggle per-entry Boss / Exclusion flags in RAM.|r")
        end
    end
    FormatToggleBtn(UI.btnTgtForceBoss, "Force Boss",   t.valid and t.fxForceBoss)
    FormatToggleBtn(UI.btnTgtExclImm,   "Exclude CC",   t.valid and t.fxExclImm)
    FormatToggleBtn(UI.btnTgtExclElem,  "Exclude Elem", t.valid and t.fxExclElem)

    -- Tab 5: Target RP & Combat Editor
    if not t.valid then
        UI.tgtLines[1]:SetText("|cffaaaaaaNo creature currently inspected.|r")
        UI.tgtLines[2]:SetText("|cff888888Target any creature (auto-inspect) or click 'Inspect Target'.|r")
        for i = 3, 6 do UI.tgtLines[i]:SetText("") end
        FormatToggleBtn(UI.btnRpBlockAI, "Block Native AI", false)
    else
        local tag = t.isBoss and " |cffff5555[BOSS]|r" or " |cffaaaaaa[Non-Boss]|r"
        UI.tgtLines[1]:SetText(string.format("|cffffffff%s|r%s  |cffcccccc(%s)|r  |  Entry: %d (Diff: %d)  |  Type: |cff66eeff%s|r  |  Scale: %.2f",
            t.name, tag, EXP_LABELS[t.exp] or "WotLK", t.entry, t.diffEntry, GetCreatureTypeName(t.ctype), t.scale))

        local immNames = {}
        if HasBit(t.immMask, 1)  then table.insert(immNames, "Stun") end
        if HasBit(t.immMask, 2)  then table.insert(immNames, "Silence/Kick") end
        if HasBit(t.immMask, 4)  then table.insert(immNames, "Hard CC") end
        if HasBit(t.immMask, 8)  then table.insert(immNames, "Movement") end
        if HasBit(t.immMask, 16) then table.insert(immNames, "Disarm") end
        UI.tgtLines[2]:SetText("Applied CC Immunities: " .. (#immNames > 0 and ("|cffffaa33" .. table.concat(immNames, ", ") .. "|r") or "|cff888888None|r"))
        UI.tgtLines[3]:SetText("Stripped Elemental Schools: |cff66ccff" .. FormatSchoolMask(t.strippedMask) .. "|r")

        local fDefs = {
            { 1, "Aura(" .. tostring(t.fxAuraId or 0) .. ")" }, { 2, "Sound(" .. tostring(t.fxSoundId or 0) .. ")" },
            { 4, "Shake(" .. tostring(t.fxShakeId or 0) .. ")" }, { 8, "Transmog(" .. tostring(t.fxTmogDisp or 0) .. ")" },
            { 16, "Yell" }, { 32, "Weather(" .. tostring(t.fxWType or 0) .. ")" },
            { 64, "Spells(" .. tostring(t.spellCount) .. ")" }, { 128, "ThreatResets(" .. tostring(t.aggroCount) .. ")" },
            { 256, "Appearance" }, { 512, "Rename" }, { 1024, "Type" }, { 2048, "BlockAI" },
        }
        local activeFeats = {}
        for _, fd in ipairs(fDefs) do
            if HasBit(t.featFlags, fd[1]) then table.insert(activeFeats, fd[2]) end
        end
        UI.tgtLines[4]:SetText("Active Features: " .. (#activeFeats > 0 and ("|cff40ff80" .. table.concat(activeFeats, ", ") .. "|r") or "|cff888888None|r"))
        UI.tgtLines[5]:SetText("Zone Affixes: " .. (e.afxActiveHere and FormatAffixMaskList(e.activeMask) or "|cff888888Inactive|r"))

        local afxState = {}
        if t.isRaging then table.insert(afxState, "|cffff6622RAGING|r") end
        if t.bolStacks > 0 then table.insert(afxState, "|cffffd700Bolstering x" .. tostring(t.bolStacks) .. "|r") end
        UI.tgtLines[6]:SetText("Live Combat Buffs: " .. (#afxState > 0 and table.concat(afxState, ", ") or "|cff888888None|r"))

        FormatToggleBtn(UI.btnRpBlockAI, "Block Native AI", HasBit(t.featFlags, 2048))
        SyncEditBoxText(UI.rpAuraBox, tostring(t.fxAuraId or 0))
        SyncEditBoxText(UI.rpShakeBox, tostring((t.fxShakeId and t.fxShakeId > 0) and t.fxShakeId or 65))
        SyncEditBoxText(UI.rpSoundBox, tostring(t.fxSoundId or 0))
        if t.fxTmogHp and t.fxTmogHp > 0 then SyncEditBoxText(UI.rpTmogHpBox, tostring(math.floor(t.fxTmogHp + 0.5))) end
        if t.fxTmogDisp and t.fxTmogDisp > 0 then SyncEditBoxText(UI.rpTmogDispBox, tostring(t.fxTmogDisp)) end
    end

    -- Tab 6: FX Studio
    FormatToggleBtn(UI.fxWeatherBtn, "Boss Weather",          fx.weatherOn)
    FormatToggleBtn(UI.fxShakeBtn,   "Camera Shake",          fx.shakeOn)
    FormatToggleBtn(UI.fxAllBossBtn, "All Bosses Auto-Shake", fx.shakeAllBosses)
    for k, eb in pairs(UI.fxBoxes) do
        SyncEditBoxText(eb, tostring(fx[k] or 0))
    end
    if UI.fxEvBtns then
        local evM = fx.shakeEvents or 3
        for bitVal, entry in pairs(UI.fxEvBtns) do
            if HasBit(evM, bitVal) then
                entry.btn:SetText("|cff40ff80" .. entry.lbl .. "|r")
            else
                entry.btn:SetText("|cff888888" .. entry.lbl .. "|r")
            end
        end
    end
    if EpicBossesUIDB then
        if UI.fxClientCB then UI.fxClientCB:SetChecked(EpicBossesUIDB.enableScreenShake and true or false) end
        SyncEditBoxText(UI.clientShakeBox, tostring(EpicBossesUIDB.shakeStrengthPct or 100))
    end

    -- Tab 7: Options
    if EpicBossesUIDB then
        for _, cb in ipairs(UI.optCBs) do
            cb:SetChecked(EpicBossesUIDB[cb.dbKey] and true or false)
        end
    end
end

--------------------------------------------------------------------------------
-- 4. Draggable Minimap Button + Right-Click Quick Action Menu
--------------------------------------------------------------------------------

local quickDropdown = CreateFrame("Frame", "EBS_QuickDropDown", UIParent, "UIDropDownMenuTemplate")

local function InitQuickDropdown(self, level)
    local info = UIDropDownMenu_CreateInfo()
    info.isTitle = true
    info.notCheckable = true
    info.text = "|cffff8833Epic Bosses Quick Menu|r"
    UIDropDownMenu_AddButton(info, level)

    local items = {
        {
            text = (EpicBossesUIDB and EpicBossesUIDB.showHUD) and "Hide Affix HUD" or "Show Affix HUD",
            func = function()
                EpicBossesUIDB.showHUD = not EpicBossesUIDB.showHUD
                RefreshStatusHUD()
            end,
        },
        {
            text = EB.afxCfg.enable and "Disable Affixes" or "|cff40ff80Enable Affixes|r",
            func = function() SendServerCmd(".epicbosses set affixes") end,
        },
        { text = "Reroll Current Instance Affixes",       func = function() SendServerCmd(".epicbosses affix reroll") end },
        { text = "Disable Affixes in Current Instance",   func = function() SendServerCmd(".epicbosses affix set none") end },
        { text = "Open Affix Tuning",                     func = function() SelectTab(2); panel:Show() end },
        { text = "Open Immersion & RP Subsystems",        func = function() SelectTab(3); panel:Show() end },
        { text = "Open Boss Immunities & Elemental Strip",func = function() SelectTab(4); panel:Show() end },
        { text = "Open Target RP & Combat Editor",        func = function() SendServerCmd(".epicbosses sync target"); SelectTab(5); panel:Show() end },
        { text = "|cff66eeffOpen Atmosphere FX Studio|r", func = function() SelectTab(6); panel:Show() end },
        { text = "|cffffaa33Test Camera Shake|r",         func = function() SendServerCmd(".epicbosses set testshake") end },
        {
            text = EB.state.enable and "|cffff6666Disable EpicBosses Module|r" or "|cff40ff80Enable EpicBosses Module|r",
            func = function() SendServerCmd(".epicbosses toggle") end,
        },
    }

    for _, def in ipairs(items) do
        local btn = UIDropDownMenu_CreateInfo()
        btn.notCheckable = true
        btn.text = def.text
        btn.func = def.func
        UIDropDownMenu_AddButton(btn, level)
    end
end

UIDropDownMenu_Initialize(quickDropdown, InitQuickDropdown, "MENU")

local minimapBtn = CreateFrame("Button", "EBS_MinimapButton", Minimap)
minimapBtn:SetSize(31, 31)
minimapBtn:SetFrameStrata("MEDIUM")
minimapBtn:SetFrameLevel(8)
minimapBtn:RegisterForClicks("LeftButtonUp", "RightButtonUp")
minimapBtn:RegisterForDrag("LeftButton")
minimapBtn:SetHighlightTexture("Interface\\Minimap\\UI-Minimap-ZoomButton-Highlight")

do
    local mmBg = minimapBtn:CreateTexture(nil, "BACKGROUND")
    mmBg:SetTexture("Interface\\Icons\\INV_Misc_Head_Dragon_01")
    mmBg:SetSize(20, 20)
    mmBg:SetPoint("CENTER", 0, 1)

    local mmBorder = minimapBtn:CreateTexture(nil, "OVERLAY")
    mmBorder:SetTexture("Interface\\Minimap\\MiniMap-TrackingBorder")
    mmBorder:SetSize(52, 52)
    mmBorder:SetPoint("TOPLEFT", 0, 0)
end

UpdateMinimapPosition = function()
    local angle = math.rad((EpicBossesUIDB and EpicBossesUIDB.minimapAngle) or 165)
    local x = math.cos(angle) * 80
    local y = math.sin(angle) * 80
    minimapBtn:ClearAllPoints()
    minimapBtn:SetPoint("CENTER", Minimap, "CENTER", x, y)
end

minimapBtn:SetScript("OnDragStart", function(self)
    self:SetScript("OnUpdate", function()
        local mx, my = Minimap:GetCenter()
        local cx, cy = GetCursorPosition()
        local scale  = Minimap:GetEffectiveScale()
        cx, cy = cx / scale, cy / scale
        local angle = math.deg(math.atan2(cy - my, cx - mx))
        if EpicBossesUIDB then EpicBossesUIDB.minimapAngle = angle end
        UpdateMinimapPosition()
    end)
end)
minimapBtn:SetScript("OnDragStop", function(self) self:SetScript("OnUpdate", nil) end)

minimapBtn:SetScript("OnClick", function(self, button)
    if button == "RightButton" then
        ToggleDropDownMenu(1, nil, quickDropdown, self, 0, 0)
    else
        if panel:IsShown() then panel:Hide() else RefreshPanelUI(); SelectTab(activeTab); panel:Show() end
    end
end)

minimapBtn:SetScript("OnEnter", function(self)
    GameTooltip:SetOwner(self, "ANCHOR_LEFT")
    GameTooltip:AddLine("|cffff8833Epic Bosses|r  |cff888888v2.1.0|r")
    GameTooltip:AddLine("Module: " .. (EB.state.enable and "|cff40ff80ENABLED|r" or "|cffff4444DISABLED|r"), 1, 1, 1)
    if EB.env.afxActiveHere and EB.env.activeMask > 0 then
        GameTooltip:AddLine("Active Affixes: " .. FormatAffixMaskList(EB.env.activeMask), 1, 0.9, 0.7)
    else
        GameTooltip:AddLine("Affixes: " .. (EB.afxCfg.enable and "|cffaaaaaaInactive in this zone|r" or "|cff888888Disabled|r"), 0.8, 0.8, 0.8)
    end
    GameTooltip:AddLine(string.format("Atmosphere FX: Weather %s | Camera Shake %s",
        EB.fxCfg.weatherOn and "|cff66eeffON|r" or "|cff888888OFF|r",
        EB.fxCfg.shakeOn and "|cffffaa33ON|r" or "|cff888888OFF|r"), 0.85, 0.85, 0.85)
    GameTooltip:AddLine(" ")
    GameTooltip:AddLine("|cff00ff00Left-Click:|r Open Control Panel", 0.8, 0.8, 0.8)
    GameTooltip:AddLine("|cff00ff00Right-Click:|r Quick Affix, FX & Module Menu", 0.8, 0.8, 0.8)
    GameTooltip:Show()
end)
minimapBtn:SetScript("OnLeave", function() GameTooltip:Hide() end)

--------------------------------------------------------------------------------
-- 5. Subtle Creature Tooltip Integration
--------------------------------------------------------------------------------

GameTooltip:HookScript("OnTooltipCleared", function(self) self._ebsStamped = nil end)

GameTooltip:HookScript("OnTooltipSetUnit", function(self)
    if self._ebsStamped or not EpicBossesUIDB or not EpicBossesUIDB.showUnitTooltip or not EB.synced or not EB.state.enable then
        return
    end
    local _, unit = self:GetUnit()
    if not unit or UnitIsPlayer(unit) then return end

    local e = EB.env
    local t = EB.target
    if t.valid and UnitExists("target") and UnitIsUnit(unit, "target") then
        local lines = {}
        if e.afxActiveHere and e.activeMask > 0 then
            table.insert(lines, "Affixes: " .. FormatAffixMaskList(e.activeMask))
        end
        if t.isRaging then table.insert(lines, "|cffff6622RAGING|r") end
        if t.bolStacks > 0 then table.insert(lines, "|cffffd700Bolstering x" .. tostring(t.bolStacks) .. "|r") end
        if t.strippedMask > 0 then table.insert(lines, "Elemental Strip: " .. FormatSchoolMask(t.strippedMask)) end
        if #lines > 0 then
            self._ebsStamped = true
            self:AddLine("|cffff8833[Epic Bosses]|r " .. table.concat(lines, " | "), 1.0, 0.82, 0.60)
            self:Show()
        end
        return
    end

    if UnitCanAttack("player", unit) and e.afxActiveHere and e.activeMask > 0 then
        self._ebsStamped = true
        self:AddLine("|cffff8833[Epic Bosses]|r Affixes: " .. FormatAffixMaskList(e.activeMask), 1.0, 0.78, 0.50)
        self:Show()
    end
end)

--------------------------------------------------------------------------------
-- 6. Protocol Parser (CHAT_MSG_ADDON prefix "EBS") & Event Loop
--------------------------------------------------------------------------------

local function RefreshAllViews()
    RefreshStatusHUD()
    if panel:IsShown() then RefreshPanelUI() end
    if UI.blizzPanel and UI.blizzPanel:IsShown() and RefreshBlizzOptionsPanel then RefreshBlizzOptionsPanel() end
end

local function HandleAddonMessage(msg)
    if not msg or msg == "" then return end
    local p = { strsplit("|", msg) }
    local tag = p[1]

    if tag == "STATE" then
        EB.synced          = true
        EB.state.enable    = (tonumber(p[2]) == 1)
        EB.state.auras     = (tonumber(p[3]) == 1)
        EB.state.sounds    = (tonumber(p[4]) == 1)
        EB.state.shake     = (tonumber(p[5]) == 1)
        EB.state.transmog  = (tonumber(p[6]) == 1)
        EB.state.yells     = (tonumber(p[7]) == 1)
        EB.state.weather   = (tonumber(p[8]) == 1)
        EB.state.spells    = (tonumber(p[9]) == 1)
        EB.state.aggro     = (tonumber(p[10]) == 1)
        EB.state.appear    = (tonumber(p[11]) == 1)
        EB.state.rename    = (tonumber(p[12]) == 1)
        EB.state.ctype     = (tonumber(p[13]) == 1)
        EB.state.blockai   = (tonumber(p[14]) == 1)
        EB.state.immOn     = (tonumber(p[15]) == 1)
        EB.state.vStun     = (tonumber(p[16]) == 1)
        EB.state.vSil      = (tonumber(p[17]) == 1)
        EB.state.vCC       = (tonumber(p[18]) == 1)
        EB.state.vMove     = (tonumber(p[19]) == 1)
        EB.state.vDisarm   = (tonumber(p[20]) == 1)
        EB.state.vElem     = (tonumber(p[21]) == 1)
        EB.state.vElemNonB = (tonumber(p[22]) == 1)
        EB.state.vElemMask = tonumber(p[23]) or 126
        EB.state.tElem     = (tonumber(p[24]) == 1)
        EB.state.tElemNonB = (tonumber(p[25]) == 1)
        EB.state.tElemMask = tonumber(p[26]) or 126
        EB.isAdmin         = (tonumber(p[27]) == 1)
        RefreshAllViews()

    elseif tag == "FXCFG" then
        EB.fxCfg.weatherOn      = (tonumber(p[2]) == 1)
        EB.fxCfg.weatherInSec   = tonumber(p[3]) or 6
        EB.fxCfg.weatherOutSec  = tonumber(p[4]) or 8
        EB.fxCfg.weatherSteps   = tonumber(p[5]) or 5
        EB.fxCfg.weatherPct     = tonumber(p[6]) or 100
        EB.fxCfg.weatherRad     = tonumber(p[7]) or 120
        EB.fxCfg.shakeOn        = (tonumber(p[8]) == 1)
        EB.fxCfg.shakePct       = tonumber(p[9]) or 100
        EB.fxCfg.shakeDurMs     = tonumber(p[10]) or 1200
        EB.fxCfg.shakePulses    = tonumber(p[11]) or 2
        EB.fxCfg.shakeEvents    = tonumber(p[12]) or 3
        EB.fxCfg.shakeAllBosses = (tonumber(p[13]) == 1)
        RefreshAllViews()

    elseif tag == "SHAKE" then
        StartClientCameraShake(tonumber(p[2]) or 12, tonumber(p[3]) or 1200, tonumber(p[4]) or 30)

    elseif tag == "AFXCFG" then
        EB.synced           = true
        EB.afxCfg.enable    = (tonumber(p[2]) == 1)
        EB.afxCfg.affDun    = (tonumber(p[3]) == 1)
        EB.afxCfg.affRaid   = (tonumber(p[4]) == 1)
        EB.afxCfg.affOW     = (tonumber(p[5]) == 1)
        EB.afxCfg.rotMode   = tonumber(p[6]) or 1
        EB.afxCfg.count     = tonumber(p[7]) or 2
        EB.afxCfg.announce  = (tonumber(p[8]) == 1)
        EB.afxCfg.poolMask  = tonumber(p[9]) or 255
        EB.afxCfg.fixedMask = tonumber(p[10]) or 0
        RefreshAllViews()

    elseif tag == "AFXVAL" then
        EB.afxVal.fortDmg  = tonumber(p[2]) or 20
        EB.afxVal.fortRed  = tonumber(p[3]) or 15
        EB.afxVal.tyrDmg   = tonumber(p[4]) or 20
        EB.afxVal.tyrRed   = tonumber(p[5]) or 20
        EB.afxVal.ragHp    = tonumber(p[6]) or 30
        EB.afxVal.ragDmg   = tonumber(p[7]) or 35
        EB.afxVal.bolRad   = tonumber(p[8]) or 30
        EB.afxVal.bolDmg   = tonumber(p[9]) or 12
        EB.afxVal.bolRed   = tonumber(p[10]) or 8
        EB.afxVal.bolMax   = tonumber(p[11]) or 5
        EB.afxVal.vampPct  = tonumber(p[12]) or 25
        EB.afxVal.vampCap  = tonumber(p[13]) or 5
        EB.afxVal.necPct   = tonumber(p[14]) or 3
        EB.afxVal.necMax   = tonumber(p[15]) or 15
        EB.afxVal.necDur   = tonumber(p[16]) or 8
        EB.afxVal.sangRad  = tonumber(p[17]) or 10
        EB.afxVal.sangHeal = tonumber(p[18]) or 10
        EB.afxVal.sangDmg  = tonumber(p[19]) or 6
        EB.afxVal.volSec   = tonumber(p[20]) or 10
        EB.afxVal.volDmg   = tonumber(p[21]) or 10
        RefreshAllViews()

    elseif tag == "ENV" then
        EB.synced            = true
        EB.env.mapId         = tonumber(p[2]) or 0
        EB.env.diff          = tonumber(p[3]) or 0
        EB.env.envType       = tonumber(p[4]) or 0
        EB.env.isExcluded    = (tonumber(p[5]) == 1)
        EB.env.afxActiveHere = (tonumber(p[6]) == 1)
        EB.env.activeMask    = tonumber(p[7]) or 0
        EB.env.isCustomInst  = (tonumber(p[8]) == 1)
        EB.env.sourceLabel   = p[9] or "None"

        local bKey = tostring(EB.env.mapId) .. ":" .. tostring(EB.env.activeMask)
        if EB.env.afxActiveHere and EB.env.activeMask > 0 and (EB.env.envType == 1 or EB.env.envType == 2) and bKey ~= EB.lastBannerKey then
            EB.lastBannerKey = bKey
            ShowAffixBanner(false)
        end
        RefreshAllViews()

    elseif tag == "NEC" then
        local stacks = tonumber(p[2]) or 0
        local durSec = tonumber(p[3]) or 8
        EB.env.necStacks   = stacks
        EB.env.necExpireAt = (stacks > 0) and (GetTime() + durSec) or 0
        RefreshStatusHUD()

    elseif tag == "EVENT" then
        ShowEventToast(p[2] or "Epic Bosses", p[3] or "")

    elseif tag == "TARGET" and p[2] == "NONE" then
        EB.target.valid = false
        RefreshAllViews()

    elseif tag == "TGT" then
        EB.target.valid        = true
        EB.target.entry        = tonumber(p[2]) or 0
        EB.target.diffEntry    = tonumber(p[3]) or 0
        EB.target.exp          = tonumber(p[4]) or 0
        EB.target.isBoss       = (tonumber(p[5]) == 1)
        EB.target.immMask      = tonumber(p[6]) or 0
        EB.target.strippedMask = tonumber(p[7]) or 0
        EB.target.featFlags    = tonumber(p[8]) or 0
        EB.target.spellCount   = tonumber(p[9]) or 0
        EB.target.aggroCount   = tonumber(p[10]) or 0
        EB.target.bolStacks    = tonumber(p[11]) or 0
        EB.target.isRaging     = (tonumber(p[12]) == 1)
        EB.target.scale        = tonumber(p[13]) or 1.0
        EB.target.ctype        = tonumber(p[14]) or 0
        EB.target.name         = p[15] or "Unknown"
        RefreshAllViews()

    elseif tag == "TGTFX" then
        EB.target.fxAuraId    = tonumber(p[2]) or 0
        EB.target.fxWType     = tonumber(p[3]) or 0
        EB.target.fxWGrade    = tonumber(p[4]) or 0.85
        EB.target.fxShakeId   = tonumber(p[5]) or 0
        EB.target.fxSoundId   = tonumber(p[6]) or 0
        EB.target.fxTmogHp    = tonumber(p[7]) or 0
        EB.target.fxTmogDisp  = tonumber(p[8]) or 0
        EB.target.fxWepMode   = tonumber(p[9]) or 0
        EB.target.fxForceBoss = (tonumber(p[10]) == 1)
        EB.target.fxExclImm   = (tonumber(p[11]) == 1)
        EB.target.fxExclElem  = (tonumber(p[12]) == 1)
        RefreshAllViews()
    end
end

local eventFrame = CreateFrame("Frame")
eventFrame:RegisterEvent("ADDON_LOADED")
eventFrame:RegisterEvent("PLAYER_ENTERING_WORLD")
eventFrame:RegisterEvent("ZONE_CHANGED_NEW_AREA")
eventFrame:RegisterEvent("PLAYER_TARGET_CHANGED")
eventFrame:RegisterEvent("CHAT_MSG_ADDON")

local pendingSyncAt = 0
local pendingTargetSyncAt = 0
local necHudTick = 0

local function InitSavedVariables()
    if type(EpicBossesUIDB) ~= "table" then EpicBossesUIDB = {} end
    for k, v in pairs(DEFAULT_DB) do
        if EpicBossesUIDB[k] == nil then EpicBossesUIDB[k] = v end
    end

    if type(EpicBossesUIDB.hudPoint) == "table" then
        local hp = EpicBossesUIDB.hudPoint
        statusHUD:ClearAllPoints()
        statusHUD:SetPoint(hp[1] or "TOPRIGHT", UIParent, hp[3] or "TOPRIGHT", hp[4] or -220, hp[5] or -408)
    end
    if type(EpicBossesUIDB.panelPoint) == "table" then
        local pp = EpicBossesUIDB.panelPoint
        panel:ClearAllPoints()
        panel:SetPoint(pp[1] or "CENTER", UIParent, pp[3] or "CENTER", pp[4] or 0, pp[5] or 0)
    end

    UpdateMinimapPosition()
    if EpicBossesUIDB.showMinimap then minimapBtn:Show() else minimapBtn:Hide() end
    RefreshStatusHUD()
end

eventFrame:SetScript("OnEvent", function(self, event, arg1, arg2)
    if event == "ADDON_LOADED" and arg1 == ADDON_NAME then
        InitSavedVariables()
        SelectTab(1)

    elseif event == "PLAYER_ENTERING_WORLD" then
        ResetWorldFrameShake()
        pendingSyncAt = GetTime() + 2.1

    elseif event == "ZONE_CHANGED_NEW_AREA" then
        pendingSyncAt = GetTime() + 1.1

    elseif event == "PLAYER_TARGET_CHANGED" then
        if not UnitExists("target") or UnitIsPlayer("target") then
            EB.target.valid = false
            EB.lastTargetGuid = ""
            RefreshAllViews()
        elseif EpicBossesUIDB and EpicBossesUIDB.autoTargetSync and EB.synced then
            local g = UnitGUID("target") or ""
            if g ~= "" and g ~= EB.lastTargetGuid then
                EB.lastTargetGuid = g
                pendingTargetSyncAt = GetTime() + 0.30
            end
        end

    elseif event == "CHAT_MSG_ADDON" and arg1 == ADDON_PREFIX then
        HandleAddonMessage(arg2)
    end
end)

eventFrame:SetScript("OnUpdate", function(self, elapsed)
    local now = GetTime()

    if pendingSyncAt > 0 and now >= pendingSyncAt then
        pendingSyncAt = 0
        SendServerCmd(".epicbosses sync")
    end

    if pendingTargetSyncAt > 0 and now >= pendingTargetSyncAt then
        pendingTargetSyncAt = 0
        if UnitExists("target") and not UnitIsPlayer("target") then
            SendServerCmd(".epicbosses sync target")
        end
    end

    if EB.env.necStacks > 0 then
        necHudTick = necHudTick + elapsed
        if necHudTick >= 0.5 then
            necHudTick = 0
            if now >= EB.env.necExpireAt then EB.env.necStacks = 0 end
            RefreshStatusHUD()
        end
    end

    if affixBanner:IsShown() and affixBanner.hideAt > 0 then
        local rem = affixBanner.hideAt - now
        if rem <= 0 then affixBanner:Hide() elseif rem < 1.0 then affixBanner:SetAlpha(rem) end
    end

    if eventToast:IsShown() and eventToast.hideAt > 0 then
        local rem = eventToast.hideAt - now
        if rem <= 0 then eventToast:Hide() elseif rem < 1.0 then eventToast:SetAlpha(rem) end
    end
end)

--------------------------------------------------------------------------------
-- 7. Blizzard Interface -> AddOns Options Panel (355px safe width)
--------------------------------------------------------------------------------

do
    local blizzPanel = CreateFrame("Frame", "EBS_InterfaceOptionsPanel", UIParent)
    blizzPanel.name = "Epic Bosses"
    UI.blizzPanel = blizzPanel

    local bpTitle = blizzPanel:CreateFontString(nil, "ARTWORK", "GameFontNormalLarge")
    bpTitle:SetPoint("TOPLEFT", 16, -16)
    bpTitle:SetText("|cffff8833Epic Bosses UI|r  |cff888888v2.1.0|r")

    local bpSub = blizzPanel:CreateFontString(nil, "ARTWORK", "GameFontHighlightSmall")
    bpSub:SetPoint("TOPLEFT", bpTitle, "BOTTOMLEFT", 0, -6)
    bpSub:SetWidth(355)
    bpSub:SetJustifyH("LEFT")
    bpSub:SetText("Companion UI for mod-epic-bosses: Dungeon/Raid Affixes, Rotation Pool & live RAM tuning, Smooth Weather & Dual-Layer Camera Shake Studio, 12 immersion/RP subsystems, interactive Vanilla/TBC immunities, and real-time Target RP & Combat editor.")

    UI.bpStatus = blizzPanel:CreateFontString(nil, "ARTWORK", "GameFontHighlightSmall")
    UI.bpStatus:SetPoint("TOPLEFT", bpSub, "BOTTOMLEFT", 0, -10)
    UI.bpStatus:SetWidth(355)
    UI.bpStatus:SetJustifyH("LEFT")
    UI.bpStatus:SetText("Server: Waiting sync...\nActive Affixes: None")

    local bpOpenBtn = CreateFrame("Button", nil, blizzPanel, "UIPanelButtonTemplate")
    bpOpenBtn:SetSize(180, 22)
    bpOpenBtn:SetPoint("TOPLEFT", UI.bpStatus, "BOTTOMLEFT", 0, -10)
    bpOpenBtn:SetText("Open Control Panel (/eboss)")
    bpOpenBtn:SetScript("OnClick", function()
        if InterfaceOptionsFrame and InterfaceOptionsFrame:IsShown() then InterfaceOptionsFrame:Hide() end
        RefreshPanelUI(); SelectTab(activeTab); panel:Show()
    end)

    local bpSyncBtn = CreateFrame("Button", nil, blizzPanel, "UIPanelButtonTemplate")
    bpSyncBtn:SetSize(145, 22)
    bpSyncBtn:SetPoint("LEFT", bpOpenBtn, "RIGHT", 8, 0)
    bpSyncBtn:SetText("Resync (.epicbosses)")
    bpSyncBtn:SetScript("OnClick", function()
        SendServerCmd(".epicbosses sync")
        PrintMsg("Requested fresh sync from server.")
    end)

    local bpOptHeader = blizzPanel:CreateFontString(nil, "ARTWORK", "GameFontNormal")
    bpOptHeader:SetPoint("TOPLEFT", bpOpenBtn, "BOTTOMLEFT", 0, -14)
    bpOptHeader:SetText("Display & Addon Options")

    UI.bpCheckboxes = {}
    local bpCheckboxDefs = {
        { label = "Show Floating Affix & Boss HUD",               dbKey = "showHUD", isHUD = true },
        { label = "Lock Floating HUD position",                   dbKey = "lockHUD" },
        { label = "Auto-inspect targeted creatures in real time", dbKey = "autoTargetSync" },
        { label = "Show affix & EpicBosses details on tooltips",  dbKey = "showUnitTooltip" },
        { label = "Show Instance Affix Banner on entry",          dbKey = "showAffixBanner" },
        { label = "Show combat affix alerts (Raging / Volcanic)", dbKey = "showEventToasts" },
        { label = "Play subtle sound on banners and alerts",      dbKey = "playSounds" },
        { label = "Enable Boss Camera Shake visual effect",       dbKey = "enableScreenShake", isShake = true },
        { label = "Show Minimap button",                          dbKey = "showMinimap", isMinimap = true },
    }

    for idx, def in ipairs(bpCheckboxDefs) do
        local cb = CreateFrame("CheckButton", "EBS_BlizzOptCB" .. idx, blizzPanel, "UICheckButtonTemplate")
        cb:SetSize(20, 20)
        cb:SetPoint("TOPLEFT", bpOptHeader, "BOTTOMLEFT", 0, -4 - (idx - 1) * 21)
        local lbl = cb:CreateFontString(nil, "ARTWORK", "GameFontHighlightSmall")
        lbl:SetPoint("LEFT", cb, "RIGHT", 4, 0)
        lbl:SetText(def.label)
        cb.dbKey = def.dbKey
        cb:SetScript("OnClick", function(self)
            local val = self:GetChecked() and true or false
            if EpicBossesUIDB then EpicBossesUIDB[def.dbKey] = val end
            if def.isMinimap and EBS_MinimapButton then
                if val then EBS_MinimapButton:Show() else EBS_MinimapButton:Hide() end
            end
            if def.isHUD then RefreshStatusHUD() end
            if def.isShake and not val then ResetWorldFrameShake() end
            if panel:IsShown() then RefreshPanelUI() end
        end)
        UI.bpCheckboxes[idx] = cb
    end

    local bpDemoBtn = CreateFrame("Button", nil, blizzPanel, "UIPanelButtonTemplate")
    bpDemoBtn:SetSize(172, 22)
    bpDemoBtn:SetPoint("TOPLEFT", bpOptHeader, "BOTTOMLEFT", 0, -200)
    bpDemoBtn:SetText("Preview HUD, Banner & Shake")
    bpDemoBtn:SetScript("OnClick", function() UI.btnDemo:Click() end)

    local bpResetBtn = CreateFrame("Button", nil, blizzPanel, "UIPanelButtonTemplate")
    bpResetBtn:SetSize(170, 22)
    bpResetBtn:SetPoint("LEFT", bpDemoBtn, "RIGHT", 8, 0)
    bpResetBtn:SetText("Reset Window Positions")
    bpResetBtn:SetScript("OnClick", function() UI.btnResetPos:Click() end)

    local bpCmdNote = blizzPanel:CreateFontString(nil, "ARTWORK", "GameFontDisableSmall")
    bpCmdNote:SetPoint("TOPLEFT", bpDemoBtn, "BOTTOMLEFT", 0, -10)
    bpCmdNote:SetWidth(355)
    bpCmdNote:SetJustifyH("LEFT")
    bpCmdNote:SetText("Slash: /eboss | tuning | systems | immunities | target | fx | options | testshake | testweather [1|2|3|86|0] | hud | reroll | sync | demo | minimap")

    RefreshBlizzOptionsPanel = function()
        local syncStr = EB.synced and "|cff40ff80Synced|r" or "|cffffaa00Waiting sync...|r"
        local modStr  = EB.state.enable and "|cff40ff80ENABLED|r" or "|cffff4444DISABLED|r"
        UI.bpStatus:SetText(string.format("Server: %s   |   Module: %s\nActive Affixes: %s",
            syncStr, modStr, EB.env.afxActiveHere and FormatAffixMaskList(EB.env.activeMask) or "|cff888888Inactive|r"))

        if EpicBossesUIDB then
            for _, cb in ipairs(UI.bpCheckboxes) do
                cb:SetChecked(EpicBossesUIDB[cb.dbKey] and true or false)
            end
        end
    end

    blizzPanel:SetScript("OnShow", RefreshBlizzOptionsPanel)
    blizzPanel.refresh = RefreshBlizzOptionsPanel
    InterfaceOptions_AddCategory(blizzPanel)
end

--------------------------------------------------------------------------------
-- 8. Slash Commands (/eboss | /epicbosses)
--------------------------------------------------------------------------------

SLASH_EBSUI1 = "/eboss"
SLASH_EBSUI2 = "/epicbosses"
SlashCmdList["EBSUI"] = function(msg)
    msg = string.lower(string.gsub(msg or "", "^%s*(.-)%s*$", "%1"))
    local cmd, arg = string.match(msg, "^(%S+)%s*(.*)$")
    cmd = cmd or ""

    if cmd == "" or cmd == "ui" or cmd == "affix" or cmd == "affixes" then
        if panel:IsShown() and cmd == "" then
            panel:Hide()
        else
            RefreshPanelUI(); SelectTab(1); panel:Show()
        end
    elseif cmd == "tuning" or cmd == "tune" or cmd == "config" then
        SelectTab(2); panel:Show()
    elseif cmd == "systems" or cmd == "sys" then
        SelectTab(3); panel:Show()
    elseif cmd == "immunities" or cmd == "imm" or cmd == "immunity" then
        SelectTab(4); panel:Show()
    elseif cmd == "target" or cmd == "rp" or cmd == "inspect" then
        SendServerCmd(".epicbosses sync target")
        SelectTab(5); panel:Show()
    elseif cmd == "fx" or cmd == "weather" or cmd == "shake" or cmd == "studio" then
        SelectTab(6); panel:Show()
    elseif cmd == "options" or cmd == "opt" then
        SelectTab(7); panel:Show()
    elseif cmd == "testshake" then
        if arg and arg ~= "" then SendServerCmd(".epicbosses set testshake " .. arg) else SendServerCmd(".epicbosses set testshake") end
    elseif cmd == "testweather" then
        if arg and arg ~= "" then SendServerCmd(".epicbosses set testweather " .. arg) else SendServerCmd(".epicbosses set testweather 1") end
    elseif cmd == "hud" then
        EpicBossesUIDB.showHUD = not EpicBossesUIDB.showHUD
        RefreshStatusHUD()
        PrintMsg("Floating Affix HUD " .. (EpicBossesUIDB.showHUD and "shown." or "hidden."))
    elseif cmd == "reroll" then
        SendServerCmd(".epicbosses affix reroll")
    elseif cmd == "sync" then
        SendServerCmd(".epicbosses sync")
        PrintMsg("Sync requested.")
    elseif cmd == "demo" then
        UI.btnDemo:Click()
    elseif cmd == "minimap" then
        EpicBossesUIDB.showMinimap = not EpicBossesUIDB.showMinimap
        if EpicBossesUIDB.showMinimap then minimapBtn:Show() else minimapBtn:Hide() end
        PrintMsg("Minimap button " .. (EpicBossesUIDB.showMinimap and "shown." or "hidden."))
    else
        PrintMsg("Commands: /eboss | tuning | systems | immunities | target | fx | options | testshake | testweather [1|2|3|86|0] | hud | reroll | sync | demo | minimap")
    end
end
