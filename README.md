# Hearth & Home

A home of your own in the open world of a Conquest of Azeroth (AzerothCore 3.3.5a) realm. Walk to a place you like, pitch a **camp**, buy the ground as your **plot** and build a **house** on it. Rooms, a house editor and retail houses follow in later releases ([plan](#roadmap)).

Made for [AFK Realm](https://github.com/aspollon/AFK-Realm), which builds it in and hands the add-on to the game. It works on any AzerothCore realm too.

## Camps

- **Anywhere in the open world.** Open the add-on with `/camp` or the minimap button, walk to a spot, press *Check this spot* and *Pitch camp here*. A camp costs 15 gold and starts with a tent and a fire to cook on.
- **Furnish it.** The *Build* tab lists about 40 pieces of camp gear with a 3D preview and a small price: tents, fires, lanterns, tables, crates, barrels, banners, fences, flowers and more. *Place in front of me* sets a piece down where you face.
- **Arrange it.** The *Arrange* tab lists your pieces nearest first. Move the selected one away, closer, left, right, up or down and turn it, in steps of 0.25 to 2 yards.
- **Rest by the fire.** Standing by a fire in any camp rests you like an inn. The cooking fire works for Cooking.
- **Travel home.** *Travel to camp* takes you back, once every 30 minutes, never out of combat or an instance.
- **Move or break camp.** *Move camp here* carries the whole camp to where you stand for 1 gold. *Break camp* removes it.
- **Everyone sees it.** Players passing within 40 yards see your camp; the rest of the world stays as it is.

Not allowed: cities, towns, sanctuaries, instances, water, indoors, within 40 yards of quest givers, trainers, vendors, flight masters and other service NPCs, and within 60 yards of another camp. One camp per account.

## Plot and house

- **Plot.** In the *Home* tab, a camp becomes your plot for 100 gold, 20 Linen Cloth, 20 Rough Stone and 10 Copper Bars. A plot is wider (45 yards), holds 120 pieces, other players see it from 120 yards, and you rest anywhere on it like in an inn. Plots keep 100 yards from other camps and plots.
- **House.** On your plot, pick one of about 20 buildings of the game (houses, huts, a barn, troll and draenei huts) and build it for 250 gold, 40 Wool Cloth, 30 Coarse Stone and 20 Bronze Bars. It goes up in front of you with the door facing you; turn and move it under *Arrange*. *Show it here* puts a building up for 30 seconds so you can see it first, because the game cannot draw buildings in the add-on's preview. Another house in the same spot costs 50 gold.
- **Travel home** with a house waits 10 minutes instead of 30.

Prices and materials are settings. These are the game's own buildings; retail houses with rooms behind the door come with stage 3.

## Install

With AFK Realm: Modules › Modules by AFK Realm › Hearth & Home. AFK Realm builds it in and copies the add-on into your game.

By hand:

1. Clone into `modules/mod-hearth-and-home` of your AzerothCore source, re-run CMake and build.
2. Copy `conf/mod_hearth_and_home.conf.dist` next to your other module configs (optional, the defaults work).
3. Copy `client/AddOns/HearthAndHome` into `World of Warcraft/Interface/AddOns/` of every player.

The module creates its tables in the characters database on the first start. `data/sql/uninstall-characters.sql` removes them again.

## Settings

All in `mod_hearth_and_home.conf`: prices, the number of pieces per camp, the camp and view radius, distances to other camps and service NPCs, resting, the travel cooldown, the phase bits camps use, and for homes the plot and house prices, materials, radius, view distance and spacing.

## How it works

Camp pieces are ordinary 3.3.5a game objects in a phase of their own. Players near a camp get that phase added, so they see the camp and the normal world together; everyone else does not see it. Camps closer than 600 yards use different phase bits (20 to 31 by default). Camps and pieces live in the characters database (`hh_camp`, `hh_camp_prop`, `hh_home`), not in the world database, so a world database reimport keeps them.

## Roadmap

1. **Camp** (0.1)
2. **House in the world** (0.2, with the game's own buildings; retail houses need CoA64's retail building loader)
3. Interior and editor: rooms behind the door, decor, gizmo
4. Progression: from camp to estate, materials, a builders' guild
5. Use and residents: workshops, garden, storage, a stall where bots buy, hired NPCs
6. Neighborhoods as an option

## Credits

- The open-world phasing follows the Warband Camp of [WOW Legends](https://github.com/WOWLegendsHQ/wow-legends-community) (AGPL-3.0).
- The add-on protocol follows [ilusixn Dev Menu](https://github.com/ilusixn/ilusixn-dev-menu), used with permission.
- Houses will build on Esteria's housing by Zach ([EsteriaWoW](https://github.com/STRHercules/EsteriaWoW), [wowdecomp](https://github.com/STRHercules/wowdecomp)), used with permission.

## License

GNU AGPL 3.0, see LICENSE.
