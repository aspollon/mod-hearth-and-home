/*
 * Hearth & Home - camps (and later houses) anywhere in the open world.
 * AGPL-3.0. The open-world phasing follows the Warband Camp of WOW Legends
 * (WOWLegendsHQ, AGPL-3.0); the addon protocol follows ilusixn's Dev Menu.
 */

#include "CellImpl.h"
#include "CharacterCache.h"
#include "Chat.h"
#include "Config.h"
#include "DatabaseEnv.h"
#include "GameObject.h"
#include "GameTime.h"
#include "GridNotifiers.h"
#include "GridNotifiersImpl.h"
#include "Log.h"
#include "Map.h"
#include "MapMgr.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "ScriptMgr.h"
#include "StringFormat.h"
#include "World.h"
#include "WorldSession.h"
#include "WorldSessionMgr.h"
#include "HearthAndHomeSites.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <list>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <unordered_map>
#include <vector>

std::string HHHousingEnter(Player* player, uint32 owner, bool builder, uint32 propId = 0);   // housing/housing.cpp
std::vector<std::pair<uint32, std::string>> HHExteriorStyles();
std::string HHHousingOpenPlot(Player* player, uint32 propId, uint32 owner, uint32 style, uint32 mapId, float x, float y, float z, float yaw);
void HHHousingSetRefresh(void (*refresh)(uint32 propId));
void HHHousingForgetHouse(uint32 propId);
void HHHousingSetDoorResolver(uint32 (*resolve)(GameObject const* door));
void HHHousingSetDoorPropResolver(uint32 (*resolve)(GameObject const* door));
void HHHousingSetBuilderCheck(bool (*check)(uint32 owner, uint32 account));

namespace
{
    constexpr char PREFIX[] = "HNH";
    constexpr uint32 TICK_MS = 1000;
    constexpr uint32 LOGIN_DELAY_MS = 3000;        // the client drops a phase change sent during login
    constexpr uint32 PROP_COOLDOWN_MS = 500;       // every spawn burns a map GUID that is never returned

    struct Conf
    {
        bool enable = true;
        uint32 campPrice = 150000;
        uint32 movePrice = 10000;
        uint32 propRate = 100;
        float viewDist = 40.0f;
        float radius = 30.0f;
        uint32 maxProps = 60;
        float minDist = 60.0f;
        float npcDist = 40.0f;
        bool rest = true;
        float restDist = 10.0f;
        uint32 travelCooldown = 1800;
        uint8 bitMin = 20;
        uint8 bitMax = 31;
        // stage 2: the plot (tier 1) and the house on it (tier 2)
        bool homes = true;
        uint32 plotPrice = 1000000;
        float plotRadius = 45.0f;
        float plotView = 120.0f;
        float plotMinDist = 100.0f;
        float plotMaxSpread = 8.0f;
        uint32 plotMaxProps = 120;
        uint32 houseTravelCooldown = 600;
        uint32 maxPlots = 3;
        uint32 maxBuilders = 10;
        uint32 retailPrice = 500000;
        float plotMaxRadius = 150.0f;
        float plotStep = 15.0f;
        float plotGap = 20.0f;
        uint32 expandPrice = 500000;
        uint32 plotMaxPropsCap = 1000;
        uint32 structurePerYard = 20000;
        uint32 decorPerYard = 2000;
        uint32 pitchCooldown = 60;
        std::vector<std::pair<uint32, uint32>> plotItems, houseItems;   // item entry, count
    } g_conf;

    struct PropDef
    {
        char const* key;
        uint32 entry;
        char const* label;
        float clearance;   // set down this far in front, or big models swallow the player
        uint32 price;      // copper, scaled by Camp.PropPriceRate
        bool fire;         // counts as a fire for resting
    };

    // Stock 3.3.5a objects, checked against the world DB and the DBC at startup.
    PropDef const g_catalogue[] =
    {
        { "cookfire",   29784, "Cooking Fire",     3.0f,  500, true  },
        { "campfire",  182059, "Campfire",         3.0f,  500, true  },
        { "bonfire",   180434, "Bonfire",          3.5f, 2000, true  },
        { "brazier",   180473, "Brazier",          2.5f, 1000, true  },
        { "tent",      184592, "Tent",             6.0f, 5000, false },
        { "tent-a",    201868, "Alliance Tent",    7.0f, 8000, false },
        { "tent-h",    201886, "Horde Tent",       7.0f, 8000, false },
        { "bigtent",   184593, "Large Tent",       8.0f, 15000, false },
        { "lantern",   179977, "Lantern",          2.0f,  500, false },
        { "torch",     180352, "Torch",            2.5f,  300, false },
        { "table",     181075, "Table",            3.5f, 1000, false },
        { "chair",     193949, "Chair",            2.5f,  500, false },
        { "bench",     190694, "Bench",            3.0f,  800, false },
        { "rug",       181077, "Rug",              3.0f, 1000, false },
        { "crate",     178646, "Supply Crate",     2.5f,  300, false },
        { "crate-h",   178442, "Horde Crate",      2.5f,  300, false },
        { "barrel",    180779, "Barrel",           2.5f,  300, false },
        { "keg",       180575, "Keg",              2.5f,  500, false },
        { "cauldron",  180414, "Cauldron",         2.5f, 1000, false },
        { "cookpot",   184670, "Cook Pot",         2.5f,  500, false },
        { "woodpile",  190687, "Wood Pile",        3.5f,  300, false },
        { "logpile",   194393, "Log Pile",         3.0f,  300, false },
        { "haybale",   180700, "Hay Bale",         3.0f,  300, false },
        { "haystack",  179968, "Haystack",         3.5f,  500, false },
        { "sack",      195197, "Grain Sack",       2.5f,  200, false },
        { "basket",    195196, "Basket",           2.5f,  200, false },
        { "bucket",      2696, "Bucket",           2.0f,  100, false },
        { "bread",     180051, "Bread",            2.0f,  100, false },
        { "food",       56903, "Spread of Food",   2.0f,  500, false },
        { "fishing",   173086, "Fishing Gear",     3.0f,  500, false },
        { "shovel",    180651, "Shovel",           2.5f,  200, false },
        { "weaponrack",183269, "Weapon Rack",      3.0f, 1500, false },
        { "banner",    180773, "Banner",           2.5f, 1000, false },
        { "banner-a",  192252, "Alliance Banner",  2.5f, 1000, false },
        { "banner-h",  192254, "Horde Banner",     2.5f, 1000, false },
        { "fence",     180035, "Fence",            4.0f,  500, false },
        { "rockwall",  211064, "Rockwall Fence",   4.0f,  800, false },
        { "signpost",  180026, "Signpost",         2.5f,  500, false },
        { "flower",    181103, "Flowers",          2.0f,  200, false },
        { "bush",      181824, "Bush",             2.5f,  200, false },
        { "pumpkin",   195164, "Pumpkin",          2.0f,  200, false },
        { "wagon",     188696, "Wagon",            8.0f, 10000, false },
    };

    std::vector<PropDef const*> g_props;   // the catalogue entries that passed the startup check

    // Whole buildings of the game (map objects, type 14), gathered at startup, sorted into categories.
    struct House
    {
        uint32 entry = 0;
        std::string key, label, category, style;
        float side = 0, centre = 0;
        uint32 price = 0;
        bool home = false;   // a dwelling: names the plot in the list and shortens the trip home
        bool building = true;   // false: small decor, allowed in camps too
    };
    std::vector<House> g_houses;

    struct Prop
    {
        uint32 id = 0;
        uint32 entry = 0;
        float x = 0, y = 0, z = 0, o = 0;
        ObjectGuid live;
        std::vector<ObjectGuid> extra;   // a retail house's other pieces
    };
    // A retail house (Esteria's exterior styles) is one prop: this bit and its style, spawned as all its pieces.
    constexpr uint32 RETAIL_MARK = 0x40000000u;
    bool IsRetail(uint32 entry) { return (entry & RETAIL_MARK) != 0; }

    // A site is a camp (one per account, packed and pitched at will) or a bought plot (several per account).
    struct Camp
    {
        uint32 key = 0;        // the account for a camp, PLOT_KEY + id for a plot
        uint32 account = 0;
        bool plot = false;
        uint32 plotId = 0;
        bool packed = false;   // a packed camp keeps its layout but stands nowhere
        uint32 map = 0;
        float x = 0, y = 0, z = 0, o = 0;
        uint8 bit = 0;
        uint32 house = 0;      // plots: prop id of the house, 0 without
        float radius = 0;      // plots: grows when expanded
        std::vector<Prop> props;
    };
    constexpr uint32 PLOT_KEY = 0x80000000u;

    struct PlayerState
    {
        uint32 timer = 0;
        uint32 campAccount = 0;
        bool ownsPhase = false;
        bool rests = false;
    };

    // World-thread data: touched only from WorldScript::OnUpdate and login/startup.
    std::unordered_map<uint32, Camp> g_camps;            // site key -> site
    std::unordered_map<uint32, uint32> g_travelReady;   // account -> unix time
    std::unordered_map<uint32, uint32> g_pitchReady;    // account -> unix time
    uint32 g_nextPlotId = 1;
    struct Builder
    {
        uint32 account = 0;
        std::string name;    // the character the owner named
        std::string owner;   // the owner's character who shared it
    };
    std::unordered_map<uint32, std::vector<Builder>> g_builders;   // plot id -> who may build there too
    std::unordered_map<uint32, uint32> g_propReady;     // account -> ms clock
    uint32 g_nextPropId = 1;
    std::string g_plotItemsText, g_houseItemsText;   // parsed once the item templates are loaded

    uint32 g_clock = 0;
    uint32 g_tick = 0;

    // Shared with the map threads (chat, map change, logout).
    std::mutex g_lock;
    std::vector<std::pair<ObjectGuid, std::string>> g_queue;
    std::map<ObjectGuid, PlayerState> g_state;

    // ---------------------------------------------------------------- helpers

    std::string Clean(std::string s, size_t max = 120)
    {
        for (char& c : s)
            if (c == '~' || c == '\t' || c == '\n' || c == '\r' || c == '|')
                c = ' ';
        if (s.size() > max)
            s.resize(max);
        return s;
    }

    template <typename... Args>
    std::string Join(Args const&... args)
    {
        std::ostringstream ss;
        ss.setf(std::ios::fixed);
        ss.precision(2);
        bool first = true;
        ((ss << (first ? "" : "~") << args, first = false), ...);
        return ss.str();
    }

    void Send(Player* p, std::string const& text)
    {
        WorldPacket data;
        ChatHandler::BuildChatPacket(data, CHAT_MSG_WHISPER, LANG_ADDON, p, p, std::string(PREFIX) + "\t" + text);
        p->GetSession()->SendPacket(&data);
    }

    void Ok(Player* p, std::string const& msg) { Send(p, Join("OK", Clean(msg, 200))); }
    void Err(Player* p, std::string const& msg) { Send(p, Join("ER", Clean(msg, 200))); }

    std::vector<std::string> Split(std::string const& s)
    {
        std::vector<std::string> out;
        std::string cur;
        for (char c : s)
        {
            if (c == '~')
            {
                out.push_back(cur);
                cur.clear();
            }
            else
                cur += c;
        }
        out.push_back(cur);
        return out;
    }

    float ToFloat(std::string const& s)
    {
        try { return std::stof(s); } catch (...) { return 0.0f; }
    }

    uint32 ToUInt(std::string const& s)
    {
        try { return uint32(std::stoul(s)); } catch (...) { return 0; }
    }

    float Dist2D(float ax, float ay, float bx, float by)
    {
        return std::hypot(ax - bx, ay - by);
    }

    bool IsRealPlayer(Player* p)
    {
        return p && p->GetSession() && !p->GetSession()->IsBot();
    }

    PropDef const* FindDef(std::string const& key)
    {
        for (PropDef const* d : g_props)
            if (key == d->key)
                return d;
        return nullptr;
    }

    PropDef const* FindDefByEntry(uint32 entry)
    {
        for (PropDef const* d : g_props)
            if (d->entry == entry)
                return d;
        return nullptr;
    }

    uint32 PropPrice(PropDef const* d)
    {
        return uint32(uint64(d->price) * g_conf.propRate / 100);
    }

    std::string Money(uint32 copper)
    {
        std::ostringstream ss;
        if (copper >= 10000)
            ss << copper / 10000 << "g ";
        if (copper % 10000 >= 100)
            ss << (copper % 10000) / 100 << "s ";
        if (copper % 100 || copper == 0)
            ss << copper % 100 << "c";
        std::string s = ss.str();
        while (!s.empty() && s.back() == ' ')
            s.pop_back();
        return s;
    }

    bool Pay(Player* p, uint32 copper)
    {
        if (!copper)
            return true;
        if (!p->HasEnoughMoney(copper))
        {
            Err(p, "You need " + Money(copper) + ".");
            return false;
        }
        p->ModifyMoney(-int32(copper));
        return true;
    }

    float RadiusOf(Camp const& c) { return c.plot ? std::max(c.radius, g_conf.plotRadius) : g_conf.radius; }
    float ViewOf(Camp const& c) { return c.plot ? RadiusOf(c) + std::max(g_conf.plotView - g_conf.plotRadius, 5.0f) : g_conf.viewDist; }
    uint32 MaxPropsOf(Camp const& c)
    {
        if (!c.plot)
            return g_conf.maxProps;
        float const grow = RadiusOf(c) / g_conf.plotRadius;
        return std::min(g_conf.plotMaxPropsCap, uint32(float(std::max(g_conf.plotMaxProps, g_conf.maxProps)) * grow * grow));
    }
    // two sites closer than this never share a phase bit: both views and some slack
    float ReuseRadius() { return std::max(600.0f, 2.0f * (g_conf.plotMaxRadius + g_conf.plotView - g_conf.plotRadius) + 50.0f); }

    // Esteria's retail exteriors as buildings, once the housing data has loaded (its own startup may come later).
    bool g_retailAdded = false;
    void EnsureRetail()
    {
        if (g_retailAdded)
            return;
        auto const styles = HHExteriorStyles();
        if (styles.empty())
            return;
        g_retailAdded = true;
        for (auto const& [style, name] : styles)
        {
            House h;
            h.entry = RETAIL_MARK | style;
            h.key = "r" + std::to_string(style);
            h.label = name;
            h.category = "Retail houses";
            h.style = name.find("Night Elf") != std::string::npos ? "Night Elf" : name.find("Human") != std::string::npos ? "Human"
                : name.find("Orc") != std::string::npos ? "Orc" : name.find("Blood Elf") != std::string::npos ? "Blood Elf" : "Other";
            h.side = 24.0f;
            h.centre = 6.0f;
            h.price = g_conf.retailPrice;
            h.home = true;
            g_houses.push_back(h);
        }
        LOG_INFO("module", "hearth_and_home: {} retail house styles", styles.size());
    }

    House const* FindHouse(std::string const& key)
    {
        EnsureRetail();
        for (House const& h : g_houses)
            if (key == h.key)
                return &h;
        return nullptr;
    }

    House const* FindHouseByEntry(uint32 entry)
    {
        EnsureRetail();
        for (House const& h : g_houses)
            if (h.entry == entry)
                return &h;
        return nullptr;
    }

    // "2589:20, 2835:20" -> items that exist in the world DB
    std::vector<std::pair<uint32, uint32>> ParseItems(std::string const& text, char const* option)
    {
        std::vector<std::pair<uint32, uint32>> out;
        std::stringstream ss(text);
        std::string part;
        while (std::getline(ss, part, ','))
        {
            size_t const colon = part.find(':');
            if (colon == std::string::npos)
                continue;
            uint32 const entry = ToUInt(part.substr(0, colon));
            uint32 const count = ToUInt(part.substr(colon + 1));
            if (!entry || !count)
                continue;
            if (!sObjectMgr->GetItemTemplate(entry))
            {
                LOG_WARN("module", "Hearth & Home: {} names item {}, which does not exist; left out", option, entry);
                continue;
            }
            out.emplace_back(entry, std::min<uint32>(count, 1000));
        }
        return out;
    }

    std::string ItemName(uint32 entry)
    {
        ItemTemplate const* t = sObjectMgr->GetItemTemplate(entry);
        return t ? t->Name1 : "item " + std::to_string(entry);
    }

    // Gold and every material are checked before anything is taken.
    bool PayWith(Player* p, uint32 copper, std::vector<std::pair<uint32, uint32>> const& items)
    {
        if (copper && !p->HasEnoughMoney(copper))
        {
            Err(p, "You need " + Money(copper) + ".");
            return false;
        }
        for (auto const& [entry, count] : items)
            if (!p->HasItemCount(entry, count))
            {
                Err(p, "You need " + std::to_string(count) + "x " + ItemName(entry) + ".");
                return false;
            }
        for (auto const& [entry, count] : items)
            p->DestroyItemCount(entry, count, true);
        if (copper)
            p->ModifyMoney(-int32(copper));
        return true;
    }

    // ---------------------------------------------------------------- catalogue

    std::string ModelOf(uint32 entry);
    std::pair<float, float> BoxOf(uint32 entry);

    bool Has(std::string const& text, std::initializer_list<char const*> words)
    {
        for (char const* w : words)
            if (text.find(w) != std::string::npos)
                return true;
        return false;
    }

    // Which people built it, from the name and the model's folders.
    std::string StyleOf(std::string const& both)
    {
        if (Has(both, { "tauren", "thunderbluff", "thunder bluff", "mulgore", "taunka" })) return "Tauren";
        if (Has(both, { "bloodelf", "blood elf", "silvermoon", "quel" })) return "Blood Elf";
        if (Has(both, { "nightelf", "night elf", "darnassus", "ashenvale", "teldrassil", "kalidar" })) return "Night Elf";
        if (Has(both, { "draenei", "exodar", "shattrath", "azuremyst" })) return "Draenei";
        if (Has(both, { "troll", "darkspear", "zandalar", "sen'jin", "senjin" })) return "Troll";
        if (Has(both, { "orc_", "orcish", "\\orc", " orc", "horde", "grunt", "durotar", "barrens", "razor hill" })) return "Orc";
        if (Has(both, { "dwarf", "ironforge", "dunmorogh", "dun morogh", "dunmor", "khaz", "loch" })) return "Dwarf";
        if (Has(both, { "gnome", "gnomer" })) return "Gnome";
        if (Has(both, { "goblin", "gadget", "ratchet" })) return "Goblin";
        if (Has(both, { "undead", "forsaken", "plague", "scourge", "lordaeron", "tirisfal", "necro" })) return "Undead";
        if (Has(both, { "human", "stormwind", "goldshire", "duskwood", "elwynn", "westfall", "redridge", "alliance", "lakeshire" })) return "Human";
        if (Has(both, { "northrend", "vrykul", "tuskarr", "nerubian", "nerub", "howling", "dragonblight", "grizzly" })) return "Northrend";
        if (Has(both, { "outland", "hellfire", "nagrand", "zangar", "netherstorm", "auchindoun", "ogre" })) return "Outland";
        return "Other";
    }

    void BuildDecor(std::vector<std::string>& seen);

    // 2026_12_15_07_hh_buildings.sql: enterable buildings of every expansion (docs/buildings-2026-12-15.md).
    bool IsPickedBuilding(uint32 entry) { return entry >= 9530000 && entry <= 9539999; }

    // Every map-object building that fits a plot; whole cities, dungeon pieces and transports stay out.
    void BuildHouses()
    {
        g_houses.clear();
        std::vector<std::string> seen;
        GameObjectTemplateContainer const* all = sObjectMgr->GetGameObjectTemplates();
        std::vector<GameObjectTemplate const*> sorted;
        for (auto const& [entry, tpl] : *all)
            if (tpl.type == GAMEOBJECT_TYPE_MAP_OBJECT)
                sorted.push_back(&tpl);
        std::sort(sorted.begin(), sorted.end(), [](auto a, auto b) { return a->entry < b->entry; });
        for (GameObjectTemplate const* tpl : sorted)
        {
            std::string const model = ModelOf(tpl->entry);
            std::string lowModel = model, name = tpl->name;
            std::transform(lowModel.begin(), lowModel.end(), lowModel.begin(), ::tolower);
            std::string low = name;
            std::transform(low.begin(), low.end(), low.begin(), ::tolower);
            if (lowModel.size() < 5 || lowModel.compare(lowModel.size() - 4, 4, ".wmo") != 0)
                continue;
            // Retail WMOs are housing parts and garrison levels, except the enterable buildings picked for the catalog.
            bool const picked = IsPickedBuilding(tpl->entry);
            if (lowModel.rfind("retail", 0) == 0 && !picked)
                continue;
            if (!picked && Has(low + " " + lowModel, { "instance", "deadmines", "lair", "balcony", " city", "stormwind", "ironforge", "orgrimmar",
                    "undercity", "booty bay", "blackrock", "zul'", "zulgurub", "prison cage", "arena", "transport", "ship", "zeppelin",
                    "boat", "test", "collision", "dungeon", "raid", "onyxia", "nefarian", "naxx", "ulduar", "icecrown", "dalaran" }))
                continue;
            if (std::find(seen.begin(), seen.end(), lowModel) != seen.end())
                continue;
            auto const box = BoxOf(tpl->entry);
            if (box.first < 2.0f || box.first > std::min(400.0f, 2.0f * g_conf.plotMaxRadius))
                continue;
            seen.push_back(lowModel);

            House h;
            h.entry = tpl->entry;
            h.key = "s" + std::to_string(tpl->entry);
            h.side = box.first;
            h.centre = box.second;
            std::string const both = low + " " + lowModel;
            if (picked)
                h.category = "Buildings", h.home = Has(low, { ", home)" });
            else if (Has(both, { "bridge" }))
                h.category = "Bridges";
            else if (Has(both, { "tower", "wall", "gate", "post", "fort", "keep", "barrack", "bastion", "palisade", "castle", "bunker" }))
                h.category = "Towers & Walls";
            else if (Has(both, { "house", "hut", "cabin", "cottage", "shack", "home", "tent", "dwelling" }))
                h.category = "Homes", h.home = true;
            else if (Has(both, { "farm", "barn", "mill", "stable", "smith", "forge", "lumber", "mine", "shed", "silo", "dock", "pier", "kennel" }))
                h.category = "Farm & Craft";
            else if (Has(both, { "inn", "hall", "chapel", "abbey", "church", "temple", "shrine", "ziggurat", "altar", "cathedral", "tavern", "town" }))
                h.category = "Halls & Temples";
            else
                h.category = "Other buildings";
            h.style = StyleOf(both);
            // "World\\wmo\\Azeroth\\Buildings\\Human_Farm\\Farm.wmo" -> "Farm"
            size_t const slash = model.find_last_of("\\/");
            std::string stem = model.substr(slash == std::string::npos ? 0 : slash + 1);
            if (size_t dot = stem.rfind('.'); dot != std::string::npos)
                stem.resize(dot);
            std::replace(stem.begin(), stem.end(), '_', ' ');
            h.label = picked ? name : name + " (" + stem + ")";
            h.price = std::max<uint32>(10000, uint32(h.side * float(g_conf.structurePerYard)));
            g_houses.push_back(h);
        }
        size_t const buildings = g_houses.size();
        BuildDecor(seen);
        LOG_INFO("module", "Hearth & Home: {} buildings and {} decor pieces available", buildings, g_houses.size() - buildings);
    }

    // World doodads behind plain objects (types 5 and 7): trees, rocks, fountains, lamps, furniture ... for worldbuilding.
    void BuildDecor(std::vector<std::string>& seen)
    {
        GameObjectTemplateContainer const* all = sObjectMgr->GetGameObjectTemplates();
        std::vector<GameObjectTemplate const*> sorted;
        for (auto const& [entry, tpl] : *all)
            if (tpl.type == GAMEOBJECT_TYPE_GENERIC || tpl.type == GAMEOBJECT_TYPE_CHAIR)
                sorted.push_back(&tpl);
        std::sort(sorted.begin(), sorted.end(), [](auto a, auto b) { return a->entry < b->entry; });
        for (GameObjectTemplate const* tpl : sorted)
        {
            if (FindDefByEntry(tpl->entry))
                continue;   // already a camp piece
            std::string const model = ModelOf(tpl->entry);
            std::string lowModel = model, low = tpl->name;
            std::transform(lowModel.begin(), lowModel.end(), lowModel.begin(), ::tolower);
            std::transform(low.begin(), low.end(), low.begin(), ::tolower);
            bool const m2 = lowModel.size() > 4 && (lowModel.compare(lowModel.size() - 3, 3, ".m2") == 0 || lowModel.compare(lowModel.size() - 4, 4, ".mdx") == 0);
            if (!m2 || lowModel.rfind("world\\", 0) != 0)
                continue;   // spell effects, creatures and interface models stay out
            if (Has(low + " " + lowModel, { "invisible", "collision", "trap", "test", "portal", "transport", "instance", "doodad_", "deathknight", "quest" }))
                continue;
            if (std::find(seen.begin(), seen.end(), lowModel) != seen.end())
                continue;
            auto const box = BoxOf(tpl->entry);
            if (box.first < 0.3f || box.first > 60.0f)
                continue;
            seen.push_back(lowModel);

            House h;
            h.entry = tpl->entry;
            h.key = "d" + std::to_string(tpl->entry);
            h.side = box.first;
            h.centre = box.second;
            h.building = false;
            std::string const both = low + " " + lowModel;
            if (Has(both, { "tree", "bush", "shrub", "plant", "flower", "mushroom", "vine", "grass", "fern", "hedge", "cactus", "palm", "stump", "log", "leaf", "root" }))
                h.category = "Trees & Plants";
            else if (Has(both, { "fountain", "water", "well", "pond", "waterfall", "lake" }))
                h.category = "Water & Fountains";
            else if (Has(both, { "rock", "stone", "boulder", "crystal", "cliff" }))
                h.category = "Rocks & Stones";
            else if (Has(both, { "fence", "gate", "post", "path", "road", "arch", "wall", "bridge", "stair", "step", "plank" }))
                h.category = "Fences & Paths";
            else if (Has(both, { "lamp", "lantern", "torch", "brazier", "candle", "light", "fire", "sconce", "chandelier" }))
                h.category = "Lights";
            else if (Has(both, { "chair", "bench", "table", "bed", "shelf", "cabinet", "rug", "book", "stool", "desk", "chest", "dresser", "throne", "couch", "pillow" }))
                h.category = "Furniture";
            else if (Has(both, { "banner", "flag", "statue", "sign", "totem", "tapestry", "monument", "obelisk", "idol", "trophy", "skull" }))
                h.category = "Banners & Statues";
            else if (Has(both, { "crate", "barrel", "sack", "box", "cart", "wagon", "keg", "basket", "bucket", "pot", "jar", "anvil", "forge" }))
                h.category = "Crates & Tools";
            else
                h.category = "Other decor";
            h.style = StyleOf(both);
            size_t const slash = model.find_last_of("\\/");
            std::string stem = model.substr(slash == std::string::npos ? 0 : slash + 1);
            if (size_t dot = stem.rfind('.'); dot != std::string::npos)
                stem.resize(dot);
            std::replace(stem.begin(), stem.end(), '_', ' ');
            h.label = stem;   // doodad names say more than the objects' names ("Elwynn Tree 01")
            h.price = std::max<uint32>(1000, uint32(h.side * float(g_conf.decorPerYard)));
            g_houses.push_back(h);
        }
    }

    void BuildCatalogue()
    {
        g_props.clear();
        for (PropDef const& def : g_catalogue)
        {
            GameObjectTemplate const* tpl = sObjectMgr->GetGameObjectTemplate(def.entry);
            if (!tpl || !tpl->displayId || !sGameObjectDisplayInfoStore.LookupEntry(tpl->displayId))
            {
                LOG_WARN("module", "Hearth & Home: prop '{}' (entry {}) has no usable template or model, left out", def.key, def.entry);
                continue;
            }
            // anything usable (chests, doors) would hand players a lootable object in a private phase
            if (tpl->type != GAMEOBJECT_TYPE_GENERIC && tpl->type != GAMEOBJECT_TYPE_SPELL_FOCUS)
            {
                LOG_WARN("module", "Hearth & Home: prop '{}' (entry {}) is type {}, left out", def.key, def.entry, tpl->type);
                continue;
            }
            g_props.push_back(&def);
        }
        LOG_INFO("module", "Hearth & Home: {} of {} camp props available", g_props.size(), std::size(g_catalogue));
        BuildHouses();
    }

    std::string ModelOf(uint32 entry)
    {
        GameObjectTemplate const* tpl = sObjectMgr->GetGameObjectTemplate(entry);
        if (!tpl)
            return "";
        GameObjectDisplayInfoEntry const* info = sGameObjectDisplayInfoStore.LookupEntry(tpl->displayId);
        return info && info->filename ? info->filename : "";
    }

    // The model's box from GameObjectDisplayInfo: largest side and centre height, so the preview can frame it.
    std::pair<float, float> BoxOf(uint32 entry)
    {
        GameObjectTemplate const* tpl = sObjectMgr->GetGameObjectTemplate(entry);
        GameObjectDisplayInfoEntry const* info = tpl ? sGameObjectDisplayInfoStore.LookupEntry(tpl->displayId) : nullptr;
        if (!info)
            return { 0.0f, 0.0f };
        float const side = std::max({ info->maxX - info->minX, info->maxY - info->minY, info->maxZ - info->minZ });
        return { side, (info->minZ + info->maxZ) * 0.5f };
    }

    // ---------------------------------------------------------------- spawning

    // Not SummonGameObject (dies with its summoner) and not SaveToDB (world DB gets reimported).
    ObjectGuid Spawn(Map* map, uint32 entry, float x, float y, float z, float o, uint32 phaseMask)
    {
        if (!sObjectMgr->GetGameObjectTemplate(entry))
            return ObjectGuid::Empty;
        GameObject* go = new GameObject();
        G3D::Quat const rot = G3D::Quat::fromAxisAngleRotation(G3D::Vector3::unitZ(), o);
        if (!go->Create(map->GenerateLowGuid<HighGuid::GameObject>(), entry, map, phaseMask, x, y, z, o, rot, 0, GO_STATE_READY))
        {
            delete go;
            return ObjectGuid::Empty;
        }
        go->SetRespawnTime(0);
        if (!map->AddToMap(go))
        {
            delete go;
            return ObjectGuid::Empty;
        }
        return go->GetGUID();
    }

    void DeleteGo(Map* map, ObjectGuid guid)
    {
        if (map && guid)
            if (GameObject* go = map->GetGameObject(guid))
            {
                go->SetRespawnTime(0);
                go->Delete();
            }
    }

#include "HearthAndHomeGarrison.inc"

    void Despawn(Map* map, Prop& prop)
    {
        if (IsGarrison(prop.entry))
            DropExtras(map, prop.id);
        DeleteGo(map, prop.live);
        for (ObjectGuid g : prop.extra)
            DeleteGo(map, g);
        prop.live.Clear();
        prop.extra.clear();
    }

    // All of a retail house's pieces, the first as `live`; a plain prop is one object.
    std::vector<ObjectGuid> SpawnAll(Map* map, uint32 entry, uint32 propId, float x, float y, float z, float o, uint32 phaseMask)
    {
        std::vector<ObjectGuid> out;
        if (IsGarrison(entry))
        {
            if (uint32 go = GShownGo(entry, propId))
                if (ObjectGuid g = Spawn(map, go, x, y, z, o, phaseMask))
                    out.push_back(g);
            if (GBuilding const* b = GOf(entry); b && !out.empty() && b->hub[GStyle(entry)])
                if (ObjectGuid g = Spawn(map, b->hub[GStyle(entry)], x, y, z, o, phaseMask))
                    out.push_back(g);
            return out;
        }
        if (!IsRetail(entry))
        {
            if (ObjectGuid g = Spawn(map, entry, x, y, z, o, phaseMask))
                out.push_back(g);
            return out;
        }
        for (HHPiece const& piece : HHExterior(propId, entry & ~RETAIL_MARK, x, y, z, o))
            if (ObjectGuid g = Spawn(map, piece.entry, piece.x, piece.y, piece.z, piece.o, phaseMask))
                out.push_back(g);
        return out;
    }

    void SpawnProp(Map* map, Prop& prop, uint32 phaseMask)
    {
        Despawn(map, prop);
        std::vector<ObjectGuid> all = SpawnAll(map, prop.entry, prop.id, prop.x, prop.y, prop.z, prop.o, phaseMask);
        static std::set<uint32> s_warned; // once per prop, not every tick
        if (all.empty())
        {
            if (s_warned.insert(prop.id).second)
                LOG_ERROR("module", "Hearth & Home: prop {} (entry {}) at {:.0f}, {:.0f}, {:.0f} could not be built", prop.id,
                    prop.entry, prop.x, prop.y, prop.z);
            return;
        }
        static std::set<uint32> s_built;
        // both always run: a warned prop that comes back is logged again
        bool const wasWarned = s_warned.erase(prop.id) != 0;
        bool const firstBuild = s_built.insert(prop.id).second;
        if (wasWarned || firstBuild)
            LOG_ERROR("module", "Hearth & Home: prop {} (entry {}) built with {} pieces in phase mask {} on map {}", prop.id,
                prop.entry, all.size(), phaseMask, map->GetId());
        prop.live = all.front();
        prop.extra.assign(all.begin() + 1, all.end());
    }

    Map* CampMap(Camp const& camp)
    {
        return sMapMgr->FindBaseNonInstanceMap(camp.map);
    }

    bool Standing(Camp const& c) { return !c.packed; }

    // A grid unload deletes our objects (they have no world DB row), so check before trusting `live`.
    void Materialise(Camp& camp, Map* map)
    {
        if (!map || camp.packed)
            return;
        for (Prop& prop : camp.props)
        {
            // A retail house is several game objects in different grids: one unloaded wall means the whole prop is
            // incomplete, so take the rest down and build it again instead of trusting the main piece alone.
            bool alive = prop.live && map->GetGameObject(prop.live) != nullptr;
            if (alive)
                for (ObjectGuid const& guid : prop.extra)
                    if (!map->GetGameObject(guid))
                    {
                        alive = false;
                        break;
                    }
            // a garrison building shows its construction site until the level is finished
            if (alive && IsGarrison(prop.entry))
                if (GameObject* go = map->GetGameObject(prop.live); go && go->GetEntry() != GShownGo(prop.entry, prop.id))
                    alive = false;
            if (!alive)
                SpawnProp(map, prop, 1u << camp.bit);
            if (IsGarrison(prop.entry) && prop.live)
                GServe(camp, map, prop);
        }
    }

    void SaveProp(Camp const& site, Prop const& prop)
    {
        if (site.plot)
            CharacterDatabase.Execute("REPLACE INTO hh_plot_prop (id, plot, entry, x, y, z, o) VALUES ({}, {}, {}, {}, {}, {}, {})",
                prop.id, site.plotId, prop.entry, prop.x, prop.y, prop.z, prop.o);
        else
            CharacterDatabase.Execute("REPLACE INTO hh_camp_prop (id, account, entry, x, y, z, o) VALUES ({}, {}, {}, {}, {}, {}, {})",
                prop.id, site.account, prop.entry, prop.x, prop.y, prop.z, prop.o);
    }

    void DeleteProp(Camp const& site, uint32 id)
    {
        CharacterDatabase.Execute(site.plot ? "DELETE FROM hh_plot_prop WHERE id = {}" : "DELETE FROM hh_camp_prop WHERE id = {}", id);
    }

    void SaveCamp(Camp const& c)
    {
        if (c.plot)
        {
            CharacterDatabase.Execute("REPLACE INTO hh_plot (id, account, map, x, y, z, o, phase_bit, house_prop, radius) VALUES ({}, {}, {}, {}, {}, {}, {}, {}, {}, {})",
                c.plotId, c.account, c.map, c.x, c.y, c.z, c.o, c.bit, c.house, RadiusOf(c));
            return;
        }
        CharacterDatabase.Execute("REPLACE INTO hh_camp (account, map, x, y, z, o, phase_bit) VALUES ({}, {}, {}, {}, {}, {}, {})",
            c.account, c.map, c.x, c.y, c.z, c.o, c.bit);
        CharacterDatabase.Execute("REPLACE INTO hh_kit (account, packed) VALUES ({}, {})", c.account, c.packed ? 1 : 0);
    }

    Camp* OwnCamp(uint32 account)
    {
        auto it = g_camps.find(account);
        return it == g_camps.end() ? nullptr : &it->second;
    }

    std::vector<Camp*> OwnPlots(uint32 account)
    {
        std::vector<Camp*> list;
        for (auto& [key, c] : g_camps)
            if (c.plot && c.account == account)
                list.push_back(&c);
        std::sort(list.begin(), list.end(), [](Camp const* a, Camp const* b) { return a->plotId < b->plotId; });
        return list;
    }

    bool IsBuilder(Camp const& c, uint32 account)
    {
        if (!c.plot)
            return false;
        auto it = g_builders.find(c.plotId);
        if (it == g_builders.end())
            return false;
        for (Builder const& b : it->second)
            if (b.account == account)
                return true;
        return false;
    }

    bool CanBuild(Camp const& c, uint32 account) { return c.account == account || IsBuilder(c, account); }

    // Plots of others this account may build on.
    std::vector<Camp*> SharedPlots(uint32 account)
    {
        std::vector<Camp*> list;
        for (auto& [key, c] : g_camps)
            if (c.plot && c.account != account && IsBuilder(c, account))
                list.push_back(&c);
        std::sort(list.begin(), list.end(), [](Camp const* a, Camp const* b) { return a->plotId < b->plotId; });
        return list;
    }

    std::string ZoneOf(Camp const& c)
    {
        if (Map* m = CampMap(c))
            if (AreaTableEntry const* a = sAreaTableStore.LookupEntry(m->GetZoneId(PHASEMASK_NORMAL, c.x, c.y, c.z)))
                return a->area_name[0] ? a->area_name[0] : "";
        return "";
    }

    // ---------------------------------------------------------------- rules

    uint8 FreeBit(uint32 mapId, float x, float y, uint32 ignoreKey)
    {
        uint32 used = 0;
        for (auto const& [key, c] : g_camps)
            if (key != ignoreKey && Standing(c) && c.map == mapId && Dist2D(c.x, c.y, x, y) < ReuseRadius())
                used |= 1u << c.bit;
        for (uint8 bit = g_conf.bitMin; bit <= g_conf.bitMax; ++bit)
            if (!(used & (1u << bit)))
                return bit;
        return 0;
    }

    struct ServiceNpcCheck
    {
        ServiceNpcCheck(WorldObject const* center, float range) : _center(center), _range(range) { }
        bool operator()(Creature* c) const
        {
            uint32 const services = UNIT_NPC_FLAG_QUESTGIVER | UNIT_NPC_FLAG_TRAINER | UNIT_NPC_FLAG_VENDOR | UNIT_NPC_FLAG_FLIGHTMASTER |
                UNIT_NPC_FLAG_SPIRITHEALER | UNIT_NPC_FLAG_INNKEEPER | UNIT_NPC_FLAG_BANKER | UNIT_NPC_FLAG_AUCTIONEER;
            return c->IsAlive() && (c->GetUInt32Value(UNIT_NPC_FLAGS) & services) && _center->IsWithinDist(c, _range, false);
        }
        WorldObject const* _center;
        float _range;
    };

    // Returns an empty string when a camp (or, with forPlot, a plot) may go down right here.
    std::string SiteBlocker(Player* p, uint32 ignoreKey, bool forPlot)
    {
        Map* map = p->GetMap();
        if (!map || map->Instanceable() || p->InBattleground() || p->InArena())
            return "Only in the open world.";
        if (p->IsInCombat())
            return "Not while you are in combat.";
        if (!p->IsAlive() || p->HasPlayerFlag(PLAYER_FLAGS_GHOST))
            return "Not while you are dead.";
        if (p->IsInWater() || p->IsUnderWater())
            return "Not in the water.";
        if (p->IsFlying() || p->IsInFlight() || p->IsFalling())
            return "Come down to the ground first.";
        if (p->GetTransport())
            return "Not aboard a ship or a zeppelin.";
        if (!p->IsOutdoors())
            return "Only under open sky.";

        AreaTableEntry const* area = sAreaTableStore.LookupEntry(p->GetAreaId());
        AreaTableEntry const* zone = sAreaTableStore.LookupEntry(p->GetZoneId());
        uint32 const cityFlags = AREA_FLAG_CAPITAL | AREA_FLAG_SLAVE_CAPITAL | AREA_FLAG_SLAVE_CAPITAL2;
        if (!area || (area->flags & cityFlags) || (zone && (zone->flags & cityFlags)))
            return "Not inside a city.";
        if (area->IsSanctuary() || (area->flags & (AREA_FLAG_ARENA | AREA_FLAG_ARENA_INSTANCE | AREA_FLAG_TOWN)))
            return "Not inside a town. Find a quieter spot.";

        float const ground = map->GetHeight(p->GetPhaseMask(), p->GetPositionX(), p->GetPositionY(), p->GetPositionZ(), true, DEFAULT_HEIGHT_SEARCH);
        if (ground <= INVALID_HEIGHT || std::fabs(p->GetPositionZ() - ground) > 3.0f)
            return "Stand on solid ground.";

        for (auto const& [key, c] : g_camps)
        {
            if (key == ignoreKey || !Standing(c) || c.map != map->GetId())
                continue;
            float const mine = forPlot ? g_conf.plotRadius : g_conf.radius;
            float const need = (forPlot || c.plot) ? std::max(g_conf.plotMinDist, mine + RadiusOf(c) + g_conf.plotGap) : g_conf.minDist;
            if (Dist2D(c.x, c.y, p->GetPositionX(), p->GetPositionY()) < need)
                return c.plot ? "Too close to someone's home." : "Too close to another camp.";
        }

        if (g_conf.npcDist > 0.0f)
        {
            std::list<Creature*> found;
            ServiceNpcCheck check(p, g_conf.npcDist);
            Acore::CreatureListSearcher<ServiceNpcCheck> searcher(p, found, check);
            Cell::VisitObjects(p, searcher, g_conf.npcDist);
            if (!found.empty())
                return "Too close to " + found.front()->GetName() + ". Leave room for the locals.";
        }

        if (!FreeBit(map->GetId(), p->GetPositionX(), p->GetPositionY(), ignoreKey))
            return "Too many camps and homes in this area.";

        // A plot on a cliff or a steep hill: sample the ground over its inner half (like Esteria's world homes).
        if (forPlot && g_conf.plotMaxSpread > 0.0f)
        {
            float low = ground, high = ground;
            float const reach = g_conf.plotRadius * 0.5f;
            for (int ring = 1; ring <= 2; ++ring)
                for (int step = 0; step < 8; ++step)
                {
                    float const a = step * 0.785398163f, r = reach * ring / 2.0f;
                    float const h = map->GetHeight(p->GetPhaseMask(), p->GetPositionX() + r * std::cos(a), p->GetPositionY() + r * std::sin(a),
                        ground + 15.0f, true, 40.0f);
                    if (h <= INVALID_HEIGHT)
                        return "The ground here is too uneven for a home.";
                    low = std::min(low, h);
                    high = std::max(high, h);
                }
            if (high - low > g_conf.plotMaxSpread)
                return "The ground here is too steep for a home. Find flatter land.";
        }
        return "";
    }

    std::string TravelBlocker(Player* p)
    {
        if (p->IsInCombat()) return "Not while you are in combat.";
        if (p->HasUnitState(UNIT_STATE_STUNNED | UNIT_STATE_FLEEING | UNIT_STATE_CONFUSED | UNIT_STATE_ROOT))
            return "You cannot concentrate well enough to travel.";
        if (!p->IsAlive() || p->HasPlayerFlag(PLAYER_FLAGS_GHOST)) return "Not while you are dead.";
        if (p->IsBeingTeleported() || p->IsInFlight() || p->IsFalling()) return "Not right now.";
        if (p->InBattleground() || p->InArena() || (p->GetMap() && p->GetMap()->Instanceable()))
            return "Not from inside an instance.";
        return "";
    }

    // The standing site under the player's feet that they may build on, if any (no message).
    Camp* SiteAt(Player* p)
    {
        uint32 const account = p->GetSession()->GetAccountId();
        Camp* best = nullptr;
        float bestDist = 1e9f;
        for (auto& [key, c] : g_camps)
        {
            if (!CanBuild(c, account) || !Standing(c) || c.map != p->GetMapId())
                continue;
            float const d = Dist2D(c.x, c.y, p->GetPositionX(), p->GetPositionY());
            if (d <= RadiusOf(c) && d < bestDist)
            {
                best = &c;
                bestDist = d;
            }
        }
        return best;
    }

    // ---------------------------------------------------------------- replies

    // Each step costs one more share than the last: 50 g, 100 g, 150 g ...
    uint32 ExpandPriceOf(Camp const* c)
    {
        if (!c || !c->plot || RadiusOf(*c) + 0.5f >= g_conf.plotMaxRadius)
            return 0;
        uint32 const done = uint32((RadiusOf(*c) - g_conf.plotRadius) / g_conf.plotStep + 0.5f);
        return g_conf.expandPrice * (done + 1);
    }

    void SendState(Player* p)
    {
        uint32 const account = p->GetSession()->GetAccountId();
        uint32 const now = uint32(GameTime::GetGameTime().count());
        uint32 const ready = g_travelReady.count(account) ? g_travelReady[account] : 0;
        uint32 const wait = ready > now ? ready - now : 0;
        Camp* here = SiteAt(p);
        Camp* camp = OwnCamp(account);
        uint32 const pitchReady = g_pitchReady.count(account) ? g_pitchReady[account] : 0;
        // ST: pitched, kit price, move price (0), max props, props, here, travel wait, zone, owns kit, packed, pitch wait
        if (!camp || camp->packed)
            Send(p, Join("ST", 0, camp ? 0 : g_conf.campPrice, 0, g_conf.maxProps, camp ? uint32(camp->props.size()) : 0, 0, wait, "",
                camp ? 1 : 0, camp ? 1 : 0, pitchReady > now ? pitchReady - now : 0));
        else
            Send(p, Join("ST", 1, 0, 0, MaxPropsOf(*camp), uint32(camp->props.size()), here == camp ? 1 : 0, wait, Clean(ZoneOf(*camp), 60),
                1, 0, pitchReady > now ? pitchReady - now : 0));

        // HS: homes on, plots owned, max plots, plot price, house price, change price, plot here (id or 0), its house key, label, props, max
        uint32 houseEntry = 0;
        if (here && here->plot)
            for (Prop const& prop : here->props)
                if (prop.id == here->house)
                    houseEntry = prop.entry;
        House const* h = FindHouseByEntry(houseEntry);
        std::vector<Camp*> plots = OwnPlots(account);
        float const r = here && here->plot ? RadiusOf(*here) : 0.0f;
        Send(p, Join("HS", g_conf.homes ? 1 : 0, uint32(plots.size()), g_conf.maxPlots, g_conf.plotPrice, ExpandPriceOf(here), 0,
            here && here->plot ? here->plotId : 0, h ? h->key : "", Clean(h ? h->label : "", 80),
            here ? uint32(here->props.size()) : 0, here ? MaxPropsOf(*here) : 0, uint32(r), uint32(std::min(r + g_conf.plotStep, g_conf.plotMaxRadius)),
            uint32(g_conf.plotMaxRadius)));
        Send(p, "HLB");
        for (Camp* c : plots)
        {
            House const* ch = nullptr;
            for (Prop const& prop : c->props)
                if (prop.id == c->house)
                    ch = FindHouseByEntry(prop.entry);
            Send(p, Join("HL", c->plotId, Clean(ZoneOf(*c), 60), Clean(ch ? ch->label : "", 80), ""));
            if (auto it = g_builders.find(c->plotId); it != g_builders.end())
                for (Builder const& b : it->second)
                    Send(p, Join("HP", c->plotId, b.account, Clean(b.name, 30)));
        }
        // HL with an owner: someone else's plot this account helps build
        for (Camp* c : SharedPlots(account))
        {
            House const* ch = nullptr;
            for (Prop const& prop : c->props)
                if (prop.id == c->house)
                    ch = FindHouseByEntry(prop.entry);
            std::string owner = "someone";
            for (Builder const& b : g_builders[c->plotId])
                if (b.account == account)
                    owner = b.owner;
            Send(p, Join("HL", c->plotId, Clean(ZoneOf(*c), 60), Clean(ch ? ch->label : "", 80), Clean(owner, 30)));
        }
        Send(p, "HLE");
    }

    // What a plot costs in materials, sent once with HELLO.
    void SendHomes(Player* p)
    {
        Send(p, "HB");
        for (auto const& [entry, count] : g_conf.plotItems)
            Send(p, Join("HM", "plot", entry, count, Clean(ItemName(entry), 60)));
        Send(p, "HE");
    }

    void SendCatalogue(Player* p)
    {
        EnsureRetail();
        Send(p, "CB");
        for (PropDef const* d : g_props)
        {
            auto const box = BoxOf(d->entry);
            Send(p, Join("CT", d->key, d->label, PropPrice(d), Clean(ModelOf(d->entry), 150),
                Acore::StringFormat("{:.2f}", box.first), Acore::StringFormat("{:.2f}", box.second), "Camp", "All"));
        }
        if (g_conf.homes)
            for (House const& h : g_houses)
                Send(p, Join("CT", h.key, Clean(h.label, 80), h.price, Clean(ModelOf(h.entry), 150),
                    Acore::StringFormat("{:.2f}", h.side), Acore::StringFormat("{:.2f}", h.centre), h.category, h.style));
        Send(p, "CE");
    }

    // Props of the own camp or plot the player stands in, nearest first.
    void SendNearby(Player* p)
    {
        Send(p, "PB");
        if (Camp* site = SiteAt(p))
        {
            std::vector<std::pair<float, Prop const*>> list;
            for (Prop const& prop : site->props)
                list.emplace_back(p->GetExactDist(prop.x, prop.y, prop.z), &prop);
            std::sort(list.begin(), list.end(), [](auto const& a, auto const& b) { return a.first < b.first; });
            uint32 n = 0;
            for (auto const& [d, prop] : list)
            {
                if (++n > 25)
                    break;
                PropDef const* def = FindDefByEntry(prop->entry);
                House const* house = def ? nullptr : FindHouseByEntry(prop->entry);
                Send(p, Join("PL", prop->id, def ? def->key : house ? house->key : "?",
                    Clean(def ? def->label : house ? house->label : "Prop", 80), d));
            }
        }
        Send(p, "PE");
    }

    // ---------------------------------------------------------------- operations

    void OpCheck(Player* p)
    {
        uint32 const account = p->GetSession()->GetAccountId();
        std::string const why = SiteBlocker(p, account, false);
        Send(p, Join("CK", why.empty() ? 1 : 0, OwnCamp(account) ? 0 : g_conf.campPrice, Clean(why, 150)));
    }

    Prop MakeProp(Player* p, PropDef const* def, float extraAngle)
    {
        Prop prop;
        prop.id = g_nextPropId++;
        prop.entry = def->entry;
        float const a = p->GetOrientation() + extraAngle;
        prop.x = p->GetPositionX() + std::cos(a) * def->clearance;
        prop.y = p->GetPositionY() + std::sin(a) * def->clearance;
        float const ground = p->GetMap()->GetHeight(PHASEMASK_NORMAL, prop.x, prop.y, p->GetPositionZ() + 2.0f, true, DEFAULT_HEIGHT_SEARCH);
        prop.z = ground > INVALID_HEIGHT ? ground : p->GetPositionZ();
        prop.o = Position::NormalizeOrientation(p->GetOrientation() + float(M_PI));   // faces the player
        return prop;
    }

    void ResetPhases();

    Prop* FindProp(Camp& camp, uint32 id)
    {
        for (Prop& prop : camp.props)
            if (prop.id == id)
                return &prop;
        return nullptr;
    }

    bool Throttled(Player* p)
    {
        uint32& ready = g_propReady[p->GetSession()->GetAccountId()];
        if (ready > g_clock)
            return true;
        ready = g_clock + PROP_COOLDOWN_MS;
        return false;
    }

    // The own camp or plot the player stands in, with a message when there is none.
    Camp* SiteHere(Player* p)
    {
        if (Camp* site = SiteAt(p))
            return site;
        Err(p, "Stand inside your camp or on a plot you may build on.");
        return nullptr;
    }

    Camp* PlotHere(Player* p)
    {
        Camp* site = SiteAt(p);
        if (site && site->plot)
            return site;
        Err(p, "Stand on one of your plots or one shared with you.");
        return nullptr;
    }

    // A house goes down far enough ahead that its walls do not swallow the player.
    Prop MakeHouseProp(Player* p, House const& h)
    {
        Prop prop;
        prop.id = g_nextPropId++;
        prop.entry = h.entry;
        float const a = p->GetOrientation();
        float const ahead = h.side * 0.5f + (h.building ? 3.0f : 1.5f);
        prop.x = p->GetPositionX() + std::cos(a) * ahead;
        prop.y = p->GetPositionY() + std::sin(a) * ahead;
        float const ground = p->GetMap()->GetHeight(PHASEMASK_NORMAL, prop.x, prop.y, p->GetPositionZ() + 5.0f, true, DEFAULT_HEIGHT_SEARCH);
        prop.z = ground > INVALID_HEIGHT ? ground : p->GetPositionZ();
        prop.o = Position::NormalizeOrientation(p->GetOrientation() + float(M_PI));   // front door towards the player
        return prop;
    }

    struct Ghost
    {
        uint32 map = 0;
        std::vector<ObjectGuid> guids;
        uint32 until = 0;   // g_clock
        uint32 site = 0;    // its house steps aside meanwhile
    };
    std::unordered_map<uint32, Ghost> g_ghosts;   // account -> a house shown for a moment

    void DropGhost(uint32 account)
    {
        auto it = g_ghosts.find(account);
        if (it == g_ghosts.end())
            return;
        if (Map* map = sMapMgr->FindBaseNonInstanceMap(it->second.map))
            for (ObjectGuid g : it->second.guids)
                DeleteGo(map, g);
        uint32 const site = it->second.site;
        g_ghosts.erase(it);
        auto c = g_camps.find(site);
        if (c != g_camps.end())
            Materialise(c->second, CampMap(c->second));
    }

    // The client cannot draw a building in a model frame, so it stands on the plot for half a minute.
    void OpShow(Player* p, std::string const& key)
    {
        Camp* plot = PlotHere(p);
        if (!plot || Throttled(p))
            return;
        House const* h = FindHouse(key);
        if (!h)
            return Err(p, "Unknown building.");
        DropGhost(plot->account);
        Prop const spot = MakeHouseProp(p, *h);
        Ghost& g = g_ghosts[plot->account];
        g.map = p->GetMapId();
        g.site = plot->key;
        g.guids = SpawnAll(p->GetMap(), h->entry, 0, spot.x, spot.y, spot.z, spot.o, 1u << plot->bit);
        g.until = g_clock + 30000;
        Ok(p, h->label + " stands here for 30 seconds.");
    }

    void ExpireGhosts()
    {
        std::vector<uint32> done;
        for (auto const& [acc, g] : g_ghosts)
            if (g.until <= g_clock)
                done.push_back(acc);
        for (uint32 acc : done)
            DropGhost(acc);
    }

    // A new plot right where the player stands; the camp is not touched.
    void OpBuyPlot(Player* p)
    {
        if (!g_conf.homes)
            return Err(p, "Homes are switched off on this realm.");
        uint32 const account = p->GetSession()->GetAccountId();
        if (OwnPlots(account).size() >= g_conf.maxPlots)
            return Err(p, "You own " + std::to_string(g_conf.maxPlots) + " plots already, as many as this realm allows.");
        Camp* camp = OwnCamp(account);
        std::string const why = SiteBlocker(p, camp && !camp->packed ? camp->key : 0, true);
        if (!why.empty())
            return Err(p, why);
        if (!PayWith(p, g_conf.plotPrice, g_conf.plotItems))
            return;
        Camp plot;
        plot.plot = true;
        plot.plotId = g_nextPlotId++;
        plot.key = PLOT_KEY + plot.plotId;
        plot.account = account;
        plot.map = p->GetMapId();
        plot.x = p->GetPositionX();
        plot.y = p->GetPositionY();
        plot.z = p->GetPositionZ();
        plot.o = p->GetOrientation();
        plot.radius = g_conf.plotRadius;
        plot.bit = FreeBit(plot.map, plot.x, plot.y, 0);
        SaveCamp(plot);
        g_camps[plot.key] = plot;
        ResetPhases();
        Ok(p, "You stake out your plot. The land is yours now; build a house on it under Home.");
        SendState(p);
        SendNearby(p);
    }

    void OpRelease(Player* p, uint32 plotId)
    {
        uint32 const account = p->GetSession()->GetAccountId();
        auto it = g_camps.find(PLOT_KEY + plotId);
        if (it == g_camps.end() || it->second.account != account)
            return Err(p, "That plot is not yours.");
        DropGhost(account);
        Map* map = CampMap(it->second);
        for (Prop& prop : it->second.props)
        {
            Despawn(map, prop);
            if (IsRetail(prop.entry)) // its plot style and interior binding go with the plot
                HHHousingForgetHouse(prop.id);
        }
        g_camps.erase(it);
        CharacterDatabase.Execute("DELETE FROM hh_plot_prop WHERE plot = {}", plotId);
        CharacterDatabase.Execute("DELETE FROM hh_plot_helper WHERE plot = {}", plotId);
        g_builders.erase(plotId);
        CharacterDatabase.Execute("DELETE FROM hh_plot WHERE id = {}", plotId);
        ResetPhases();
        Ok(p, "You give up the plot. The land is free again.");
        SendState(p);
        SendNearby(p);
    }

    // A bigger plot in one step, if the land around is free.
    void OpExpand(Player* p)
    {
        Camp* plot = PlotHere(p);
        if (!plot)
            return;
        uint32 const price = ExpandPriceOf(plot);   // 0 when the realm gives it for free
        if (RadiusOf(*plot) + 0.5f >= g_conf.plotMaxRadius)
            return Err(p, "Your plot is as big as this realm allows.");
        float grown = std::min(RadiusOf(*plot) + g_conf.plotStep, g_conf.plotMaxRadius);
        // the land may be free for a part of the step: the plot grows as far as it is. Its owner's other plots and camp
        // need no gap, only their own land.
        Camp const* wall = nullptr;
        for (auto const& [key, c] : g_camps)
        {
            if (key == plot->key || !Standing(c) || c.map != plot->map)
                continue;
            float const room = Dist2D(c.x, c.y, plot->x, plot->y) - RadiusOf(c) - (c.account == plot->account ? 0.0f : g_conf.plotGap);
            if (room < grown)
            {
                grown = room;
                wall = &c;
            }
        }
        grown = std::floor(grown);
        if (wall && grown < RadiusOf(*plot) + 3.0f)
        {
            bool const own = wall->account == plot->account;
            float const dx = wall->x - plot->x, dy = wall->y - plot->y;
            static char const* const Winds[] = { "north", "north-west", "west", "south-west", "south", "south-east", "east", "north-east" };
            int const wind = int(std::lround(std::atan2(dy, dx) / (float(M_PI) / 4.0f)) + 8) % 8;
            return Err(p, std::string(own ? (wall->plot ? "Another plot of yours" : "Your camp") : (wall->plot ? "Someone's plot" : "Someone's camp"))
                + " is in the way, " + std::to_string(uint32(std::sqrt(dx * dx + dy * dy))) + " yards to the " + Winds[wind]
                + " of this plot's middle. " + (own && !wall->plot ? "Pack it up or pitch it farther away." : "There is no room to grow here."));
        }
        // a part of the step costs that part of the price
        float const part = std::min(1.0f, (grown - RadiusOf(*plot)) / std::max(1.0f, std::min(g_conf.plotStep, g_conf.plotMaxRadius - RadiusOf(*plot))));
        if (!Pay(p, uint32(float(price) * part)))
            return;
        plot->radius = grown;
        SaveCamp(*plot);
        ResetPhases();
        Ok(p, "Your plot now reaches " + std::to_string(uint32(grown)) + " yards from its middle.");
        SendState(p);
    }

    // The kit is bought once; pitching it, or pitching it somewhere else, is free.
    void OpClaim(Player* p)
    {
        uint32 const account = p->GetSession()->GetAccountId();
        Camp* existing = OwnCamp(account);
        std::string const why = SiteBlocker(p, account, false);
        if (!why.empty())
            return Err(p, why);
        uint32 const now = uint32(GameTime::GetGameTime().count());
        if (existing && g_pitchReady[account] > now)
            return Err(p, "You can pitch your camp again in " + std::to_string(g_pitchReady[account] - now) + " s.");
        if (!existing && !Pay(p, g_conf.campPrice))
            return;

        DropGhost(account);
        Camp& camp = g_camps[account];
        bool const fresh = !existing;
        Map* oldMap = !fresh && !camp.packed ? CampMap(camp) : nullptr;
        float const ox = camp.x, oy = camp.y;
        for (Prop& prop : camp.props)
            Despawn(oldMap, prop);

        camp.key = account;
        camp.account = account;
        camp.plot = false;
        camp.packed = false;
        camp.map = p->GetMapId();
        camp.x = p->GetPositionX();
        camp.y = p->GetPositionY();
        camp.z = p->GetPositionZ();
        camp.o = p->GetOrientation();
        camp.bit = FreeBit(camp.map, camp.x, camp.y, account);

        if (!fresh && !camp.props.empty())
        {
            // the layout travels along and settles onto the new ground
            for (Prop& prop : camp.props)
            {
                prop.x = camp.x + (prop.x - ox);
                prop.y = camp.y + (prop.y - oy);
                float const ground = p->GetMap()->GetHeight(PHASEMASK_NORMAL, prop.x, prop.y, camp.z + 10.0f, true, 30.0f);
                prop.z = ground > INVALID_HEIGHT ? ground : camp.z;
                SaveProp(camp, prop);
            }
        }
        else
        {
            // a camp starts with a tent and a fire to cook on
            if (PropDef const* tent = FindDef("tent"))
                camp.props.push_back(MakeProp(p, tent, 0.0f));
            if (PropDef const* fire = FindDef("cookfire") ? FindDef("cookfire") : FindDef("campfire"))
                camp.props.push_back(MakeProp(p, fire, float(M_PI) / 2.5f));
            for (Prop const& prop : camp.props)
                SaveProp(camp, prop);
        }
        g_pitchReady[account] = now + g_conf.pitchCooldown;
        SaveCamp(camp);
        Materialise(camp, p->GetMap());
        ResetPhases();
        Ok(p, fresh ? "You pitch your camp. The kit is yours now: pack it up and pitch it anywhere, free of charge."
                    : "You pitch your camp here.");
        SendState(p);
        SendNearby(p);
    }

    // Packing keeps everything for the next pitch.
    void OpAbandon(Player* p)
    {
        uint32 const account = p->GetSession()->GetAccountId();
        Camp* camp = OwnCamp(account);
        if (!camp || camp->packed)
            return Err(p, "Your camp is packed already.");
        DropGhost(account);
        Map* map = CampMap(*camp);
        for (Prop& prop : camp->props)
            Despawn(map, prop);
        camp->packed = true;
        SaveCamp(*camp);
        ResetPhases();
        Ok(p, "You pack up your camp. Everything is stowed for the next time you pitch it.");
        SendState(p);
        SendNearby(p);
    }

    void OpPlace(Player* p, std::string const& key)
    {
        Camp* site = SiteHere(p);
        if (!site || Throttled(p))
            return;
        PropDef const* def = FindDef(key);
        House const* building = def ? nullptr : FindHouse(key);
        if (!def && !building)
            return Err(p, "Unknown item.");
        if (building && building->building && !site->plot)
            return Err(p, "Buildings go on a plot, not into a camp.");
        if (MaxPropsOf(*site) && site->props.size() >= MaxPropsOf(*site))
            return Err(p, site->plot ? "Your plot is full. Expand it under Home for more room." : "Your camp is full.");
        Prop prop = def ? MakeProp(p, def, 0.0f) : MakeHouseProp(p, *building);
        if (Dist2D(prop.x, prop.y, site->x, site->y) > RadiusOf(*site))
            return Err(p, "That would stand outside. Step closer to the middle.");
        if (!Pay(p, def ? PropPrice(def) : building->price))
            return;
        DropGhost(site->account);
        SpawnProp(p->GetMap(), prop, 1u << site->bit);
        site->props.push_back(prop);
        SaveProp(*site, prop);
        if (building && building->home && !site->house)
        {
            site->house = prop.id;
            SaveCamp(*site);
        }
        Send(p, Join("SEL", prop.id));
        SendState(p);
        SendNearby(p);
    }

    // Offsets come relative to the player's facing, so "forward" means away from them.
    float OnFooting(Camp const& site, uint32 selfId, float x, float y, float z);

    void OpNudge(Player* p, std::vector<std::string> const& a)
    {
        if (a.size() < 6)
            return;
        Camp* site = SiteHere(p);
        if (!site || Throttled(p))
            return;
        Prop* prop = FindProp(*site, ToUInt(a[1]));
        if (!prop)
            return Err(p, "That piece is gone.");
        float const fwd = std::clamp(ToFloat(a[2]), -25.0f, 25.0f);
        float const right = std::clamp(ToFloat(a[3]), -25.0f, 25.0f);
        float const up = std::clamp(ToFloat(a[4]), -10.0f, 10.0f);
        float const turn = std::clamp(ToFloat(a[5]), -180.0f, 180.0f) * float(M_PI) / 180.0f;
        float const o = p->GetOrientation();
        float const nx = prop->x + std::cos(o) * fwd + std::cos(o - float(M_PI) / 2) * right;
        float const ny = prop->y + std::sin(o) * fwd + std::sin(o - float(M_PI) / 2) * right;
        if (Dist2D(nx, ny, site->x, site->y) > RadiusOf(*site))
            return Err(p, "That would stand outside.");
        float nz = prop->z + up;
        if (up == 0.0f && (fwd != 0.0f || right != 0.0f))
        {
            float const ground = p->GetMap()->GetHeight(PHASEMASK_NORMAL, nx, ny, prop->z + 3.0f, true, 10.0f);
            if (ground > INVALID_HEIGHT)
                nz = ground;
            nz = OnFooting(*site, prop->id, nx, ny, nz);
        }
        Despawn(p->GetMap(), *prop);
        prop->x = nx;
        prop->y = ny;
        prop->z = nz;
        prop->o = Position::NormalizeOrientation(prop->o + turn);
        SpawnProp(p->GetMap(), *prop, 1u << site->bit);
        SaveProp(*site, *prop);
        SendNearby(p);
    }

    void OpRemove(Player* p, uint32 id)
    {
        Camp* site = SiteHere(p);
        if (!site)
            return;
        for (auto it = site->props.begin(); it != site->props.end(); ++it)
            if (it->id == id)
            {
                Despawn(p->GetMap(), *it);
                if (IsRetail(it->entry))
                    HHHousingForgetHouse(id);
                if (IsGarrison(it->entry))
                    GForget(p->GetMap(), id);
                site->props.erase(it);
                DeleteProp(*site, id);
                if (site->plot && id == site->house)
                {
                    // another dwelling on the plot takes over the name
                    site->house = 0;
                    for (Prop const& other : site->props)
                        if (House const* h = FindHouseByEntry(other.entry); h && h->home)
                        {
                            site->house = other.id;
                            break;
                        }
                    SaveCamp(*site);
                }
                SendState(p);
                SendNearby(p);
                return;
            }
        Err(p, "That piece is gone.");
    }

    // "camp" or a plot id
    void OpTravel(Player* p, std::string const& target)
    {
        uint32 const account = p->GetSession()->GetAccountId();
        Camp* dest = nullptr;
        if (target.empty() || target == "camp")
        {
            dest = OwnCamp(account);
            if (!dest || dest->packed)
                return Err(p, "Your camp is packed. Pitch it somewhere first.");
        }
        else
        {
            auto it = g_camps.find(PLOT_KEY + ToUInt(target));
            if (it == g_camps.end() || !CanBuild(it->second, account))
                return Err(p, "That plot is not yours, and nobody shared it with you.");
            dest = &it->second;
        }
        std::string const why = TravelBlocker(p);
        if (!why.empty())
            return Err(p, why);
        uint32 const now = uint32(GameTime::GetGameTime().count());
        if (g_travelReady[account] > now)
            return Err(p, "You can travel home again in " + std::to_string((g_travelReady[account] - now + 59) / 60) + " min.");
        g_travelReady[account] = now + (dest->plot ? g_conf.houseTravelCooldown : g_conf.travelCooldown);
        p->TeleportTo(dest->map, dest->x, dest->y, dest->z + 0.5f, dest->o);
    }

    // The owner lets another account build on a plot, named by any of its characters.
    void OpShare(Player* p, uint32 plotId, std::string name)
    {
        uint32 const account = p->GetSession()->GetAccountId();
        auto it = g_camps.find(PLOT_KEY + plotId);
        if (it == g_camps.end() || it->second.account != account)
            return Err(p, "That plot is not yours.");
        if (!g_conf.maxBuilders)
            return Err(p, "Sharing plots is switched off on this realm.");
        if (Throttled(p))
            return;
        if (!normalizePlayerName(name))
            return Err(p, "Type the name of a character.");
        uint32 const other = sCharacterCache->GetCharacterAccountIdByName(name);
        if (!other)
            return Err(p, "There is no character called " + name + ".");
        if (other == account)
            return Err(p, name + " is on your own account and may build there already.");
        std::vector<Builder>& list = g_builders[plotId];
        for (Builder const& b : list)
            if (b.account == other)
                return Err(p, b.name + " may build there already (that account).");
        if (list.size() >= g_conf.maxBuilders)
            return Err(p, "This plot has " + std::to_string(g_conf.maxBuilders) + " builders already, as many as this realm allows.");
        list.push_back({ other, name, p->GetName() });
        CharacterDatabase.Execute("REPLACE INTO hh_plot_helper (plot, account, name, owner_name) VALUES ({}, {}, '{}', '{}')",
            plotId, other, name, p->GetName());
        Ok(p, name + " may now build on this plot, and travel there.");
        SendState(p);
        if (Player* friendly = ObjectAccessor::FindPlayerByName(name))
        {
            Ok(friendly, p->GetName() + " shares a plot with you. You find it under Home.");
            SendState(friendly);
        }
    }

    // The owner takes the right back, or a builder gives it up.
    void OpUnshare(Player* p, uint32 plotId, uint32 who)
    {
        uint32 const account = p->GetSession()->GetAccountId();
        auto site = g_camps.find(PLOT_KEY + plotId);
        auto it = g_builders.find(plotId);
        if (site == g_camps.end() || it == g_builders.end())
            return Err(p, "Nobody else builds there.");
        bool const owner = site->second.account == account;
        if (!owner)
            who = account;
        auto b = std::find_if(it->second.begin(), it->second.end(), [who](Builder const& x) { return x.account == who; });
        if (b == it->second.end())
            return Err(p, "Nobody else builds there.");
        std::string const name = b->name;
        it->second.erase(b);
        if (it->second.empty())
            g_builders.erase(it);
        CharacterDatabase.Execute("DELETE FROM hh_plot_helper WHERE plot = {} AND account = {}", plotId, who);
        Ok(p, owner ? name + " no longer builds on this plot." : "You no longer build on that plot.");
        SendState(p);
        SendNearby(p);
    }

    // Whether the owner shares one of their plots with this account (the house's builders are the plots' builders).
    bool SharesWith(uint32 owner, uint32 account)
    {
        // world thread only, like every other reader of g_camps
        for (auto const& [key, c] : g_camps)
            if (c.plot && c.account == owner && IsBuilder(c, account))
                return true;
        return false;
    }

    // The plot window changed a retail house: its pieces go up again.
    void RespawnRetail(uint32 propId)
    {
        for (auto& [key, c] : g_camps)
            for (Prop& prop : c.props)
                if (prop.id == propId && IsRetail(prop.entry))
                {
                    if (Map* map = CampMap(c); map && !c.packed)
                        SpawnProp(map, prop, 1u << c.bit);
                    return;
                }
    }

    // Esteria's plot window for the retail house the player picked under Arrange (builders too).
    void OpStyle(Player* p, uint32 id)
    {
        Camp* site = SiteHere(p);
        if (!site || Throttled(p))
            return;
        Prop* prop = id ? FindProp(*site, id) : nullptr;
        if (!id) // the retail house nearest the player
            for (Prop& other : site->props)
                if (IsRetail(other.entry) && (!prop || Dist2D(other.x, other.y, p->GetPositionX(), p->GetPositionY())
                    < Dist2D(prop->x, prop->y, p->GetPositionX(), p->GetPositionY())))
                    prop = &other;
        if (!prop || !IsRetail(prop->entry))
            return Err(p, "There is no retail house here. Place one from the Retail Houses category first.");
        std::string const error = HHHousingOpenPlot(p, prop->id, site->account, prop->entry & ~RETAIL_MARK, site->map, prop->x, prop->y,
            prop->z, prop->o);
        if (!error.empty())
            Err(p, error);
    }

    // The plot whose retail house this door belongs to: its owner's account.
    uint32 DoorOwner(GameObject const* door)
    {
        for (auto const& [key, c] : g_camps)
        {
            if (!c.plot || c.map != door->GetMapId())
                continue;
            for (Prop const& prop : c.props)
                if (IsRetail(prop.entry) && (prop.live == door->GetGUID()
                    || std::find(prop.extra.begin(), prop.extra.end(), door->GetGUID()) != prop.extra.end()))
                    return c.account;
        }
        return 0;
    }

    // The retail house prop whose door this is, so an account with several houses enters the one on this plot.
    uint32 DoorProp(GameObject const* door)
    {
        for (auto const& [key, c] : g_camps)
        {
            if (!c.plot || c.map != door->GetMapId())
                continue;
            for (Prop const& prop : c.props)
                if (IsRetail(prop.entry) && (prop.live == door->GetGUID()
                    || std::find(prop.extra.begin(), prop.extra.end(), door->GetGUID()) != prop.extra.end()))
                    return prop.id;
        }
        return 0;
    }

    // The retail house of the plot under the player's feet: its owner's, entered by the owner and the plot's builders.
    void OpHouse(Player* p)
    {
        Camp* c = PlotHere(p);
        if (!c)
            return;
        if (Throttled(p))
            return;
        uint32 const account = p->GetSession()->GetAccountId();
        std::string const error = HHHousingEnter(p, c->account, c->account != account && IsBuilder(*c, account), c->house);
        if (!error.empty())
            Err(p, error);
    }

    std::string SitePrecheck(Player* p, Camp*& site);

    std::string Minutes(uint32 seconds)
    {
        uint32 const m = (seconds + 59) / 60;
        return m >= 60 ? std::to_string(m / 60) + " h " + std::to_string(m % 60) + " min" : std::to_string(m) + " min";
    }

    // /hh building, /hh upgrade, /hh collect: the garrison building nearest to the player on their own plot
    // GS~count~(prop~name~level~seconds left~seconds in all~next level's price, 0 = none)* for the plot the player stands on
    void OpGarrisonList(Player* p)
    {
        Camp* site = g_conf.enable ? SiteAt(p) : nullptr;
        std::ostringstream ss;
        uint32 n = 0;
        uint32 const now = Now();
        if (site)
            for (Prop const& prop : site->props)
                if (GBuilding const* b = GOf(prop.entry); b && n < 12)
                {
                    uint32 const level = std::min<uint32>(GLevel(prop.entry), 3), style = GStyle(prop.entry);
                    bool const ready = GReady(prop.id);
                    uint32 const next = ready && level < 3 && b->go[style][level + 1] ? b->price[level + 1] : 0;
                    ss << "~" << prop.id << "~" << Clean(b->name, 40) << "~" << level << "~" << (ready ? 0 : g_gReady[prop.id] - now)
                       << "~" << b->minutes[level] * MINUTE << "~" << next;
                    ++n;
                }
        Send(p, "GS~" + std::to_string(n) + ss.str());
    }

    void OpGarrison(Player* p, std::string const& op, uint32 propId = 0)
    {
        if (op == "GLIST")
            return OpGarrisonList(p);
        Camp* site = nullptr;
        if (std::string const why = SitePrecheck(p, site); !why.empty())
            return Err(p, why);
        Prop* best = nullptr;
        float bestDist = 60.0f;
        for (Prop& prop : site->props)
            if (IsGarrison(prop.entry) && (!propId || prop.id == propId))
                if (float const d = propId ? 0.0f : p->GetDistance2d(prop.x, prop.y); d < bestDist)
                {
                    best = &prop;
                    bestDist = d;
                }
        GBuilding const* b = best ? GOf(best->entry) : nullptr;
        if (!b)
            return Err(p, "No garrison building nearby.");
        uint32 const style = GStyle(best->entry), level = GLevel(best->entry), now = Now();
        uint32 const next = level < 3 && b->go[style][level + 1] ? level + 1 : 0;
        bool const ready = GReady(best->id);
        if (op == "GINFO")
        {
            std::string text = b->name + ", level " + std::to_string(level) + ": ";
            if (!ready)
                text += "under construction, ready in " + Minutes(g_gReady[best->id] - now) + ".";
            else if (next)
                text += "level " + std::to_string(next) + " costs " + Money(b->price[next]) + " and takes " + Minutes(b->minutes[next] * MINUTE) + " (/hh upgrade).";
            else
                text += "fully built.";
            return Ok(p, text);
        }
        if (op == "GUP")
        {
            if (!ready)
                return Err(p, b->name + " is still being built: " + Minutes(g_gReady[best->id] - now) + " to go.");
            if (!next)
                return Err(p, b->name + " is already at its highest level.");
            if (!p->HasEnoughMoney(b->price[next]))
                return Err(p, "You need " + Money(b->price[next]) + ".");
            p->ModifyMoney(-int32(b->price[next]));
            best->entry = GEntry(b->id, style, next);
            g_gReady[best->id] = now + b->minutes[next] * MINUTE;
            SaveG(best->id);
            SaveProp(*site, *best);
            SpawnProp(p->GetMap(), *best, 1u << site->bit);
            OpGarrisonList(p);
            return Ok(p, b->name + ": building level " + std::to_string(next) + ", ready in " + Minutes(b->minutes[next] * MINUTE) + ".");
        }
        // GCOLLECT: without the profession the mine or garden still yields a small crate once a day
        if (b->func != GF_ORE && b->func != GF_HERB)
            return Err(p, b->name + " has nothing to collect.");
        if (!ready)
            return Err(p, b->name + " is still being built.");
        uint32 const skill = p->GetSkillValue(b->func == GF_ORE ? SKILL_MINING : SKILL_HERBALISM);
        if (skill)
            return Err(p, "With your profession you gather here yourself: the deposits come up once a day.");
        uint32 const day = now / DAY;
        if (g_gNodeDay[best->id] == day + 1000000)
            return Err(p, "Collected already today.");
        uint32 const item = b->func == GF_ORE ? 2770 : 2447, count = 2 + level * 2;   // Copper Ore, Peacebloom
        if (!p->AddItem(item, count))
            return Err(p, "Your bags are full.");
        g_gNodeDay[best->id] = day + 1000000;   // collected (the offset keeps it apart from a day the nodes came up)
        SaveG(best->id);
        Ok(p, "You collect the day's yield.");
    }

    void Dispatch(Player* p, std::string const& payload)
    {
        std::vector<std::string> a = Split(payload);
        if (a.size() < 2)
            return;
        a.erase(a.begin());   // the "Q"
        std::string const& op = a[0];
        if (op == "HELLO")
        {
            Send(p, Join("HI", g_conf.enable ? 1 : 0, 2));
            SendCatalogue(p);
            SendHomes(p);
            SendState(p);
            SendNearby(p);
            return;
        }
        if (!g_conf.enable)
            return Err(p, "Hearth & Home is switched off on this realm.");
        if (op == "STATE")   { SendState(p); SendNearby(p); return; }
        if (op == "CHECK")   return OpCheck(p);
        if (op == "CLAIM")   return OpClaim(p);
        if (op == "ABANDON" || op == "PACK") return OpAbandon(p);
        if (op == "TRAVEL")  return OpTravel(p, a.size() > 1 ? a[1] : "camp");
        if (op == "NEAR")    return SendNearby(p);
        if (op == "PLACE" && a.size() > 1) return OpPlace(p, a[1]);
        if (op == "NUDGE")   return OpNudge(p, a);
        if (op == "REMOVE" && a.size() > 1) return OpRemove(p, ToUInt(a[1]));
        if (op == "UPGRADE" || op == "BUYPLOT") return OpBuyPlot(p);
        if (op == "RELEASE" && a.size() > 1) return OpRelease(p, ToUInt(a[1]));
        if (op == "EXPAND")  return OpExpand(p);
        if (op == "SHOW" && a.size() > 1) return OpShow(p, a[1]);
        if (op == "SHARE" && a.size() > 2) return OpShare(p, ToUInt(a[1]), a[2]);
        if (op == "HOUSE") return OpHouse(p);
        if (op == "STYLE" && a.size() > 1) return OpStyle(p, ToUInt(a[1]));
        if (op == "UNSHARE" && a.size() > 2) return OpUnshare(p, ToUInt(a[1]), ToUInt(a[2]));
        if (op == "GINFO" || op == "GUP" || op == "GCOLLECT" || op == "GLIST") return OpGarrison(p, op, a.size() > 1 ? ToUInt(a[1]) : 0);
        Err(p, "Unknown request.");
    }

    // ---------------------------------------------------------------- proximity

    bool InCapital(Player* p)
    {
        AreaTableEntry const* zone = sAreaTableStore.LookupEntry(p->GetZoneId());
        return zone && (zone->flags & AREA_FLAG_CAPITAL);
    }

    void DropCamp(Player* p, PlayerState& st)
    {
        if (st.rests)
        {
            st.rests = false;
            if (!InCapital(p))
                p->RemoveRestFlag(REST_FLAG_IN_CITY);
        }
        st.campAccount = 0;
        if (st.ownsPhase)
        {
            st.ownsPhase = false;
            if (p->IsGameMaster())
                return;
            uint32 mask = p->GetPhaseMask();
            uint32 clean = mask;
            for (uint32 bit = g_conf.bitMin; bit <= g_conf.bitMax; ++bit)
                clean &= ~(1u << bit);
            if (clean != mask)
                p->SetPhaseMask(clean, true);
        }
    }

    void UpdatePlayer(Player* p, PlayerState& st)
    {
        uint32 const mapId = p->GetMapId();
        float const px = p->GetPositionX(), py = p->GetPositionY();
        // A grid unload takes our objects away while the site is still in view. Put them back every tick, also for
        // GMs and quest-phased characters, whose phase mask this function must not change.
        for (auto& [key, c] : g_camps)
            if (Standing(c) && c.map == mapId && Dist2D(c.x, c.y, px, py) <= ViewOf(c))
                Materialise(c, p->GetMap());

        // GM vision owns the mask; never overwrite it. Quest phasing may use other bits, so only the camp/plot
        // bits are cleared here and ORed back below.
        if (p->IsGameMaster())
        {
            st.campAccount = 0;
            st.ownsPhase = false;
            return;
        }

        uint32 want = p->GetPhaseMask();
        for (uint32 bit = g_conf.bitMin; bit <= g_conf.bitMax; ++bit)
            want &= ~(1u << bit);
        Camp* nearest = nullptr;
        float best = 1e9f;
        bool byFire = false;
        for (auto& [key, c] : g_camps)
        {
            if (!Standing(c) || c.map != mapId)
                continue;
            float const d = Dist2D(c.x, c.y, px, py);
            if (d > ViewOf(c))
                continue;
            want |= 1u << c.bit;
            if (d <= best)
            {
                best = d;
                nearest = &c;
            }
            // a plot rests you anywhere on it, like an inn
            if (g_conf.rest && c.plot && d <= RadiusOf(c))
                byFire = true;
            if (g_conf.rest && !byFire)
                for (Prop const& prop : c.props)
                    if (PropDef const* def = FindDefByEntry(prop.entry))
                        if (def->fire && Dist2D(prop.x, prop.y, px, py) <= g_conf.restDist)
                        {
                            byFire = true;
                            break;
                        }
        }

        if (!nearest)
            return DropCamp(p, st);

        if (p->GetPhaseMask() != want)
            p->SetPhaseMask(want, true);
        st.ownsPhase = true;
        st.campAccount = nearest->account;

        // a fire in your own or a friend's camp rests you like an inn
        if (byFire && !p->IsInCombat())
        {
            if (!p->HasRestFlag(REST_FLAG_IN_CITY))
                p->SetRestFlag(REST_FLAG_IN_CITY);
            st.rests = true;
        }
        else if (st.rests)
        {
            st.rests = false;
            if (!InCapital(p))
                p->RemoveRestFlag(REST_FLAG_IN_CITY);
        }
    }

    // After a site appears, moves or goes: everyone re-evaluates on the next tick.
    void ResetPhases()
    {
        std::lock_guard<std::mutex> lock(g_lock);
        for (auto& [guid, st] : g_state)
            if (Player* p = ObjectAccessor::FindPlayer(guid))
                if (st.ownsPhase && p->GetPhaseMask() != PHASEMASK_NORMAL)
                    p->SetPhaseMask(PHASEMASK_NORMAL, true);
        for (auto& [guid, st] : g_state)
        {
            st.ownsPhase = false;
            st.timer = 0;
        }
    }

    void Tick()
    {
        std::lock_guard<std::mutex> lock(g_lock);
        for (auto const& [id, session] : sWorldSessionMgr->GetAllSessions())
        {
            if (!session || session->IsBot())
                continue;
            Player* p = session->GetPlayer();
            if (!p || !p->IsInWorld() || p->IsBeingTeleported())
                continue;
            PlayerState& st = g_state[p->GetGUID()];
            if (st.timer > TICK_MS)
            {
                st.timer -= TICK_MS;
                continue;
            }
            st.timer = 0;
            UpdatePlayer(p, st);
        }
    }

    // ---------------------------------------------------------------- loading

    void LoadConfig()
    {
        g_conf.enable = sConfigMgr->GetOption<bool>("HearthAndHome.Enable", true);
        g_conf.campPrice = sConfigMgr->GetOption<uint32>("HearthAndHome.Camp.Price", 150000);
        g_conf.movePrice = sConfigMgr->GetOption<uint32>("HearthAndHome.Camp.MovePrice", 10000);
        g_conf.propRate = sConfigMgr->GetOption<uint32>("HearthAndHome.Camp.PropPriceRate", 100);
        g_conf.viewDist = std::clamp(sConfigMgr->GetOption<float>("HearthAndHome.Camp.ViewDistance", 40.0f), 20.0f, 250.0f);
        g_conf.radius = std::clamp(sConfigMgr->GetOption<float>("HearthAndHome.Camp.Radius", 30.0f), 5.0f, 60.0f);
        g_conf.viewDist = std::max(g_conf.viewDist, g_conf.radius + 5.0f);
        g_conf.maxProps = sConfigMgr->GetOption<uint32>("HearthAndHome.Camp.MaxProps", 60);
        g_conf.minDist = sConfigMgr->GetOption<float>("HearthAndHome.Camp.MinDistance", 60.0f);
        g_conf.npcDist = sConfigMgr->GetOption<float>("HearthAndHome.Camp.ServiceNpcDistance", 40.0f);
        g_conf.rest = sConfigMgr->GetOption<bool>("HearthAndHome.Camp.Rest", true);
        g_conf.restDist = sConfigMgr->GetOption<float>("HearthAndHome.Camp.RestDistance", 10.0f);
        g_conf.travelCooldown = sConfigMgr->GetOption<uint32>("HearthAndHome.Camp.TravelCooldown", 1800);
        g_conf.bitMin = uint8(std::clamp<uint32>(sConfigMgr->GetOption<uint32>("HearthAndHome.PhaseBitFirst", 20), 1, 31));
        g_conf.bitMax = uint8(std::clamp<uint32>(sConfigMgr->GetOption<uint32>("HearthAndHome.PhaseBitLast", 31), g_conf.bitMin, 31));
        g_conf.homes = sConfigMgr->GetOption<bool>("HearthAndHome.Home.Enable", true);
        g_conf.plotPrice = sConfigMgr->GetOption<uint32>("HearthAndHome.Plot.Price", 1000000);
        g_conf.plotRadius = std::clamp(sConfigMgr->GetOption<float>("HearthAndHome.Plot.Radius", 45.0f), 20.0f, 80.0f);
        g_conf.plotView = std::clamp(sConfigMgr->GetOption<float>("HearthAndHome.Plot.ViewDistance", 120.0f), g_conf.plotRadius + 5.0f, 250.0f);
        g_conf.plotMinDist = sConfigMgr->GetOption<float>("HearthAndHome.Plot.MinDistance", 100.0f);
        g_conf.plotMaxSpread = sConfigMgr->GetOption<float>("HearthAndHome.Plot.MaxHeightSpread", 8.0f);
        g_conf.plotMaxProps = sConfigMgr->GetOption<uint32>("HearthAndHome.Plot.MaxProps", 120);
        g_conf.houseTravelCooldown = sConfigMgr->GetOption<uint32>("HearthAndHome.House.TravelCooldown", 600);
        // 0 = as far as the land is free (kept under 1000 yards so phases stay apart)
        float const maxR = sConfigMgr->GetOption<float>("HearthAndHome.Plot.MaxRadius", 0.0f);
        g_conf.plotMaxRadius = maxR <= 0.0f ? 1000.0f : std::clamp(maxR, g_conf.plotRadius, 1000.0f);
        g_conf.plotStep = std::clamp(sConfigMgr->GetOption<float>("HearthAndHome.Plot.ExpandStep", 15.0f), 5.0f, 100.0f);
        g_conf.plotGap = std::max(0.0f, sConfigMgr->GetOption<float>("HearthAndHome.Plot.Gap", 20.0f));
        g_conf.expandPrice = sConfigMgr->GetOption<uint32>("HearthAndHome.Plot.ExpandPrice", 500000);
        g_conf.plotMaxPropsCap = sConfigMgr->GetOption<uint32>("HearthAndHome.Plot.MaxPropsCap", 0);
        if (!g_conf.plotMaxPropsCap)
            g_conf.plotMaxPropsCap = 100000;
        g_conf.structurePerYard = sConfigMgr->GetOption<uint32>("HearthAndHome.Building.PricePerYard", 20000);
        g_conf.decorPerYard = sConfigMgr->GetOption<uint32>("HearthAndHome.Decor.PricePerYard", 2000);
        g_conf.maxPlots = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("HearthAndHome.Plot.MaxPerAccount", 3), 1, 50);
        g_conf.maxBuilders = std::min<uint32>(sConfigMgr->GetOption<uint32>("HearthAndHome.Plot.MaxBuilders", 10), 50);
        g_conf.retailPrice = sConfigMgr->GetOption<uint32>("HearthAndHome.Retail.Price", 500000);
        g_conf.pitchCooldown = sConfigMgr->GetOption<uint32>("HearthAndHome.Camp.PitchCooldown", 60);
        g_plotItemsText = sConfigMgr->GetOption<std::string>("HearthAndHome.Plot.Materials", "");
        g_houseItemsText = sConfigMgr->GetOption<std::string>("HearthAndHome.House.Materials", "");
    }

    // 0.2 kept a plot inside the camp (hh_home). Such a camp becomes a plot of its own; every camp owner gets the kit.
    void Migrate()
    {
        QueryResult has = CharacterDatabase.Query("SELECT COUNT(*) FROM information_schema.tables WHERE table_schema = DATABASE() AND table_name = 'hh_home'");
        if (!has || has->Fetch()[0].Get<uint64>() == 0)
            return;
        uint32 nextId = 1;
        if (QueryResult r = CharacterDatabase.Query("SELECT COALESCE(MAX(id), 0) FROM hh_plot"))
            nextId = r->Fetch()[0].Get<uint32>() + 1;
        uint32 moved = 0;
        if (QueryResult r = CharacterDatabase.Query("SELECT h.account, h.house_prop FROM hh_home h JOIN hh_camp c ON c.account = h.account WHERE h.tier >= 1"))
            do
            {
                Field* f = r->Fetch();
                uint32 const account = f[0].Get<uint32>(), id = nextId++;
                CharacterDatabase.DirectExecute("INSERT INTO hh_plot (id, account, map, x, y, z, o, phase_bit, house_prop) "
                    "SELECT {}, account, map, x, y, z, o, phase_bit, {} FROM hh_camp WHERE account = {}", id, f[1].Get<uint32>(), account);
                CharacterDatabase.DirectExecute("INSERT INTO hh_plot_prop (id, plot, entry, x, y, z, o) "
                    "SELECT id, {}, entry, x, y, z, o FROM hh_camp_prop WHERE account = {}", id, account);
                CharacterDatabase.DirectExecute("DELETE FROM hh_camp_prop WHERE account = {}", account);
                CharacterDatabase.DirectExecute("DELETE FROM hh_camp WHERE account = {}", account);
                CharacterDatabase.DirectExecute("REPLACE INTO hh_kit (account, packed) VALUES ({}, 1)", account);
                ++moved;
            } while (r->NextRow());
        CharacterDatabase.DirectExecute("INSERT IGNORE INTO hh_kit (account, packed) SELECT account, 0 FROM hh_camp");
        CharacterDatabase.DirectExecute("RENAME TABLE hh_home TO hh_home_old");
        LOG_INFO("module", "Hearth & Home: {} plot(s) of version 0.2 moved into their own homes", moved);
    }

    void LoadCamps()
    {
        CharacterDatabase.DirectExecute(
            "CREATE TABLE IF NOT EXISTS hh_camp (account INT UNSIGNED NOT NULL PRIMARY KEY, map SMALLINT UNSIGNED NOT NULL, "
            "x FLOAT NOT NULL, y FLOAT NOT NULL, z FLOAT NOT NULL, o FLOAT NOT NULL, phase_bit TINYINT UNSIGNED NOT NULL) "
            "ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='Hearth & Home camps, one per account'");
        CharacterDatabase.DirectExecute(
            "CREATE TABLE IF NOT EXISTS hh_camp_prop (id INT UNSIGNED NOT NULL PRIMARY KEY, account INT UNSIGNED NOT NULL, "
            "entry INT UNSIGNED NOT NULL, x FLOAT NOT NULL, y FLOAT NOT NULL, z FLOAT NOT NULL, o FLOAT NOT NULL, KEY account (account)) "
            "ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='Hearth & Home camp props'");
        CharacterDatabase.DirectExecute(
            "CREATE TABLE IF NOT EXISTS hh_kit (account INT UNSIGNED NOT NULL PRIMARY KEY, packed TINYINT UNSIGNED NOT NULL DEFAULT 0) "
            "ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='Hearth & Home: who owns a camp kit and whether it is packed'");
        CharacterDatabase.DirectExecute(
            "CREATE TABLE IF NOT EXISTS hh_plot (id INT UNSIGNED NOT NULL PRIMARY KEY, account INT UNSIGNED NOT NULL, map SMALLINT UNSIGNED NOT NULL, "
            "x FLOAT NOT NULL, y FLOAT NOT NULL, z FLOAT NOT NULL, o FLOAT NOT NULL, phase_bit TINYINT UNSIGNED NOT NULL, "
            "house_prop INT UNSIGNED NOT NULL DEFAULT 0, KEY account (account)) "
            "ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='Hearth & Home plots, several per account'");
        CharacterDatabase.DirectExecute(
            "CREATE TABLE IF NOT EXISTS hh_plot_prop (id INT UNSIGNED NOT NULL PRIMARY KEY, plot INT UNSIGNED NOT NULL, "
            "entry INT UNSIGNED NOT NULL, x FLOAT NOT NULL, y FLOAT NOT NULL, z FLOAT NOT NULL, o FLOAT NOT NULL, KEY plot (plot)) "
            "ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='Hearth & Home plot props'");
        CharacterDatabase.DirectExecute(
            "CREATE TABLE IF NOT EXISTS hh_plot_helper (plot INT UNSIGNED NOT NULL, account INT UNSIGNED NOT NULL, "
            "name VARCHAR(12) NOT NULL DEFAULT '', owner_name VARCHAR(12) NOT NULL DEFAULT '', PRIMARY KEY (plot, account), KEY account (account)) "
            "ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='Hearth & Home: who else may build on a plot'");
        Migrate();
        if (QueryResult r = CharacterDatabase.Query("SELECT COUNT(*) FROM information_schema.columns WHERE table_schema = DATABASE() AND table_name = 'hh_plot' AND column_name = 'radius'"))
            if (r->Fetch()[0].Get<uint64>() == 0)
                CharacterDatabase.DirectExecute("ALTER TABLE hh_plot ADD COLUMN radius FLOAT NOT NULL DEFAULT 0");

        g_camps.clear();
        std::unordered_map<uint32, bool> kits;
        if (QueryResult r = CharacterDatabase.Query("SELECT account, packed FROM hh_kit"))
            do
            {
                Field* f = r->Fetch();
                kits[f[0].Get<uint32>()] = f[1].Get<uint8>() != 0;
            } while (r->NextRow());
        if (QueryResult r = CharacterDatabase.Query("SELECT account, map, x, y, z, o, phase_bit FROM hh_camp"))
            do
            {
                Field* f = r->Fetch();
                uint32 const account = f[0].Get<uint32>();
                Camp& c = g_camps[account];
                c.key = c.account = account;
                c.map = f[1].Get<uint32>();
                c.x = f[2].Get<float>();
                c.y = f[3].Get<float>();
                c.z = f[4].Get<float>();
                c.o = f[5].Get<float>();
                c.bit = f[6].Get<uint8>();
                c.packed = kits.count(account) && kits[account];
            } while (r->NextRow());
        // a kit without a camp row: bought, packed, nothing built yet
        for (auto const& [account, packed] : kits)
            if (!g_camps.count(account))
            {
                Camp& c = g_camps[account];
                c.key = c.account = account;
                c.packed = true;
            }
        if (QueryResult r = CharacterDatabase.Query("SELECT id, account, map, x, y, z, o, phase_bit, house_prop, radius FROM hh_plot"))
            do
            {
                Field* f = r->Fetch();
                Camp c;
                c.plot = true;
                c.plotId = f[0].Get<uint32>();
                c.key = PLOT_KEY + c.plotId;
                c.account = f[1].Get<uint32>();
                c.map = f[2].Get<uint32>();
                c.x = f[3].Get<float>();
                c.y = f[4].Get<float>();
                c.z = f[5].Get<float>();
                c.o = f[6].Get<float>();
                c.bit = f[7].Get<uint8>();
                c.house = f[8].Get<uint32>();
                c.radius = f[9].Get<float>();
                g_nextPlotId = std::max(g_nextPlotId, c.plotId + 1);
                g_camps[c.key] = c;
            } while (r->NextRow());

        g_builders.clear();
        if (QueryResult r = CharacterDatabase.Query("SELECT plot, account, name, owner_name FROM hh_plot_helper"))
            do
            {
                Field* f = r->Fetch();
                uint32 const plotId = f[0].Get<uint32>();
                if (g_camps.count(PLOT_KEY + plotId))
                    g_builders[plotId].push_back({ f[1].Get<uint32>(), f[2].Get<std::string>(), f[3].Get<std::string>() });
            } while (r->NextRow());

        uint32 count = 0;
        auto readProp = [](Field* f) {
            Prop prop;
            prop.id = f[0].Get<uint32>();
            prop.entry = f[2].Get<uint32>();
            prop.x = f[3].Get<float>();
            prop.y = f[4].Get<float>();
            prop.z = f[5].Get<float>();
            prop.o = f[6].Get<float>();
            g_nextPropId = std::max(g_nextPropId, prop.id + 1);
            return prop;
        };
        if (QueryResult r = CharacterDatabase.Query("SELECT id, account, entry, x, y, z, o FROM hh_camp_prop ORDER BY id"))
            do
            {
                Field* f = r->Fetch();
                auto it = g_camps.find(f[1].Get<uint32>());
                if (it != g_camps.end())
                {
                    it->second.props.push_back(readProp(f));
                    ++count;
                }
            } while (r->NextRow());
        if (QueryResult r = CharacterDatabase.Query("SELECT id, plot, entry, x, y, z, o FROM hh_plot_prop ORDER BY id"))
            do
            {
                Field* f = r->Fetch();
                auto it = g_camps.find(PLOT_KEY + f[1].Get<uint32>());
                if (it != g_camps.end())
                {
                    it->second.props.push_back(readProp(f));
                    ++count;
                }
            } while (r->NextRow());

        // a bit outside the configured range (conf changed) is reassigned
        for (auto& [key, c] : g_camps)
            if (Standing(c) && (c.bit < g_conf.bitMin || c.bit > g_conf.bitMax))
            {
                c.bit = FreeBit(c.map, c.x, c.y, key);
                SaveCamp(c);
            }
        LOG_INFO("module", "Hearth & Home: {} camps and plots with {} props loaded", g_camps.size(), count);
    }

    // ---------------------------------------------------------------- the housing editor outdoors (HearthAndHomeSites.h)

    std::string SitePrecheck(Player* p, Camp*& site)
    {
        site = g_conf.enable ? SiteAt(p) : nullptr;
        if (!site)
            return "Stand inside your camp or on a plot you may build on.";
        return Throttled(p) ? "Too fast; slow down." : "";
    }

    bool Inside(Camp const& site, float x, float y, float z, Player* p)
    {
        return std::isfinite(x) && std::isfinite(y) && std::isfinite(z) && Dist2D(x, y, site.x, site.y) <= RadiusOf(site)
            && std::fabs(z - p->GetPositionZ()) < 60.0f;
    }

    // Retail housing platforms (HouseDecor 2099-2118): collision box from their M2, origin-relative.
    struct Footing { float x0, y0, x1, y1, top; };
    Footing const* FootingOf(uint32 entry)
    {
        // no "small": <rpcndr.h> defines it as char on Windows
        static Footing const beamFoot { -0.5f, -2.6f, 0.5f, 2.6f, 1.0f }, largeFoot { -2.5f, -2.5f, 2.5f, 2.5f, 0.8f },
            smallFoot { -2.0f, -2.0f, 2.0f, 2.0f, 0.8f }, quarterFoot { -5.0f, -5.0f, 0.0f, 0.0f, 0.8f };
        if (entry < 9501184 || entry > 9501203)
            return nullptr;
        // per city in FileDataID order: Stormwind beam round large small angled, then Silvermoon, Bel'ameth, Orgrimmar
        static Footing const* const stormwind[] = { &beamFoot, &quarterFoot, &largeFoot, &smallFoot, &quarterFoot };
        static Footing const* const other[] = { &beamFoot, &largeFoot, &smallFoot, &quarterFoot, &quarterFoot };
        uint32 const i = entry - 9501184, city = i / 5;
        return (city == 0 || city == 3 ? stormwind : other)[i % 5];
    }

    // Anything set down on a platform stands on its top, so a house or garrison building rises with its foundation.
    float OnFooting(Camp const& site, uint32 selfId, float x, float y, float z)
    {
        float best = z;
        for (Prop const& f : site.props)
        {
            Footing const* ft = f.id == selfId ? nullptr : FootingOf(f.entry);
            if (!ft)
                continue;
            float const dx = x - f.x, dy = y - f.y, c = std::cos(f.o), s = std::sin(f.o);
            float const lx = dx * c + dy * s, ly = -dx * s + dy * c;
            float const top = f.z + ft->top;
            if (lx >= ft->x0 - 0.1f && lx <= ft->x1 + 0.1f && ly >= ft->y0 - 0.1f && ly <= ft->y1 + 0.1f
                && top > z - 0.3f && top < z + 3.0f && top > best)
                best = top;
        }
        return best;
    }

    std::string SitePlace(Player* p, uint32 entry, uint32 price, float x, float y, float z, float o, uint32& id)
    {
        Camp* site = nullptr;
        if (std::string const why = SitePrecheck(p, site); !why.empty())
            return why;
        PropDef const* def = FindDefByEntry(entry);
        House const* building = def ? nullptr : FindHouseByEntry(entry);
        if (building && building->building && !site->plot)
            return "Buildings go on a plot, not into a camp.";
        GBuilding const* gb = def || building ? nullptr : GOf(entry);
        if (IsGarrison(entry))
        {
            if (!gb || GLevel(entry) != 1 || !gb->go[GStyle(entry)][1])
                return "Unknown building.";
            if (!site->plot)
                return "Buildings go on a plot, not into a camp.";
            for (Prop const& other : site->props)
                if (IsGarrison(other.entry) && GType(other.entry) == GType(entry) && (gb->func == GF_ORE || gb->func == GF_HERB))
                    return "One " + gb->name + " per plot.";
        }
        if (MaxPropsOf(*site) && site->props.size() >= MaxPropsOf(*site))
            return site->plot ? "Your plot is full. Expand it for more room." : "Your camp is full.";
        if (!Inside(*site, x, y, z, p))
            return "That would stand outside.";
        uint32 const cost = def ? PropPrice(def) : building ? building->price : gb ? gb->price[1] : price;
        if (cost && !p->HasEnoughMoney(cost))
            return "You need " + Money(cost) + ".";
        if (cost)
            p->ModifyMoney(-int32(cost));
        Prop prop;
        prop.id = g_nextPropId++;
        prop.entry = entry;
        prop.x = x; prop.y = y; prop.z = OnFooting(*site, prop.id, x, y, z);
        prop.o = Position::NormalizeOrientation(o);
        DropGhost(site->account);
        if (gb)
        {
            g_gReady[prop.id] = Now() + gb->minutes[1] * MINUTE;
            SaveG(prop.id);
        }
        SpawnProp(p->GetMap(), prop, 1u << site->bit);
        site->props.push_back(prop);
        SaveProp(*site, prop);
        if (building && building->home && !site->house)
        {
            site->house = prop.id;
            SaveCamp(*site);
        }
        id = prop.id;
        return "";
    }

    std::string SiteMove(Player* p, uint32 id, float x, float y, float z, float o)
    {
        Camp* site = nullptr;
        if (std::string const why = SitePrecheck(p, site); !why.empty())
            return why;
        Prop* prop = FindProp(*site, id);
        if (!prop)
            return "That piece is gone.";
        if (!Inside(*site, x, y, z, p))
            return "That would stand outside.";
        Despawn(p->GetMap(), *prop);
        prop->x = x; prop->y = y; prop->z = OnFooting(*site, id, x, y, z);
        prop->o = Position::NormalizeOrientation(o);
        SpawnProp(p->GetMap(), *prop, 1u << site->bit);
        SaveProp(*site, *prop);
        return "";
    }

    std::string SiteRemove(Player* p, uint32 id)
    {
        Camp* site = g_conf.enable ? SiteAt(p) : nullptr;
        if (!site)
            return "Stand inside your camp or on a plot you may build on.";
        if (!FindProp(*site, id))
            return "That piece is gone.";
        OpRemove(p, id);
        return "";
    }
}

bool HHSiteOf(Player* player, HHSite& out)
{
    Camp* site = player && g_conf.enable ? SiteAt(player) : nullptr;
    if (!site)
        return false;
    out.key = site->key;
    out.plot = site->plot;
    out.x = site->x; out.y = site->y; out.z = site->z;
    out.radius = RadiusOf(*site);
    out.maxProps = MaxPropsOf(*site);
    out.items.clear();
    for (Prop const& prop : site->props)
        out.items.push_back({ prop.id, prop.entry, prop.x, prop.y, prop.z, prop.o });
    return true;
}

std::vector<HHOffer> HHSiteOffers()
{
    std::vector<HHOffer> out;
    for (PropDef const* d : g_props)
        out.push_back({ d->entry, d->label, PropPrice(d), HHOfferCamp });
    EnsureRetail();
    for (House const& h : g_houses)
        if (!h.building || IsRetail(h.entry) || IsPickedBuilding(h.entry)) // loose WotLK buildings were only leftovers
            out.push_back({ h.entry, h.label, h.price, IsRetail(h.entry) ? HHOfferRetail : IsPickedBuilding(h.entry) ? HHOfferBuilding : HHOfferDecor });
    for (auto const& [id, b] : g_gb)
        for (uint32 style = 0; style < 2; ++style)
            if (b.go[style][1])
                out.push_back({ GEntry(id, style, 1), b.name + (style ? " (Horde)" : " (Alliance)"), b.price[1], HHOfferGarrison });
    return out;
}

uint32 HHGarrisonGo(uint32 entry)
{
    GBuilding const* b = GOf(entry);
    return b ? b->go[GStyle(entry)][std::max<uint32>(1, std::min<uint32>(GLevel(entry), 3))] : 0;
}

std::string HHSitePlace(Player* player, uint32 entry, uint32 price, float x, float y, float z, float o, uint32& id)
{
    return SitePlace(player, entry, price, x, y, z, o, id);
}

std::string HHSiteMove(Player* player, uint32 id, float x, float y, float z, float o) { return SiteMove(player, id, x, y, z, o); }
std::string HHSiteRemove(Player* player, uint32 id) { return SiteRemove(player, id); }

class HearthAndHomePlayer : public PlayerScript
{
public:
    HearthAndHomePlayer() : PlayerScript("HearthAndHomePlayer", { PLAYERHOOK_ON_BEFORE_SEND_CHAT_MESSAGE, PLAYERHOOK_ON_LOGIN,
        PLAYERHOOK_ON_LOGOUT, PLAYERHOOK_ON_MAP_CHANGED }) { }

    void OnPlayerBeforeSendChatMessage(Player* player, uint32& type, uint32& lang, std::string& msg) override
    {
        if (!player || type != CHAT_MSG_WHISPER || lang != LANG_ADDON)
            return;
        std::string const pfx = std::string(PREFIX) + "\t";
        if (msg.compare(0, pfx.size(), pfx) != 0 || msg.compare(pfx.size(), 2, "Q~") != 0)
            return;
        // chat runs inside the map update; spawning and money happen on the world thread
        std::lock_guard<std::mutex> lock(g_lock);
        if (g_queue.size() < 512)
            g_queue.emplace_back(player->GetGUID(), msg.substr(pfx.size()));
    }

    void OnPlayerLogin(Player* player) override
    {
        if (!IsRealPlayer(player))
            return;
        std::lock_guard<std::mutex> lock(g_lock);
        PlayerState& st = g_state[player->GetGUID()];
        st = PlayerState();
        st.timer = LOGIN_DELAY_MS;
        // A crash inside a camp leaves its phase bit in the character. Clear only the camp/plot bits, never quest
        // phasing, so the ordinary path below applies the site the player actually stands on.
        uint32 const mask = player->GetPhaseMask();
        uint32 clean = mask;
        for (uint32 bit = g_conf.bitMin; bit <= g_conf.bitMax; ++bit)
            clean &= ~(1u << bit);
        if (clean != mask && !player->IsGameMaster() && !player->GetPhaseByAuras())
            player->SetPhaseMask(clean, false);
    }

    void OnPlayerMapChanged(Player* player) override
    {
        if (!IsRealPlayer(player))
            return;
        std::lock_guard<std::mutex> lock(g_lock);
        auto it = g_state.find(player->GetGUID());
        if (it != g_state.end())
            DropCamp(player, it->second);
    }

    void OnPlayerLogout(Player* player) override
    {
        std::lock_guard<std::mutex> lock(g_lock);
        auto it = g_state.find(player->GetGUID());
        if (it == g_state.end())
            return;
        if (it->second.rests && !InCapital(player))
            player->RemoveRestFlag(REST_FLAG_IN_CITY);
        if (it->second.ownsPhase && !player->IsGameMaster())
        {
            // keeps only the camp bit out of the saved character; quest phasing stays
            uint32 mask = player->GetPhaseMask();
            uint32 clean = mask;
            for (uint32 bit = g_conf.bitMin; bit <= g_conf.bitMax; ++bit)
                clean &= ~(1u << bit);
            if (clean != mask)
                player->SetPhaseMask(clean, false);
        }
        g_state.erase(it);
    }
};

class HearthAndHomeWorld : public WorldScript
{
public:
    HearthAndHomeWorld() : WorldScript("HearthAndHomeWorld", { WORLDHOOK_ON_AFTER_CONFIG_LOAD, WORLDHOOK_ON_STARTUP, WORLDHOOK_ON_UPDATE }) { }

    void OnAfterConfigLoad(bool /*reload*/) override { LoadConfig(); }

    void OnStartup() override
    {
        BuildCatalogue();
        g_conf.plotItems = ParseItems(g_plotItemsText, "HearthAndHome.Plot.Materials");
        g_conf.houseItems = ParseItems(g_houseItemsText, "HearthAndHome.House.Materials");
        LoadCamps();
        LoadGarrison();
        HHHousingSetBuilderCheck(SharesWith);
        HHHousingSetDoorResolver(DoorOwner);
        HHHousingSetDoorPropResolver(DoorProp);
        HHHousingSetRefresh(RespawnRetail);
    }

    // between map updates: safe to spawn, pay, teleport and change phases
    void OnUpdate(uint32 diff) override
    {
        g_clock += diff;
        std::vector<std::pair<ObjectGuid, std::string>> work;
        {
            std::lock_guard<std::mutex> lock(g_lock);
            work.swap(g_queue);
        }
        for (auto const& [guid, payload] : work)
        {
            Player* player = ObjectAccessor::FindPlayer(guid);
            if (!player || !player->IsInWorld())
                continue;
            try
            {
                Dispatch(player, payload);
            }
            catch (std::exception const& e)
            {
                LOG_ERROR("module", "Hearth & Home: {} failed: {}", payload, e.what());
                Err(player, "Server error, see the worldserver log.");
            }
        }

        g_tick += diff;
        if (g_tick < TICK_MS || !g_conf.enable)
            return;
        g_tick = 0;
        ExpireGhosts();
        Tick();
    }
};

void AddSC_hearth_and_home()
{
    new HearthAndHomePlayer();
    new HearthAndHomeWorld();
}
