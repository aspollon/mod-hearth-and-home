# Retail housing: port plan (from 2026-12-09)

Goal: Esteria's retail housing, but in the open world. A Hearth & Home plot carries the retail house's exterior; its
door leads into the house's own instance with rooms built from retail room pieces and decor placed with Esteria's
editor and gizmo. No neighborhood maps.

Sources (public): client `STRHercules/wowdecomp` branch `Esteria` (601e06ae): `Extensions/Housing`, `Addons/EsteriaHousing`,
`Engine/Source/Retail/RetailWmo.*`, `RetailTerrain.*`; server `STRHercules/EsteriaWoW` `modules/mod-esteria-housing`
(main 303d89d) plus its core hooks (`src/server/game/Handlers/EsteriaHousing*`, Opcodes, `MapInstanced.cpp`).

## Done

- CoA64 exe (patches 0001/0002, 2026-12-09): retail WMOs through the Retail source; the housing extension on CoA's
  module runtime (`CoA/Source/Modules/Housing/`, docs/2026-12-09-housing.md in CoA64).

## Opcodes (must match CoA64's HousingWire.h)

CMSG HELLO 0x533, CATALOG 0x534, EDIT 0x535, ENTER 0x536, ACTION 0x537 (free in CoA's server table, need handlers in
the core patch). SMSG HELLO 0x781, CATALOG 0x782, EDIT_ACK 0x783, STATE 0x784, PLOT 0x785, LAYOUT 0x786,
NEIGHBORHOOD 0x787, COMMERCE 0x788 (above NUM_MSG_TYPES 0x700, outbound only, like CoA's 0x90B).

## Server steps

1. Core patch `patches/core-housing.patch` (AFK applies it like mod-subclass): `EsteriaHousingHooks.h`,
   `EsteriaHousingHandler.cpp`, the five CMSG entries pointing at `HandleEsteriaHousingOpcode`
   (PROCESS_THREADUNSAFE, STATUS_LOGGEDIN), `MapInstanced::CreateInstanceForPlayer` asking the instance picker first.
   Leave out the MirrorImage hook until merchants come.
2. Module code: take `mod_esteria_housing.cpp`, `HousingRooms.h`, `HousingRules.h`, `HousingWire.h` (our numbers).
   Keep the neighborhood code inert at first (no neighborhood maps configured) and replace the entry points:
   - claiming: a Hearth & Home plot's owner gets a house (Claim) when they place a retail house exterior;
   - entering: the exterior's front door (go_..._front_door) and a Home-tab button send them into the instance;
   - leaving: the exit object returns them to the plot's door.
   Stub `EsteriaPerkFx` probes; BodyShape/RetailLook wire headers only matter for the .inc extras (later).
3. Interior map: Esteria uses 2783 (a retail map added to Map.dbc on both sides, loaded by RetailTerrain). First
   step here: map 35 (Stormwind Vault, an instanced map the client and server have) with the rooms 30 yd above its
   entry, as Esteria's Phase 1/2a did. 2783 later, with RetailTerrain and the Map.dbc rows.
4. Data: `housing_world_tables.sql`, the room kit / themes / stairs and the decor catalog from `housing_world.sql`
   (GameObject templates 9500000+, display rows 60000+ -> GameObjectDisplayInfo rows for `retail\<id>.m2/.wmo`,
   client and server: the client rows go into a patch MPQ that AFK installs, the server rows into its dbc).
   Characters: `housing_characters.sql` without the neighborhood tables' data.
5. Add-on: `Addons/EsteriaHousing` (editor, gizmo, layout); drop Neighborhood.lua's button or keep it hidden.
6. Exterior on the plot (Esteria's Exterior()/fixtures, spawned into the continent map in the plot's phase).
7. Extras one by one: household (.inc), commerce, adventure, collections.

## Checks per step

Build CoA64 (Chris), build the server via AFK, then in game: `/console housingEnabled 1`, the Logs (CoA log lines
"Housing: ...", RetailAssets.log for failed retail files), the server log lines "housing: ...".
