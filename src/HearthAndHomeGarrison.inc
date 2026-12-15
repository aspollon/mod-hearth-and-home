    // ---------------------------------------------------------------- garrison buildings (Warlords of Draenor)
    // Included into hearth_and_home.cpp's anonymous namespace. A garrison building is one prop whose entry carries
    // GARR_MARK, the building, the look (0 Alliance, 1 Horde) and the level; it costs gold and takes time to build.

    constexpr uint32 GARR_MARK = 0x10000000u;
    bool IsGarrison(uint32 entry) { return (entry & 0xF0000000u) == GARR_MARK; }
    uint32 GType(uint32 entry) { return (entry >> 8) & 0xFF; }
    uint32 GStyle(uint32 entry) { return (entry >> 4) & 0x1; }
    uint32 GLevel(uint32 entry) { return entry & 0xF; }
    uint32 GEntry(uint32 type, uint32 style, uint32 level) { return GARR_MARK | (type << 8) | (style << 4) | level; }

    enum GFunc : uint8 { GF_NONE = 0, GF_ORE = 1, GF_HERB = 2, GF_TRADE = 3, GF_INN = 4, GF_STABLE = 5, GF_BANK = 6 };

    struct GBuilding
    {
        uint32 id = 0;
        std::string name;
        char size = 'M';
        uint8 func = GF_NONE;
        uint32 price[4] = {}, minutes[4] = {};
        uint32 go[2][4] = {};   // [look][level], level 0 = construction site
        uint32 hub[2] = {};     // [look] a second model under every level (unused so far)
        uint32 con[2][4] = {};  // [look][level] the construction site while that level is being built
    };

    std::map<uint32, GBuilding> g_gb;
    std::unordered_map<uint32, uint32> g_gReady;     // prop -> unix time the current level is finished
    std::unordered_map<uint32, uint32> g_gNodeDay;   // prop -> day its ore or herbs last came up
    std::unordered_map<uint32, std::vector<ObjectGuid>> g_gNpcs, g_gNodes;

    struct GNode { uint32 entry, skill; };
    std::vector<GNode> g_ore, g_herb;

    uint32 Now() { return uint32(GameTime::GetGameTime().count()); }

    GBuilding const* GOf(uint32 entry)
    {
        auto it = g_gb.find(GType(entry));
        return IsGarrison(entry) && it != g_gb.end() ? &it->second : nullptr;
    }

    bool GReady(uint32 propId) { auto it = g_gReady.find(propId); return it == g_gReady.end() || Now() >= it->second; }

    // what stands there now: the level once built; before that the construction site, the level below or the level itself
    uint32 GShownGo(uint32 entry, uint32 propId)
    {
        GBuilding const* b = GOf(entry);
        if (!b)
            return 0;
        uint32 const s = GStyle(entry), l = std::min<uint32>(GLevel(entry), 3);
        if (GReady(propId) || !l)
            return b->go[s][l];
        if (b->con[s][l])
            return b->con[s][l];
        if (b->go[s][0])
            return b->go[s][0];
        return l > 1 && b->go[s][l - 1] ? b->go[s][l - 1] : b->go[s][l];
    }

    void SaveG(uint32 propId)
    {
        CharacterDatabase.Execute("REPLACE INTO hh_garrison (prop, ready_at, node_day) VALUES ({}, {}, {})", propId, g_gReady[propId],
            g_gNodeDay[propId]);
    }

    void DropExtras(Map* map, uint32 propId)
    {
        for (ObjectGuid const& g : g_gNpcs[propId])
            if (Creature* c = map ? map->GetCreature(g) : nullptr)
                c->DespawnOrUnsummon();
        for (ObjectGuid const& g : g_gNodes[propId])
            DeleteGo(map, g);
        g_gNpcs.erase(propId);
        g_gNodes.erase(propId);
    }

    void GForget(Map* map, uint32 propId)
    {
        DropExtras(map, propId);
        g_gReady.erase(propId);
        g_gNodeDay.erase(propId);
        CharacterDatabase.Execute("DELETE FROM hh_garrison WHERE prop = {}", propId);
    }

    void BuildGatherNodes()
    {
        g_ore.clear();
        g_herb.clear();
        std::set<std::string> seen;
        std::vector<std::pair<uint32, GameObjectTemplate const*>> all;
        for (auto const& [entry, t] : *sObjectMgr->GetGameObjectTemplates())
            all.emplace_back(entry, &t);
        std::sort(all.begin(), all.end(), [](auto const& a, auto const& b) { return a.first < b.first; });
        for (auto const& [entry, t] : all)
        {
            if (t->type != GAMEOBJECT_TYPE_CHEST || t->name.empty() || !seen.insert(t->name).second)
                continue;
            LockEntry const* lock = sLockStore.LookupEntry(t->chest.lockId);
            if (!lock)
                continue;
            for (uint8 i = 0; i < MAX_LOCK_CASE; ++i)
                if (lock->Type[i] == LOCK_KEY_SKILL && (lock->Index[i] == LOCKTYPE_MINING || lock->Index[i] == LOCKTYPE_HERBALISM))
                {
                    (lock->Index[i] == LOCKTYPE_MINING ? g_ore : g_herb).push_back({ entry, lock->Skill[i] });
                    break;
                }
        }
        LOG_INFO("module", "Hearth & Home: {} ore and {} herb kinds for garrison mines and gardens", g_ore.size(), g_herb.size());
    }

    void LoadGarrison()
    {
        g_gb.clear();
        if (QueryResult r = WorldDatabase.Query("SELECT building, name, size, func, price1, price2, price3, minutes1, minutes2, minutes3, "
                "go_a0, go_a1, go_a2, go_a3, go_h0, go_h1, go_h2, go_h3, hub_a, hub_h, "
                "con_a1, con_a2, con_a3, con_h1, con_h2, con_h3 FROM hh_garrison_building"))
            do
            {
                Field* f = r->Fetch();
                GBuilding b;
                b.id = f[0].Get<uint8>();
                b.name = f[1].Get<std::string>();
                std::string const size = f[2].Get<std::string>();
                b.size = size.empty() ? 'M' : size[0];
                b.func = f[3].Get<uint8>();
                for (uint8 l = 1; l <= 3; ++l)
                {
                    b.price[l] = f[3 + l].Get<uint32>();
                    b.minutes[l] = f[6 + l].Get<uint32>();
                }
                for (uint8 l = 0; l <= 3; ++l)
                {
                    b.go[0][l] = f[10 + l].Get<uint32>();
                    b.go[1][l] = f[14 + l].Get<uint32>();
                }
                b.hub[0] = f[18].Get<uint32>();
                b.hub[1] = f[19].Get<uint32>();
                for (uint8 l = 1; l <= 3; ++l)
                {
                    b.con[0][l] = f[19 + l].Get<uint32>();
                    b.con[1][l] = f[22 + l].Get<uint32>();
                }
                g_gb[b.id] = b;
            } while (r->NextRow());
        if (QueryResult r = CharacterDatabase.Query("SELECT prop, ready_at, node_day FROM hh_garrison"))
            do
            {
                Field* f = r->Fetch();
                g_gReady[f[0].Get<uint32>()] = f[1].Get<uint32>();
                g_gNodeDay[f[0].Get<uint32>()] = f[2].Get<uint32>();
            } while (r->NextRow());
        BuildGatherNodes();
        LOG_INFO("module", "Hearth & Home: {} garrison buildings", g_gb.size());
    }

    float GRadius(GBuilding const& b) { return b.size == 'S' ? 8.0f : b.size == 'L' ? 18.0f : 12.0f; }

    // a service NPC from the world's own creatures: the first with that flag (and words in its subname)
    uint32 FindServiceNpc(uint32 flag, std::string const& sub)
    {
        static std::map<std::pair<uint32, std::string>, uint32> cache;
        auto key = std::make_pair(flag, sub);
        if (auto it = cache.find(key); it != cache.end())
            return it->second;
        uint32 best = 0;
        for (auto const& [entry, ct] : *sObjectMgr->GetCreatureTemplates())
        {
            if (!(ct.npcflag & flag) || ct.Name.empty() || (best && entry >= best))
                continue;
            if (!sub.empty() && ct.SubName.find(sub) == std::string::npos)
                continue;
            if (flag == UNIT_NPC_FLAG_VENDOR)
                if (VendorItemData const* v = sObjectMgr->GetNpcVendorItemList(entry); !v || v->Empty())
                    continue;
            best = entry;
        }
        cache[key] = best;
        return best;
    }

    std::vector<uint32> GServices(GBuilding const& b, uint32 level)
    {
        std::vector<uint32> out;
        auto add = [&](uint32 flag, std::string const& sub) { if (uint32 e = FindServiceNpc(flag, sub)) out.push_back(e); };
        switch (b.func)
        {
            case GF_TRADE: add(UNIT_NPC_FLAG_VENDOR, "General Goods"); if (level >= 3) add(UNIT_NPC_FLAG_AUCTIONEER, ""); break;
            case GF_INN: add(UNIT_NPC_FLAG_INNKEEPER, ""); break;
            case GF_STABLE: add(UNIT_NPC_FLAG_STABLEMASTER, ""); break;
            case GF_BANK: add(UNIT_NPC_FLAG_BANKER, ""); break;
            default: break;
        }
        return out;
    }

    Player* OwnerOnline(Camp const& camp)
    {
        WorldSession* s = sWorldSessionMgr->FindSession(camp.account);
        return s ? s->GetPlayer() : nullptr;
    }

    // a node the owner can gather, mostly from the top of their skill so the profession still grows at home
    uint32 PickNode(std::vector<GNode> const& pool, uint32 skill)
    {
        std::vector<GNode const*> can, top;
        for (GNode const& n : pool)
            if (n.skill <= skill)
                can.push_back(&n);
        if (can.empty())
            return 0;
        for (GNode const* n : can)
            if (n->skill + 50 >= skill)
                top.push_back(n);
        std::vector<GNode const*> const& from = !top.empty() && urand(1, 100) <= 75 ? top : can;
        return from[urand(0, uint32(from.size()) - 1)]->entry;
    }

    void GServe(Camp& camp, Map* map, Prop& prop)
    {
        GBuilding const* b = GOf(prop.entry);
        if (!b || !GReady(prop.id))
            return;
        uint32 const level = GLevel(prop.entry), mask = 1u << camp.bit;
        float const r = GRadius(*b);

        // service NPCs stand in front of the building
        std::vector<uint32> const npcs = GServices(*b, level);
        std::vector<ObjectGuid>& live = g_gNpcs[prop.id];
        bool missing = live.size() != npcs.size();
        for (ObjectGuid const& g : live)
            if (!map->GetCreature(g))
                missing = true;
        if (missing && !npcs.empty())
        {
            for (ObjectGuid const& g : live)
                if (Creature* c = map->GetCreature(g))
                    c->DespawnOrUnsummon();
            live.clear();
            for (size_t i = 0; i < npcs.size(); ++i)
            {
                float const side = (float(i) - float(npcs.size() - 1) * 0.5f) * 3.0f;
                float const x = prop.x + std::cos(prop.o) * r * 0.7f - std::sin(prop.o) * side;
                float const y = prop.y + std::sin(prop.o) * r * 0.7f + std::cos(prop.o) * side;
                float const z = map->GetHeight(mask, x, y, prop.z + 5.0f, true, 20.0f);
                Position const pos(x, y, z > INVALID_HEIGHT ? z : prop.z, prop.o);
                if (TempSummon* c = map->SummonCreature(npcs[i], pos))
                {
                    c->SetPhaseMask(mask, true);
                    c->SetFaction(35);
                    c->SetHomePosition(pos);
                    live.push_back(c->GetGUID());
                }
            }
        }

        // the mine's ore and the garden's herbs come up once a day, while the owner is about
        if (b->func != GF_ORE && b->func != GF_HERB)
            return;
        uint32 const day = Now() / DAY;
        if (g_gNodeDay[prop.id] == day || g_gNodeDay[prop.id] == day + 1000000)   // + 1000000: crate taken today
            return;
        Player* owner = OwnerOnline(camp);
        if (!owner)
            return;
        uint32 const skill = owner->GetSkillValue(b->func == GF_ORE ? SKILL_MINING : SKILL_HERBALISM);
        g_gNodeDay[prop.id] = day;
        SaveG(prop.id);
        if (!skill)
            return;   // without the profession: /hh collect hands out a small crate instead
        std::vector<ObjectGuid>& nodes = g_gNodes[prop.id];
        for (ObjectGuid const& g : nodes)
            DeleteGo(map, g);
        nodes.clear();
        uint32 const count = level >= 3 ? 7 : level == 2 ? 5 : 3;
        for (uint32 i = 0; i < count; ++i)
        {
            uint32 const entry = PickNode(b->func == GF_ORE ? g_ore : g_herb, skill);
            if (!entry)
                break;
            float const a = frand(0.0f, 2.0f * float(M_PI)), d = r + frand(2.0f, 6.0f);
            float const x = prop.x + std::cos(a) * d, y = prop.y + std::sin(a) * d;
            float const z = map->GetHeight(mask, x, y, prop.z + 5.0f, true, 20.0f);
            if (z <= INVALID_HEIGHT)
                continue;
            if (ObjectGuid g = Spawn(map, entry, x, y, z, frand(0.0f, 2.0f * float(M_PI)), mask))
                nodes.push_back(g);
        }
    }
