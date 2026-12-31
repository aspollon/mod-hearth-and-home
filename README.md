# Hearth & Home

A home of your own in the open world of a Conquest of Azeroth (AzerothCore 3.3.5a) realm. Walk to a place you like, pitch a **camp**, buy the ground as your **plot** and build a **house** on it. Rooms, a house editor and retail houses follow in later releases ([plan](#roadmap)).

Made for [AFK Realm](https://github.com/aspollon/AFK-Realm), which builds it in and hands the add-on to the game. It works on any AzerothCore realm too.

## Camps

- **Anywhere in the open world.** Open the add-on with `/camp` or the minimap button, walk to a spot, press *Check this spot* and *Pitch camp here*. A camp costs 15 gold and starts with a tent and a fire to cook on.
- **Furnish it.** Stand in your camp and press *Decorate*: the *Camp* category of the editor's chest holds about 40 pieces of camp gear with a 3D preview and a small price: tents, fires, lanterns, tables, crates, barrels, banners, fences, flowers and more. Pick one and set it down where you click.
- **Arrange it.** Click a placed piece to pick it up again, or select it and move and turn it with the gizmo; undo and redo work as in the house.
- **Rest by the fire.** Standing by a fire in any camp rests you like an inn. The cooking fire works for Cooking.
- **Travel home.** *Travel to camp* takes you back, once every 30 minutes, never out of combat or an instance.
- **Move or break camp.** *Move camp here* carries the whole camp to where you stand for 1 gold. *Break camp* removes it.
- **Everyone sees it.** Players passing within 40 yards see your camp; the rest of the world stays as it is.

Not allowed: cities, towns, sanctuaries, instances, water, indoors, within 40 yards of quest givers, trainers, vendors, flight masters and other service NPCs, and within 60 yards of another camp. One camp per account.

## Camp and home

- **Camp.** A camp kit costs 15 gold once. Pitch it anywhere in the open world, pack it up when you move on and pitch it somewhere else - free, with everything you built in it. Sitting by a fire rests you like an inn.
- **Plots.** In the *Plots* tab, buy the land you stand on as a plot for 100 gold. A plot is yours for good, separate from your camp: 45 yards wide, 120 pieces, seen from 120 yards, and you rest anywhere on it like in an inn. You can own up to 3 plots (a setting); each keeps 100 yards from other camps and plots. Travel to each from the list, or give one up.
- **Expand.** Standing on a plot, the *Plots* tab expands it by 15 yards at a time, as long as the land around is free (50 gold, then 100, 150 ...). If only a part of that is free, it grows as far as it can for that part of the price; if nothing is, it says what is in the way and where. Your own plots and camp may lie right next to it. A bigger plot holds more pieces; by default there is no upper limit but the neighbours.
- **Decor.** The *Outdoor Decor* category holds the world's own decor - trees and plants, rocks, fountains and wells, fences and paths, lamps and torches, furniture, banners and statues, crates and tools - sorted by kind and by people, for camps and plots alike. Priced by size (20 silver per yard).
- **Buildings.** On a plot, the *Buildings* category offers the game's own buildings - about every whole building WotLK has, sorted by kind (homes, towers and walls, bridges, farm and craft, halls and temples, other) and by people (Human, Orc, Tauren, Troll, Dwarf, Night Elf, Undead, Northrend ...). Place as many as the plot holds; the editor shows each one where it will stand before you click. The price follows the size (2 gold per yard). Build a farmstead, a village or a fortress; a dwelling names the plot in your list and shortens the trip home to 10 minutes.

- **Building together.** *Share* next to a plot in the *Plots* tab lets other players build there too - type the name of any of their characters, and their whole account may build, arrange, remove, expand and travel there (up to 10 builders per plot, a setting). The plot appears in their list with your name; they can leave it, you can take the right back. Only the owner can give a plot up. Camps stay personal.

- **World home (Esteria's, 0.9.9).** One retail house per account, placed anywhere allowed in the open world (`/worldhome`, or *World Home* in the Neighborhood window): ground, water, slope and spacing are checked, a preview shows where it stands, it can be nudged, turned and sized. A weekly upkeep is paid from the home's coffer; wear is mended with building materials; unpaid, it locks and is packed up after some weeks. Your homes show on the minimap. GMs place apartment buildings (`.apartment add`), where players rent a unit as their world home. Settings: `HearthAndHome.WorldHome.*` and `HearthAndHome.Apartment.*`. Lockpicking from Esteria needs its City Watch and stays off; Esteria's own house models (StarCraft, floating islands) are not part of it.
- **Retail house (first stage, 0.7).** Standing on a plot, *Enter the house* in the *Plots* tab takes you into the plot's house: an instance of its own with retail rooms - a catalogue of about 2,800 retail decor pieces with 3D previews, a gizmo to move, turn and scale, and the room planner to add rooms. The owner and the plot's builders may edit; visitors come in if the owner lets them. Retail exteriors stand under *Retail Houses* (17 styles, 50 gold): placed on a plot, the house goes up from all its retail pieces, and its front door leads inside too. *House style* changes its walls, roof, door and windows. The extras come along: household services, storage chest, crafting stations and the House Hearthstone, player shops, training dummies and portals, trophies and displays - as decor in the house catalogue. Houses stand on a map of their own, *Home* (2783): empty, with no terrain and no walls but the house's own, which AFK Realm's client patch adds to the game. Needs CoA64 with the housing extension (December 2026 or newer) and the realm's `HearthAndHome.Interior.Enable`; the retail models load from Blizzard's servers on each player's computer.

- **One editor everywhere (0.8).** The house editor builds the camp and the plots too: stand in your camp or on a plot and press *Decorate* at the top of the screen (or type `/hh`). Its chest holds the camp pieces, the buildings, the outdoor decor, the retail houses and the retail decor, each with its price; place, move, turn and remove with the gizmo, undo and redo. Camp and plot management (pitch, pack, travel, buy, expand, builders) is in the *Hearth & Home* window: the minimap button, the house button on the editor's bar, or `/hh` anywhere else. Needs CoA64.

Prices are settings; materials can be required on top (off by default). Plots from version 0.2 become plots of their own on the first start of 0.3.

## Install

With AFK Realm: Modules › Modules by AFK Realm › Hearth & Home. AFK Realm builds it in and copies the add-on into your game.

By hand:

1. Clone into `modules/mod-hearth-and-home` of your AzerothCore source, re-run CMake and build.
2. Copy `conf/mod_hearth_and_home.conf.dist` next to your other module configs (optional, the defaults work).
3. Apply `patches/core-housing.patch` to the core (the house messages and instances).
4. Copy `client/AddOns/HearthAndHome` and `client/AddOns/EsteriaHousing` (empty: it retires the old add-on) into `World of Warcraft/Interface/AddOns/` of every player.

The module creates its camp tables in the characters database on the first start; the house tables and the retail catalogue come with `data/sql` (applied by the core's database updater). `data/sql/uninstall-characters.sql` removes them again.

## Settings

All in `mod_hearth_and_home.conf`: prices, the number of pieces per camp, the camp and view radius, distances to other camps and service NPCs, resting, the travel cooldown, the phase bits camps use, and for homes the plot and house prices, materials, radius, view distance and spacing.

## How it works

Camp pieces are ordinary 3.3.5a game objects in a phase of their own. Players near a camp get that phase added, so they see the camp and the normal world together; everyone else does not see it. Camps closer than 600 yards use different phase bits (20 to 31 by default). Camps and pieces live in the characters database (`hh_camp`, `hh_camp_prop`, `hh_kit`, `hh_plot`, `hh_plot_prop`, `hh_plot_helper`), not in the world database, so a world database reimport keeps them.

## Roadmap

1. **Camp** (0.1)
2. **House in the world** (0.2, with the game's own buildings; retail houses need CoA64's retail building loader)
3. Interior and editor: rooms behind the door, decor, gizmo (0.7: the interior, the retail exterior on the plot and Esteria's extras; next: choosing the exterior's parts, the retail NPC looks)
4. Progression: from camp to estate, materials, a builders' guild
5. Use and residents: workshops, garden, storage, a stall where bots buy, hired NPCs
6. Neighborhoods as an option

## Credits

- The open-world phasing follows the Warband Camp of [WOW Legends](https://github.com/WOWLegendsHQ/wow-legends-community) (AGPL-3.0).
- The add-on protocol follows [ilusixn Dev Menu](https://github.com/ilusixn/ilusixn-dev-menu), used with permission.
- Houses will build on Esteria's housing by Zach ([EsteriaWoW](https://github.com/STRHercules/EsteriaWoW), [wowdecomp](https://github.com/STRHercules/wowdecomp)), used with permission.

## License

GNU AGPL 3.0, see LICENSE.
