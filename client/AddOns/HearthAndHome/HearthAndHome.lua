-- Hearth & Home: camps anywhere in the open world (client side of mod-hearth-and-home).

local PFX = "HNH"
local ADDON = "Hearth & Home"

local HH = {
    available = nil,     -- nil = not asked yet, false = no answer from the server
    state = { hasCamp = false },
    catalogue = {},
    nearby = {},
    pending = nil,       -- list being received
    selectedKey = nil,
    selectedProp = nil,
    step = 0.5,
}
HearthAndHomeDB = HearthAndHomeDB or {}

local function Money(c)
    c = tonumber(c) or 0
    if c == 0 then return "free" end
    return GetCoinTextureString(c)
end

local function Say(msg, r, g, b)
    DEFAULT_CHAT_FRAME:AddMessage("|cffe8b04a" .. ADDON .. ":|r " .. msg, r or 1, g or 1, b or 1)
end

local function Request(...)
    local parts = { "Q", ... }
    for i = 1, #parts do parts[i] = tostring(parts[i]) end
    SendAddonMessage(PFX, table.concat(parts, "~"), "WHISPER", UnitName("player"))
end

local function Split(s)
    local out = {}
    for piece in (s .. "~"):gmatch("([^~]*)~") do out[#out + 1] = piece end
    return out
end

-- ------------------------------------------------------------------ frame

local f = CreateFrame("Frame", "HearthAndHomeFrame", UIParent)
f:SetSize(400, 470)
f:SetPoint("CENTER")
f:SetBackdrop({
    bgFile = "Interface\\DialogFrame\\UI-DialogBox-Background",
    edgeFile = "Interface\\DialogFrame\\UI-DialogBox-Border",
    tile = true, tileSize = 32, edgeSize = 32,
    insets = { left = 11, right = 12, top = 12, bottom = 11 },
})
f:SetMovable(true)
f:EnableMouse(true)
f:RegisterForDrag("LeftButton")
f:SetScript("OnDragStart", f.StartMoving)
f:SetScript("OnDragStop", f.StopMovingOrSizing)
f:SetClampedToScreen(true)
f:Hide()
tinsert(UISpecialFrames, "HearthAndHomeFrame")

local title = f:CreateFontString(nil, "OVERLAY", "GameFontNormalLarge")
title:SetPoint("TOP", 0, -18)
title:SetText(ADDON)

local close = CreateFrame("Button", nil, f, "UIPanelCloseButton")
close:SetPoint("TOPRIGHT", -6, -6)

local function MakeButton(parent, text, width)
    local b = CreateFrame("Button", nil, parent, "UIPanelButtonTemplate")
    b:SetSize(width or 160, 24)
    b:SetText(text)
    return b
end

local function MakeText(parent, template)
    local t = parent:CreateFontString(nil, "OVERLAY", template or "GameFontHighlight")
    t:SetJustifyH("LEFT")
    return t
end

-- tabs
local panels, tabs = {}, {}
local function ShowPanel(name)
    for k, p in pairs(panels) do
        if k == name then p:Show() else p:Hide() end
    end
    for k, t in pairs(tabs) do
        if k == name then t:LockHighlight() else t:UnlockHighlight() end
    end
    HH.current = name
    if name == "arrange" then Request("NEAR") end
end

local tabNames = { { "camp", "Camp" }, { "build", "Build" }, { "arrange", "Arrange" }, { "home", "Home" } }
for i, def in ipairs(tabNames) do
    local b = MakeButton(f, def[2], 84)
    b:SetPoint("TOPLEFT", 22 + (i - 1) * 89, -44)
    b:SetScript("OnClick", function() ShowPanel(def[1]) end)
    tabs[def[1]] = b
    local p = CreateFrame("Frame", nil, f)
    p:SetPoint("TOPLEFT", 20, -76)
    p:SetPoint("BOTTOMRIGHT", -20, 20)
    p:Hide()
    panels[def[1]] = p
end

-- ------------------------------------------------------------------ camp panel

local camp = panels.camp
local status = MakeText(camp, "GameFontHighlight")
status:SetPoint("TOPLEFT", 4, -6)
status:SetWidth(352)

local spot = MakeText(camp, "GameFontNormalSmall")
spot:SetPoint("TOPLEFT", status, "BOTTOMLEFT", 0, -14)
spot:SetWidth(352)

local checkBtn = MakeButton(camp, "Check this spot", 170)
checkBtn:SetPoint("TOPLEFT", 4, -96)
checkBtn:SetScript("OnClick", function() Request("CHECK") end)

local pitchBtn = MakeButton(camp, "Pitch camp here", 170)
pitchBtn:SetPoint("LEFT", checkBtn, "RIGHT", 10, 0)

local travelBtn = MakeButton(camp, "Travel to camp", 170)
travelBtn:SetPoint("TOPLEFT", checkBtn, "BOTTOMLEFT", 0, -10)
travelBtn:SetScript("OnClick", function() Request("TRAVEL") end)

local breakBtn = MakeButton(camp, "Pack up camp", 170)
breakBtn:SetPoint("LEFT", travelBtn, "RIGHT", 10, 0)

local help = MakeText(camp, "GameFontDisableSmall")
help:SetPoint("TOPLEFT", travelBtn, "BOTTOMLEFT", 0, -18)
help:SetWidth(352)
help:SetText("Your camp is a kit you buy once. Pitch it anywhere in the open world, pack it up when you move on "
    .. "and pitch it again somewhere else - free, with everything you built in it. A new camp comes with a tent and a fire to cook on.\n\n"
    .. "Sitting by a fire in any camp rests you like an inn. Other players and their friends see your camp when they pass by.\n\n"
    .. "Not allowed: cities, towns, near quest givers, flight masters and other service NPCs, water, indoors.")

StaticPopupDialogs["HEARTHANDHOME_CLAIM"] = {
    text = "%s",
    button1 = YES, button2 = NO,
    OnAccept = function() Request("CLAIM") end,
    timeout = 0, whileDead = false, hideOnEscape = true,
}
StaticPopupDialogs["HEARTHANDHOME_ABANDON"] = {
    text = "Pack up your camp? Everything stays in your kit for the next time you pitch it.",
    button1 = YES, button2 = NO,
    OnAccept = function() Request("ABANDON") end,
    timeout = 0, whileDead = true, hideOnEscape = true,
}
StaticPopupDialogs["HEARTHANDHOME_REMOVE"] = {
    text = "Remove %s from your camp?",
    button1 = YES, button2 = NO,
    OnAccept = function(self) Request("REMOVE", self.data) end,
    timeout = 0, whileDead = false, hideOnEscape = true,
}

pitchBtn:SetScript("OnClick", function()
    local s = HH.state
    local text
    if not s.ownsKit then
        text = "Buy a camp kit for " .. Money(s.campPrice) .. " and pitch it here?"
    elseif s.hasCamp then
        text = "Move your camp and everything in it to this spot?"
    else
        text = "Pitch your camp here?"
    end
    StaticPopup_Show("HEARTHANDHOME_CLAIM", text)
end)
breakBtn:SetScript("OnClick", function() StaticPopup_Show("HEARTHANDHOME_ABANDON") end)

local function UpdateCamp()
    local s = HH.state
    if HH.available == false then
        status:SetText("|cffff6060This realm does not run Hearth & Home.|r")
        for _, b in ipairs({ checkBtn, pitchBtn, travelBtn, breakBtn }) do b:Disable() end
        return
    end
    for _, b in ipairs({ checkBtn, pitchBtn }) do b:Enable() end
    if (s.pitchWait or 0) > 0 and s.ownsKit then pitchBtn:Disable() end
    if s.hasCamp then
        local where = (s.zone and s.zone ~= "") and s.zone or "somewhere in the world"
        status:SetText(string.format("Your camp: |cffffffff%s|r\nPieces: %d / %d%s", where, s.props or 0, s.maxProps or 0,
            s.campHere and "\n|cff60ff60You are in your camp.|r" or ""))
        pitchBtn:SetText("Move camp here")
        travelBtn:Enable()
        breakBtn:Enable()
        if (s.cooldown or 0) > 0 then
            travelBtn:SetText(string.format("Travel (%d min)", math.ceil(s.cooldown / 60)))
        else
            travelBtn:SetText("Travel to camp")
        end
    elseif s.ownsKit then
        status:SetText(string.format("Your camp is packed (%d pieces).\nPitch it wherever you like, free of charge.", s.props or 0))
        pitchBtn:SetText("Pitch camp here")
        travelBtn:Disable()
        breakBtn:Disable()
    else
        status:SetText("You have no camp kit yet.\nIt costs " .. Money(s.campPrice) .. " once.")
        pitchBtn:SetText("Buy kit, pitch here")
        travelBtn:Disable()
        breakBtn:Disable()
    end
end

-- ------------------------------------------------------------------ build panel

local build = panels.build
local ROWS, ROW_H = 11, 20

-- A turning 3D model; the server sends each model's size so it can be fitted.
local FIT = 1.4
local function MakePreview(parent, size)
    local preview = CreateFrame("Model", nil, parent)
    preview:SetSize(size, size)
    preview:SetBackdrop({ bgFile = "Interface\\Tooltips\\UI-Tooltip-Background", edgeFile = "Interface\\Tooltips\\UI-Tooltip-Border",
        tile = true, tileSize = 16, edgeSize = 12, insets = { left = 3, right = 3, top = 3, bottom = 3 } })
    preview:SetBackdropColor(0, 0, 0, 0.6)
    preview.facing, preview.zoom, preview.lift = 0, 1, 0
    local function FramePreview(self)
        local side = self.side or 0
        local base = side > 0.05 and math.min(math.max(FIT / side, 0.03), 3) or 1
        self:SetModelScale(base * self.zoom)
        self:SetPosition(0, 0, self.lift - (self.centre or 0) * base * self.zoom)
    end
    preview.Refit = FramePreview
    preview.Show3D = function(self, key, path, side, centre)
        if not path then self:ClearModel(); self.shown = nil; return end
        if self.shown ~= key then
            self:SetModel(path)
            self.shown, self.side, self.centre = key, side, centre
            self.zoom, self.lift = 1, 0
        end
        FramePreview(self)
    end
    preview:EnableMouse(true)
    preview:EnableMouseWheel(true)
    preview:SetScript("OnMouseWheel", function(self, delta)
        self.zoom = math.min(math.max(self.zoom * (delta > 0 and 1.2 or 1 / 1.2), 0.1), 10)
        FramePreview(self)
    end)
    preview:SetScript("OnMouseDown", function(self, button)
        self.dragging, self.dragButton = true, button
        self.dragX, self.dragY = GetCursorPosition()
    end)
    preview:SetScript("OnMouseUp", function(self) self.dragging = false end)
    preview:SetScript("OnHide", function(self) self.dragging = false end)
    preview:SetScript("OnUpdate", function(self, elapsed)
        if self.dragging then
            local x, y = GetCursorPosition()
            local scale = self:GetEffectiveScale()
            if self.dragButton == "RightButton" then
                self.lift = math.min(math.max(self.lift + (y - self.dragY) / scale / 60, -3), 3)
                FramePreview(self)
            else
                self.facing = (self.facing + (x - self.dragX) / scale / 40) % (2 * math.pi)
            end
            self.dragX, self.dragY = x, y
        else
            self.facing = (self.facing + elapsed * 0.6) % (2 * math.pi)
        end
        self:SetFacing(self.facing)
    end)

    local previewHint = MakeText(preview, "GameFontDisableSmall")
    previewHint:SetPoint("BOTTOM", 0, 5)
    previewHint:SetWidth(size - 10)
    previewHint:SetText("Wheel: zoom  Drag: turn  Right-drag: up/down")
    previewHint:SetAlpha(0.8)
    return preview
end

local preview = MakePreview(build, 170)
preview:SetPoint("TOPRIGHT", 0, -4)

local previewName = MakeText(build, "GameFontNormal")
previewName:SetPoint("TOP", preview, "BOTTOM", 0, -6)
previewName:SetWidth(170)
previewName:SetJustifyH("CENTER")

local previewPrice = MakeText(build, "GameFontHighlightSmall")
previewPrice:SetPoint("TOP", previewName, "BOTTOM", 0, -4)
previewPrice:SetWidth(170)
previewPrice:SetJustifyH("CENTER")

local placeBtn = MakeButton(build, "Place in front of me", 170)
placeBtn:SetPoint("TOP", previewPrice, "BOTTOM", 0, -10)
placeBtn:SetScript("OnClick", function()
    if HH.selectedKey then Request("PLACE", HH.selectedKey) end
end)

local showBtn = MakeButton(build, "Show it here", 170)
showBtn:SetPoint("TOP", placeBtn, "BOTTOM", 0, -4)
showBtn:SetScript("OnClick", function()
    if HH.selectedKey then Request("SHOW", HH.selectedKey) end
end)

local buildingNote = MakeText(preview, "GameFontNormalSmall")
buildingNote:SetPoint("CENTER")
buildingNote:SetWidth(150)
buildingNote:SetJustifyH("CENTER")
buildingNote:SetText("Buildings have no preview here.\n\"Show it here\" puts it up on your plot for 30 seconds.")
buildingNote:Hide()

local buildHelp = MakeText(build, "GameFontDisableSmall")
buildHelp:SetPoint("TOP", showBtn, "BOTTOM", 0, -8)
buildHelp:SetWidth(170)
buildHelp:SetText("Face where it should go and fine-tune it under Arrange. Decor goes anywhere, buildings on plots only.")

-- categories: camp pieces first, then the buildings for plots
local CATEGORY_ORDER = { "Camp", "Trees & Plants", "Rocks & Stones", "Water & Fountains", "Fences & Paths", "Lights", "Furniture",
    "Banners & Statues", "Crates & Tools", "Other decor", "Homes", "Towers & Walls", "Bridges", "Farm & Craft", "Halls & Temples", "Other buildings" }
HH.category = "Camp"
local catPrev = MakeButton(build, "<", 24)
catPrev:SetPoint("TOPLEFT", 0, -4)
local catNext = MakeButton(build, ">", 24)
catNext:SetPoint("TOPLEFT", 136, -4)
local catText = MakeText(build, "GameFontNormalSmall")
catText:SetPoint("LEFT", catPrev, "RIGHT", 2, 0)
catText:SetWidth(108)
catText:SetJustifyH("CENTER")

-- the people who built it: Human, Orc, Tauren ...
HH.style = "All"
local stylePrev = MakeButton(build, "<", 24)
stylePrev:SetPoint("TOPLEFT", 0, -28)
local styleNext = MakeButton(build, ">", 24)
styleNext:SetPoint("TOPLEFT", 136, -28)
local styleText = MakeText(build, "GameFontHighlightSmall")
styleText:SetPoint("LEFT", stylePrev, "RIGHT", 2, 0)
styleText:SetWidth(108)
styleText:SetJustifyH("CENTER")

local list = CreateFrame("ScrollFrame", "HearthAndHomeBuildScroll", build, "FauxScrollFrameTemplate")
list:SetPoint("TOPLEFT", 0, -54)
list:SetSize(160, (ROWS - 2) * ROW_H)
local rows = {}

local function ModelPath(path)
    if not path or path == "" then return nil end
    return (path:gsub("%.[mM][dD][xXlL]$", ".m2"))
end

local function Categories()
    local present, out = {}, {}
    for _, item in ipairs(HH.catalogue) do present[item.category or "Camp"] = true end
    local known = {}
    for _, c in ipairs(CATEGORY_ORDER) do
        known[c] = true
        if present[c] then out[#out + 1] = c end
    end
    for c in pairs(present) do if not known[c] then out[#out + 1] = c end end
    return out
end

local function Styles()
    local present, out = {}, { "All" }
    for _, item in ipairs(HH.catalogue) do
        if (item.category or "Camp") == HH.category and item.style and item.style ~= "All" then present[item.style] = true end
    end
    local names = {}
    for name in pairs(present) do if name ~= "Other" then names[#names + 1] = name end end
    table.sort(names)
    for _, n in ipairs(names) do out[#out + 1] = n end
    if present.Other then out[#out + 1] = "Other" end
    return out
end

local function UpdateBuild()
    local items = {}
    local styleOk = false
    for _, st in ipairs(Styles()) do if st == HH.style then styleOk = true end end
    if not styleOk then HH.style = "All" end
    for _, item in ipairs(HH.catalogue) do
        if (item.category or "Camp") == HH.category and (HH.style == "All" or item.style == HH.style) then items[#items + 1] = item end
    end
    catText:SetText(HH.category)
    styleText:SetText(HH.style == "All" and ("All peoples (" .. #items .. ")") or (HH.style .. " (" .. #items .. ")"))
    FauxScrollFrame_Update(list, #items, ROWS - 2, ROW_H)
    local offset = FauxScrollFrame_GetOffset(list)
    for i = 1, ROWS - 2 do
        local row, item = rows[i], items[i + offset]
        if item then
            row.text:SetText(item.label)
            row.key = item.key
            if item.key == HH.selectedKey then row:LockHighlight() else row:UnlockHighlight() end
            row:Show()
        else
            row:Hide()
        end
    end
    local sel
    for _, item in ipairs(items) do if item.key == HH.selectedKey then sel = item end end
    local wmo = sel and sel.model and sel.model:lower():find("%.wmo$")
    showBtn:Disable()
    if sel then
        previewName:SetText(sel.label)
        previewPrice:SetText(Money(sel.price) .. (wmo and string.format("  -  %d yd across", sel.side or 0) or ""))
        if wmo then
            preview:Show3D(nil)
            buildingNote:Show()
            if (HH.home.herePlot or 0) > 0 then showBtn:Enable() end
        else
            preview:Show3D(sel.key, ModelPath(sel.model), sel.side, sel.centre)
            buildingNote:Hide()
        end
        placeBtn:Enable()
    else
        previewName:SetText("Pick something")
        previewPrice:SetText("")
        preview:Show3D(nil)
        buildingNote:Hide()
        placeBtn:Disable()
    end
end

local function StepCategory(delta)
    local cats = Categories()
    if #cats == 0 then return end
    local at = 1
    for i, c in ipairs(cats) do if c == HH.category then at = i end end
    HH.category = cats[(at - 1 + delta) % #cats + 1]
    HH.selectedKey = nil
    FauxScrollFrame_SetOffset(list, 0)
    local bar = _G[list:GetName() .. "ScrollBar"]
    if bar then bar:SetValue(0) end
    UpdateBuild()
end
catPrev:SetScript("OnClick", function() StepCategory(-1) end)
catNext:SetScript("OnClick", function() StepCategory(1) end)

local function StepStyle(delta)
    local styles = Styles()
    local at = 1
    for i, st in ipairs(styles) do if st == HH.style then at = i end end
    HH.style = styles[(at - 1 + delta) % #styles + 1]
    HH.selectedKey = nil
    FauxScrollFrame_SetOffset(list, 0)
    local bar = _G[list:GetName() .. "ScrollBar"]
    if bar then bar:SetValue(0) end
    UpdateBuild()
end
stylePrev:SetScript("OnClick", function() StepStyle(-1) end)
styleNext:SetScript("OnClick", function() StepStyle(1) end)

for i = 1, ROWS - 2 do
    local row = CreateFrame("Button", nil, build)
    row:SetSize(160, ROW_H)
    row:SetPoint("TOPLEFT", list, "TOPLEFT", 0, -(i - 1) * ROW_H)
    row:SetHighlightTexture("Interface\\QuestFrame\\UI-QuestTitleHighlight", "ADD")
    row.text = MakeText(row, "GameFontHighlightSmall")
    row.text:SetPoint("LEFT", 4, 0)
    row:SetScript("OnClick", function(self)
        HH.selectedKey = self.key
        UpdateBuild()
    end)
    rows[i] = row
end
list:SetScript("OnVerticalScroll", function(self, offset)
    FauxScrollFrame_OnVerticalScroll(self, offset, ROW_H, UpdateBuild)
end)

-- ------------------------------------------------------------------ arrange panel

local arrange = panels.arrange
local NROWS = 8
local nlist = CreateFrame("ScrollFrame", "HearthAndHomeArrangeScroll", arrange, "FauxScrollFrameTemplate")
nlist:SetPoint("TOPLEFT", 0, -4)
nlist:SetSize(330, NROWS * ROW_H)
local nrows = {}

local selText = MakeText(arrange, "GameFontNormal")
selText:SetPoint("TOPLEFT", 4, -(NROWS * ROW_H + 14))
selText:SetWidth(352)

local function UpdateArrange()
    local items = HH.nearby
    FauxScrollFrame_Update(nlist, #items, NROWS, ROW_H)
    local offset = FauxScrollFrame_GetOffset(nlist)
    local selected
    for i = 1, NROWS do
        local row, item = nrows[i], items[i + offset]
        if item then
            row.text:SetText(string.format("%s  |cff999999%.1f yd|r", item.label, item.dist))
            row.id = item.id
            if item.id == HH.selectedProp then row:LockHighlight() else row:UnlockHighlight() end
            row:Show()
        else
            row:Hide()
        end
    end
    for _, item in ipairs(items) do if item.id == HH.selectedProp then selected = item end end
    if selected then
        selText:SetText("Selected: |cffffffff" .. selected.label .. "|r")
    elseif #items == 0 then
        selText:SetText(HH.state.here and "Nothing placed yet." or "Stand in your camp or on your plot to arrange it.")
    else
        selText:SetText("Pick a piece from the list (nearest first).")
    end
    HH.selectedLabel = selected and selected.label
end

for i = 1, NROWS do
    local row = CreateFrame("Button", nil, arrange)
    row:SetSize(330, ROW_H)
    row:SetPoint("TOPLEFT", nlist, "TOPLEFT", 0, -(i - 1) * ROW_H)
    row:SetHighlightTexture("Interface\\QuestFrame\\UI-QuestTitleHighlight", "ADD")
    row.text = MakeText(row, "GameFontHighlightSmall")
    row.text:SetPoint("LEFT", 4, 0)
    row:SetScript("OnClick", function(self)
        HH.selectedProp = self.id
        UpdateArrange()
    end)
    nrows[i] = row
end
nlist:SetScript("OnVerticalScroll", function(self, offset)
    FauxScrollFrame_OnVerticalScroll(self, offset, ROW_H, UpdateArrange)
end)

local function Nudge(fwd, right, up, turn)
    if not HH.selectedProp then
        Say("Pick a piece first.")
        return
    end
    Request("NUDGE", HH.selectedProp, fwd, right, up, turn)
end

local pad = CreateFrame("Frame", nil, arrange)
pad:SetSize(360, 120)
pad:SetPoint("TOPLEFT", selText, "BOTTOMLEFT", 0, -8)

local function PadButton(text, x, y, fn, w)
    local b = MakeButton(pad, text, w or 70)
    b:SetPoint("TOPLEFT", x, y)
    b:SetScript("OnClick", fn)
    return b
end

PadButton("Away", 75, 0, function() Nudge(HH.step, 0, 0, 0) end)
PadButton("Left", 0, -28, function() Nudge(0, -HH.step, 0, 0) end)
PadButton("Right", 150, -28, function() Nudge(0, HH.step, 0, 0) end)
PadButton("Closer", 75, -56, function() Nudge(-HH.step, 0, 0, 0) end)
PadButton("Up", 250, 0, function() Nudge(0, 0, math.max(0.1, HH.step / 5), 0) end, 50)
PadButton("Down", 250, -28, function() Nudge(0, 0, -math.max(0.1, HH.step / 5), 0) end, 50)
PadButton("Turn <", 250, -56, function() Nudge(0, 0, 0, 15) end, 50)
PadButton("Turn >", 305, -56, function() Nudge(0, 0, 0, -15) end, 50)

local stepBtn = PadButton("Step 0.5", 0, -88, nil, 100)
stepBtn:SetScript("OnClick", function(self)
    local steps = { 0.25, 0.5, 1, 2, 5, 10 }
    local nextStep = steps[1]
    for i, v in ipairs(steps) do if v == HH.step then nextStep = steps[i % #steps + 1] end end
    HH.step = nextStep
    self:SetText("Step " .. nextStep)
end)

local removeBtn = PadButton("Remove", 110, -88, function()
    if HH.selectedProp then
        local dlg = StaticPopup_Show("HEARTHANDHOME_REMOVE", HH.selectedLabel or "this")
        if dlg then dlg.data = HH.selectedProp end
    end
end, 90)

local refreshBtn = PadButton("Refresh", 210, -88, function() Request("NEAR") end, 90)
-- a retail house: Esteria's plot window (style, walls, roof, door, windows, roof spots, placement)
PadButton("House style", 0, -116, function()
    if HH.selectedProp then Request("STYLE", HH.selectedProp) end
end, 110)

-- ------------------------------------------------------------------ home panel

local home = panels.home
HH.materials, HH.home, HH.plots, HH.builders = { plot = {} }, { plots = 0, maxPlots = 0, herePlot = 0 }, {}, {}
local PROWS = 5
local ShowBuilders

local homeStatus = MakeText(home, "GameFontHighlight")
homeStatus:SetPoint("TOPLEFT", 4, -4)
homeStatus:SetWidth(352)

-- the own plots (Travel, Share, Give up), then plots shared with you (Travel, Leave)
local plotRows = {}
for i = 1, PROWS do
    local row = CreateFrame("Frame", nil, home)
    row:SetSize(352, ROW_H)
    row:SetPoint("TOPLEFT", 4, -24 - (i - 1) * (ROW_H + 2))
    row.text = MakeText(row, "GameFontHighlightSmall")
    row.text:SetPoint("LEFT", 0, 0)
    row.text:SetWidth(162)
    row.go = MakeButton(row, "Travel", 60)
    row.go:SetHeight(ROW_H)
    row.go:SetPoint("LEFT", 164, 0)
    row.share = MakeButton(row, "Share", 60)
    row.share:SetHeight(ROW_H)
    row.share:SetPoint("LEFT", row.go, "RIGHT", 2, 0)
    row.drop = MakeButton(row, "Give up", 60)
    row.drop:SetHeight(ROW_H)
    row.drop:SetPoint("LEFT", row.share, "RIGHT", 2, 0)
    row.go:SetScript("OnClick", function(self) Request("TRAVEL", self:GetParent().plotId) end)
    row.share:SetScript("OnClick", function(self) ShowBuilders(self:GetParent().plotId, self:GetParent().label) end)
    row.drop:SetScript("OnClick", function(self)
        local r = self:GetParent()
        local dlg = StaticPopup_Show(r.owner and "HEARTHANDHOME_LEAVE" or "HEARTHANDHOME_RELEASE", r.label or "this plot")
        if dlg then dlg.data = r.plotId end
    end)
    row:Hide()
    plotRows[i] = row
end

local costText = MakeText(home, "GameFontHighlightSmall")
costText:SetPoint("TOPLEFT", 4, -24 - PROWS * (ROW_H + 2) - 10)
costText:SetWidth(352)

local upgradeBtn = MakeButton(home, "Buy a plot here", 170)
upgradeBtn:SetPoint("TOPLEFT", costText, "BOTTOMLEFT", 0, -8)

local plotText = MakeText(home, "GameFontHighlightSmall")
plotText:SetPoint("TOPLEFT", upgradeBtn, "BOTTOMLEFT", 0, -16)
plotText:SetWidth(352)

local expandBtn = MakeButton(home, "Expand this plot", 170)
expandBtn:SetPoint("TOPLEFT", plotText, "BOTTOMLEFT", 0, -8)
-- the retail house: its interior is an instance of its own, built and decorated with the Esteria house editor
local houseBtn = MakeButton(home, "Enter the house", 140)
houseBtn:SetPoint("LEFT", expandBtn, "RIGHT", 6, 0)
houseBtn:SetScript("OnClick", function() Request("HOUSE") end)

local homeHelp = MakeText(home, "GameFontDisableSmall")
homeHelp:SetPoint("BOTTOMLEFT", 4, 0)
homeHelp:SetWidth(352)
homeHelp:SetText("Build on a plot under Build: houses, towers, walls, gates, bridges, farms, halls - as many as the plot holds. "
    .. "A bigger plot holds more. Walk around your land and turn it into a farmstead, a village or a fortress.")

local function MaterialLines(kind)
    local lines = {}
    for _, m in ipairs(HH.materials[kind] or {}) do
        local have = GetItemCount(m.id, true) or 0
        local colour = have >= m.count and "|cff60ff60" or "|cffff6060"
        lines[#lines + 1] = string.format("%s%d/%d|r %s", colour, math.min(have, m.count), m.count, m.name)
    end
    return table.concat(lines, ", ")
end

local function UpdateHome()
    local h = HH.home
    upgradeBtn:Disable()
    expandBtn:Disable()
    houseBtn:Disable()
    if not h.enabled then
        homeStatus:SetText("|cffff6060Homes are switched off on this realm.|r")
        costText:SetText("")
        plotText:SetText("")
        for _, r in ipairs(plotRows) do r:Hide() end
        return
    end
    homeStatus:SetText(string.format("Your plots: %d / %d", h.plots or 0, h.maxPlots or 0))
    for i, r in ipairs(plotRows) do
        local plot = HH.plots[i]
        if plot then
            local zone = plot.zone ~= "" and plot.zone or "Somewhere"
            r.label = zone .. (plot.house ~= "" and (" - " .. plot.house) or "")
            r.owner = plot.owner ~= "" and plot.owner or nil
            local shown = r.label .. (r.owner and ("|cffa0a0ff (" .. r.owner .. ")|r") or "")
            local n = #(HH.builders[plot.id] or {})
            if not r.owner and n > 0 then shown = shown .. string.format(" |cffa0a0ff+%d|r", n) end
            r.text:SetText((plot.id == h.herePlot and "|cff60ff60" or "") .. shown .. (plot.id == h.herePlot and "|r" or ""))
            r.plotId = plot.id
            if r.owner then r.share:Hide(); r.drop:SetText("Leave") else r.share:Show(); r.drop:SetText("Give up") end
            if (HH.state.cooldown or 0) > 0 then r.go:Disable() else r.go:Enable() end
            r:Show()
        else
            r:Hide()
        end
    end

    local mats = MaterialLines("plot")
    costText:SetText("A plot costs " .. Money(h.plotPrice) .. (mats ~= "" and (", " .. mats) or "")
        .. ". It is yours for good, and you rest anywhere on it like in an inn.")
    if (h.herePlot or 0) == 0 and (h.plots or 0) < (h.maxPlots or 0) then upgradeBtn:Enable() end

    if (h.herePlot or 0) > 0 then
        houseBtn:Enable()
        local text = string.format("This plot: %d yards from its middle, %d / %d pieces.", h.radius or 0, h.props or 0, h.maxProps or 0)
        if (h.expandPrice or 0) > 0 then
            text = text .. string.format("\nExpand to %d yards for %s (if the land around is free).", h.nextRadius or 0, Money(h.expandPrice))
            expandBtn:Enable()
        else
            text = text .. "\nIt is as big as this realm allows."
        end
        plotText:SetText(text)
    else
        plotText:SetText("Stand on one of your plots to see and expand it.")
    end
end

StaticPopupDialogs["HEARTHANDHOME_UPGRADE"] = {
    text = "%s",
    button1 = YES, button2 = NO,
    OnAccept = function() Request("BUYPLOT") end,
    timeout = 0, whileDead = false, hideOnEscape = true,
}
StaticPopupDialogs["HEARTHANDHOME_EXPAND"] = {
    text = "%s",
    button1 = YES, button2 = NO,
    OnAccept = function() Request("EXPAND") end,
    timeout = 0, whileDead = false, hideOnEscape = true,
}
StaticPopupDialogs["HEARTHANDHOME_LEAVE"] = {
    text = "Stop building on %s? Only its owner can share it with you again.",
    button1 = YES, button2 = NO,
    OnAccept = function(self) Request("UNSHARE", self.data, 0) end,
    timeout = 0, whileDead = true, hideOnEscape = true,
}
StaticPopupDialogs["HEARTHANDHOME_SHARE"] = {
    text = "Who may build on %s? Type the name of one of their characters.",
    button1 = ACCEPT, button2 = CANCEL,
    hasEditBox = true, maxLetters = 12,
    OnAccept = function(self)
        local name = self.editBox:GetText()
        if name and name ~= "" then Request("SHARE", self.data, name) end
    end,
    EditBoxOnEnterPressed = function(self)
        local parent = self:GetParent()
        local name = self:GetText()
        if name and name ~= "" then Request("SHARE", parent.data, name) end
        parent:Hide()
    end,
    EditBoxOnEscapePressed = function(self) self:GetParent():Hide() end,
    OnShow = function(self) self.editBox:SetText(""); self.editBox:SetFocus() end,
    timeout = 0, whileDead = true, hideOnEscape = true,
}

-- builders of one plot: everyone listed may build, arrange, remove and expand there
local bf = CreateFrame("Frame", "HearthAndHomeBuilders", f)
bf:SetSize(240, 330)
bf:SetPoint("TOPLEFT", f, "TOPRIGHT", -6, 0)
bf:SetBackdrop({
    bgFile = "Interface\\DialogFrame\\UI-DialogBox-Background",
    edgeFile = "Interface\\DialogFrame\\UI-DialogBox-Border",
    tile = true, tileSize = 32, edgeSize = 32,
    insets = { left = 11, right = 12, top = 12, bottom = 11 },
})
bf:EnableMouse(true)
bf:Hide()
local bfTitle = MakeText(bf, "GameFontNormal")
bfTitle:SetPoint("TOPLEFT", 18, -18)
bfTitle:SetWidth(200)
local bfClose = CreateFrame("Button", nil, bf, "UIPanelCloseButton")
bfClose:SetPoint("TOPRIGHT", -4, -4)
local bfNote = MakeText(bf, "GameFontDisableSmall")
bfNote:SetPoint("BOTTOMLEFT", 18, 48)
bfNote:SetWidth(204)
bfNote:SetText("They may build, arrange, remove, expand and travel there. Only you can give the plot up.")
local bfAdd = MakeButton(bf, "Add a builder", 140)
bfAdd:SetPoint("BOTTOMLEFT", 16, 16)
bfAdd:SetScript("OnClick", function()
    local dlg = StaticPopup_Show("HEARTHANDHOME_SHARE", bf.label or "this plot")
    if dlg then dlg.data = bf.plotId end
end)
local bRows = {}
for i = 1, 10 do
    local row = CreateFrame("Frame", nil, bf)
    row:SetSize(204, ROW_H)
    row:SetPoint("TOPLEFT", 18, -40 - (i - 1) * (ROW_H + 2))
    row.text = MakeText(row, "GameFontHighlightSmall")
    row.text:SetPoint("LEFT", 0, 0)
    row.text:SetWidth(130)
    row.del = MakeButton(row, "Remove", 70)
    row.del:SetHeight(ROW_H)
    row.del:SetPoint("RIGHT", 0, 0)
    row.del:SetScript("OnClick", function(self) Request("UNSHARE", bf.plotId, self:GetParent().account) end)
    row:Hide()
    bRows[i] = row
end

local function UpdateBuilders()
    if not bf:IsShown() then return end
    local list = HH.builders[bf.plotId] or {}
    bfTitle:SetText("Builders: " .. (bf.label or "plot"))
    for i, r in ipairs(bRows) do
        local b = list[i]
        if b then
            r.text:SetText(b.name)
            r.account = b.account
            r:Show()
        else
            r:Hide()
        end
    end
    if #list == 0 then bRows[1].text:SetText("|cffa0a0a0Only you so far.|r"); bRows[1].del:Hide(); bRows[1]:Show()
    else bRows[1].del:Show() end
end

ShowBuilders = function(plotId, label)
    bf.plotId, bf.label = plotId, label
    bf:Show()
    UpdateBuilders()
end

StaticPopupDialogs["HEARTHANDHOME_RELEASE"] = {
    text = "Give up %s? The plot and everything built on it are gone for good, and nothing is refunded.",
    button1 = YES, button2 = NO,
    OnAccept = function(self) Request("RELEASE", self.data) end,
    timeout = 0, whileDead = true, hideOnEscape = true,
}
upgradeBtn:SetScript("OnClick", function()
    StaticPopup_Show("HEARTHANDHOME_UPGRADE", "Buy the land you stand on as a plot for " .. Money(HH.home.plotPrice) .. "?")
end)
expandBtn:SetScript("OnClick", function()
    StaticPopup_Show("HEARTHANDHOME_EXPAND", string.format("Expand this plot to %d yards for %s?", HH.home.nextRadius or 0, Money(HH.home.expandPrice or 0)))
end)

-- ------------------------------------------------------------------ messages

local function RefreshAll()
    UpdateCamp()
    UpdateBuild()
    UpdateArrange()
    UpdateHome()
end

local handlers = {}
handlers.HI = function(a) HH.available = a[2] == "1" end
handlers.ST = function(a)
    local s = HH.state
    s.hasCamp = a[2] == "1"
    s.campPrice, s.maxProps = tonumber(a[3]), tonumber(a[5])
    s.props, s.campHere, s.cooldown, s.zone = tonumber(a[6]) or 0, a[7] == "1", tonumber(a[8]) or 0, a[9]
    s.ownsKit, s.packed, s.pitchWait = a[10] == "1", a[11] == "1", tonumber(a[12]) or 0
    s.here = s.campHere or (HH.home.herePlot or 0) > 0
    UpdateCamp()
    UpdateHome()
end
handlers.HS = function(a)
    local h = HH.home
    h.enabled, h.plots, h.maxPlots = a[2] == "1", tonumber(a[3]) or 0, tonumber(a[4]) or 0
    h.plotPrice, h.expandPrice = tonumber(a[5]), tonumber(a[6]) or 0
    h.herePlot = tonumber(a[8]) or 0
    h.houseKey, h.houseLabel = a[9] ~= "" and a[9] or nil, a[10]
    h.props, h.maxProps = tonumber(a[11]) or 0, tonumber(a[12]) or 0
    h.radius, h.nextRadius, h.maxRadius = tonumber(a[13]) or 0, tonumber(a[14]) or 0, tonumber(a[15]) or 0
    HH.state.here = HH.state.campHere or h.herePlot > 0
    UpdateHome()
    UpdateBuild()
end
handlers.HLB = function() HH.pendingPlots, HH.pendingBuilders = {}, {} end
handlers.HL = function(a)
    if HH.pendingPlots then
        HH.pendingPlots[#HH.pendingPlots + 1] = { id = tonumber(a[2]), zone = a[3] or "", house = a[4] or "", owner = a[5] or "" }
    end
end
handlers.HP = function(a)
    if HH.pendingBuilders then
        local id = tonumber(a[2])
        HH.pendingBuilders[id] = HH.pendingBuilders[id] or {}
        table.insert(HH.pendingBuilders[id], { account = tonumber(a[3]), name = a[4] or "?" })
    end
end
handlers.HLE = function()
    HH.plots, HH.pendingPlots = HH.pendingPlots or {}, nil
    HH.builders, HH.pendingBuilders = HH.pendingBuilders or {}, nil
    UpdateHome()
    UpdateBuilders()
end
handlers.HB = function() HH.pendingMats = { plot = {} } end
handlers.HM = function(a)
    if HH.pendingMats and HH.pendingMats[a[2]] then
        local list = HH.pendingMats[a[2]]
        list[#list + 1] = { id = tonumber(a[3]), count = tonumber(a[4]) or 1, name = a[5] or "?" }
    end
end
handlers.HE = function()
    HH.materials, HH.pendingMats = HH.pendingMats or { plot = {} }, nil
    UpdateHome()
end
handlers.CK = function(a)
    if a[2] == "1" then
        local price = tonumber(a[3]) or 0
        spot:SetText("|cff60ff60Good spot.|r" .. (price > 0 and (" A camp kit costs " .. Money(price) .. ".") or " Pitching here is free."))
    else
        spot:SetText("|cffff6060" .. (a[4] or "Not here.") .. "|r")
    end
end
handlers.CB = function() HH.pending = {} end
handlers.CT = function(a)
    if HH.pending then
        HH.pending[#HH.pending + 1] = { key = a[2], label = a[3], price = tonumber(a[4]), model = a[5],
            side = tonumber(a[6]) or 0, centre = tonumber(a[7]) or 0, category = (a[8] and a[8] ~= "") and a[8] or "Camp",
            style = (a[9] and a[9] ~= "") and a[9] or "All" }
    end
end
handlers.CE = function()
    HH.catalogue = HH.pending or {}
    HH.pending = nil
    UpdateBuild()
end
handlers.PB = function() HH.pendingNear = {} end
handlers.PL = function(a)
    if HH.pendingNear then
        HH.pendingNear[#HH.pendingNear + 1] = { id = tonumber(a[2]), key = a[3], label = a[4], dist = tonumber(a[5]) or 0 }
    end
end
handlers.PE = function()
    HH.nearby = HH.pendingNear or {}
    HH.pendingNear = nil
    UpdateArrange()
end
handlers.SEL = function(a)
    HH.selectedProp = tonumber(a[2])
    ShowPanel("arrange")
end
handlers.OK = function(a)
    Say(a[2] or "")
    UIErrorsFrame:AddMessage(a[2] or "", 0.4, 1, 0.4)
    spot:SetText("")
end
handlers.ER = function(a)
    Say("|cffff6060" .. (a[2] or "") .. "|r")
    UIErrorsFrame:AddMessage(a[2] or "", 1, 0.3, 0.3)
end

local ev = CreateFrame("Frame")
ev:RegisterEvent("CHAT_MSG_ADDON")
ev:RegisterEvent("PLAYER_ENTERING_WORLD")
ev:RegisterEvent("BAG_UPDATE")
ev:SetScript("OnEvent", function(_, event, prefix, msg, channel, sender)
    if event == "PLAYER_ENTERING_WORLD" then
        HH.helloAt = GetTime() + 3
        return
    end
    if event == "BAG_UPDATE" then
        if f:IsShown() and HH.current == "home" then UpdateHome() end
        return
    end
    if prefix ~= PFX or sender ~= UnitName("player") or not msg or msg:sub(1, 2) == "Q~" then return end
    local a = Split(msg)
    local h = handlers[a[1]]
    if h then h(a) end
end)

-- hello after login, and a gentle note when the realm never answers
ev:SetScript("OnUpdate", function()
    if HH.helloAt and GetTime() >= HH.helloAt then
        HH.helloAt = nil
        HH.timeoutAt = GetTime() + 5
        Request("HELLO")
    end
    if HH.timeoutAt and GetTime() >= HH.timeoutAt then
        HH.timeoutAt = nil
        if HH.available == nil then
            HH.available = false
            UpdateCamp()
        end
    end
    if f:IsShown() and (HH.current == "camp" or HH.current == "home") then
        HH.stateAt = HH.stateAt or 0
        if GetTime() >= HH.stateAt then
            HH.stateAt = GetTime() + 5
            if HH.available then Request("STATE") end
        end
    end
end)

f:SetScript("OnShow", function()
    if HH.available == false then HH.available = nil end
    Request("HELLO")
    HH.timeoutAt = GetTime() + 5
    ShowPanel(HH.current or "camp")
    RefreshAll()
end)

-- ------------------------------------------------------------------ minimap button + slash

local mm = CreateFrame("Button", "HearthAndHomeMinimapButton", Minimap)
mm:SetSize(31, 31)
mm:SetFrameStrata("MEDIUM")
mm:SetHighlightTexture("Interface\\Minimap\\UI-Minimap-ZoomButton-Highlight")
local icon = mm:CreateTexture(nil, "BACKGROUND")
icon:SetTexture("Interface\\Icons\\INV_Misc_Bag_08")
icon:SetSize(20, 20)
icon:SetPoint("CENTER", 0, 1)
local border = mm:CreateTexture(nil, "OVERLAY")
border:SetTexture("Interface\\Minimap\\MiniMap-TrackingBorder")
border:SetSize(53, 53)
border:SetPoint("TOPLEFT")

local function PlaceMinimap()
    local angle = math.rad(HearthAndHomeDB.minimap or 200)
    mm:ClearAllPoints()
    mm:SetPoint("CENTER", Minimap, "CENTER", math.cos(angle) * 80, math.sin(angle) * 80)
end
mm:RegisterForDrag("LeftButton")
mm:SetScript("OnDragStart", function(self)
    self:SetScript("OnUpdate", function()
        local mx, my = Minimap:GetCenter()
        local cx, cy = GetCursorPosition()
        local scale = Minimap:GetEffectiveScale()
        HearthAndHomeDB.minimap = math.deg(math.atan2(cy / scale - my, cx / scale - mx))
        PlaceMinimap()
    end)
end)
mm:SetScript("OnDragStop", function(self) self:SetScript("OnUpdate", nil) end)
mm:SetScript("OnClick", function() if f:IsShown() then f:Hide() else f:Show() end end)
mm:SetScript("OnEnter", function(self)
    GameTooltip:SetOwner(self, "ANCHOR_LEFT")
    GameTooltip:AddLine(ADDON)
    GameTooltip:AddLine("Your camp in the open world. Click to open.", 1, 1, 1, true)
    GameTooltip:Show()
end)
mm:SetScript("OnLeave", function() GameTooltip:Hide() end)

local loader = CreateFrame("Frame")
loader:RegisterEvent("VARIABLES_LOADED")
loader:SetScript("OnEvent", function()
    HearthAndHomeDB = HearthAndHomeDB or {}
    PlaceMinimap()
end)

SLASH_HEARTHANDHOME1 = "/camp"
SLASH_HEARTHANDHOME2 = "/hearth"
SlashCmdList.HEARTHANDHOME = function() if f:IsShown() then f:Hide() else f:Show() end end
