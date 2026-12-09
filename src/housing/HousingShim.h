#ifndef HOUSING_SHIM_H
#define HOUSING_SHIM_H

// Esteria core features the housing extras call that CoA has no counterpart for (yet).
#include "Define.h"
#include <vector>

class Item;
class Player;

// CoA64 takes Esteria's retail look and body shape messages at these numbers (CoA/Source/Modules/Esteria/EsteriaNet.cpp).
constexpr uint16 SMSG_ESTERIA_BODY_SHAPE = 0x575;
constexpr uint16 SMSG_ESTERIA_RETAIL_LOOK = 0x576;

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
}

#endif
