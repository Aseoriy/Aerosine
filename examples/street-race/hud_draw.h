// Draws the race. Nothing in here knows the rules: it gets a View (plain numbers) and draws it, so you can change the look
// without breaking the race, and the race without breaking the look.
#pragma once
#include "kerosene_addon.h"
#include "track.h"

struct GateView {           // a gate in the world
    float x, y, z;          // the middle of the road, on the ground
    float heading;          // radians, the way you drive through it
    float half_width;       // metres from the middle to a post
    float meters;           // from the player's car
};
struct ResultRow { char label[24]; char value[24]; uint32_t color; };

struct View {
    double race_time = 0;               // seconds
    int gate = 0, gates = 0;            // passed, all
    float progress = 0, ghost = -1;     // 0..1 of the way. ghost -1: no ghost
    float split = 0, split_age = -1;    // seconds against the ghost (below 0 is faster), and how long ago. -1: never
    float bearing = 0, meters = 0;      // to the next gate: degrees clockwise from straight ahead, metres
    float speed = 0;  bool mph = false; // in the unit that's shown
    float rpm = -1, redline = 0.86f;    // 0..1 of the dial. rpm -1: this car's engine can't be read
    int gear = 0;                       // -1 reverse, 0 not known
    float nitro = 0;  bool boosting = false;
    bool nitro_ready = false;  // enough for one push
    int streak = 0;
    char pop[40] = "";  float pop_age = -1;  int pop_points = 0;
    float count = -1;                   // 3..0 before the start, 0..-1 is GO
    float wrong_way = -1;               // seconds you've been going the wrong way
    GateView next[2] = {};  int next_count = 0;
    GateView passed = {};   float passed_age = -1;
    P3 rival = {};          bool rival_shown = false;  // the ghost, in the world
    // results
    float result_age = -1;  double time = 0, best = 0;  int medal = 3;  bool record = false;  int points = 0;
    char track[40] = "";    ResultRow rows[4] = {};
    KeroTexture photo = 0;  float photo_w = 0, photo_h = 0;  // its size in pixels
};

void hudInit(const KeroseneApiV1* api, KeroTexture sheet);
void drawStrip(const View& v, const KeroHudFrameV1* f);     // 640 x 150, top
void drawDash(const View& v, const KeroHudFrameV1* f);      // 330 x 300, bottom right
void drawCallouts(const View& v, const KeroHudFrameV1* f);  // 900 x 420, middle
void drawWorld(const View& v, const KeroHudFrameV1* f);     // the whole window
void drawResults(const View& v, const KeroHudFrameV1* f);   // 860 x 484, middle
struct PhoneView {  // what the phone shows: at most 8 tracks at once
    int tab = 0, row = 0; const char* tracks[8] = {}; const char* lengths[8] = {}; const char* bests[8] = {}; int medals[8] = {}; int count = 0; bool racing = false; };
void drawPhone(const PhoneView& p, const View& v, const KeroHudFrameV1* f);  // 512 x 1024
