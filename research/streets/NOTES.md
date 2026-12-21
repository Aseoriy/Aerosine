# Street names (2026-12-19, game 1.0.2.1)

Goal: show the street you're on, GTA V style, and name map markers after streets. [run] in a ViceHook plugin under
larp-more-better and VODKA. More notes: https://github.com/DarthPotato/gta6-mod-research

## From a spot to a street's name
- `PATHFIND::GET_STREET_NAME_AT_COORD(Vector3 pos, Any* street, Any* crossing)` (`0x4B3E1B3FD14BEF8D`) writes two
  32-bit codes into the two buffers: the street, and at a junction the crossing street. Off the road both are 0; at
  a junction it may give only the crossing. [run]
- A code is the joaat of a road's key in `common.rpf/data/levels/americas/locationnamelookups.meta`, `<RoadNames>`:
  `<Item key="CustomEntity19_2030"><Name>STREET_SHOREDRIVE_NAME</Name></Item>`, so joaat("CustomEntity19_2030") is
  Shore Drive's code. 409 roads, every one with a text; 71 codes from a drive in game all matched. [archive] [run]
- The road's `<Name>` is a text key: joaat(`STREET_SHOREDRIVE_NAME`) is its label in `global.zldbmt`. [archive]
- The codes are **not** text labels and aren't in the usual name lists: a map marker named with a code shows nothing.
  Named with the road's text key (ViceHook `mapMarkerName(id, joaat("STREET_..._NAME"))`), it shows the street name
  on the pause map. [run]
- The same file has `<LocationNames>`, `<InteriorNames>` (for example `LOCATION_JASONS_HOUSE_NAME`) and
  `<RiverNames>`. [archive]
- No native turns a label into text, so a plugin that draws the name itself needs a table built from the game's
  text (for example with `vicerpf lang export`).
