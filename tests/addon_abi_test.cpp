// The addon API's table (include/kerosene_addon.h) only grows at its end: an addon built for 1.0 to 1.3 finds every call
// where it was. Each version's last call and size, as released. A new call goes after the last one; never change a number.
#include "kerosene_addon.h"

#include <cstdio>

#define ENDS_AT(call, bytes) \
    static_assert(offsetof(KeroseneApiV1, call) + sizeof(void*) == (bytes), "the addon API table moved: " #call)

ENDS_AT(item_set_saved, 320);  // 1.1 (Kerosene 0.10.0) ended here
ENDS_AT(get_player_position, 376);  // 1.2 (Kerosene 0.12.1)
ENDS_AT(addon_info, 832);     // 1.3 (Kerosene 0.13.5 to 0.14.5) ended here
ENDS_AT(get_game_dir, 832 + 8);   // 1.4: the first call
ENDS_AT(get_tools_dir, 832 + 16);  // 1.4: the second
ENDS_AT(has_feature, 832 + 24);    // 1.4: the third
ENDS_AT(vehicle_handling_get, 832 + 32);
ENDS_AT(vehicle_handling_set, 832 + 40);
ENDS_AT(vehicle_handling_reset, 832 + 48);
ENDS_AT(vehicle_plate_get, 832 + 56);
ENDS_AT(vehicle_plate_set, 832 + 64);
ENDS_AT(vehicle_siren_traffic, 832 + 72);
ENDS_AT(marker_add, 832 + 80);
ENDS_AT(marker_add_entity, 832 + 88);
ENDS_AT(marker_move, 832 + 96);
ENDS_AT(marker_look, 832 + 104);
ENDS_AT(marker_remove, 832 + 112);
ENDS_AT(game_show, 832 + 120);
ENDS_AT(game_hide, 832 + 128);
ENDS_AT(game_poll, 832 + 136);
ENDS_AT(game_info, 832 + 144);
ENDS_AT(sound_play_at, 832 + 152);
ENDS_AT(sound_move, 832 + 160);
ENDS_AT(sound_volume, 832 + 168);
ENDS_AT(sound_stop, 832 + 176);
ENDS_AT(sound_is_playing, 832 + 184);
ENDS_AT(radio_station_add, 832 + 192);
ENDS_AT(radio_station_tune, 832 + 200);
ENDS_AT(radio_station_now, 832 + 208);
ENDS_AT(radio_station_remove, 832 + 216);
ENDS_AT(world_list, 832 + 224);
ENDS_AT(entity_owner_set, 832 + 232);
ENDS_AT(entity_owner_get, 832 + 240);
ENDS_AT(spawn_budget, 832 + 248);
ENDS_AT(picture_preset_set, 832 + 256);
ENDS_AT(picture_preset_clear, 832 + 264);
ENDS_AT(picture_preset_state, 832 + 272);
ENDS_AT(picture_value_get, 832 + 280);
ENDS_AT(picture_value_set, 832 + 288);
ENDS_AT(picture_value_clear, 832 + 296);
ENDS_AT(ped_body_get, 832 + 304);
ENDS_AT(ped_body_set, 832 + 312);
ENDS_AT(ped_body_clear, 832 + 320);
ENDS_AT(ped_body_info, 832 + 328);
ENDS_AT(ped_bone_turn, 832 + 336);
ENDS_AT(ped_bone_move, 832 + 344);
ENDS_AT(ped_bone_scale, 832 + 352);
ENDS_AT(ped_bone_clear, 832 + 360);
ENDS_AT(ped_worn_list, 832 + 368);
ENDS_AT(ped_worn_equip, 832 + 376);
ENDS_AT(ped_worn_remove, 832 + 384);
ENDS_AT(ped_worn_clear, 832 + 392);
ENDS_AT(game_value_get, 832 + 400);
ENDS_AT(game_value_set, 832 + 408);
ENDS_AT(game_value_clear, 832 + 416);
ENDS_AT(game_value_info, 832 + 424);
ENDS_AT(phone_app_add, 832 + 432);
ENDS_AT(phone_app_remove, 832 + 440);
ENDS_AT(phone_app_open, 832 + 448);
ENDS_AT(phone_app_close, 832 + 456);
ENDS_AT(phone_app_redraw, 832 + 464);
ENDS_AT(phone_is_open, 832 + 472);
ENDS_AT(weapon_find, 832 + 480);
ENDS_AT(weapon_give, 832 + 488);
ENDS_AT(weapon_list, 832 + 496);
ENDS_AT(weapon_ammo_get, 832 + 504);
ENDS_AT(weapon_ammo_set, 832 + 512);
ENDS_AT(weapon_stat_get, 832 + 520);
ENDS_AT(weapon_stat_set, 832 + 528);
ENDS_AT(weapon_stat_clear, 832 + 536);
ENDS_AT(wheel_item_add, 832 + 544);
ENDS_AT(wheel_item_remove, 832 + 552);
ENDS_AT(screenshot, 832 + 560);
ENDS_AT(screenshot_state, 832 + 568);
ENDS_AT(draw_gradient, 832 + 576);
ENDS_AT(draw_image_part, 832 + 584);
static_assert(sizeof(KeroWeaponV1) == 84 && offsetof(KeroWeaponV1, name) == 20 && sizeof(KeroPhoneSelectEventV1) == 12 && sizeof(KeroPedDressedEventV1) == 24, "the 1.4 weapon and event structs have no holes");
static_assert(offsetof(KeroGameValueV1, low) == 16 && offsetof(KeroGameValueV1, name) == 32 && sizeof(KeroGameValueV1) == 96, "KeroGameValueV1 has no holes");
static_assert(KEROSENE_ADDON_ABI_MAJOR == 1 && KEROSENE_ADDON_ABI_MINOR >= 4, "addon API 1.4 or later");

int main() {
    // KEROSENE_API_HAS says no for a 1.3 Kerosene's smaller table, and yes for this one
    KeroseneApiV1 api{};
    api.size = 832;
    const bool old = KEROSENE_API_HAS(&api, addon_info) && !KEROSENE_API_HAS(&api, get_game_dir) && !KEROSENE_API_HAS(&api, get_tools_dir) && !KEROSENE_API_HAS(&api, has_feature);
    api.size = sizeof api;
    const bool now = KEROSENE_API_HAS(&api, get_game_dir) && KEROSENE_API_HAS(&api, get_tools_dir) && KEROSENE_API_HAS(&api, has_feature);
    if (!old || !now) std::printf("KEROSENE_API_HAS: 1.3 table %s, this table %s\n", old ? "ok" : "WRONG", now ? "ok" : "WRONG");
    else std::printf("addon_abi_test: all passed\n");
    return old && now ? 0 : 1;
}
