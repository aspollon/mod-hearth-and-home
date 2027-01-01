-- Hearth & Home: the camp and the plots (pitch, pack, travel, buy, expand, builders) in the house editor's look.
-- Building and arranging happen in the editor itself (Editor.lua) once you stand in your camp or on a plot.
-- The server side is mod-hearth-and-home's addon channel: requests "Q~OP~...", answers ST, HS, HL..., OK and ER.

local H = HearthAndHomeUI
if not H or not H.Kit then return end
local K = H.Kit

local PFX = "HNH"
local ADDON = "Hearth & Home"
local LINE_H = K.LINE_H or 22

local HH = { state = {}, home = { plots = 0, maxPlots = 0, herePlot = 0 }, plots = {}, builders = {}, materials = { plot = {} } }
HearthAndHomeDB = HearthAndHomeDB or {}

local function Money(c)
  c = tonumber(c) or 0
  if c == 0 then return "free" end
  return GetCoinTextureString(c)
end

local function Say(msg) DEFAULT_CHAT_FRAME:AddMessage("|cffe8b04a" .. ADDON .. ":|r " .. msg) end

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

local function Popup(key, text, onAccept, extra)
  local d = { text = text, button1 = YES, button2 = NO, OnAccept = onAccept, timeout = 0, whileDead = true, hideOnEscape = true }
  for k, v in pairs(extra or {}) do d[k] = v end
  -- in front of the window it was opened from, not behind it
  local shown, hidden = d.OnShow, d.OnHide
  d.OnShow = function(self, ...) self:SetFrameStrata("FULLSCREEN_DIALOG") if shown then shown(self, ...) end end
  d.OnHide = function(self, ...) self:SetFrameStrata("DIALOG") if hidden then hidden(self, ...) end end
  StaticPopupDialogs[key] = d
end

-- ------------------------------------------------------------------------------------------------ window

local f = K.Window("HearthAndHomeFrame", 420, 500, "Interface\\Icons\\INV_Misc_Bag_08")
f:SetPoint("CENTER", 0, 40)
f:SetFrameStrata("DIALOG")
f.title:SetText(ADDON)
local box = K.Inset(f, -116, 16)
local pages = K.Tabs(f, box, { "Camp", "Plots", "Ship" }, function(i) HH.tab = i; f:PickTab(i); H.RedrawHome() end)
local campPage, plotPage, shipPage = pages[1], pages[2], pages[3]

local function Text(parent, template, width)
  local t = parent:CreateFontString(nil, "OVERLAY", template or "GameFontHighlightSmall")
  t:SetJustifyH("LEFT"); t:SetWidth(width or 360)
  return t
end

-- ------------------------------------------------------------------------------------------------ camp

local campStatus = Text(campPage, "GameFontHighlight")
campStatus:SetPoint("TOPLEFT", 10, -12)
local spot = Text(campPage)
spot:SetPoint("TOPLEFT", campStatus, "BOTTOMLEFT", 0, -10)

local checkBtn = K.Button(campPage, "Check this spot", 170)
checkBtn:SetPoint("TOPLEFT", 10, -96)
checkBtn:SetScript("OnClick", function() Request("CHECK") end)
local pitchBtn = K.Button(campPage, "Pitch camp here", 170)
pitchBtn:SetPoint("LEFT", checkBtn, "RIGHT", 10, 0)
local travelBtn = K.Button(campPage, "Travel to camp", 170)
travelBtn:SetPoint("TOPLEFT", checkBtn, "BOTTOMLEFT", 0, -8)
travelBtn:SetScript("OnClick", function() Request("TRAVEL") end)
local packBtn = K.Button(campPage, "Pack up camp", 170)
packBtn:SetPoint("LEFT", travelBtn, "RIGHT", 10, 0)

local campHelp = Text(campPage, "GameFontDisableSmall")
campHelp:SetPoint("TOPLEFT", travelBtn, "BOTTOMLEFT", 0, -16)
campHelp:SetText("Your camp is a kit you buy once. Pitch it anywhere in the open world, pack it up when you move on and "
  .. "pitch it again somewhere else - free, with everything you built in it.\n\n"
  .. "Stand in your camp and press Decorate (or type /hh) to furnish it: the Camp category holds tents, fires and the like.\n\n"
  .. "Sitting by a fire in any camp rests you like an inn.\n\n"
  .. "Not allowed: cities, towns, near quest givers, flight masters and other service NPCs, water, indoors.")

Popup("HEARTHANDHOME_CLAIM", "%s", function() Request("CLAIM") end)
Popup("HEARTHANDHOME_PACK", "Pack up your camp? Everything stays in your kit for the next time you pitch it.",
  function() Request("ABANDON") end)
pitchBtn:SetScript("OnClick", function()
  local s = HH.state
  local text = not s.ownsKit and ("Buy a camp kit for " .. Money(s.campPrice) .. " and pitch it here?")
    or s.hasCamp and "Move your camp and everything in it to this spot?" or "Pitch your camp here?"
  StaticPopup_Show("HEARTHANDHOME_CLAIM", text)
end)
packBtn:SetScript("OnClick", function() StaticPopup_Show("HEARTHANDHOME_PACK") end)

-- seconds until the next trip home; counted here, the realm only tells it when the window opens
local function TravelWait()
  return math.max(0, (HH.state.readyAt or 0) - GetTime())
end

local function RedrawCamp()
  local s = HH.state
  if HH.available == false then
    campStatus:SetText("|cffff6060This realm does not run Hearth & Home.|r")
    for _, b in ipairs({ checkBtn, pitchBtn, travelBtn, packBtn }) do b:Disable() end
    return
  end
  checkBtn:Enable(); pitchBtn:Enable()
  if (s.pitchWait or 0) > 0 and s.ownsKit then pitchBtn:Disable() end
  if s.hasCamp then
    local where = (s.zone and s.zone ~= "") and s.zone or "somewhere in the world"
    campStatus:SetText(string.format("Your camp: |cffffffff%s|r\nPieces: %d / %d%s", where, s.props or 0, s.maxProps or 0,
      s.campHere and "\n|cff60ff60You are in your camp.|r" or ""))
    pitchBtn:SetText("Move camp here"); travelBtn:Enable(); packBtn:Enable()
    local wait = TravelWait()
    travelBtn:SetText(wait > 0 and string.format("Travel (%d min)", math.ceil(wait / 60)) or "Travel to camp")
  elseif s.ownsKit then
    campStatus:SetText(string.format("Your camp is packed (%d pieces).\nPitch it wherever you like, free of charge.", s.props or 0))
    pitchBtn:SetText("Pitch camp here"); travelBtn:Disable(); packBtn:Disable()
  else
    campStatus:SetText("You have no camp kit yet.\nIt costs " .. Money(s.campPrice) .. " once.")
    pitchBtn:SetText("Buy kit, pitch here"); travelBtn:Disable(); packBtn:Disable()
  end
end

-- ------------------------------------------------------------------------------------------------ plots

local PROWS = 6
local ShowBuilders
local plotStatus = Text(plotPage, "GameFontHighlight")
plotStatus:SetPoint("TOPLEFT", 10, -10)

-- the own plots (Travel, Share, Give up), then plots shared with you (Travel, Leave)
local plotRows = {}
for i = 1, PROWS do
  local row = K.Line(plotPage, i, -30, "")
  row.label:SetWidth(170); row.label:SetJustifyH("LEFT")
  row.drop = K.Button(row, "Give up", 62); row.drop:SetHeight(LINE_H - 2); row.drop:SetPoint("RIGHT", -2, 0)
  row.share = K.Button(row, "Share", 56); row.share:SetHeight(LINE_H - 2); row.share:SetPoint("RIGHT", row.drop, "LEFT", -2, 0)
  row.go = K.Button(row, "Travel", 56); row.go:SetHeight(LINE_H - 2); row.go:SetPoint("RIGHT", row.share, "LEFT", -2, 0)
  row.go:SetScript("OnClick", function(self) Request("TRAVEL", self:GetParent().plotId) end)
  row.share:SetScript("OnClick", function(self) ShowBuilders(self:GetParent().plotId, self:GetParent().text) end)
  row.drop:SetScript("OnClick", function(self)
    local r = self:GetParent()
    local dlg = StaticPopup_Show(r.owner and "HEARTHANDHOME_LEAVE" or "HEARTHANDHOME_RELEASE", r.text or "this plot")
    if dlg then dlg.data = r.plotId end
  end)
  row:Hide()
  plotRows[i] = row
end

local costText = Text(plotPage)
costText:SetPoint("TOPLEFT", 10, -30 - PROWS * (LINE_H + 2) - 8)
local buyBtn = K.Button(plotPage, "Buy a plot here", 170)
buyBtn:SetPoint("TOPLEFT", costText, "BOTTOMLEFT", 0, -6)
local hereText = Text(plotPage)
hereText:SetPoint("TOPLEFT", buyBtn, "BOTTOMLEFT", 0, -12)
local expandBtn = K.Button(plotPage, "Expand this plot", 120)
expandBtn:SetPoint("TOPLEFT", hereText, "BOTTOMLEFT", 0, -6)
local buildingsBtn = K.Button(plotPage, "Buildings", 110)
buildingsBtn:SetPoint("LEFT", buyBtn, "RIGHT", 4, 0)
buildingsBtn:SetScript("OnClick", function() H.ToggleBuildings() end)
-- a retail house on the plot: its interior is an instance of its own, decorated with the same editor
local enterBtn = K.Button(plotPage, "Enter the house", 120)
enterBtn:SetPoint("LEFT", expandBtn, "RIGHT", 4, 0)
enterBtn:SetScript("OnClick", function() Request("HOUSE") end)
local styleBtn = K.Button(plotPage, "House style", 110)
styleBtn:SetPoint("LEFT", enterBtn, "RIGHT", 4, 0)
styleBtn:SetScript("OnClick", function() Request("STYLE", 0) end)
-- the plot under your feet: give it up (owner) or stop building there (builder)
local dropHereBtn = K.Button(plotPage, "Give up this plot", 170)
dropHereBtn:SetPoint("TOPLEFT", expandBtn, "BOTTOMLEFT", 0, -6)
dropHereBtn:SetScript("OnClick", function()
  local id = HH.home.herePlot or 0
  local plot
  for _, p in ipairs(HH.plots) do if p.id == id then plot = p end end
  local label = plot and ((plot.zone ~= "" and plot.zone or "this plot") .. (plot.house ~= "" and (" - " .. plot.house) or "")) or "this plot"
  local dlg = StaticPopup_Show(plot and plot.owner ~= "" and "HEARTHANDHOME_LEAVE" or "HEARTHANDHOME_RELEASE", label)
  if dlg then dlg.data = id end
end)

local function MaterialLines(kind)
  local lines = {}
  for _, m in ipairs(HH.materials[kind] or {}) do
    local have = GetItemCount(m.id, true) or 0
    lines[#lines + 1] = string.format("%s%d/%d|r %s", have >= m.count and "|cff60ff60" or "|cffff6060", math.min(have, m.count), m.count, m.name)
  end
  return table.concat(lines, ", ")
end

local function RedrawPlots()
  local h = HH.home
  buyBtn:Disable(); expandBtn:Disable(); enterBtn:Disable(); styleBtn:Disable(); dropHereBtn:Disable(); dropHereBtn:SetText("Give up this plot")
  if not h.enabled then
    plotStatus:SetText("|cffff6060Homes are switched off on this realm.|r")
    costText:SetText(""); hereText:SetText("")
    for _, r in ipairs(plotRows) do r:Hide() end
    return
  end
  plotStatus:SetText(string.format("Your plots: %d / %d", h.plots or 0, h.maxPlots or 0))
  for i, r in ipairs(plotRows) do
    local plot = HH.plots[i]
    if plot then
      r.text = (plot.zone ~= "" and plot.zone or "Somewhere") .. (plot.house ~= "" and (" - " .. plot.house) or "")
      r.owner = plot.owner ~= "" and plot.owner or nil
      local shown = r.text .. (r.owner and ("|cffa0a0ff (" .. r.owner .. ")|r") or "")
      local n = #(HH.builders[plot.id] or {})
      if not r.owner and n > 0 then shown = shown .. string.format(" |cffa0a0ff+%d|r", n) end
      r.label:SetText(plot.id == h.herePlot and ("|cff60ff60" .. shown .. "|r") or shown)
      r.plotId = plot.id
      if r.owner then r.share:Hide(); r.drop:SetText("Leave") else r.share:Show(); r.drop:SetText("Give up") end
      if TravelWait() > 0 then r.go:Disable() else r.go:Enable() end
      r:Show()
    else
      r:Hide()
    end
  end
  local mats = MaterialLines("plot")
  costText:SetText("A plot costs " .. Money(h.plotPrice) .. (mats ~= "" and (", " .. mats) or "")
    .. ". It is yours for good, and you rest anywhere on it like in an inn.")
  if (h.herePlot or 0) == 0 and (h.plots or 0) < (h.maxPlots or 0) then buyBtn:Enable() end
  if (h.herePlot or 0) > 0 then
    enterBtn:Enable(); styleBtn:Enable(); dropHereBtn:Enable()
    for _, p in ipairs(HH.plots) do if p.id == h.herePlot and p.owner ~= "" then dropHereBtn:SetText("Stop building here") end end
    local text = string.format("This plot: %d yards from its middle, %d / %d pieces.", h.radius or 0, h.props or 0, h.maxProps or 0)
    if (h.nextRadius or 0) > (h.radius or 0) then -- the price may be 0: this realm gives it for free
      text = text .. string.format("\nExpand to %d yards, price: %s (if the land around is free).", h.nextRadius or 0, Money(h.expandPrice))
      expandBtn:Enable()
    else
      text = text .. "\nIt is as big as this realm allows."
    end
    hereText:SetText(text .. "\nPress Decorate (or /hh) to build: houses, towers, walls, farms, retail houses and decor.")
  else
    hereText:SetText("Stand on one of your plots to expand it, build on it or enter its house.")
  end
end

Popup("HEARTHANDHOME_BUYPLOT", "%s", function() Request("BUYPLOT") end)
Popup("HEARTHANDHOME_EXPAND", "%s", function() Request("EXPAND") end)
Popup("HEARTHANDHOME_RELEASE", "Give up %s? The plot and everything built on it are gone for good, and nothing is refunded.",
  function(self) Request("RELEASE", self.data) end)
Popup("HEARTHANDHOME_LEAVE", "Stop building on %s? Only its owner can share it with you again.",
  function(self) Request("UNSHARE", self.data, 0) end)
Popup("HEARTHANDHOME_SHARE", "Who may build on %s? Type the name of one of their characters.", function(self)
  local name = self.editBox:GetText()
  if name and name ~= "" then Request("SHARE", self.data, name) end
end, {
  button1 = ACCEPT, button2 = CANCEL, hasEditBox = true, maxLetters = 12,
  EditBoxOnEnterPressed = function(self)
    local parent = self:GetParent()
    if self:GetText() ~= "" then Request("SHARE", parent.data, self:GetText()) end
    parent:Hide()
  end,
  EditBoxOnEscapePressed = function(self) self:GetParent():Hide() end,
  OnShow = function(self) self.editBox:SetText(""); self.editBox:SetFocus() end,
})
buyBtn:SetScript("OnClick", function()
  StaticPopup_Show("HEARTHANDHOME_BUYPLOT", "Buy the land you stand on as a plot for " .. Money(HH.home.plotPrice) .. "?")
end)
expandBtn:SetScript("OnClick", function()
  StaticPopup_Show("HEARTHANDHOME_EXPAND", string.format("Expand this plot to %d yards? Price: %s.", HH.home.nextRadius or 0, Money(HH.home.expandPrice or 0)))
end)

-- builders of one plot: everyone listed may build, arrange, remove and expand there
local bf = K.Window("HearthAndHomeBuilders", 260, 400, "Interface\\Icons\\Achievement_GuildPerk_EverybodysFriend")
bf:SetPoint("TOPLEFT", f, "TOPRIGHT", 4, 0)
bf:SetFrameStrata("DIALOG")
bf.note:SetText("They may build, expand and travel there.")
local bfBox = K.Inset(bf, -96, 48)
local bfAdd = K.Button(bf, "Add a builder", 140)
bfAdd:SetPoint("BOTTOMLEFT", 16, 16)
bfAdd:SetScript("OnClick", function()
  local dlg = StaticPopup_Show("HEARTHANDHOME_SHARE", bf.label or "this plot")
  if dlg then dlg.data = bf.plotId end
end)
local bRows = {}
for i = 1, 10 do
  local row = K.Line(bfBox, i, -6, "")
  row.del = K.Button(row, "Remove", 66); row.del:SetHeight(LINE_H - 2); row.del:SetPoint("RIGHT", -2, 0)
  row.del:SetScript("OnClick", function(self) Request("UNSHARE", bf.plotId, self:GetParent().account) end)
  row:Hide()
  bRows[i] = row
end

local function RedrawBuilders()
  if not bf:IsShown() then return end
  local list = HH.builders[bf.plotId] or {}
  bf.title:SetText("Builders")
  bf.status:SetText(bf.label or "")
  for i, r in ipairs(bRows) do
    local b = list[i]
    if b then r.label:SetText(b.name); r.account = b.account; r.del:Show(); r:Show() else r:Hide() end
  end
  if #list == 0 then bRows[1].label:SetText("|cffa0a0a0Only you so far.|r"); bRows[1].del:Hide(); bRows[1]:Show() end
end

ShowBuilders = function(plotId, label)
  bf.plotId, bf.label = plotId, label
  bf:Show()
  RedrawBuilders()
end

-- ------------------------------------------------------------------------------------------------ ship
-- Seamless Sea's ship and shipyard (EsteriaShips addon), reachable from here as well as from the spyglass.
local shipStatus = Text(shipPage, "GameFontHighlight")
shipStatus:SetPoint("TOPLEFT", 10, -12)
local shipWindowBtn = K.Button(shipPage, "Your ship", 170)
shipWindowBtn:SetPoint("TOPLEFT", shipStatus, "BOTTOMLEFT", 0, -14)
shipWindowBtn:SetScript("OnClick", function() if EsteriaShips_Toggle then EsteriaShips_Toggle() end end)
local yardBtn = K.Button(shipPage, "Shipyard: decorate the deck", 220)
yardBtn:SetPoint("TOPLEFT", shipWindowBtn, "BOTTOMLEFT", 0, -8)
yardBtn:SetScript("OnClick", function() if EsteriaShips_OpenShipyard then f:Hide(); EsteriaShips_OpenShipyard() end end)
local shipHelp = Text(shipPage, "GameFontDisableSmall")
shipHelp:SetPoint("TOPLEFT", yardBtn, "BOTTOMLEFT", 0, -14)
shipHelp:SetText("Your ship is your home at sea. Buy hulls from a shipwright at the harbours, call your ship with the "
  .. "whistle in deep water, and furnish its deck in the shipyard the way you furnish a house. The shipyard opens while "
  .. "you stand aboard your own Sloop or larger (or a Vrykul longboat).")

function H.RedrawShip()
  local have = EsteriaShips_Toggle ~= nil
  shipStatus:SetText(have and "Ship and shipyard" or "|cffff6060The ship addon (EsteriaShips) is not loaded.|r")
  if have then shipWindowBtn:Enable() else shipWindowBtn:Disable() end
  if EsteriaShips_OpenShipyard then yardBtn:Enable() else yardBtn:Disable() end
end

function H.RedrawHome()
  if not f:IsShown() then return end
  f.status:SetText(HH.available == false and "No answer from the realm." or "Your camp and your plots")
  local tab = HH.tab or 1
  if tab == 1 then RedrawCamp() elseif tab == 2 then RedrawPlots() else H.RedrawShip() end
end

function H.ToggleHome(tab)
  if f:IsShown() and not tab then f:Hide() return end
  HH.tab = tab or HH.tab or ((HH.home.herePlot or 0) > 0 and 2 or 1)
  f:Show()
  f:PickTab(HH.tab)
  H.RedrawHome()
end

f:SetScript("OnShow", function()
  if HH.available == false then HH.available = nil end
  Request("HELLO"); Request("STATE")
  HH.timeoutAt = GetTime() + 5
end)
f:SetScript("OnHide", function() bf:Hide() end)

-- the travel buttons come back by themselves when the wait is over
local ticker, sinceTick, waiting = CreateFrame("Frame", nil, f), 0, false
ticker:SetScript("OnUpdate", function(_, elapsed)
  sinceTick = sinceTick + elapsed
  if sinceTick < 1 then return end
  sinceTick = 0
  local now = TravelWait() > 0
  if now or waiting then H.RedrawHome() end
  waiting = now
end)

-- ------------------------------------------------------------------------------------------------ answers

local handlers = {}
handlers.HI = function(a) HH.available = a[2] == "1" end
handlers.ST = function(a)
  local s = HH.state
  s.hasCamp = a[2] == "1"
  s.campPrice, s.maxProps = tonumber(a[3]), tonumber(a[5])
  s.props, s.campHere, s.cooldown, s.zone = tonumber(a[6]) or 0, a[7] == "1", tonumber(a[8]) or 0, a[9]
  s.readyAt = GetTime() + s.cooldown
  s.ownsKit, s.packed, s.pitchWait = a[10] == "1", a[11] == "1", tonumber(a[12]) or 0
end
handlers.HS = function(a)
  local h = HH.home
  h.enabled, h.plots, h.maxPlots = a[2] == "1", tonumber(a[3]) or 0, tonumber(a[4]) or 0
  h.plotPrice, h.expandPrice = tonumber(a[5]), tonumber(a[6]) or 0
  h.herePlot = tonumber(a[8]) or 0
  h.props, h.maxProps = tonumber(a[11]) or 0, tonumber(a[12]) or 0
  h.radius, h.nextRadius = tonumber(a[13]) or 0, tonumber(a[14]) or 0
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
  RedrawBuilders()
end
handlers.HB = function() HH.pendingMats = { plot = {} } end
handlers.HM = function(a)
  local list = HH.pendingMats and HH.pendingMats[a[2]]
  if list then list[#list + 1] = { id = tonumber(a[3]), count = tonumber(a[4]) or 1, name = a[5] or "?" } end
end
handlers.HE = function() HH.materials, HH.pendingMats = HH.pendingMats or { plot = {} }, nil end
handlers.CK = function(a)
  if a[2] == "1" then
    local price = tonumber(a[3]) or 0
    spot:SetText("|cff60ff60Good spot.|r" .. (price > 0 and (" A camp kit costs " .. Money(price) .. ".") or " Pitching here is free."))
  else
    spot:SetText("|cffff6060" .. (a[4] or "Not here.") .. "|r")
  end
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
ev:SetScript("OnEvent", function(_, event, prefix, msg, _, sender)
  if event == "PLAYER_ENTERING_WORLD" then HH.helloAt = GetTime() + 3 return end
  if event == "BAG_UPDATE" then H.RedrawHome() return end
  if prefix ~= PFX or sender ~= UnitName("player") or not msg or msg:sub(1, 2) == "Q~" then return end
  local a = Split(msg)
  local handler = handlers[a[1]]
  if handler then handler(a); H.RedrawHome() end
end)

-- the garrison buildings of the plot you stand on: countdown while building, an upgrade button once done
local build = CreateFrame("Frame", "HearthAndHomeConstruction", UIParent)
build:SetSize(250, 24); build:SetPoint("TOP", UIParent, "TOP", 0, -120)
build:SetBackdrop({ bgFile = "Interface\\Tooltips\\UI-Tooltip-Background", edgeFile = "Interface\\Tooltips\\UI-Tooltip-Border",
  tile = true, tileSize = 16, edgeSize = 12, insets = { left = 3, right = 3, top = 3, bottom = 3 } })
build:SetBackdropColor(0, 0, 0, 0.7)
build:SetMovable(true); build:EnableMouse(true); build:RegisterForDrag("LeftButton")
build:SetScript("OnDragStart", build.StartMoving); build:SetScript("OnDragStop", build.StopMovingOrSizing)
build.title = build:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall")
build.title:SetPoint("TOPLEFT", 8, -6); build.title:SetText("Garrison buildings")
build.close = CreateFrame("Button", nil, build, "UIPanelCloseButton")
build.close:SetSize(20, 20); build.close:SetPoint("TOPRIGHT", 0, 0)
build.close:SetScript("OnClick", function() build.closed = true; build:Hide() end) -- back with /hh buildings or the next plot
build.lines, build.items = {}, {}
build:Hide()
local function Clock(s)
  s = math.max(0, math.floor(s))
  if s >= 3600 then return string.format("%d:%02d:%02d", s / 3600, (s % 3600) / 60, s % 60) end
  return string.format("%d:%02d", s / 60, s % 60)
end
local function Line(n)
  local line = build.lines[n]
  if line then return line end
  line = { name = build:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall"), bar = CreateFrame("StatusBar", nil, build),
    up = CreateFrame("Button", nil, build, "UIPanelButtonTemplate") }
  line.bar:SetSize(234, 6); line.bar:SetStatusBarTexture("Interface\\TargetingFrame\\UI-StatusBar")
  line.bar:SetStatusBarColor(0.9, 0.7, 0.2); line.bar:SetMinMaxValues(0, 1)
  line.up:SetSize(110, 18)
  line.up:SetScript("OnClick", function(self) Request("GUP", self.prop) end)
  line.up:SetScript("OnEnter", function(self)
    GameTooltip:SetOwner(self, "ANCHOR_RIGHT")
    GameTooltip:SetText("Upgrade to level " .. (self.level + 1))
    GameTooltip:AddLine("Costs " .. GetCoinTextureString(self.price) .. ".", 1, 1, 1)
    GameTooltip:Show()
  end)
  line.up:SetScript("OnLeave", function() GameTooltip:Hide() end)
  build.lines[n] = line
  return line
end
local function DrawBuild()
  local now = GetTime()
  local n = 0
  for _, it in ipairs(build.items) do
    n = n + 1
    local line, top = Line(n), -8 - n * 26 + 4
    local left = it.doneAt - now
    line.name:ClearAllPoints(); line.name:SetPoint("TOPLEFT", 8, top)
    line.bar:ClearAllPoints(); line.bar:SetPoint("TOPLEFT", 8, top - 14)
    line.up:ClearAllPoints(); line.up:SetPoint("TOPRIGHT", -8, top + 3)
    if left > 0 then
      line.name:SetText(it.name .. " " .. it.level .. "  |cffffffff" .. Clock(left) .. "|r")
      line.bar:SetValue(it.total > 0 and 1 - left / it.total or 1); line.bar:Show(); line.up:Hide()
    else
      line.name:SetText(it.name .. " |cffffffff" .. it.level .. "|r")
      line.bar:Hide()
      if it.price > 0 then
        line.up.prop, line.up.level, line.up.price = it.prop, it.level, it.price
        line.up:SetText("Upgrade " .. math.floor(it.price / 10000) .. "g"); line.up:Show()
      else
        line.up:Hide(); line.name:SetText(line.name:GetText() .. "  |cff80ff80max|r")
      end
    end
    line.name:Show()
  end
  for i = n + 1, #build.lines do build.lines[i].name:Hide(); build.lines[i].bar:Hide(); build.lines[i].up:Hide() end
  if n == 0 or build.closed then build:Hide() else build:SetHeight(18 + n * 26); build:Show() end
end
build:SetScript("OnUpdate", function(self, e)
  self.tick = (self.tick or 0) + e
  if self.tick >= 0.5 then self.tick = 0; DrawBuild() end
end)
-- the window's button on the plot page and a right-click on the minimap button
function H.ToggleBuildings()
  if build:IsShown() then build.closed = true; build:Hide() return end
  build.closed = nil
  Request("GLIST")
  if #build.items == 0 then Say("No garrison buildings on the plot you stand on.") end
end
-- GS~count~(prop~name~level~seconds left~seconds in all~next level's price)*
handlers.GS = function(a)
  local had = #build.items
  build.items = {}
  local now = GetTime()
  for i = 3, #a, 6 do
    build.items[#build.items + 1] = { prop = tonumber(a[i]) or 0, name = a[i + 1] or "", level = tonumber(a[i + 2]) or 0,
      doneAt = now + (tonumber(a[i + 3]) or 0), total = tonumber(a[i + 4]) or 0, price = tonumber(a[i + 5]) or 0 }
  end
  if had == 0 and #build.items > 0 then build.closed = nil end -- a new plot opens the window again
  DrawBuild()
end

-- hello after login, and a note when the realm never answers; the open window refreshes every few seconds
ev:SetScript("OnUpdate", function()
  local now = GetTime()
  if HH.available and now >= (HH.buildAt or 0) then HH.buildAt = now + 15; Request("GLIST") end
  if HH.helloAt and now >= HH.helloAt then HH.helloAt = nil; HH.timeoutAt = now + 5; Request("HELLO") end
  if HH.timeoutAt and now >= HH.timeoutAt then
    HH.timeoutAt = nil
    if HH.available == nil then HH.available = false; H.RedrawHome() end
  end
  if f:IsShown() and HH.available and now >= (HH.stateAt or 0) then HH.stateAt = now + 5; Request("STATE") end
end)

-- ------------------------------------------------------------------------------------------------ minimap button and /hh

local mm = CreateFrame("Button", "HearthAndHomeMinimapButton", Minimap)
mm:SetSize(31, 31); mm:SetFrameStrata("MEDIUM")
mm:SetHighlightTexture("Interface\\Minimap\\UI-Minimap-ZoomButton-Highlight")
local icon = mm:CreateTexture(nil, "BACKGROUND")
icon:SetTexture("Interface\\Icons\\INV_Misc_Bag_08"); icon:SetSize(20, 20); icon:SetPoint("CENTER", 0, 1)
local ring = mm:CreateTexture(nil, "OVERLAY")
ring:SetTexture("Interface\\Minimap\\MiniMap-TrackingBorder"); ring:SetSize(53, 53); ring:SetPoint("TOPLEFT")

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
mm:RegisterForClicks("LeftButtonUp", "RightButtonUp")
mm:SetScript("OnClick", function(_, button) if button == "RightButton" then H.ToggleBuildings() else H.ToggleHome() end end)
mm:SetScript("OnEnter", function(self)
  GameTooltip:SetOwner(self, "ANCHOR_LEFT")
  GameTooltip:AddLine(ADDON)
  GameTooltip:AddLine("Your camp and your plots. Click to open, right-click for your garrison buildings; /hh in your camp or on a plot starts building.", 1, 1, 1, true)
  GameTooltip:Show()
end)
mm:SetScript("OnLeave", function() GameTooltip:Hide() end)

local loader = CreateFrame("Frame")
loader:RegisterEvent("VARIABLES_LOADED")
loader:SetScript("OnEvent", function() HearthAndHomeDB = HearthAndHomeDB or {}; PlaceMinimap() end)

-- /hh: build where you may, otherwise the camp and plots window
SLASH_HEARTHANDHOME1 = "/hh"
SLASH_HEARTHANDHOME2 = "/camp"
SLASH_HEARTHANDHOME3 = "/hearth"
SlashCmdList.HEARTHANDHOME = function(msg)
  local s = HearthAndHome_IsAvailable and HearthAndHome_IsAvailable() and HearthAndHome_GetState and HearthAndHome_GetState()
  -- /hh leave: out of any house, whatever the panels show
  if (msg or ""):lower():match("^%s*leave") then
    if s and s.inHouse and not s.outdoors and HearthAndHome_Leave then HearthAndHome_Leave() else DEFAULT_CHAT_FRAME:AddMessage("|cffffd100Hearth & Home:|r you are not inside a house.") end
    return
  end
  -- /hh building, /hh upgrade, /hh collect: the garrison building you stand next to
  local word = (msg or ""):lower():match("^%s*(%a+)")
  if word == "buildings" then H.ToggleBuildings(); return end
  if word == "building" or word == "upgrade" or word == "collect" then
    Request(word == "building" and "GINFO" or word == "upgrade" and "GUP" or "GCOLLECT")
    return
  end
  if s and s.inHouse and s.isOwner and H.SetMode then H.SetMode("decor") else H.ToggleHome() end
end
