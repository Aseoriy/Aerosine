// Kerosene API Test: an addon as people built it for an older Kerosene. build.bat makes three from this one file, each with the
// header of its time (old_api\1.1, 1.2 and 1.3: as released, never to be changed). Each makes every call that header had (but unregister_addon) and
// says in old_addon_result whether it got the answers that header promises. API Test asks each of the three.
//
// The 1.1 one says it needs only 1.0: both came with Kerosene 0.10.0, in one header.
#include "kerosene_addon.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <string>

#if KEROSENE_ADDON_ABI_MINOR == 1
#define OLD_ID "kerosene.apitest.old1"
#define OLD_NAME "API Test 1.1"
#define OLD_NEEDS 0
#elif KEROSENE_ADDON_ABI_MINOR == 2
#define OLD_ID "kerosene.apitest.old2"
#define OLD_NAME "API Test 1.2"
#define OLD_NEEDS 2
#else
#define OLD_ID "kerosene.apitest.old3"
#define OLD_NAME "API Test 1.3"
#define OLD_NEEDS 3
#endif

namespace {
const KeroseneApiV1* A;
void* C;
int g_checks = 0, g_ticks = 0, g_jobs = 0;
std::string g_wrong;
bool g_done = false;

void ok(bool good, const char* what) {
    ++g_checks;
    if (good) return;
    g_wrong += (g_wrong.empty() ? "" : "; ") + std::string(what);
    A->log(C, KEROSENE_LOG_ERROR, (std::string("not as it was: ") + what).c_str());
}
#define OK(call) ok(A->call == KEROSENE_OK, #call)
#define IS(call, want) ok(A->call == (want), #call " is " #want)
#define NOT0(call) ok(A->call != 0, #call)

std::string g_result;  // "busy", "ok", "not drawn", or what was wrong: API Test asks for it

void KEROSENE_CALL press(void*) {}
void KEROSENE_CALL number(void*, int32_t) {}
void KEROSENE_CALL real(void*, float) {}
void KEROSENE_CALL words(void*, const char*) {}
void KEROSENE_CALL live(void*, char* out, uint32_t cap) { if (cap) *out = 0; }
void KEROSENE_CALL event(void*, const KeroEventV1*) {}

void pages() {  // 1.0 and 1.1
    const KeroMenu m = A->menu_create(C, OLD_NAME), two = A->menu_create(C, OLD_NAME " 2");
    static const char* const opts[] = {"a", "b", "c"};
    ok(m && two, "menu_create");
    OK(menu_set_visible(C, two, 0));
    const KeroItem a = A->add_action(C, m, "Action", "", press, nullptr), t = A->add_toggle(C, m, "Toggle", "", 1, number, nullptr),
                   i = A->add_int(C, m, "Int", "", 5, 0, 10, 1, "%d s", number, nullptr), f = A->add_float(C, m, "Float", "", 0.5f, 0, 1, 0.1f, "%.1f", real, nullptr),
                   l = A->add_list(C, m, "List", "", opts, 3, 1, number, nullptr), s = A->add_text_input(C, m, "Text", "", nullptr, "x", words, nullptr);
    ok(a && t && i && f && l && s, "a row of every kind");
    NOT0(add_link(C, m, "Link", "", two));
    NOT0(add_info(C, m, "Info", "", live, nullptr));
    NOT0(add_header(C, m, "Header"));
    OK(item_set_label(C, a, "Action 2"));
    OK(item_set_badge(C, a, KEROSENE_BADGE_EXP));
    OK(item_set_toggle(C, t, 0));
    OK(item_set_int(C, i, 99));  // past the most: the most, as ever
    OK(item_set_float(C, f, 0.7f));
    OK(item_set_list(C, l, 2));
    OK(item_set_text(C, s, "y"));
    OK(item_set_visible(C, a, 0));
    OK(item_set_description(C, a, "d"));
    OK(item_set_saved(C, i, 0));
    IS(item_set_int(C, a, 1), KEROSENE_BAD_HANDLE);
    IS(item_set_badge(C, a, 7), KEROSENE_BAD_HANDLE);
    IS(add_int(C, m, "x", "", 0, 2, 1, 1, "%d", number, nullptr), 0u);
    OK(item_remove(C, a));
    IS(item_remove(C, a), KEROSENE_BAD_HANDLE);
    OK(menu_clear(C, m));
    IS(item_set_toggle(C, t, 1), KEROSENE_BAD_HANDLE);
    NOT0(add_info(C, m, "What This Is", "An addon as built for an older Kerosene. API Test checks that it still works.", live, nullptr));
}
void rest11() {
    A->notify(C, nullptr);
    A->log(C, KEROSENE_LOG_INFO, "started");
    const int32_t sub = A->subscribe(C, KEROSENE_EVENT_CLEAN_MODE_CHANGED, event, nullptr);
    ok(sub > 0, "subscribe");
    OK(unsubscribe(C, sub));
    IS(unsubscribe(C, sub), KEROSENE_BAD_HANDLE);
    char dir[600], tiny[4];
    OK(get_data_dir(C, dir, sizeof dir));
    IS(get_data_dir(C, tiny, sizeof tiny), KEROSENE_LIMIT);
    ok((A->get_state(C) & ~7u) == 0, "get_state has only the flags it had");
    IS(add_data(C, 9, "x", "x", 0), KEROSENE_BAD_ARG);
    IS(add_location(C, "", 1, 2, 3, "", "", ""), KEROSENE_BAD_ARG);
#ifdef OLD_ADDS_DATA  // only in tests\undo_addons_test.cpp: in the game these would be in the player's lists
    OK(add_data(C, KEROSENE_DATA_VEHICLE, "Old", "buffalo", 0));
    OK(add_data(C, KEROSENE_DATA_SCENARIO, nullptr, "Old", 5));
    OK(add_location(C, "Old", 1, 2, 3, nullptr, nullptr, nullptr));
#endif
}
#if KEROSENE_ADDON_ABI_MINOR >= 2
void spawns(bool job) {
    uint64_t e[2] = {1, 1};
    const int32_t want = job ? KEROSENE_BAD_ARG : KEROSENE_NOT_IN_JOB;  // model 0: nothing is made
    IS(spawn_vehicle(C, 0, 0, 0, 0, 0, e), want);
    IS(spawn_ped(C, 0, 0, 0, 0, 0, e), want);
    IS(spawn_object(C, 0, 0, 0, 0, 0, e), want);
    ok(!e[0] && !e[1], "the handle is zeroed");
    IS(delete_spawned(C, e), KEROSENE_BAD_ARG);
}
void rest12() {
    float at[4];
    const int32_t r = A->get_player_position(C, at);
    ok(r == KEROSENE_OK || r == KEROSENE_ERROR, "get_player_position");
    NOT0(model_key(C, "buffalo"));
    IS(model_kind(C, 0), -1);
}
#endif
#if KEROSENE_ADDON_ABI_MINOR >= 3
int32_t KEROSENE_CALL twice(void*, const KeroCallV1* c) {
    char n[16];
    A->json_get(C, c->json, "n", n, sizeof n);
    return A->call_reply(C, c, (std::string("{\"n\":") + n + n + "}").c_str());
}
KeroHud g_hud = 0, g_drawHud = 0;
KeroTexture g_pic = 0;
bool g_drawn = false;
void KEROSENE_CALL draw(void*, const KeroHudFrameV1* f) {
    if (g_drawn) return;
    g_drawn = true;
    ok(f->size >= sizeof(KeroHudFrameV1) && f->width == 100, "the draw function's frame");
    const float p[6] = {0, 0, 9, 0, 9, 9};
    KeroBoxStyleV1 b;
    memset(&b, 0, sizeof b);
    b.size = sizeof b, b.fill = 1;  // see-through, as all of it here
    KeroTextStyleV1 t = KEROSENE_TEXT_STYLE(20, 1);
    A->draw_rect(C, 0, 0, 9, 9, 1), A->draw_box(C, 0, 0, 9, 9, &b), A->draw_line(C, 0, 0, 9, 9, 1, 1), A->draw_lines(C, p, 3, 1, 1, 0), A->draw_poly(C, p, 3, 1);
    A->draw_circle(C, 9, 9, 5, 0, 1), A->draw_arc(C, 9, 9, 5, 1, 0, 90, 1), A->draw_text(C, 0, 0, "x", 20, 1, 0), A->draw_text_ex(C, 0, 0, "x", &t);
    A->clip_begin(C, 0, 0, 9, 9, 0), A->draw_image(C, g_pic, 0, 0, 9, 9, 0.01f), A->draw_image_glow(C, g_pic, 0, 0, 9, 9, 1), A->clip_end(C);
    float at[3] = {0, 0, 0}, xy[2];
    A->world_to_screen(C, at, xy);
}
void rest13() {
    KeroHudDescV1 d;
    memset(&d, 0, sizeof d);
    d.size = sizeof d, d.id = "old", d.name = OLD_NAME, d.width = 100, d.height = 50, d.draw = draw;
    g_drawHud = A->hud_create(C, &d);
    ok(g_drawHud != 0, "hud_create");
    IS(hud_create(C, &d), 0u);  // the same id twice
    d.id = "old.2", g_hud = A->hud_create(C, &d);
    KeroHudInfoV1 hi;
    hi.size = sizeof hi;
    OK(hud_get_info(C, g_hud, &hi));
    OK(hud_set_visible(C, g_hud, 0));
    OK(hud_set_size(C, g_hud, 50, 50));
    OK(hud_redraw(C, g_hud));
    OK(hud_remove(C, g_hud));
    KeroTextStyleV1 t = KEROSENE_TEXT_STYLE(20, 0xFFFFFFFF);
    float h = 0;
    ok(A->measure_text(C, "Hello", &t, &h) > 0 && h > 0, "measure_text");
    const uint32_t px[4] = {1, 2, 3, 4};
    uint32_t wh[2] = {0, 0};
    g_pic = A->texture_create(C, 2, 2, px);
    OK(texture_update(C, g_pic, 1, 2, px));
    OK(texture_size(C, g_pic, wh));
    ok(wh[0] == 1 && wh[1] == 2, "texture_size follows");
    IS(texture_load(C, "no such file.png"), 0u);
    IS(font_load(C, "no such folder"), 0u);
    IS(texture_release(C, 0), KEROSENE_BAD_HANDLE);
    KeroHotkeyDescV1 k;
    memset(&k, 0, sizeof k);
    k.size = sizeof k, k.id = "old", k.name = OLD_NAME;
    const KeroHotkey key = A->register_hotkey(C, &k);
    ok(key != 0, "register_hotkey");
    KeroHotkeyInfoV1 ki;
    ki.size = sizeof ki;
    OK(hotkey_get_info(C, key, &ki));
    OK(hotkey_set_enabled(C, key, 0));
    IS(hotkey_state(C, key), 0u);
    const KeroMenu m = A->menu_create(C, OLD_NAME " 3");
    A->menu_set_visible(C, m, 0);
    NOT0(add_hotkey_row(C, m, key));
    OK(hotkey_remove(C, key));
    A->key_state(C, 'W'), A->key_modifiers(C);
    char b[64];
    ok(A->input_name(C, 'W', 0, 0, b, sizeof b) == 1 && !strcmp(b, "W"), "input_name");
    A->text_typed(C, b, sizeof b);
    KeroPadStateV1 pad;
    pad.size = sizeof pad;
    A->pad_state(C, &pad);
    KeroMouseStateV1 mouse;
    mouse.size = sizeof mouse;
    A->mouse_state(C, &mouse), A->mouse_in_hud(C, g_hud, nullptr);
    IS(input_capture(C, 0), 0u);
    IS(block_key(C, 0), KEROSENE_BAD_ARG);
    KeroWorkshopInfoV1 w;
    w.size = sizeof w;
    A->get_workshop_info(C, &w);
    IS(open_workshop_page(nullptr, "x"), KEROSENE_NOT_ACTIVE);  // with our context it would open one
    OK(emit_event(C, "apitest.old", "{}"));
    IS(emit_event(C, "player_died", "{}"), KEROSENE_BAD_ARG);
    const int32_t sub = A->subscribe_named(C, "apitest.nothing", event, nullptr);
    ok(sub > 0 && A->unsubscribe(C, sub) == KEROSENE_OK, "subscribe_named");
    ok(A->json_quote(C, "a\"b", b, sizeof b) == 6 && !strcmp(b, "\"a\\\"b\""), "json_quote");
    ok(A->json_get(C, "{\"a\":[1,2]}", "a.1", b, sizeof b) == KEROSENE_JSON_NUMBER && !strcmp(b, "2"), "json_get");
    OK(publish(C, "apitest.old.twice", twice, nullptr));
    const char* r = nullptr;
    ok(A->call(C, "apitest.old.twice", "{\"n\":4}", &r) == KEROSENE_OK && r && !strcmp(r, "{\"n\":44}"), "call and call_reply");
    static const int table = 5;
    OK(publish_interface(C, "apitest.old.table", &table));
    ok(A->get_interface(C, "apitest.old.table") == &table, "get_interface");
    KeroServiceInfoV1 si;
    si.size = sizeof si;
    ok(A->service_info(C, "apitest.old.twice", &si) == KEROSENE_OK && si.kind == KEROSENE_SERVICE_FUNCTION && !strcmp(si.provider, OLD_ID), "service_info");
    OK(unpublish(C, "apitest.old.twice"));
    KeroAddonStatusV1 st;
    st.size = sizeof st;
    ok(A->addon_info(C, "kerosene", &st) == KEROSENE_OK && st.state == KEROSENE_ADDON_RUNNING, "addon_info");
    IS(has_addon(C, "kerosene >= 0.13.5"), 1);
}
#endif

void KEROSENE_CALL job(void*) {
#if KEROSENE_ADDON_ABI_MINOR >= 2
    spawns(true);
#endif
    ++g_jobs;
}
void KEROSENE_CALL tick(void*, double dt) {
    if (g_done) return;
    if (g_ticks >= 0 && ++g_ticks == 1) ok(dt >= 0 && dt < 60, "the tick's time");
    if (!g_jobs && g_ticks >= 0 && g_ticks < 1200) return;  // the worker may be busy with someone's spawn
    if (g_ticks != -1) ok(g_jobs == 1, "post_job ran the job once"), g_ticks = -1;
#if KEROSENE_ADDON_ABI_MINOR >= 3
    g_result = g_wrong.empty() ? "not drawn" : g_wrong;
    if (!g_drawn) return;  // widgets are off, or clean recording mode is on: until it is
    OK(hud_remove(C, g_drawHud));
    OK(texture_release(C, g_pic));
#endif
    g_done = true;
    g_result = g_wrong.empty() ? "ok" : g_wrong;
}
}  // namespace

#if KEROSENE_ADDON_ABI_MINOR >= 3
KEROSENE_ADDON_MANIFEST(OLD_ID, OLD_NAME, "1.0", OLD_NEEDS);
KEROSENE_ADDON_REQUIRES("kerosene >= 0.10.0");
#endif
#define OLD_EXPORT extern "C" __declspec(dllexport)
OLD_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out) {
    out->abi_major = 1, out->abi_minor = OLD_NEEDS;
    snprintf(out->id, sizeof out->id, "%s", OLD_ID);
    snprintf(out->name, sizeof out->name, "%s", OLD_NAME);
    snprintf(out->version, sizeof out->version, "1.0");
    return out->size == sizeof *out ? KEROSENE_OK : KEROSENE_ERROR;  // the struct is what it was
}
OLD_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api) {
    A = api, C = api->context;
    g_checks = g_ticks = g_jobs = 0, g_done = false, g_wrong.clear();  // switched off and on again, the file stays loaded
#if KEROSENE_ADDON_ABI_MINOR >= 3
    g_drawn = false;
#endif
    g_result = "busy";
    ok(api->size >= sizeof(KeroseneApiV1) && api->abi_major == 1 && api->abi_minor >= KEROSENE_ADDON_ABI_MINOR && api->init_reason <= 3, "the table's head");
    ok(api->kerosene_version && *api->kerosene_version, "kerosene_version");
    pages();
    rest11();
#if KEROSENE_ADDON_ABI_MINOR >= 2
    spawns(false);
    rest12();
#endif
#if KEROSENE_ADDON_ABI_MINOR >= 3
    rest13();
#endif
    OK(register_tick(C, tick, nullptr));
    OK(post_job(C, "old", job, nullptr));
    return KEROSENE_OK;
}
OLD_EXPORT void KEROSENE_CALL kerosene_addon_shutdown(void) {}
extern "C" __declspec(dllexport) const char* KEROSENE_CALL old_addon_result(void) { return g_result.c_str(); }
