#ifndef HEARTH_AND_HOME_SITES_H
#define HEARTH_AND_HOME_SITES_H

// The housing editor outdoors works on Hearth & Home's camps and plots (hearth_and_home.cpp keeps them).
#include "Define.h"
#include <string>
#include <vector>

class Player;

struct HHSiteItem { uint32 id = 0, entry = 0; float x = 0, y = 0, z = 0, o = 0; };

struct HHSite
{
    uint32 key = 0;            // the site's key, unique across camps and plots
    bool plot = false;
    float x = 0, y = 0, z = 0, radius = 0;
    uint32 maxProps = 0;
    std::vector<HHSiteItem> items;
};

// What can be built there: camp props, buildings, outdoor decor and the retail houses.
enum HHOfferKind : uint8 { HHOfferCamp = 0, HHOfferBuilding = 1, HHOfferDecor = 2, HHOfferRetail = 3, HHOfferGarrison = 4 };
struct HHOffer { uint32 entry = 0; std::string name; uint32 price = 0; HHOfferKind kind = HHOfferCamp; };

// One piece of a retail house (housing.cpp builds them from the house's style and look).
struct HHPiece { uint32 entry; float x, y, z, o; };
// A garrison building offer's gameobject at its level (the catalog's ghost).
uint32 HHGarrisonGo(uint32 entry);
std::vector<HHPiece> HHExterior(uint32 propId, uint32 style, float x, float y, float z, float yaw);

// Errors come back as the reason; an empty string means done.
bool HHSiteOf(Player* player, HHSite& out);
std::vector<HHOffer> HHSiteOffers();
std::string HHSitePlace(Player* player, uint32 entry, uint32 price, float x, float y, float z, float o, uint32& id);
std::string HHSiteMove(Player* player, uint32 id, float x, float y, float z, float o);
std::string HHSiteRemove(Player* player, uint32 id);

#endif
