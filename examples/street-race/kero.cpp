// Teaches: ask before you use a new call, and tell the player why something doesn't work.
// What each function is for is in the .h file of the same name.
#include "kero.h"

#include <chrono>
#include <cstdarg>
#include <cstdio>

namespace kero {
const KeroseneApiV1* api = nullptr;
void* ctx = nullptr;
double (*clock)() = [] { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); };

namespace {
// The names are from the has_feature list in docs/ADDONS.md. The order is the one of Part in kero.h.
struct Row { const char* name; const char* title; };
constexpr Row kRows[] = {
    {"marker", "Gates on the map"}, {"marker_look", "Colours on the map"}, {"game_objective", "What to do, in the game's own text"},
    {"game_subtitle", "The starter's words"}, {"game_notice", "Short news lines"}, {"game_hint", "Help in the corner"},
    {"game_prompt", "Buttons: Race Again, Close"}, {"sound", "Sounds in the world"}, {"radio_station", "Race Music"},
    {"vehicle_handling", "Race Tuning and nitro"}, {"vehicle_plate", "The race car's license plate"},
    {"vehicle_siren_traffic", "Traffic Stops for You"}, {"game_value", "Revs, gear and top speed"}, {"world_list", "Near-Miss Points"},
    {"entity_owner", "Telling other mods it's our car"}, {"spawn_budget", "Room for the crowd"}, {"ped_bone_turn", "The starter's arm"},
    {"ped_body", "A different body for everyone"}, {"weapon_give", "The starting pistol"}, {"weapon_ammo", "An empty starting pistol"},
    {"picture_value", "The flash at GO"}, {"screenshot", "Photo Finish"}, {"draw_gradient", "Smooth colours on the screen"},
    {"draw_image_part", "Icons and medals"}, {"phone_app", "The phone app"},
};
static_assert(sizeof kRows / sizeof kRows[0] == kParts, "kRows and Part must have the same parts, in the same order");
bool g_can[kParts];
char g_why[kParts][256];
}  // namespace

void start(const KeroseneApiV1* table) {
    api = table, ctx = table->context;
    // has_feature itself is new in 1.4. KEROSENE_API_HAS looks whether this Kerosene's table is long enough to have it: ask that first,
    // or an older Kerosene jumps into nowhere.
    const bool ask = KEROSENE_API_HAS(api, has_feature);
    for (int i = 0; i < kParts; ++i) {
        snprintf(g_why[i], sizeof g_why[i], "This needs Kerosene 0.15.0 or newer.");
        // NO is 0. YES and UNKNOWN both mean: go ahead, and look at what the call returns.
        g_can[i] = ask && api->has_feature(ctx, kRows[i].name, g_why[i], sizeof g_why[i]) != KEROSENE_FEATURE_NO;
    }
}
bool can(Part p) { return g_can[p]; }
const char* title(Part p) { return kRows[p].title; }
const char* why(Part p) { return g_can[p] ? "" : g_why[p]; }

void log(const char* format, ...) {
    char line[512];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof line, format, args);
    va_end(args);
    api->log(ctx, KEROSENE_LOG_INFO, line);
}
std::string folder() {
    char path[1024];
    return api->get_data_dir(ctx, path, sizeof path) == KEROSENE_OK ? path : "";
}
}  // namespace kero
