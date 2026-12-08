/*
 * Hearth & Home - camps (and later houses) anywhere in the open world.
 * AGPL-3.0. The open-world phasing follows the Warband Camp of WOW Legends
 * (WOWLegendsHQ, AGPL-3.0); the addon protocol follows ilusixn's Dev Menu.
 */

#include "CellImpl.h"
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

#include <algorithm>
#include <cmath>
#include <iterator>
#include <list>
#include <map>
#include <mutex>
#include <sstream>
#include <unordered_map>
#include <vector>

namespace
{
    constexpr char PREFIX[] = "HNH";
    constexpr float PHASE_REUSE_RADIUS = 600.0f;   // two camps closer than this never share a bit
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

    struct Prop
    {
        uint32 id = 0;
        uint32 entry = 0;
        float x = 0, y = 0, z = 0, o = 0;
        ObjectGuid live;
    };

    struct Camp
    {
        uint32 account = 0;
        uint32 map = 0;
        float x = 0, y = 0, z = 0, o = 0;
        uint8 bit = 0;
        std::vector<Prop> props;
    };

    struct PlayerState
    {
        uint32 timer = 0;
        uint32 campAccount = 0;
        bool ownsPhase = false;
        bool rests = false;
    };

    // World-thread data: touched only from WorldScript::OnUpdate and login/startup.
    std::unordered_map<uint32, Camp> g_camps;
    std::unordered_map<uint32, uint32> g_travelReady;   // account -> unix time
    std::unordered_map<uint32, uint32> g_propReady;     // account -> ms clock
    uint32 g_nextPropId = 1;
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

    // ---------------------------------------------------------------- catalogue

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

    void Despawn(Map* map, Prop& prop)
    {
        if (map && prop.live)
            if (GameObject* go = map->GetGameObject(prop.live))
            {
                go->SetRespawnTime(0);
                go->Delete();
            }
        prop.live.Clear();
    }

    Map* CampMap(Camp const& camp)
    {
        return sMapMgr->FindBaseNonInstanceMap(camp.map);
    }

    // A grid unload deletes our objects (they have no world DB row), so check before trusting `live`.
    void Materialise(Camp& camp, Map* map)
    {
        if (!map)
            return;
        for (Prop& prop : camp.props)
        {
            if (prop.live && map->GetGameObject(prop.live))
                continue;
            prop.live = Spawn(map, prop.entry, prop.x, prop.y, prop.z, prop.o, 1u << camp.bit);
        }
    }

    void SaveProp(uint32 account, Prop const& prop)
    {
        CharacterDatabase.Execute("REPLACE INTO hh_camp_prop (id, account, entry, x, y, z, o) VALUES ({}, {}, {}, {}, {}, {}, {})",
            prop.id, account, prop.entry, prop.x, prop.y, prop.z, prop.o);
    }

    void SaveCamp(Camp const& camp)
    {
        CharacterDatabase.Execute("REPLACE INTO hh_camp (account, map, x, y, z, o, phase_bit) VALUES ({}, {}, {}, {}, {}, {}, {})",
            camp.account, camp.map, camp.x, camp.y, camp.z, camp.o, camp.bit);
    }

    // ---------------------------------------------------------------- rules

    uint8 FreeBit(uint32 mapId, float x, float y, uint32 ignoreAccount)
    {
        uint32 used = 0;
        for (auto const& [acc, c] : g_camps)
            if (acc != ignoreAccount && c.map == mapId && Dist2D(c.x, c.y, x, y) < PHASE_REUSE_RADIUS)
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

    // Returns an empty string when the player may pitch a camp right here.
    std::string SiteBlocker(Player* p, uint32 ignoreAccount)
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
            return "Camps go under open sky.";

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

        for (auto const& [acc, c] : g_camps)
            if (acc != ignoreAccount && c.map == map->GetId() && Dist2D(c.x, c.y, p->GetPositionX(), p->GetPositionY()) < g_conf.minDist)
                return "Too close to another camp.";

        if (g_conf.npcDist > 0.0f)
        {
            std::list<Creature*> found;
            ServiceNpcCheck check(p, g_conf.npcDist);
            Acore::CreatureListSearcher<ServiceNpcCheck> searcher(p, found, check);
            Cell::VisitObjects(p, searcher, g_conf.npcDist);
            if (!found.empty())
                return "Too close to " + found.front()->GetName() + ". Leave room for the locals.";
        }

        if (!FreeBit(map->GetId(), p->GetPositionX(), p->GetPositionY(), ignoreAccount))
            return "Too many camps in this area.";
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

    // ---------------------------------------------------------------- replies

    void SendState(Player* p)
    {
        uint32 const account = p->GetSession()->GetAccountId();
        auto it = g_camps.find(account);
        if (it == g_camps.end())
        {
            Send(p, Join("ST", 0, g_conf.campPrice, g_conf.movePrice, g_conf.maxProps));
            return;
        }
        Camp const& c = it->second;
        bool const here = p->GetMapId() == c.map && Dist2D(c.x, c.y, p->GetPositionX(), p->GetPositionY()) <= g_conf.radius;
        std::string zone;
        if (Map* m = CampMap(c))
            if (AreaTableEntry const* a = sAreaTableStore.LookupEntry(m->GetZoneId(PHASEMASK_NORMAL, c.x, c.y, c.z)))
                zone = a->area_name[0] ? a->area_name[0] : "";
        uint32 const now = uint32(GameTime::GetGameTime().count());
        uint32 const ready = g_travelReady.count(account) ? g_travelReady[account] : 0;
        Send(p, Join("ST", 1, g_conf.campPrice, g_conf.movePrice, g_conf.maxProps, uint32(c.props.size()), here ? 1 : 0,
            ready > now ? ready - now : 0, Clean(zone, 60)));
    }

    void SendCatalogue(Player* p)
    {
        Send(p, "CB");
        for (PropDef const* d : g_props)
        {
            auto const box = BoxOf(d->entry);
            Send(p, Join("CT", d->key, d->label, PropPrice(d), Clean(ModelOf(d->entry), 150),
                Acore::StringFormat("{:.2f}", box.first), Acore::StringFormat("{:.2f}", box.second)));
        }
        Send(p, "CE");
    }

    // Own props near the player, nearest first.
    void SendNearby(Player* p)
    {
        Send(p, "PB");
        auto it = g_camps.find(p->GetSession()->GetAccountId());
        if (it != g_camps.end() && it->second.map == p->GetMapId())
        {
            std::vector<std::pair<float, Prop const*>> list;
            for (Prop const& prop : it->second.props)
                list.emplace_back(p->GetExactDist(prop.x, prop.y, prop.z), &prop);
            std::sort(list.begin(), list.end(), [](auto const& a, auto const& b) { return a.first < b.first; });
            uint32 n = 0;
            for (auto const& [d, prop] : list)
            {
                if (++n > 25)
                    break;
                PropDef const* def = FindDefByEntry(prop->entry);
                Send(p, Join("PL", prop->id, def ? def->key : "?", def ? def->label : "Prop", d));
            }
        }
        Send(p, "PE");
    }

    // ---------------------------------------------------------------- operations

    void OpCheck(Player* p)
    {
        uint32 const account = p->GetSession()->GetAccountId();
        bool const has = g_camps.count(account) != 0;
        std::string const why = SiteBlocker(p, account);
        Send(p, Join("CK", why.empty() ? 1 : 0, has ? g_conf.movePrice : g_conf.campPrice, Clean(why, 150)));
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

    void OpClaim(Player* p)
    {
        uint32 const account = p->GetSession()->GetAccountId();
        bool const moving = g_camps.count(account) != 0;
        std::string const why = SiteBlocker(p, account);
        if (!why.empty())
            return Err(p, why);
        if (!Pay(p, moving ? g_conf.movePrice : g_conf.campPrice))
            return;

        Camp& camp = g_camps[account];
        Map* oldMap = moving ? CampMap(camp) : nullptr;
        float const ox = camp.x, oy = camp.y;
        for (Prop& prop : camp.props)
            Despawn(oldMap, prop);

        camp.account = account;
        camp.map = p->GetMapId();
        camp.x = p->GetPositionX();
        camp.y = p->GetPositionY();
        camp.z = p->GetPositionZ();
        camp.o = p->GetOrientation();
        camp.bit = FreeBit(camp.map, camp.x, camp.y, account);

        if (moving)
        {
            // the layout travels along and settles onto the new ground
            for (Prop& prop : camp.props)
            {
                prop.x = camp.x + (prop.x - ox);
                prop.y = camp.y + (prop.y - oy);
                float const ground = p->GetMap()->GetHeight(PHASEMASK_NORMAL, prop.x, prop.y, camp.z + 10.0f, true, 30.0f);
                prop.z = ground > INVALID_HEIGHT ? ground : camp.z;
                SaveProp(account, prop);
            }
        }
        else
        {
            // a new camp starts with a tent and a fire to cook on
            if (PropDef const* tent = FindDef("tent"))
                camp.props.push_back(MakeProp(p, tent, 0.0f));
            if (PropDef const* fire = FindDef("cookfire") ? FindDef("cookfire") : FindDef("campfire"))
                camp.props.push_back(MakeProp(p, fire, float(M_PI) / 2.5f));
            for (Prop const& prop : camp.props)
                SaveProp(account, prop);
        }
        SaveCamp(camp);
        ResetPhases();
        Ok(p, moving ? "Your camp has moved here." : "You pitch your camp. Welcome home.");
        SendState(p);
        SendNearby(p);
    }

    void OpAbandon(Player* p)
    {
        uint32 const account = p->GetSession()->GetAccountId();
        auto it = g_camps.find(account);
        if (it == g_camps.end())
            return Err(p, "You have no camp.");
        Map* map = CampMap(it->second);
        for (Prop& prop : it->second.props)
            Despawn(map, prop);
        g_camps.erase(it);
        CharacterDatabase.Execute("DELETE FROM hh_camp_prop WHERE account = {}", account);
        CharacterDatabase.Execute("DELETE FROM hh_camp WHERE account = {}", account);
        ResetPhases();
        Ok(p, "You break camp. Nothing is left but trampled grass.");
        SendState(p);
        SendNearby(p);
    }

    Camp* CampHere(Player* p)
    {
        auto it = g_camps.find(p->GetSession()->GetAccountId());
        if (it == g_camps.end())
        {
            Err(p, "You have no camp yet.");
            return nullptr;
        }
        Camp& c = it->second;
        if (c.map != p->GetMapId() || Dist2D(c.x, c.y, p->GetPositionX(), p->GetPositionY()) > g_conf.radius)
        {
            Err(p, "Stand inside your camp to build.");
            return nullptr;
        }
        return &c;
    }

    bool Throttled(Player* p)
    {
        uint32& ready = g_propReady[p->GetSession()->GetAccountId()];
        if (ready > g_clock)
            return true;
        ready = g_clock + PROP_COOLDOWN_MS;
        return false;
    }

    void OpPlace(Player* p, std::string const& key)
    {
        Camp* camp = CampHere(p);
        if (!camp || Throttled(p))
            return;
        PropDef const* def = FindDef(key);
        if (!def)
            return Err(p, "Unknown item.");
        if (g_conf.maxProps && camp->props.size() >= g_conf.maxProps)
            return Err(p, "Your camp is full.");
        Prop prop = MakeProp(p, def, 0.0f);
        if (Dist2D(prop.x, prop.y, camp->x, camp->y) > g_conf.radius)
            return Err(p, "That would stand outside your camp.");
        if (!Pay(p, PropPrice(def)))
            return;
        prop.live = Spawn(p->GetMap(), prop.entry, prop.x, prop.y, prop.z, prop.o, 1u << camp->bit);
        camp->props.push_back(prop);
        SaveProp(camp->account, prop);
        Send(p, Join("SEL", prop.id));
        SendState(p);
        SendNearby(p);
    }

    Prop* FindProp(Camp& camp, uint32 id)
    {
        for (Prop& prop : camp.props)
            if (prop.id == id)
                return &prop;
        return nullptr;
    }

    // Offsets come relative to the player's facing, so "forward" means away from them.
    void OpNudge(Player* p, std::vector<std::string> const& a)
    {
        if (a.size() < 6)
            return;
        Camp* camp = CampHere(p);
        if (!camp || Throttled(p))
            return;
        Prop* prop = FindProp(*camp, ToUInt(a[1]));
        if (!prop)
            return Err(p, "That piece is gone.");
        float const fwd = std::clamp(ToFloat(a[2]), -5.0f, 5.0f);
        float const right = std::clamp(ToFloat(a[3]), -5.0f, 5.0f);
        float const up = std::clamp(ToFloat(a[4]), -2.0f, 2.0f);
        float const turn = std::clamp(ToFloat(a[5]), -180.0f, 180.0f) * float(M_PI) / 180.0f;
        float const o = p->GetOrientation();
        float const nx = prop->x + std::cos(o) * fwd + std::cos(o - float(M_PI) / 2) * right;
        float const ny = prop->y + std::sin(o) * fwd + std::sin(o - float(M_PI) / 2) * right;
        if (Dist2D(nx, ny, camp->x, camp->y) > g_conf.radius)
            return Err(p, "That would stand outside your camp.");
        float nz = prop->z + up;
        if (up == 0.0f && (fwd != 0.0f || right != 0.0f))
        {
            float const ground = p->GetMap()->GetHeight(PHASEMASK_NORMAL, nx, ny, prop->z + 3.0f, true, 10.0f);
            if (ground > INVALID_HEIGHT)
                nz = ground;
        }
        Despawn(p->GetMap(), *prop);
        prop->x = nx;
        prop->y = ny;
        prop->z = nz;
        prop->o = Position::NormalizeOrientation(prop->o + turn);
        prop->live = Spawn(p->GetMap(), prop->entry, prop->x, prop->y, prop->z, prop->o, 1u << camp->bit);
        SaveProp(camp->account, *prop);
        SendNearby(p);
    }

    void OpRemove(Player* p, uint32 id)
    {
        Camp* camp = CampHere(p);
        if (!camp)
            return;
        for (auto it = camp->props.begin(); it != camp->props.end(); ++it)
            if (it->id == id)
            {
                Despawn(p->GetMap(), *it);
                camp->props.erase(it);
                CharacterDatabase.Execute("DELETE FROM hh_camp_prop WHERE id = {}", id);
                SendState(p);
                SendNearby(p);
                return;
            }
        Err(p, "That piece is gone.");
    }

    void OpTravel(Player* p)
    {
        uint32 const account = p->GetSession()->GetAccountId();
        auto it = g_camps.find(account);
        if (it == g_camps.end())
            return Err(p, "You have no camp.");
        std::string const why = TravelBlocker(p);
        if (!why.empty())
            return Err(p, why);
        uint32 const now = uint32(GameTime::GetGameTime().count());
        if (g_travelReady[account] > now)
            return Err(p, "You can travel to your camp again in " + std::to_string((g_travelReady[account] - now + 59) / 60) + " min.");
        g_travelReady[account] = now + g_conf.travelCooldown;
        Camp const& c = it->second;
        p->TeleportTo(c.map, c.x, c.y, c.z + 0.5f, c.o);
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
            Send(p, Join("HI", g_conf.enable ? 1 : 0, 1));
            SendState(p);
            SendCatalogue(p);
            SendNearby(p);
            return;
        }
        if (!g_conf.enable)
            return Err(p, "Hearth & Home is switched off on this realm.");
        if (op == "STATE")   { SendState(p); SendNearby(p); return; }
        if (op == "CHECK")   return OpCheck(p);
        if (op == "CLAIM")   return OpClaim(p);
        if (op == "ABANDON") return OpAbandon(p);
        if (op == "TRAVEL")  return OpTravel(p);
        if (op == "NEAR")    return SendNearby(p);
        if (op == "PLACE" && a.size() > 1) return OpPlace(p, a[1]);
        if (op == "NUDGE")   return OpNudge(p, a);
        if (op == "REMOVE" && a.size() > 1) return OpRemove(p, ToUInt(a[1]));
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
            if (!p->IsGameMaster() && !p->GetPhaseByAuras())
                p->SetPhaseMask(PHASEMASK_NORMAL, true);
        }
    }

    void UpdatePlayer(Player* p, PlayerState& st)
    {
        // GM vision and quest phasing own the mask; never overwrite them
        if (p->IsGameMaster() || p->GetPhaseByAuras())
        {
            st.campAccount = 0;
            st.ownsPhase = false;
            return;
        }
        if (!st.ownsPhase && p->GetPhaseMask() != PHASEMASK_NORMAL)
            return;

        uint32 const mapId = p->GetMapId();
        float const px = p->GetPositionX(), py = p->GetPositionY();
        uint32 want = PHASEMASK_NORMAL;
        Camp* nearest = nullptr;
        float best = g_conf.viewDist;
        bool byFire = false;
        for (auto& [acc, c] : g_camps)
        {
            if (c.map != mapId)
                continue;
            float const d = Dist2D(c.x, c.y, px, py);
            if (d > g_conf.viewDist)
                continue;
            want |= 1u << c.bit;
            if (d <= best)
            {
                best = d;
                nearest = &c;
            }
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
        {
            for (auto& [acc, c] : g_camps)
                if (c.map == mapId && Dist2D(c.x, c.y, px, py) <= g_conf.viewDist)
                    Materialise(c, p->GetMap());
            p->SetPhaseMask(want, true);
        }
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

    // After a camp appears, moves or goes: everyone re-evaluates on the next tick.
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

        g_camps.clear();
        if (QueryResult r = CharacterDatabase.Query("SELECT account, map, x, y, z, o, phase_bit FROM hh_camp"))
            do
            {
                Field* f = r->Fetch();
                Camp& c = g_camps[f[0].Get<uint32>()];
                c.account = f[0].Get<uint32>();
                c.map = f[1].Get<uint32>();
                c.x = f[2].Get<float>();
                c.y = f[3].Get<float>();
                c.z = f[4].Get<float>();
                c.o = f[5].Get<float>();
                c.bit = f[6].Get<uint8>();
            } while (r->NextRow());

        uint32 count = 0;
        if (QueryResult r = CharacterDatabase.Query("SELECT id, account, entry, x, y, z, o FROM hh_camp_prop ORDER BY id"))
            do
            {
                Field* f = r->Fetch();
                Prop prop;
                prop.id = f[0].Get<uint32>();
                prop.entry = f[2].Get<uint32>();
                prop.x = f[3].Get<float>();
                prop.y = f[4].Get<float>();
                prop.z = f[5].Get<float>();
                prop.o = f[6].Get<float>();
                g_nextPropId = std::max(g_nextPropId, prop.id + 1);
                auto it = g_camps.find(f[1].Get<uint32>());
                if (it != g_camps.end())
                {
                    it->second.props.push_back(prop);
                    ++count;
                }
            } while (r->NextRow());

        // a bit outside the configured range (conf changed) is reassigned
        for (auto& [acc, c] : g_camps)
            if (c.bit < g_conf.bitMin || c.bit > g_conf.bitMax)
            {
                c.bit = FreeBit(c.map, c.x, c.y, acc);
                SaveCamp(c);
            }
        LOG_INFO("module", "Hearth & Home: {} camps with {} props loaded", g_camps.size(), count);
    }
}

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
        if (it->second.ownsPhase && !player->IsGameMaster() && !player->GetPhaseByAuras())
            player->SetPhaseMask(PHASEMASK_NORMAL, false);   // keeps the camp bit out of the saved character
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
        LoadCamps();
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
        Tick();
    }
};

void AddSC_hearth_and_home()
{
    new HearthAndHomePlayer();
    new HearthAndHomeWorld();
}
