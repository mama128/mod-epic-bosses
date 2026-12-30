--------------------------------------------------------------------------------
-- EpicBossesUI (WoW 3.3.5a Companion Addon for mod-epic-bosses v2.0.0)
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
    { id = 10, name = "Not Spec." },
    { id = 11, name = "Totem" },
    { id = 12, name = "Non-Combat" },
    { id = 13, name = "Gas Cloud" },
}

local AFFIX_DEFS = {
    { bit = 1,   key = "fortified",  name = "Fortified",  color = "|cff66ccff", short = "Fort",  desc = "Non-bosses deal +%d%% dmg & take -%d%% dmg." },
    { bit = 2,   key = "tyrannical", name = "Tyrannical", color = "|cffff5555", short = "Tyr",   desc = "Bosses deal +%d%% dmg & take -%d%% dmg." },
    { bit = 4,   key = "raging",     name = "Raging",     color = "|cffff8833", short = "Rage",  desc = "Enemies below %d%% HP deal +%d%% damage." },
    { bit = 8,   key = "bolstering", name = "Bolstering", color = "|cffffd700", short = "Bolst", desc = "Non-boss deaths empower allies (%d yd): +%d%% dmg, -%d%% taken (max %d)." },
    { bit = 16,  key = "vampiric",   name = "Vampiric",   color = "|cffff44aa", short = "Vamp",  desc = "Enemies heal for %d%% of damage dealt (cap %d%% max HP/hit)." },
    { bit = 32,  key = "necrotic",   name = "Necrotic",   color = "|cff88ee44", short = "Necr",  desc = "Enemy melee stacks -%d%% healing received (max %d stacks, %ds)." },
    { bit = 64,  key = "sanguine",   name = "Sanguine",   color = "|cffee3366", short = "Sang",  desc = "Non-boss deaths pulse %d yd: heal foes %d%% HP, deal %d%% HP Shadow." },
    { bit = 128, key = "volcanic",   name = "Volcanic",   color = "|cffff6622", short = "Volc",  desc = "Every %ds in combat, erupts under a player for %d%% HP Fire." },
}

local DEFAULT_DB = {
    showMinimap     = true,
    minimapAngle    = 165,
    showHUD         = false,
    lockHUD         = false,
    autoTargetSync  = true,
    showUnitTooltip = true,
    showAffixBanner = true,
    showEventToasts = true,
    playSounds      = true,
    hudPoint        = { "TOPRIGHT", "UIParent", "TOPRIGHT", -220, -408 },
    panelPoint      = { "CENTER",   "UIParent", "CENTER",   0,    0    },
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
    },
    lastBannerKey  = "",
    lastTargetGuid = "",
    demoMode       = false,
    rpTypeIdx      = 3,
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
    DEFAULT_CHAT_FRAME:AddMessage("|cffff8833[EB]|r " .. tostring(msg))
end

local function SafePlaySound(soundName)
    if EpicBossesUIDB and EpicBossesUIDB.playSounds and soundName then
        pcall(PlaySound, soundName)
    end
end

local function SendServerCmd(cmd)
    if not cmd or cmd == "" then
        return
    end
    SendChatMessage(cmd, "SAY")
end

local function ParseInputNumber(editBox, minVal, maxVal, isInt)
    local raw = (editBox and editBox:GetText()) or ""
    raw = string.gsub(raw, ",", ".")
    raw = string.gsub(raw, "^%s*(.-)%s*$", "%1")
    local num = tonumber(raw)
    if not num then
        return nil
    end
    if isInt then
        num = math.floor(num + 0.5)
    end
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
        if onSubmit then
            onSubmit(self)
        end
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
    if k == "fortified" then
        return string.format(def.desc, v.fortDmg, v.fortRed)
    elseif k == "tyrannical" then
        return string.format(def.desc, v.tyrDmg, v.tyrRed)
    elseif k == "raging" then
        return string.format(def.desc, v.ragHp, v.ragDmg)
    elseif k == "bolstering" then
        return string.format(def.desc, v.bolRad, v.bolDmg, v.bolRed, v.bolMax)
    elseif k == "vampiric" then
        return string.format(def.desc, v.vampPct, v.vampCap)
    elseif k == "necrotic" then
        return string.format(def.desc, v.necPct, v.necMax, v.necDur)
    elseif k == "sanguine" then
        return string.format(def.desc, v.sangRad, v.sangHeal, v.sangDmg)
    elseif k == "volcanic" then
        return string.format(def.desc, v.volSec, v.volDmg)
    end
    return ""
end

local function FormatAffixMaskList(mask, useShort)
    local parts = {}
    for _, def in ipairs(AFFIX_DEFS) do
        if HasBit(mask, def.bit) then
            table.insert(parts, def.color .. (useShort and def.short or def.name) .. "|r")
        end
    end
    if #parts == 0 then
        return "|cff888888None|r"
    end
    return table.concat(parts, ", ")
end

local function FormatSchoolMask(mask)
    if not mask or mask == 0 then return "None" end
    if mask == 126 then return "All Magic (126)" end
    if mask == 127 then return "All (127)" end
    local names = {
        { 1, "Phys" }, { 2, "Holy" }, { 4, "Fire" },
        { 8, "Nat" }, { 16, "Frost" }, { 32, "Shad" }, { 64, "Arc" },
    }
    local p = {}
    for _, s in ipairs(names) do
        if HasBit(mask, s[1]) then table.insert(p, s[2]) end
    end
    return table.concat(p, "/") .. " (" .. tostring(mask) .. ")"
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
-- 1. Movable Compact Floating Affix & Boss HUD
--------------------------------------------------------------------------------

local statusHUD = CreateFrame("Frame", "EBS_StatusHUD", UIParent)
statusHUD:SetSize(244, 114)
statusHUD:SetPoint("TOPRIGHT", UIParent, "TOPRIGHT", -220, -408)
statusHUD:SetFrameStrata("MEDIUM")
statusHUD:SetClampedToScreen(true)
statusHUD:EnableMouse(true)
statusHUD:SetMovable(true)
statusHUD:RegisterForDrag("LeftButton")
ApplyBackdrop(statusHUD, 0.90, 0.92, 0.48, 0.20)
statusHUD:Hide()

statusHUD:SetScript("OnDragStart", function(self)
    if EpicBossesUIDB and EpicBossesUIDB.lockHUD then
        return
    end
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
        if EpicBossesUIDB then
            EpicBossesUIDB.showHUD = false
        end
        statusHUD:Hide()
        if RefreshPanelUI then RefreshPanelUI() end
        if RefreshBlizzOptionsPanel then RefreshBlizzOptionsPanel() end
    end)

    UI.hudLine1 = statusHUD:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    UI.hudLine1:SetPoint("TOPLEFT", 10, -26)
    UI.hudLine1:SetPoint("TOPRIGHT", -10, -26)
    UI.hudLine1:SetJustifyH("LEFT")

    UI.hudLine2 = statusHUD:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    UI.hudLine2:SetPoint("TOPLEFT", 10, -42)
    UI.hudLine2:SetPoint("TOPRIGHT", -10, -42)
    UI.hudLine2:SetJustifyH("LEFT")

    UI.hudLine3 = statusHUD:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    UI.hudLine3:SetPoint("TOPLEFT", 10, -58)
    UI.hudLine3:SetPoint("TOPRIGHT", -10, -58)
    UI.hudLine3:SetJustifyH("LEFT")

    UI.hudLine4 = statusHUD:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall")
    UI.hudLine4:SetPoint("TOPLEFT", 10, -73)
    UI.hudLine4:SetPoint("TOPRIGHT", -10, -73)
    UI.hudLine4:SetJustifyH("LEFT")

    UI.hudPanelBtn = CreateFrame("Button", nil, statusHUD, "UIPanelButtonTemplate")
    UI.hudPanelBtn:SetSize(68, 18)
    UI.hudPanelBtn:SetPoint("BOTTOMLEFT", 8, 7)
    UI.hudPanelBtn:SetText("Panel")

    local hudRerollBtn = CreateFrame("Button", nil, statusHUD, "UIPanelButtonTemplate")
    hudRerollBtn:SetSize(74, 18)
    hudRerollBtn:SetPoint("LEFT", UI.hudPanelBtn, "RIGHT", 4, 0)
    hudRerollBtn:SetText("Reroll")
    hudRerollBtn:SetScript("OnClick", function()
        SendServerCmd(".epicbosses affix reroll")
    end)

    local hudClearBtn = CreateFrame("Button", nil, statusHUD, "UIPanelButtonTemplate")
    hudClearBtn:SetSize(76, 18)
    hudClearBtn:SetPoint("LEFT", hudRerollBtn, "RIGHT", 4, 0)
    hudClearBtn:SetText("No Affix")
    hudClearBtn:SetScript("OnClick", function()
        SendServerCmd(".epicbosses affix set none")
    end)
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
    UI.hudHeader:SetText("|cffff8833Epic Bosses:|r " .. stateTag .. (EB.demoMode and " |cffffd700(Demo)|r" or ""))

    local e = EB.env
    local zone = GetRealZoneText() or ("Map #" .. tostring(e.mapId))
    local envName = ENV_LABELS[e.envType] or "World"
    UI.hudLine1:SetText(string.format("%s |cffcccccc(%s)|r", zone, envName))

    if EB.demoMode and e.activeMask == 0 then
        UI.hudLine2:SetText("Affixes: |cffff5555Tyrannical|r, |cffff8833Raging|r")
    elseif e.afxActiveHere and e.activeMask > 0 then
        UI.hudLine2:SetText("Affixes: " .. FormatAffixMaskList(e.activeMask, true))
    elseif not EB.afxCfg.enable then
        UI.hudLine2:SetText("|cff888888Affixes: Disabled|r")
    else
        UI.hudLine2:SetText("|cff888888Affixes: Inactive here|r")
    end

    local now = GetTime()
    if e.necStacks > 0 and e.necExpireAt > now then
        local rem = math.max(0, e.necExpireAt - now)
        local red = math.min(90, e.necStacks * (EB.afxVal.necPct or 3))
        UI.hudLine3:SetText(string.format("|cff88ee44Necrotic: %d stack(s) (-%d%% heal, %.0fs)|r", e.necStacks, red, rem))
    else
        UI.hudLine3:SetText(string.format("Mode: |cff66eeff%s|r (%d) | Imm: %s",
            ROT_LABELS[EB.afxCfg.rotMode] or "Inst", EB.afxCfg.count or 2, EB.state.immOn and "ON" or "OFF"))
    end

    local t = EB.target
    if t.valid and UnitExists("target") then
        local extras = {}
        if t.isRaging then table.insert(extras, "|cffff6622RAGING|r") end
        if t.bolStacks > 0 then table.insert(extras, "|cffffd700Bolst x" .. tostring(t.bolStacks) .. "|r") end
        if t.isBoss then table.insert(extras, "|cffff5555Boss|r") end
        if #extras == 0 then table.insert(extras, "Entry " .. tostring(t.entry)) end
        UI.hudLine4:SetText("|cffffffffTgt:|r " .. table.concat(extras, " | "))
    else
        UI.hudLine4:SetText(string.format("|cffaaaaaaV.Elem: %s | T.Elem: %s | RP: %s|r",
            EB.state.vElem and "Strip" or "Nat", EB.state.tElem and "Strip" or "Nat",
            (EB.state.appear or EB.state.rename or EB.state.ctype) and "ON" or "OFF"))
    end
end

--------------------------------------------------------------------------------
-- 2. Instance Affix Entry Banner & Combat Event Toast
--------------------------------------------------------------------------------

local affixBanner = CreateFrame("Frame", "EBS_AffixBanner", UIParent)
affixBanner:SetSize(410, 50)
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
    if not forceDemo and (not EpicBossesUIDB or not EpicBossesUIDB.showAffixBanner) then
        return
    end
    local e = EB.env
    local mask = forceDemo and 13 or e.activeMask
    if not forceDemo and (not e.afxActiveHere or mask == 0) then
        return
    end

    local zone = GetRealZoneText() or ("Map #" .. tostring(e.mapId))
    UI.bannerTitle:SetText("|cffff8833[Epic Bosses - Instance Affixes]|r " .. zone)
    UI.bannerSub:SetText(FormatAffixMaskList(mask, false) .. "  |cffaaaaaa(" .. (e.sourceLabel or "Active") .. ")|r")

    affixBanner.hideAt = GetTime() + 6.5
    affixBanner:SetAlpha(1.0)
    affixBanner:Show()
    SafePlaySound("RaidWarning")
end

local eventToast = CreateFrame("Button", "EBS_EventToast", UIParent)
eventToast:SetSize(290, 42)
eventToast:SetPoint("TOP", UIParent, "TOP", 0, -176)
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
    if not EpicBossesUIDB or not EpicBossesUIDB.showEventToasts then
        return
    end
    UI.etTitle:SetText("|cffff8833" .. tostring(title or "Epic Bosses") .. "|r")
    UI.etBody:SetText(tostring(body or ""))
    eventToast.hideAt = GetTime() + 4.5
    eventToast:SetAlpha(1.0)
    eventToast:Show()
end

--------------------------------------------------------------------------------
-- 3. Main Control Panel (Affixes | Tuning | Systems | Target | Options)
--------------------------------------------------------------------------------

local panel = CreateFrame("Frame", "EBS_MainPanel", UIParent)
panel:SetSize(424, 476)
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
    panelTitle:SetText("|cffff8833Epic Bosses|r")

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
    for i = 1, 5 do
        if tabContents[i] then
            if i == idx then tabContents[i]:Show() else tabContents[i]:Hide() end
        end
        if tabButtons[i] then
            if i == idx then tabButtons[i]:Disable() else tabButtons[i]:Enable() end
        end
    end
    if RefreshPanelUI then
        RefreshPanelUI()
    end
end

do
    local tabNames = { "Affixes", "Tuning", "Systems", "Target", "Options" }
    for i = 1, 5 do
        local tb = CreateFrame("Button", nil, panel, "UIPanelButtonTemplate")
        tb:SetSize(76, 22)
        tb:SetPoint("TOPLEFT", 14 + (i - 1) * 80, -36)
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

--- TAB 1: Affixes (Status + 8 Interactive Affix Pickers + Rotation & Scope Controls) ---
do
    local tab1 = tabContents[1]

    local ovBox = CreateFrame("Frame", nil, tab1)
    ovBox:SetPoint("TOPLEFT", 2, -2)
    ovBox:SetPoint("TOPRIGHT", -2, -2)
    ovBox:SetHeight(76)
    ApplyBackdrop(ovBox, 0.72, 0.85, 0.45, 0.20)

    local ovKeys = { "ovLine1", "ovLine2", "ovLine3", "ovLine4" }
    for idx, k in ipairs(ovKeys) do
        local fs = ovBox:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
        fs:SetPoint("TOPLEFT", 8, -8 - (idx - 1) * 16)
        fs:SetPoint("TOPRIGHT", -8, -8 - (idx - 1) * 16)
        fs:SetJustifyH("LEFT")
        UI[k] = fs
    end

    local afxHdr = tab1:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    afxHdr:SetPoint("TOPLEFT", 4, -84)
    afxHdr:SetText("Live Affixes (Click to Toggle Here | Hover for Effects)")

    UI.afxBtns = {}
    for idx, def in ipairs(AFFIX_DEFS) do
        local col = (idx - 1) % 2
        local row = math.floor((idx - 1) / 2)
        local b = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
        b:SetSize(192, 24)
        b:SetPoint("TOPLEFT", 4 + col * 198, -102 - row * 28)
        b:SetText(def.name)
        b:SetScript("OnClick", function()
            SendServerCmd(".epicbosses affix toggle " .. def.key)
        end)
        b:SetScript("OnEnter", function(self)
            GameTooltip:SetOwner(self, "ANCHOR_RIGHT")
            GameTooltip:AddLine(def.color .. def.name .. "|r")
            GameTooltip:AddLine(GetAffixDesc(def), 0.9, 0.9, 0.9, true)
            GameTooltip:AddLine(" ", 1, 1, 1)
            GameTooltip:AddLine("|cff00ff00Click:|r Toggle this affix live in current zone/instance", 0.75, 0.75, 0.75)
            GameTooltip:Show()
        end)
        b:SetScript("OnLeave", function() GameTooltip:Hide() end)
        UI.afxBtns[idx] = b
    end

    local btnReroll = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    btnReroll:SetSize(94, 22)
    btnReroll:SetPoint("TOPLEFT", 4, -218)
    btnReroll:SetText("Reroll")
    btnReroll:SetScript("OnClick", function() SendServerCmd(".epicbosses affix reroll") end)

    local btnAfxNone = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    btnAfxNone:SetSize(94, 22)
    btnAfxNone:SetPoint("LEFT", btnReroll, "RIGHT", 5, 0)
    btnAfxNone:SetText("Set None")
    btnAfxNone:SetScript("OnClick", function() SendServerCmd(".epicbosses affix set none") end)

    local btnAfxClear = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    btnAfxClear:SetSize(94, 22)
    btnAfxClear:SetPoint("LEFT", btnAfxNone, "RIGHT", 5, 0)
    btnAfxClear:SetText("Reset Rot.")
    btnAfxClear:SetScript("OnClick", function() SendServerCmd(".epicbosses affix clear") end)

    local btnAfxList = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    btnAfxList:SetSize(94, 22)
    btnAfxList:SetPoint("LEFT", btnAfxClear, "RIGHT", 5, 0)
    btnAfxList:SetText("Chat List")
    btnAfxList:SetScript("OnClick", function() SendServerCmd(".epicbosses affix list") end)

    local cfgHdr = tab1:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    cfgHdr:SetPoint("TOPLEFT", 4, -248)
    cfgHdr:SetText("Affix Engine Scope & Rotation (RAM-Only Live Config)")

    UI.btnAfxMaster = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    UI.btnAfxMaster:SetSize(128, 22)
    UI.btnAfxMaster:SetPoint("TOPLEFT", 4, -266)
    UI.btnAfxMaster:SetScript("OnClick", function() SendServerCmd(".epicbosses set affixes") end)

    UI.btnAfxRot = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    UI.btnAfxRot:SetSize(134, 22)
    UI.btnAfxRot:SetPoint("LEFT", UI.btnAfxMaster, "RIGHT", 6, 0)
    UI.btnAfxRot:SetScript("OnClick", function()
        local nxt = ((EB.afxCfg.rotMode or 1) + 1) % 4
        SendServerCmd(".epicbosses set affixrotation " .. tostring(nxt))
    end)

    UI.btnAfxCount = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    UI.btnAfxCount:SetSize(116, 22)
    UI.btnAfxCount:SetPoint("LEFT", UI.btnAfxRot, "RIGHT", 6, 0)
    UI.btnAfxCount:SetScript("OnClick", function()
        local nxt = ((EB.afxCfg.count or 2) % 4) + 1
        SendServerCmd(".epicbosses set affixcount " .. tostring(nxt))
    end)

    UI.btnAfxDun = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    UI.btnAfxDun:SetSize(94, 22)
    UI.btnAfxDun:SetPoint("TOPLEFT", 4, -292)
    UI.btnAfxDun:SetScript("OnClick", function() SendServerCmd(".epicbosses set affixdungeons") end)

    UI.btnAfxRaid = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    UI.btnAfxRaid:SetSize(94, 22)
    UI.btnAfxRaid:SetPoint("LEFT", UI.btnAfxDun, "RIGHT", 5, 0)
    UI.btnAfxRaid:SetScript("OnClick", function() SendServerCmd(".epicbosses set affixraids") end)

    UI.btnAfxOW = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    UI.btnAfxOW:SetSize(94, 22)
    UI.btnAfxOW:SetPoint("LEFT", UI.btnAfxRaid, "RIGHT", 5, 0)
    UI.btnAfxOW:SetScript("OnClick", function() SendServerCmd(".epicbosses set affixoverworld") end)

    UI.btnAfxAnn = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    UI.btnAfxAnn:SetSize(94, 22)
    UI.btnAfxAnn:SetPoint("LEFT", UI.btnAfxOW, "RIGHT", 5, 0)
    UI.btnAfxAnn:SetScript("OnClick", function() SendServerCmd(".epicbosses set affixannounce") end)

    local actHdr = tab1:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    actHdr:SetPoint("TOPLEFT", 4, -322)
    actHdr:SetText("Quick Actions")

    local btnModToggle = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    btnModToggle:SetSize(128, 22)
    btnModToggle:SetPoint("TOPLEFT", 4, -340)
    btnModToggle:SetText("Module ON/OFF")
    btnModToggle:SetScript("OnClick", function() SendServerCmd(".epicbosses toggle") end)

    local btnShowHUD = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    btnShowHUD:SetSize(128, 22)
    btnShowHUD:SetPoint("LEFT", btnModToggle, "RIGHT", 6, 0)
    btnShowHUD:SetText("Toggle HUD")
    btnShowHUD:SetScript("OnClick", function()
        if EpicBossesUIDB then EpicBossesUIDB.showHUD = not EpicBossesUIDB.showHUD end
        RefreshStatusHUD()
        RefreshPanelUI()
    end)

    local btnReload = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    btnReload:SetSize(124, 22)
    btnReload:SetPoint("LEFT", btnShowHUD, "RIGHT", 6, 0)
    btnReload:SetText(".reload config")
    btnReload:SetScript("OnClick", function() SendServerCmd(".reload config") end)

    local btnInfo = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    btnInfo:SetSize(192, 22)
    btnInfo:SetPoint("TOPLEFT", 4, -366)
    btnInfo:SetText("Print .epicbosses info")
    btnInfo:SetScript("OnClick", function() SendServerCmd(".epicbosses info") end)

    local btnResync = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    btnResync:SetSize(192, 22)
    btnResync:SetPoint("LEFT", btnInfo, "RIGHT", 8, 0)
    btnResync:SetText("Resync Now")
    btnResync:SetScript("OnClick", function()
        SendServerCmd(".epicbosses sync")
        PrintMsg("Requested fresh sync from server.")
    end)
end

--- TAB 2: Affix Tuning (Live RAM-Only Numeric Tuning for All 8 Affixes) ---
do
    local tab2 = tabContents[2]

    local tHdr = tab2:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    tHdr:SetPoint("TOPLEFT", 4, -2)
    tHdr:SetText("Live Affix Parameters (Press Enter or Click Set)")

    UI.tuneBoxes = {}

    local function AddParamPair(yOff, rowLabel, p1Label, p1Key, p1Cmd, p1Min, p1Max, p2Label, p2Key, p2Cmd, p2Min, p2Max)
        local rLbl = tab2:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall")
        rLbl:SetPoint("TOPLEFT", 4, yOff)
        rLbl:SetText(rowLabel)

        local l1 = tab2:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
        l1:SetPoint("TOPLEFT", 82, yOff)
        l1:SetText(p1Label)

        local function Submit1()
            local v = ParseInputNumber(UI.tuneBoxes[p1Key], p1Min, p1Max, true)
            if v ~= nil then SendServerCmd(".epicbosses set " .. p1Cmd .. " " .. tostring(v)) end
        end

        local eb1 = CreateNumericBox(tab2, "EBS_Tune_" .. p1Key, 36, 3, Submit1)
        eb1:SetPoint("LEFT", l1, "RIGHT", 5, 0)
        UI.tuneBoxes[p1Key] = eb1

        local b1 = CreateFrame("Button", nil, tab2, "UIPanelButtonTemplate")
        b1:SetSize(34, 18)
        b1:SetPoint("LEFT", eb1, "RIGHT", 3, 0)
        b1:SetText("Set")
        b1:SetScript("OnClick", Submit1)

        if p2Label then
            local l2 = tab2:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
            l2:SetPoint("TOPLEFT", 240, yOff)
            l2:SetText(p2Label)

            local function Submit2()
                local v = ParseInputNumber(UI.tuneBoxes[p2Key], p2Min, p2Max, true)
                if v ~= nil then SendServerCmd(".epicbosses set " .. p2Cmd .. " " .. tostring(v)) end
            end

            local eb2 = CreateNumericBox(tab2, "EBS_Tune_" .. p2Key, 36, 3, Submit2)
            eb2:SetPoint("LEFT", l2, "RIGHT", 5, 0)
            UI.tuneBoxes[p2Key] = eb2

            local b2 = CreateFrame("Button", nil, tab2, "UIPanelButtonTemplate")
            b2:SetSize(34, 18)
            b2:SetPoint("LEFT", eb2, "RIGHT", 3, 0)
            b2:SetText("Set")
            b2:SetScript("OnClick", Submit2)
        end
    end

    AddParamPair(-26,  "|cff66ccffFortified|r",  "Dmg%:", "fortDmg",  "fortdmg",  0, 200, "Red%:", "fortRed",  "fortred",  0, 80)
    AddParamPair(-54,  "|cffff5555Tyrannical|r", "Dmg%:", "tyrDmg",   "tyrdmg",   0, 200, "Red%:", "tyrRed",   "tyrred",   0, 80)
    AddParamPair(-82,  "|cffff8833Raging|r",     "HP%:",  "ragHp",    "raghp",    5, 95,  "Dmg%:", "ragDmg",   "ragdmg",   0, 200)
    AddParamPair(-110, "|cffffd700Bolster 1|r",  "Rad:",  "bolRad",   "bolrad",   5, 100, "Max:",  "bolMax",   "bolmax",   1, 20)
    AddParamPair(-138, "|cffffd700Bolster 2|r",  "Dmg%:", "bolDmg",   "boldmg",   0, 100, "Red%:", "bolRed",   "bolred",   0, 50)
    AddParamPair(-166, "|cffff44aaVampiric|r",   "Heal%:", "vampPct", "vamppct",  0, 200, "Cap%:", "vampCap",  "vampcap",  1, 50)
    AddParamPair(-194, "|cff88ee44Necrotic 1|r", "Pct:",  "necPct",   "necpct",   1, 25,  "Max:",  "necMax",   "necmax",   1, 50)
    AddParamPair(-222, "|cff88ee44Necrotic 2|r", "Dur:",  "necDur",   "necdur",   2, 30,  nil,     nil,        nil,        0, 0)
    AddParamPair(-250, "|cffee3366Sanguine 1|r", "Rad:",  "sangRad",  "sangrad",  3, 40,  "Heal%:", "sangHeal", "sangheal", 0, 50)
    AddParamPair(-278, "|cffee3366Sanguine 2|r", "Dmg%:", "sangDmg",  "sangdmg",  0, 50,  nil,     nil,        nil,        0, 0)
    AddParamPair(-306, "|cffff6622Volcanic|r",   "Sec:",  "volSec",   "volsec",   3, 60,  "Dmg%:", "volDmg",   "voldmg",   1, 50)

    local foot = tab2:CreateFontString(nil, "OVERLAY", "GameFontDisableSmall")
    foot:SetPoint("TOPLEFT", 4, -342)
    foot:SetWidth(262)
    foot:SetJustifyH("LEFT")
    foot:SetText("All changes apply immediately in RAM without editing mod_epic_bosses.conf. Press Enter in any box or click Set.")

    local btnRestore = CreateFrame("Button", nil, tab2, "UIPanelButtonTemplate")
    btnRestore:SetSize(124, 22)
    btnRestore:SetPoint("TOPRIGHT", -4, -342)
    btnRestore:SetText("Restore .conf")
    btnRestore:SetScript("OnClick", function() SendServerCmd(".reload config") end)
end

--- TAB 3: Systems & Immunities (All 13 Subsystems + Vanilla/TBC Immunities) ---
do
    local tab3 = tabContents[3]

    local sysHdr = tab3:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    sysHdr:SetPoint("TOPLEFT", 4, -2)
    sysHdr:SetText("Encounter Immersion & RP Subsystems (13 Modules)")

    local sysDefs = {
        { uiKey = "sysAuras",    label = "Auras",     cmd = "auras" },
        { uiKey = "sysSounds",   label = "Sounds",    cmd = "sounds" },
        { uiKey = "sysShake",    label = "CamShake",  cmd = "shake" },
        { uiKey = "sysTransmog", label = "Transmog",  cmd = "transmog" },
        { uiKey = "sysYells",    label = "Yells",     cmd = "yells" },
        { uiKey = "sysWeather",  label = "Weather",   cmd = "weather" },
        { uiKey = "sysSpells",   label = "Spells",    cmd = "spells" },
        { uiKey = "sysAggro",    label = "AggroRst",  cmd = "aggroreset" },
        { uiKey = "sysAppear",   label = "Appear.",   cmd = "appearance" },
        { uiKey = "sysRename",   label = "Rename",    cmd = "rename" },
        { uiKey = "sysCtype",    label = "MobType",   cmd = "creaturetype" },
        { uiKey = "sysBlockAI",  label = "BlockAI",   cmd = "blockai" },
    }

    for idx, def in ipairs(sysDefs) do
        local col = (idx - 1) % 3
        local row = math.floor((idx - 1) / 3)
        local b = CreateFrame("Button", nil, tab3, "UIPanelButtonTemplate")
        b:SetSize(126, 22)
        b:SetPoint("TOPLEFT", 4 + col * 132, -20 - row * 25)
        b:SetScript("OnClick", function() SendServerCmd(".epicbosses set " .. def.cmd) end)
        UI[def.uiKey] = b
    end

    local immHdr = tab3:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    immHdr:SetPoint("TOPLEFT", 4, -128)
    immHdr:SetText("Vanilla Boss CC Immunities")

    local immDefs = {
        { uiKey = "immMaster", label = "Immunities", cmd = "immunities" },
        { uiKey = "immStun",   label = "V.Stun",     cmd = "vstun" },
        { uiKey = "immSil",    label = "V.Silence",  cmd = "vsilence" },
        { uiKey = "immCC",     label = "V.HardCC",   cmd = "vcc" },
        { uiKey = "immMove",   label = "V.Move",     cmd = "vmove" },
        { uiKey = "immDisarm", label = "V.Disarm",   cmd = "vdisarm" },
    }

    for idx, def in ipairs(immDefs) do
        local col = (idx - 1) % 3
        local row = math.floor((idx - 1) / 3)
        local b = CreateFrame("Button", nil, tab3, "UIPanelButtonTemplate")
        b:SetSize(126, 22)
        b:SetPoint("TOPLEFT", 4 + col * 132, -146 - row * 25)
        b:SetScript("OnClick", function() SendServerCmd(".epicbosses set " .. def.cmd) end)
        UI[def.uiKey] = b
    end

    local elHdr = tab3:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    elHdr:SetPoint("TOPLEFT", 4, -204)
    elHdr:SetText("Vanilla & TBC Natural Elemental Immunity Strip")

    UI.btnVElem = CreateFrame("Button", nil, tab3, "UIPanelButtonTemplate")
    UI.btnVElem:SetSize(116, 22)
    UI.btnVElem:SetPoint("TOPLEFT", 4, -222)
    UI.btnVElem:SetScript("OnClick", function() SendServerCmd(".epicbosses set velem") end)

    UI.btnVElemNonB = CreateFrame("Button", nil, tab3, "UIPanelButtonTemplate")
    UI.btnVElemNonB:SetSize(116, 22)
    UI.btnVElemNonB:SetPoint("LEFT", UI.btnVElem, "RIGHT", 5, 0)
    UI.btnVElemNonB:SetScript("OnClick", function() SendServerCmd(".epicbosses set velemnonboss") end)

    local vmLbl = tab3:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    vmLbl:SetPoint("LEFT", UI.btnVElemNonB, "RIGHT", 8, 0)
    vmLbl:SetText("Mask:")

    local function SubmitVMask()
        local v = ParseInputNumber(UI.vMaskBox, 0, 127, true)
        if v ~= nil then SendServerCmd(".epicbosses set velemmask " .. tostring(v)) end
    end
    UI.vMaskBox = CreateNumericBox(tab3, "EBS_VMaskBox", 42, 3, SubmitVMask)
    UI.vMaskBox:SetPoint("LEFT", vmLbl, "RIGHT", 6, 0)

    local btnVMaskSet = CreateFrame("Button", nil, tab3, "UIPanelButtonTemplate")
    btnVMaskSet:SetSize(44, 20)
    btnVMaskSet:SetPoint("LEFT", UI.vMaskBox, "RIGHT", 4, 0)
    btnVMaskSet:SetText("Set")
    btnVMaskSet:SetScript("OnClick", SubmitVMask)

    UI.btnTElem = CreateFrame("Button", nil, tab3, "UIPanelButtonTemplate")
    UI.btnTElem:SetSize(116, 22)
    UI.btnTElem:SetPoint("TOPLEFT", 4, -250)
    UI.btnTElem:SetScript("OnClick", function() SendServerCmd(".epicbosses set telem") end)

    UI.btnTElemNonB = CreateFrame("Button", nil, tab3, "UIPanelButtonTemplate")
    UI.btnTElemNonB:SetSize(116, 22)
    UI.btnTElemNonB:SetPoint("LEFT", UI.btnTElem, "RIGHT", 5, 0)
    UI.btnTElemNonB:SetScript("OnClick", function() SendServerCmd(".epicbosses set telemnonboss") end)

    local tmLbl = tab3:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    tmLbl:SetPoint("LEFT", UI.btnTElemNonB, "RIGHT", 8, 0)
    tmLbl:SetText("Mask:")

    local function SubmitTMask()
        local v = ParseInputNumber(UI.tMaskBox, 0, 127, true)
        if v ~= nil then SendServerCmd(".epicbosses set telemmask " .. tostring(v)) end
    end
    UI.tMaskBox = CreateNumericBox(tab3, "EBS_TMaskBox", 42, 3, SubmitTMask)
    UI.tMaskBox:SetPoint("LEFT", tmLbl, "RIGHT", 6, 0)

    local btnTMaskSet = CreateFrame("Button", nil, tab3, "UIPanelButtonTemplate")
    btnTMaskSet:SetSize(44, 20)
    btnTMaskSet:SetPoint("LEFT", UI.tMaskBox, "RIGHT", 4, 0)
    btnTMaskSet:SetText("Set")
    btnTMaskSet:SetScript("OnClick", SubmitTMask)

    local maskHint = tab3:CreateFontString(nil, "OVERLAY", "GameFontDisableSmall")
    maskHint:SetPoint("TOPLEFT", 4, -278)
    maskHint:SetWidth(388)
    maskHint:SetJustifyH("LEFT")
    maskHint:SetText("SchoolMask bits: 1=Phys, 2=Holy, 4=Fire, 8=Nature, 16=Frost, 32=Shadow, 64=Arcane. Default 126 = all Magic (keeps Physical untouched).")

    local btnMask126 = CreateFrame("Button", nil, tab3, "UIPanelButtonTemplate")
    btnMask126:SetSize(124, 22)
    btnMask126:SetPoint("TOPLEFT", 4, -310)
    btnMask126:SetText("Both: Magic (126)")
    btnMask126:SetScript("OnClick", function()
        SendServerCmd(".epicbosses set velemmask 126")
        SendServerCmd(".epicbosses set telemmask 126")
    end)

    local btnMaskAll = CreateFrame("Button", nil, tab3, "UIPanelButtonTemplate")
    btnMaskAll:SetSize(124, 22)
    btnMaskAll:SetPoint("LEFT", btnMask126, "RIGHT", 6, 0)
    btnMaskAll:SetText("Both: All (127)")
    btnMaskAll:SetScript("OnClick", function()
        SendServerCmd(".epicbosses set velemmask 127")
        SendServerCmd(".epicbosses set telemmask 127")
    end)

    local btnSysRestore = CreateFrame("Button", nil, tab3, "UIPanelButtonTemplate")
    btnSysRestore:SetSize(124, 22)
    btnSysRestore:SetPoint("LEFT", btnMaskAll, "RIGHT", 6, 0)
    btnSysRestore:SetText("Restore .conf")
    btnSysRestore:SetScript("OnClick", function() SendServerCmd(".reload config") end)
end

--- TAB 4: Target Inspector & Live RAM RP Editor ---
do
    local tab4 = tabContents[4]

    local tgtHdr = tab4:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    tgtHdr:SetPoint("TOPLEFT", 4, -2)
    tgtHdr:SetText("Live Target Inspector")

    local tgtBox = CreateFrame("Frame", nil, tab4)
    tgtBox:SetPoint("TOPLEFT", 2, -18)
    tgtBox:SetPoint("TOPRIGHT", -2, -18)
    tgtBox:SetHeight(134)
    ApplyBackdrop(tgtBox, 0.72, 0.75, 0.45, 0.25)

    UI.tgtLines = {}
    for i = 1, 7 do
        local fs = tgtBox:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
        fs:SetPoint("TOPLEFT", 8, -8 - (i - 1) * 17)
        fs:SetPoint("TOPRIGHT", -8, -8 - (i - 1) * 17)
        fs:SetJustifyH("LEFT")
        UI.tgtLines[i] = fs
    end

    local btnInspect = CreateFrame("Button", nil, tab4, "UIPanelButtonTemplate")
    btnInspect:SetSize(192, 22)
    btnInspect:SetPoint("TOPLEFT", 4, -158)
    btnInspect:SetText("Inspect Selected Target")
    btnInspect:SetScript("OnClick", function() SendServerCmd(".epicbosses sync target") end)

    local btnChatStatus = CreateFrame("Button", nil, tab4, "UIPanelButtonTemplate")
    btnChatStatus:SetSize(192, 22)
    btnChatStatus:SetPoint("LEFT", btnInspect, "RIGHT", 8, 0)
    btnChatStatus:SetText("Print .epicbosses status")
    btnChatStatus:SetScript("OnClick", function() SendServerCmd(".epicbosses status") end)

    local rpHdr = tab4:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    rpHdr:SetPoint("TOPLEFT", 4, -188)
    rpHdr:SetText("Live RAM RP Editor (Applies to Selected Creature Entry)")

    local auLbl = tab4:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    auLbl:SetPoint("TOPLEFT", 4, -210)
    auLbl:SetText("Aura SpellID:")

    local function SubmitAura()
        local id = ParseInputNumber(UI.rpAuraBox, 0, 999999, true)
        if id ~= nil then SendServerCmd(".epicbosses target aura " .. tostring(id)) end
    end
    UI.rpAuraBox = CreateNumericBox(tab4, "EBS_RpAuraBox", 66, 6, SubmitAura)
    UI.rpAuraBox:SetPoint("LEFT", auLbl, "RIGHT", 8, 0)

    local btnAuSet = CreateFrame("Button", nil, tab4, "UIPanelButtonTemplate")
    btnAuSet:SetSize(56, 20)
    btnAuSet:SetPoint("LEFT", UI.rpAuraBox, "RIGHT", 5, 0)
    btnAuSet:SetText("Apply")
    btnAuSet:SetScript("OnClick", SubmitAura)

    local btnAuClr = CreateFrame("Button", nil, tab4, "UIPanelButtonTemplate")
    btnAuClr:SetSize(56, 20)
    btnAuClr:SetPoint("LEFT", btnAuSet, "RIGHT", 4, 0)
    btnAuClr:SetText("Clear")
    btnAuClr:SetScript("OnClick", function() SendServerCmd(".epicbosses target aura 0") end)

    UI.btnRpBlockAI = CreateFrame("Button", nil, tab4, "UIPanelButtonTemplate")
    UI.btnRpBlockAI:SetSize(112, 20)
    UI.btnRpBlockAI:SetPoint("LEFT", btnAuClr, "RIGHT", 6, 0)
    UI.btnRpBlockAI:SetText("BlockAI: OFF")
    UI.btnRpBlockAI:SetScript("OnClick", function() SendServerCmd(".epicbosses target blockai") end)

    local apLbl = tab4:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    apLbl:SetPoint("TOPLEFT", 4, -238)
    apLbl:SetText("Model/eID:")

    UI.rpModelBox = CreateFrame("EditBox", "EBS_RpModelBox", tab4, "InputBoxTemplate")
    UI.rpModelBox:SetSize(68, 20)
    UI.rpModelBox:SetPoint("LEFT", apLbl, "RIGHT", 8, 0)
    UI.rpModelBox:SetAutoFocus(false)
    UI.rpModelBox:SetMaxLetters(10)
    UI.rpModelBox:SetScript("OnEscapePressed", function(self) self:ClearFocus() end)

    local scLbl = tab4:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    scLbl:SetPoint("LEFT", UI.rpModelBox, "RIGHT", 8, 0)
    scLbl:SetText("Scale:")

    UI.rpScaleBox = CreateNumericBox(tab4, "EBS_RpScaleBox", 42, 4)
    UI.rpScaleBox:SetPoint("LEFT", scLbl, "RIGHT", 6, 0)
    UI.rpScaleBox:SetText("0.0")

    local btnApSet = CreateFrame("Button", nil, tab4, "UIPanelButtonTemplate")
    btnApSet:SetSize(66, 20)
    btnApSet:SetPoint("LEFT", UI.rpScaleBox, "RIGHT", 6, 0)
    btnApSet:SetText("Apply")
    btnApSet:SetScript("OnClick", function()
        local tok = string.gsub(UI.rpModelBox:GetText() or "", "^%s*(.-)%s*$", "%1")
        local sc = ParseInputNumber(UI.rpScaleBox, 0.0, 15.0, false) or 0.0
        if tok == "" then tok = "0" end
        SendServerCmd(string.format(".epicbosses target appearance %s %.2f", tok, sc))
    end)

    local btnApClr = CreateFrame("Button", nil, tab4, "UIPanelButtonTemplate")
    btnApClr:SetSize(58, 20)
    btnApClr:SetPoint("LEFT", btnApSet, "RIGHT", 4, 0)
    btnApClr:SetText("Clear")
    btnApClr:SetScript("OnClick", function() SendServerCmd(".epicbosses target appearance clear") end)

    local rnLbl = tab4:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    rnLbl:SetPoint("TOPLEFT", 4, -266)
    rnLbl:SetText("Rename:")

    UI.rpRenameBox = CreateFrame("EditBox", "EBS_RpRenameBox", tab4, "InputBoxTemplate")
    UI.rpRenameBox:SetSize(188, 20)
    UI.rpRenameBox:SetPoint("LEFT", rnLbl, "RIGHT", 8, 0)
    UI.rpRenameBox:SetAutoFocus(false)
    UI.rpRenameBox:SetMaxLetters(48)
    UI.rpRenameBox:SetScript("OnEscapePressed", function(self) self:ClearFocus() end)

    local btnRnSet = CreateFrame("Button", nil, tab4, "UIPanelButtonTemplate")
    btnRnSet:SetSize(66, 20)
    btnRnSet:SetPoint("LEFT", UI.rpRenameBox, "RIGHT", 6, 0)
    btnRnSet:SetText("Rename")
    btnRnSet:SetScript("OnClick", function()
        local nm = string.gsub(UI.rpRenameBox:GetText() or "", "^%s*(.-)%s*$", "%1")
        if nm ~= "" then SendServerCmd(".epicbosses target rename " .. nm) end
    end)

    local btnRnClr = CreateFrame("Button", nil, tab4, "UIPanelButtonTemplate")
    btnRnClr:SetSize(58, 20)
    btnRnClr:SetPoint("LEFT", btnRnSet, "RIGHT", 4, 0)
    btnRnClr:SetText("Clear")
    btnRnClr:SetScript("OnClick", function() SendServerCmd(".epicbosses target rename clear") end)

    local ctLbl = tab4:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    ctLbl:SetPoint("TOPLEFT", 4, -294)
    ctLbl:SetText("Mob Type:")

    UI.btnRpTypePick = CreateFrame("Button", nil, tab4, "UIPanelButtonTemplate")
    UI.btnRpTypePick:SetSize(134, 20)
    UI.btnRpTypePick:SetPoint("LEFT", ctLbl, "RIGHT", 8, 0)
    UI.btnRpTypePick:SetText("Demon (3)")
    UI.btnRpTypePick:SetScript("OnClick", function(self)
        EB.rpTypeIdx = (EB.rpTypeIdx % #CREATURE_TYPES) + 1
        local ct = CREATURE_TYPES[EB.rpTypeIdx]
        self:SetText(ct.name .. " (" .. tostring(ct.id) .. ")")
    end)

    local btnCtSet = CreateFrame("Button", nil, tab4, "UIPanelButtonTemplate")
    btnCtSet:SetSize(82, 20)
    btnCtSet:SetPoint("LEFT", UI.btnRpTypePick, "RIGHT", 6, 0)
    btnCtSet:SetText("Set Type")
    btnCtSet:SetScript("OnClick", function()
        local ct = CREATURE_TYPES[EB.rpTypeIdx]
        SendServerCmd(".epicbosses target type " .. tostring(ct.id))
    end)

    local btnCtClr = CreateFrame("Button", nil, tab4, "UIPanelButtonTemplate")
    btnCtClr:SetSize(82, 20)
    btnCtClr:SetPoint("LEFT", btnCtSet, "RIGHT", 4, 0)
    btnCtClr:SetText("Reset Type")
    btnCtClr:SetScript("OnClick", function() SendServerCmd(".epicbosses target type 0") end)

    local btnClearAllRP = CreateFrame("Button", nil, tab4, "UIPanelButtonTemplate")
    btnClearAllRP:SetSize(192, 22)
    btnClearAllRP:SetPoint("TOPLEFT", 4, -324)
    btnClearAllRP:SetText("Clear All Live RP on Target")
    btnClearAllRP:SetScript("OnClick", function() SendServerCmd(".epicbosses target clear") end)

    local btnTgtReload = CreateFrame("Button", nil, tab4, "UIPanelButtonTemplate")
    btnTgtReload:SetSize(192, 22)
    btnTgtReload:SetPoint("LEFT", btnClearAllRP, "RIGHT", 8, 0)
    btnTgtReload:SetText("Restore All from .conf")
    btnTgtReload:SetScript("OnClick", function() SendServerCmd(".reload config") end)

    local rpTip = tab4:CreateFontString(nil, "OVERLAY", "GameFontDisableSmall")
    rpTip:SetPoint("TOPLEFT", 4, -352)
    rpTip:SetWidth(388)
    rpTip:SetJustifyH("LEFT")
    rpTip:SetText("Tip: Rename supports 'Name|Title'. Appearance accepts DisplayID (21135), eEntryID (e17880), or 0 (keep model, scale only). All edits are RAM-only.")
end

--- TAB 5: Options ---
do
    local tab5 = tabContents[5]

    local optHdr = tab5:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    optHdr:SetPoint("TOPLEFT", 4, -2)
    optHdr:SetText("Display & Addon Options")

    local function CreateOptCB(yOff, label, dbKey, onToggle)
        local cb = CreateFrame("CheckButton", nil, tab5, "UICheckButtonTemplate")
        cb:SetSize(22, 22)
        cb:SetPoint("TOPLEFT", 2, yOff)
        local txt = cb:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
        txt:SetPoint("LEFT", cb, "RIGHT", 4, 0)
        txt:SetText(label)
        cb.dbKey = dbKey
        cb:SetScript("OnClick", function(self)
            local val = self:GetChecked() and true or false
            if EpicBossesUIDB then
                EpicBossesUIDB[dbKey] = val
            end
            if onToggle then
                onToggle(val)
            end
            if UI.blizzPanel and UI.blizzPanel:IsShown() and RefreshBlizzOptionsPanel then
                RefreshBlizzOptionsPanel()
            end
        end)
        return cb
    end

    UI.optCBs = {
        CreateOptCB(-22,  "Show Floating Affix & Boss HUD", "showHUD", function() RefreshStatusHUD() end),
        CreateOptCB(-44,  "Lock Floating HUD position", "lockHUD"),
        CreateOptCB(-66,  "Auto-inspect targeted creatures in real time", "autoTargetSync"),
        CreateOptCB(-88,  "Show affix & EpicBosses hints on creature tooltips", "showUnitTooltip"),
        CreateOptCB(-110, "Show Instance Affix Banner on dungeon/raid entry", "showAffixBanner"),
        CreateOptCB(-132, "Show combat affix alerts (Raging / Volcanic / etc.)", "showEventToasts"),
        CreateOptCB(-154, "Play subtle sound on banners & alerts", "playSounds"),
        CreateOptCB(-176, "Show Minimap button", "showMinimap", function(val)
            if EBS_MinimapButton then
                if val then EBS_MinimapButton:Show() else EBS_MinimapButton:Hide() end
            end
        end),
    }

    UI.btnDemo = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    UI.btnDemo:SetSize(192, 22)
    UI.btnDemo:SetPoint("TOPLEFT", 4, -210)
    UI.btnDemo:SetText("Preview HUD & Banner")
    UI.btnDemo:SetScript("OnClick", function()
        EB.demoMode = true
        RefreshStatusHUD()
        ShowAffixBanner(true)
        ShowEventToast("Volcanic Eruption!", "Preview combat affix alert")
    end)

    UI.btnResetPos = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    UI.btnResetPos:SetSize(192, 22)
    UI.btnResetPos:SetPoint("LEFT", UI.btnDemo, "RIGHT", 8, 0)
    UI.btnResetPos:SetText("Reset Window Positions")
    UI.btnResetPos:SetScript("OnClick", function()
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

    local cmdHint = tab5:CreateFontString(nil, "OVERLAY", "GameFontDisableSmall")
    cmdHint:SetPoint("TOPLEFT", 4, -244)
    cmdHint:SetWidth(388)
    cmdHint:SetJustifyH("LEFT")
    cmdHint:SetText("Slash commands: /eboss (or /epicbosses) | /eboss tuning | /eboss systems | /eboss target | /eboss hud | /eboss reroll | /eboss sync | /eboss demo | /eboss minimap")
end

RefreshPanelUI = function()
    if EB.synced then
        UI.panelSyncLabel:SetText("|cff40ff80Synced|r" .. (EB.isAdmin and " |cffffd700(Admin)|r" or ""))
    else
        UI.panelSyncLabel:SetText("|cffffaa00Waiting sync...|r")
    end

    local s = EB.state
    local ac = EB.afxCfg
    local av = EB.afxVal
    local e = EB.env

    -- Tab 1: Affixes
    local zone = GetRealZoneText() or ("Map #" .. tostring(e.mapId))
    UI.ovLine1:SetText(string.format("Module: %s  |  Affixes: %s  |  Immunities: %s",
        s.enable and "|cff40ff80ENABLED|r" or "|cffff4444DISABLED|r",
        ac.enable and "|cff40ff80ON|r" or "|cff888888OFF|r",
        s.immOn and "|cff40ff80ON|r" or "|cff888888OFF|r"))
    UI.ovLine2:SetText(string.format("Zone: |cffffffff%s|r (%s)  |  Active Here: %s",
        zone, ENV_LABELS[e.envType] or "World",
        e.isExcluded and "|cffff5555Excluded|r" or (e.afxActiveHere and "|cff40ff80YES|r" or "|cff888888NO|r")))
    UI.ovLine3:SetText("Active Affixes: " .. FormatAffixMaskList(e.activeMask, false))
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

    FormatToggleBtn(UI.btnAfxMaster, "Affixes", ac.enable)
    UI.btnAfxRot:SetText("Rot: |cff66eeff" .. (ROT_LABELS[ac.rotMode] or "Inst") .. "|r")
    UI.btnAfxCount:SetText("Count: |cffffd700" .. tostring(ac.count or 2) .. "|r")
    FormatToggleBtn(UI.btnAfxDun,  "Dun",  ac.affDun)
    FormatToggleBtn(UI.btnAfxRaid, "Raid", ac.affRaid)
    FormatToggleBtn(UI.btnAfxOW,   "OW",   ac.affOW)
    FormatToggleBtn(UI.btnAfxAnn,  "Ann",  ac.announce)

    -- Tab 2: Tuning
    for k, eb in pairs(UI.tuneBoxes) do
        SyncEditBoxText(eb, tostring(av[k] or 0))
    end

    -- Tab 3: Systems & Immunities
    FormatToggleBtn(UI.sysAuras,    "Auras",    s.auras)
    FormatToggleBtn(UI.sysSounds,   "Sounds",   s.sounds)
    FormatToggleBtn(UI.sysShake,    "CamShake", s.shake)
    FormatToggleBtn(UI.sysTransmog, "Transmog", s.transmog)
    FormatToggleBtn(UI.sysYells,    "Yells",    s.yells)
    FormatToggleBtn(UI.sysWeather,  "Weather",  s.weather)
    FormatToggleBtn(UI.sysSpells,   "Spells",   s.spells)
    FormatToggleBtn(UI.sysAggro,    "AggroRst", s.aggro)
    FormatToggleBtn(UI.sysAppear,   "Appear.",  s.appear)
    FormatToggleBtn(UI.sysRename,   "Rename",   s.rename)
    FormatToggleBtn(UI.sysCtype,    "MobType",  s.ctype)
    FormatToggleBtn(UI.sysBlockAI,  "BlockAI",  s.blockai)

    FormatToggleBtn(UI.immMaster, "Immunities", s.immOn)
    FormatToggleBtn(UI.immStun,   "V.Stun",     s.vStun)
    FormatToggleBtn(UI.immSil,    "V.Silence",  s.vSil)
    FormatToggleBtn(UI.immCC,     "V.HardCC",   s.vCC)
    FormatToggleBtn(UI.immMove,   "V.Move",     s.vMove)
    FormatToggleBtn(UI.immDisarm, "V.Disarm",   s.vDisarm)

    FormatToggleBtn(UI.btnVElem,     "V.Elem",    s.vElem)
    FormatToggleBtn(UI.btnVElemNonB, "V.NonBoss", s.vElemNonB)
    FormatToggleBtn(UI.btnTElem,     "T.Elem",    s.tElem)
    FormatToggleBtn(UI.btnTElemNonB, "T.NonBoss", s.tElemNonB)
    SyncEditBoxText(UI.vMaskBox, tostring(s.vElemMask or 126))
    SyncEditBoxText(UI.tMaskBox, tostring(s.tElemMask or 126))

    -- Tab 4: Target Inspector
    local t = EB.target
    if not t.valid then
        UI.tgtLines[1]:SetText("|cffaaaaaaNo creature currently inspected.|r")
        UI.tgtLines[2]:SetText("|cff888888Target any creature (auto-inspect) or click 'Inspect Selected Target'.|r")
        for i = 3, 7 do UI.tgtLines[i]:SetText("") end
        FormatToggleBtn(UI.btnRpBlockAI, "BlockAI", false)
    else
        local tag = t.isBoss and " |cffff5555[BOSS]|r" or " |cffaaaaaa[Non-Boss]|r"
        UI.tgtLines[1]:SetText(string.format("|cffffffff%s|r%s  |cffcccccc(%s)|r",
            t.name, tag, EXP_LABELS[t.exp] or "WotLK"))
        UI.tgtLines[2]:SetText(string.format("Entry: |cffcccccc%d|r (Diff: %d)  |  Type: |cff66eeff%s|r  |  Scale: %.2f",
            t.entry, t.diffEntry, GetCreatureTypeName(t.ctype), t.scale))

        local immNames = {}
        if HasBit(t.immMask, 1)  then table.insert(immNames, "Stun") end
        if HasBit(t.immMask, 2)  then table.insert(immNames, "Sil/Kick") end
        if HasBit(t.immMask, 4)  then table.insert(immNames, "CC") end
        if HasBit(t.immMask, 8)  then table.insert(immNames, "Move") end
        if HasBit(t.immMask, 16) then table.insert(immNames, "Disarm") end
        UI.tgtLines[3]:SetText("Applied CC Immunities: " .. (#immNames > 0 and ("|cffffaa33" .. table.concat(immNames, ", ") .. "|r") or "|cff888888None|r"))
        UI.tgtLines[4]:SetText("Stripped Elem Schools: |cff66ccff" .. FormatSchoolMask(t.strippedMask) .. "|r")

        local fDefs = {
            { 1, "Aura" }, { 2, "Sound" }, { 4, "Shake" }, { 8, "Tmog" },
            { 16, "Yell" }, { 32, "Weather" }, { 64, "Spells(" .. tostring(t.spellCount) .. ")" },
            { 128, "Aggro(" .. tostring(t.aggroCount) .. ")" }, { 256, "Appear" },
            { 512, "Rename" }, { 1024, "Type" }, { 2048, "BlockAI" },
        }
        local activeFeats = {}
        for _, fd in ipairs(fDefs) do
            if HasBit(t.featFlags, fd[1]) then table.insert(activeFeats, fd[2]) end
        end
        UI.tgtLines[5]:SetText("Active Features: " .. (#activeFeats > 0 and ("|cff40ff80" .. table.concat(activeFeats, ", ") .. "|r") or "|cff888888None|r"))

        local afxState = {}
        if t.isRaging then table.insert(afxState, "|cffff6622RAGING|r") end
        if t.bolStacks > 0 then table.insert(afxState, "|cffffd700Bolstering x" .. tostring(t.bolStacks) .. "|r") end
        UI.tgtLines[6]:SetText("Zone Affixes: " .. (e.afxActiveHere and FormatAffixMaskList(e.activeMask, true) or "|cff888888Inactive|r"))
        UI.tgtLines[7]:SetText("Live Combat Buffs: " .. (#afxState > 0 and table.concat(afxState, ", ") or "|cff888888None|r"))

        FormatToggleBtn(UI.btnRpBlockAI, "BlockAI", HasBit(t.featFlags, 2048))
    end

    -- Tab 5: Options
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
        {
            text = "Reroll Current Instance Affixes",
            func = function() SendServerCmd(".epicbosses affix reroll") end,
        },
        {
            text = "Disable Affixes in Current Instance",
            func = function() SendServerCmd(".epicbosses affix set none") end,
        },
        {
            text = "Open Affix Tuning",
            func = function() SelectTab(2); panel:Show() end,
        },
        {
            text = "Open Systems & Immunities",
            func = function() SelectTab(3); panel:Show() end,
        },
        {
            text = "Open Target RP Editor",
            func = function() SendServerCmd(".epicbosses sync target"); SelectTab(4); panel:Show() end,
        },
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
        if EpicBossesUIDB then
            EpicBossesUIDB.minimapAngle = angle
        end
        UpdateMinimapPosition()
    end)
end)

minimapBtn:SetScript("OnDragStop", function(self)
    self:SetScript("OnUpdate", nil)
end)

minimapBtn:SetScript("OnClick", function(self, button)
    if button == "RightButton" then
        ToggleDropDownMenu(1, nil, quickDropdown, self, 0, 0)
    else
        if panel:IsShown() then
            panel:Hide()
        else
            RefreshPanelUI()
            SelectTab(activeTab)
            panel:Show()
        end
    end
end)

minimapBtn:SetScript("OnEnter", function(self)
    GameTooltip:SetOwner(self, "ANCHOR_LEFT")
    GameTooltip:AddLine("|cffff8833Epic Bosses|r")
    GameTooltip:AddLine("Module: " .. (EB.state.enable and "|cff40ff80ENABLED|r" or "|cffff4444DISABLED|r"), 1, 1, 1)
    if EB.env.afxActiveHere and EB.env.activeMask > 0 then
        GameTooltip:AddLine("Active Affixes: " .. FormatAffixMaskList(EB.env.activeMask, false), 1, 0.9, 0.7)
    else
        GameTooltip:AddLine("Affixes: " .. (EB.afxCfg.enable and "|cffaaaaaaInactive in this zone|r" or "|cff888888Disabled|r"), 0.8, 0.8, 0.8)
    end
    GameTooltip:AddLine(" ")
    GameTooltip:AddLine("|cff00ff00Left-Click:|r Open Control Panel", 0.8, 0.8, 0.8)
    GameTooltip:AddLine("|cff00ff00Right-Click:|r Quick Affix & Module Menu", 0.8, 0.8, 0.8)
    GameTooltip:Show()
end)

minimapBtn:SetScript("OnLeave", function() GameTooltip:Hide() end)

--------------------------------------------------------------------------------
-- 5. Subtle Creature Tooltip Integration
--------------------------------------------------------------------------------

GameTooltip:HookScript("OnTooltipCleared", function(self)
    self._ebsStamped = nil
end)

GameTooltip:HookScript("OnTooltipSetUnit", function(self)
    if self._ebsStamped or not EpicBossesUIDB or not EpicBossesUIDB.showUnitTooltip or not EB.synced or not EB.state.enable then
        return
    end
    local _, unit = self:GetUnit()
    if not unit or UnitIsPlayer(unit) then
        return
    end

    local e = EB.env
    local t = EB.target
    if t.valid and UnitExists("target") and UnitIsUnit(unit, "target") then
        local lines = {}
        if e.afxActiveHere and e.activeMask > 0 then
            table.insert(lines, "Affixes: " .. FormatAffixMaskList(e.activeMask, true))
        end
        if t.isRaging then table.insert(lines, "|cffff6622RAGING|r") end
        if t.bolStacks > 0 then table.insert(lines, "|cffffd700Bolstering x" .. tostring(t.bolStacks) .. "|r") end
        if t.strippedMask > 0 then table.insert(lines, "Elem Strip: " .. FormatSchoolMask(t.strippedMask)) end
        if #lines > 0 then
            self._ebsStamped = true
            self:AddLine("|cffff8833[EB]|r " .. table.concat(lines, " | "), 1.0, 0.82, 0.60)
            self:Show()
        end
        return
    end

    if UnitCanAttack("player", unit) and e.afxActiveHere and e.activeMask > 0 then
        self._ebsStamped = true
        self:AddLine("|cffff8833[EB]|r Affixes: " .. FormatAffixMaskList(e.activeMask, true), 1.0, 0.78, 0.50)
        self:Show()
    end
end)

--------------------------------------------------------------------------------
-- 6. Protocol Parser (CHAT_MSG_ADDON prefix "EBS") & Event Loop
--------------------------------------------------------------------------------

local function RefreshAllViews()
    RefreshStatusHUD()
    if panel:IsShown() then
        RefreshPanelUI()
    end
    if UI.blizzPanel and UI.blizzPanel:IsShown() and RefreshBlizzOptionsPanel then
        RefreshBlizzOptionsPanel()
    end
end

local function HandleAddonMessage(msg)
    if not msg or msg == "" then
        return
    end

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
    if type(EpicBossesUIDB) ~= "table" then
        EpicBossesUIDB = {}
    end
    for k, v in pairs(DEFAULT_DB) do
        if EpicBossesUIDB[k] == nil then
            EpicBossesUIDB[k] = v
        end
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
    if EpicBossesUIDB.showMinimap then
        minimapBtn:Show()
    else
        minimapBtn:Hide()
    end
    RefreshStatusHUD()
end

eventFrame:SetScript("OnEvent", function(self, event, arg1, arg2)
    if event == "ADDON_LOADED" and arg1 == ADDON_NAME then
        InitSavedVariables()
        SelectTab(1)

    elseif event == "PLAYER_ENTERING_WORLD" then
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
            if now >= EB.env.necExpireAt then
                EB.env.necStacks = 0
            end
            RefreshStatusHUD()
        end
    end

    if affixBanner:IsShown() and affixBanner.hideAt > 0 then
        local rem = affixBanner.hideAt - now
        if rem <= 0 then
            affixBanner:Hide()
        elseif rem < 1.0 then
            affixBanner:SetAlpha(rem)
        end
    end

    if eventToast:IsShown() and eventToast.hideAt > 0 then
        local rem = eventToast.hideAt - now
        if rem <= 0 then
            eventToast:Hide()
        elseif rem < 1.0 then
            eventToast:SetAlpha(rem)
        end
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
    bpTitle:SetText("|cffff8833Epic Bosses UI|r  |cff888888v2.0.0|r")

    local bpSub = blizzPanel:CreateFontString(nil, "ARTWORK", "GameFontHighlightSmall")
    bpSub:SetPoint("TOPLEFT", bpTitle, "BOTTOMLEFT", 0, -6)
    bpSub:SetWidth(355)
    bpSub:SetJustifyH("LEFT")
    bpSub:SetText("Companion UI for mod-epic-bosses: Dungeon/Raid Affixes control & live RAM tuning, all 13 subsystem & Vanilla/TBC immunity toggles, and real-time Target Inspector & RP editor.")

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
        if InterfaceOptionsFrame and InterfaceOptionsFrame:IsShown() then
            InterfaceOptionsFrame:Hide()
        end
        RefreshPanelUI()
        SelectTab(activeTab)
        panel:Show()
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
        { label = "Show Floating Affix & Boss HUD",                  dbKey = "showHUD", isHUD = true },
        { label = "Lock Floating HUD position",                      dbKey = "lockHUD" },
        { label = "Auto-inspect targeted creatures in real time",    dbKey = "autoTargetSync" },
        { label = "Show affix & EpicBosses hints on tooltips",       dbKey = "showUnitTooltip" },
        { label = "Show Instance Affix Banner on entry",             dbKey = "showAffixBanner" },
        { label = "Show combat affix alerts (Raging / Volcanic)",    dbKey = "showEventToasts" },
        { label = "Play subtle sound on banners & alerts",           dbKey = "playSounds" },
        { label = "Show Minimap button",                             dbKey = "showMinimap", isMinimap = true },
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
            if EpicBossesUIDB then
                EpicBossesUIDB[def.dbKey] = val
            end
            if def.isMinimap and EBS_MinimapButton then
                if val then EBS_MinimapButton:Show() else EBS_MinimapButton:Hide() end
            end
            if def.isHUD then
                RefreshStatusHUD()
            end
            if panel:IsShown() then
                RefreshPanelUI()
            end
        end)
        UI.bpCheckboxes[idx] = cb
    end

    local bpDemoBtn = CreateFrame("Button", nil, blizzPanel, "UIPanelButtonTemplate")
    bpDemoBtn:SetSize(165, 22)
    bpDemoBtn:SetPoint("TOPLEFT", bpOptHeader, "BOTTOMLEFT", 0, -178)
    bpDemoBtn:SetText("Preview HUD & Banner")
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
    bpCmdNote:SetText("Slash commands: /eboss | /eboss tuning | /eboss systems | /eboss target | /eboss hud | /eboss reroll | /eboss sync | /eboss demo | /eboss minimap")

    RefreshBlizzOptionsPanel = function()
        local syncStr = EB.synced and "|cff40ff80Synced|r" or "|cffffaa00Waiting sync...|r"
        local modStr  = EB.state.enable and "|cff40ff80ENABLED|r" or "|cffff4444DISABLED|r"
        UI.bpStatus:SetText(string.format("Server: %s   |   Module: %s\nActive Affixes: %s",
            syncStr, modStr, EB.env.afxActiveHere and FormatAffixMaskList(EB.env.activeMask, false) or "|cff888888Inactive|r"))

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
    local cmd = string.match(msg, "^(%S+)") or ""

    if cmd == "" or cmd == "ui" or cmd == "affix" or cmd == "affixes" then
        if panel:IsShown() and cmd == "" then
            panel:Hide()
        else
            RefreshPanelUI()
            SelectTab(1)
            panel:Show()
        end
    elseif cmd == "tuning" or cmd == "tune" or cmd == "config" then
        SelectTab(2)
        panel:Show()
    elseif cmd == "systems" or cmd == "immunities" or cmd == "imm" then
        SelectTab(3)
        panel:Show()
    elseif cmd == "target" or cmd == "rp" or cmd == "inspect" then
        SendServerCmd(".epicbosses sync target")
        SelectTab(4)
        panel:Show()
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
        PrintMsg("Demo HUD, Affix Banner, and Alert displayed.")
    elseif cmd == "minimap" then
        EpicBossesUIDB.showMinimap = not EpicBossesUIDB.showMinimap
        if EpicBossesUIDB.showMinimap then minimapBtn:Show() else minimapBtn:Hide() end
        PrintMsg("Minimap button " .. (EpicBossesUIDB.showMinimap and "shown." or "hidden."))
    else
        PrintMsg("Commands: /eboss | /eboss tuning | /eboss systems | /eboss target | /eboss hud | /eboss reroll | /eboss sync | /eboss demo | /eboss minimap")
    end
end
