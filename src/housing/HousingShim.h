#ifndef HOUSING_SHIM_H
#define HOUSING_SHIM_H

// Esteria core features the housing extras call that CoA has no counterpart for (yet).
#include "Define.h"
#include <vector>

class Item;
class Player;

// CoA64 reads Esteria's look/body messages here; own names, since mod-custom-races may add the same opcodes to the core.
constexpr uint16 HH_SMSG_BODY_SHAPE = 0x575;
constexpr uint16 HH_SMSG_RETAIL_LOOK = 0x576;

namespace HousingShim
{
    // Esteria's account-wide digital inventory and bank: CoA has none, so they hold nothing.
    struct NoStorage
    {
        std::vector<Item*> const& Items() const { static std::vector<Item*> const none; return none; }
        Item* TakeForShop(uint32) { return nullptr; }
        void LoadBank() { }
    };
    inline NoStorage& Digital(Player*) { static NoStorage s; return s; }

    // Esteria's City Watch (arrests, the Underbelly Fence's lockpicks): CoA has none.
    constexpr bool CrimeSystem = false;
    constexpr uint32 FenceLockpickEntry = 0;

    // Esteria's account-wide Legacy talents: no credit, no discounts.
    struct NoLegacy
    {
        template <class... A> void Credit(A&&...) { }
        template <class... A> void CreditOnce(A&&...) { }
        template <class... A> void CreditAccount(A&&...) { }
        template <class W, class... A> uint32 Discounted(W&&, uint32 price, A&&...) { return price; }
        template <class... A> float ModAccount(A&&...) { return 0.0f; }
    };
    inline NoLegacy* Legacy() { static NoLegacy l; return &l; }
}

#define sLegacyMgr HousingShim::Legacy()
enum { LEGACY_HOMESTEADING = 0, LEGACY_MILESTONE_DECOR = 0, LEGACY_MILESTONE_WORLD_HOME = 0 };

#endif
