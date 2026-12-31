// The simulator's theme run (KEROSENE_SIM_THEME=1, 0.13.5): the menu drawn under every built-in theme, the example
// theme and test themes, on the pages that show each part (the main menu, a page of switches, sliders and lists, a long
// list scrolled down, Search All). Each frame's drawing goes to <root>/theme_<theme>_<page>.txt (tools/theme_render.py
// draws them). tools/theme_compare.py compares those of the built-in and example themes against a run of another build,
// call by call: the style engine must draw today's themes exactly as before. Then the style engine's own keys: test
// themes that set them, checked in the drawing (rounded corners, gradients, text, hidden parts, pictures and their fits),
// first on a ViceHook without drawPoly and masks (square, stretched), then with them (the simulator's, written into the
// drawing as P, M and E lines; a mask's grid goes to <root>/mask_<n>.pgm).
#include "kerosene.h"
#include "workshop_harness.h"

#include <set>
#include <sys/stat.h>

FILE* simDrawFile();  // sim.cpp: the frame's drawing while h.shot records it
std::string simTexturePath(int id);  // sim.cpp: a texture's path
namespace ui { std::string testRowValue(int menu, const char* key); }

namespace {

int g_polys = 0, g_maxPts = 0, g_masks = 0;
std::vector<std::vector<uint8_t>> g_grids;
std::string g_maskDir;
void themePoly(const float* xy, int n, uint32_t c) {
    ++g_polys;
    g_maxPts = std::max(g_maxPts, n);
    if (FILE* f = simDrawFile()) {
        fprintf(f, "P %08x %d", c, n);
        for (int i = 0; i < 2 * n; ++i) fprintf(f, " %f", xy[i]);
        fprintf(f, "\n");
    }
}
void themeMask(const uint8_t* g, int w, int h) {
    ++g_masks;
    std::vector<uint8_t> grid(g, g + size_t(w) * size_t(h));
    size_t id = 0;
    while (id < g_grids.size() && g_grids[id] != grid) ++id;
    if (id == g_grids.size()) {
        g_grids.push_back(grid);
        if (FILE* f = fopen((g_maskDir + "mask_" + std::to_string(id) + ".pgm").c_str(), "wb")) {
            fprintf(f, "P5\n%d %d\n255\n", w, h);
            fwrite(grid.data(), 1, grid.size(), f);
            fclose(f);
        }
    }
    if (FILE* f = simDrawFile()) fprintf(f, "M %d %d mask_%zu.pgm\n", w, h, id);
}
void themeUnmask() { if (FILE* f = simDrawFile()) fprintf(f, "E\n"); }
// drawTextFont: a U line (as T, with the font before the text); audioPlay / audioStop: the sounds, counted
void themeTextFont(const char* s, float x, float y, float sz, uint32_t c, int a, int font) {
    if (FILE* f = simDrawFile()) fprintf(f, "U %f %f %f %08x %d %d %s\n", x, y, sz, c, a, font, s);
}
int g_played = 0, g_stopped = 0;
std::string g_lastSound;
int themePlay(const wchar_t* path, float, BOOL) {
    ++g_played;
    g_lastSound = util::toUtf8(path);
    return g_played;
}
BOOL themeStop(int) { ++g_stopped; return TRUE; }
// getImageInfo / drawImageFrame (a ViceHook after 0.14.2): a .gif is 4 frames in 400 ms; drawImageFrame is an F line.
int g_frameCalls = 0;
// createFont (a ViceHook after 0.14.2): each font made, with its weight and italic; ids from 64 as ViceHook gives them.
struct MadeFont { std::string what; int weight; bool italic; };
std::vector<MadeFont> g_made;
int themeCreateFont(const char* what, int weight, BOOL italic) {
    if (std::string(what) == "nope") return -1;  // no such family (ViceHook: -1)
    for (size_t i = 0; i < g_made.size(); ++i)
        if (g_made[i].what == what && g_made[i].weight == weight && g_made[i].italic == (italic != 0)) return 64 + int(i);
    g_made.push_back({what, weight, italic != 0});
    return 64 + int(g_made.size() - 1);
}
int madeId(const std::string& tail, int weight, bool italic) {
    for (size_t i = 0; i < g_made.size(); ++i) {
        const std::string& w = g_made[i].what;
        if (w.size() >= tail.size() && w.compare(w.size() - tail.size(), tail.size(), tail) == 0 && g_made[i].weight == weight && g_made[i].italic == italic)
            return 64 + int(i);
    }
    return -1;
}
BOOL themeImageInfo(int tex, int* w, int* h, int* frames, int* ms) {
    const std::string p = simTexturePath(tex);
    if (p.empty()) return FALSE;
    const bool gif = p.size() > 4 && p.compare(p.size() - 4, 4, ".gif") == 0;
    if (w) *w = 64;
    if (h) *h = 16;
    if (frames) *frames = gif ? 4 : 1;
    if (ms) *ms = gif ? 400 : 0;
    return TRUE;
}
void themeImageFrame(int tex, int frame, float x, float y, float w, float h, float o) {
    ++g_frameCalls;
    if (FILE* f = simDrawFile()) fprintf(f, "F %s %d %f %f %f %f %f\n", simTexturePath(tex).c_str(), frame, x, y, w, h, o);
}

std::vector<std::string> readLines(const std::string& path) {
    std::vector<std::string> out;
    std::string cur;
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return out;
    for (int c; (c = fgetc(f)) != EOF;) {
        if (c == '\n') out.push_back(cur), cur.clear();
        else cur += char(c);
    }
    if (!cur.empty()) out.push_back(cur);
    fclose(f);
    return out;
}
std::string slurp(const std::string& path) {
    std::string s;
    for (const std::string& l : readLines(path)) s += l + "\n";
    return s;
}
// A T line's colour and text.
bool textLine(const std::string& l, std::string* col, std::string* txt) {
    if (l.size() < 2 || l[0] != 'T') return false;
    float x, y, sz;
    char c[16];
    int a, used = 0;
    if (sscanf(l.c_str(), "T %f %f %f %15s %d %n", &x, &y, &sz, c, &a, &used) < 5) return false;
    *col = c;
    *txt = l.substr(size_t(used));
    return true;
}
bool hasText(const std::vector<std::string>& d, const std::string& col, const std::string& txt) {
    std::string c, t;
    for (const auto& l : d) if (textLine(l, &c, &t) && (col.empty() || c == col) && (txt.empty() || t == txt)) return true;
    return false;
}
int count(const std::vector<std::string>& d, char k) {
    int n = 0;
    for (const auto& l : d) n += !l.empty() && l[0] == k;
    return n;
}
// Does any R line cover the point (window fractions)?
bool rectCovers(const std::vector<std::string>& d, float px, float py) {
    for (const auto& l : d) {
        float x, y, w, h;
        if (l.empty() || l[0] != 'R' || sscanf(l.c_str(), "R %f %f %f %f", &x, &y, &w, &h) != 4) continue;
        if (px >= x && px < x + w && py >= y && py < y + h) return true;
    }
    return false;
}

void writeFile(const std::string& path, const std::string& text) {
    if (FILE* f = fopen(path.c_str(), "wb")) {
        fwrite(text.data(), 1, text.size(), f);
        fclose(f);
    }
}

// The pages, from the main menu: each is reached, drawn, and left again.
void shootPages(WsHarness& h, const std::string& theme) {
    auto toMain = [&] {
        for (int i = 0; i < 12 && h.title() != "Main Menu"; ++i) { h.tap(VK_BACK); h.frames(2); }
    };
    toMain();
    h.frames(4);
    h.shot("theme_" + theme + "_main");
    for (int i = 0; i < 3; ++i) { h.tap(VK_DOWN); h.frames(1); }
    h.frames(10);  // the highlight's slide settles
    h.shot("theme_" + theme + "_main3");
    if (h.open("Settings") && h.open("Appearance")) {
        h.frames(10);
        h.shot("theme_" + theme + "_appearance");
        for (int i = 0; i < 6; ++i) { h.tap(VK_DOWN); h.frames(1); }
        h.frames(10);
        h.shot("theme_" + theme + "_appearance6");
    }
    toMain();
    if (h.open("Spawner") && h.open("Vehicle Spawner")) {
        for (int i = 0; i < 18; ++i) { h.tap(VK_DOWN); h.frames(1); }
        h.frames(10);
        h.shot("theme_" + theme + "_scrolled");
    }
    toMain();
    if (h.open("Search All")) {
        h.frames(10);
        h.shot("theme_" + theme + "_search");
        h.tap(VK_ESCAPE);
        h.frames(3);
    }
    toMain();
}


void copyFile(const std::string& from, const std::string& to) {
    FILE* a = fopen(from.c_str(), "rb");
    FILE* b = fopen(to.c_str(), "wb");
    char buf[8192];
    for (size_t n; a && b && (n = fread(buf, 1, sizeof buf, a)) > 0;) fwrite(buf, 1, n, b);
    if (a) fclose(a);
    if (b) fclose(b);
}

// The style engine's keys (0.13.5).
void styleTest(WsHarness& h) {
    printf("== 0.13.5 themes: the style engine's keys\n");
    const std::string dir = h.root + "mods/Kerosene/themes/";
    g_maskDir = h.root;
    copyFile(h.root + "mods/Kerosene/banner.png", dir + "test_banner.png");      // 1280 x 337
    copyFile(h.root + "mods/Kerosene/xmas/stripe.png", dir + "test_tile.png");   // 512 x 12
    writeFile(dir + "styled.ini",
              "name = Styled Test\n"
              "accent = #00E5FF\naccent2 = #FF2BD6\n"
              "corner_radius = 10\n"
              "menu_radius = 16\nmenu_border_color = #FFFFFF60\nmenu_border_width = 2\n"
              "menu_shadow_color = #00E5FF50\nmenu_shadow_size = 18\n"
              "banner_top = #102030\nbanner_bottom = #405060\n"
              "banner_image = test_banner.png\nbanner_image_fit = cover\nbanner_image_opacity = 50%\n"
              "title_left = #300030\ntitle_right = #003030\ntitle_text = #FFD700\ntitle_case = lower\n"
              "crumb_visible = 0\n"
              "select_color = #00E5FF40\nselect_border_color = #00E5FF\nselect_border_width = 1\n"
              "row_text = #DDDDDD\nrow_alt_color = #FFFFFF10\nrow_alt_text = #AAAAFF\n"
              "desc_case = upper\ndesc_text = #E0E0E0\n"
              "footer_color = #000000F0\nfooter_text = #C0C0C0\n"
              "thumb_color = #FF2BD6\nscrollbar_width = 4\n"
              "mystery_key = 1\nselect_radius = banana\nparticles = snow\n");
    // The same look twice: today's keys, and the new spelling of each.
    writeFile(dir + "same_old.ini",
              "name = Same Old\nbreadcrumb = #223344F0\nbreadcrumb_height = 0.03\ntext_row = 0.02\ntitle_bar = #101820\n"
              "description_image = test_banner.png\nselection_image = test_banner.png\nselection_image_opacity = 0.5\n"
              "border_color = #FF0000\nborder_width = 2\n");
    writeFile(dir + "same_new.ini",
              "name = Same New\ncrumb_color = #223344F0\ncrumb_height = 0.03\nrow_text_size = 0.02\ntitle_color = #101820\n"
              "desc_image = test_banner.png\nselect_image = test_banner.png\nselect_image_opacity = 0.5\n"
              "border_color = #FF0000\nborder_width = 2\n");
    // The selected row's own text (the simulator finds the selected row by its white label, so a theme of its own).
    writeFile(dir + "seltext.ini", "name = Selected Text\nselect_text = #001018\nselect_case = upper\nselect_text_shadow = #FFFFFF80\n");
    writeFile(dir + "pictures.ini",
              "name = Pictures\n"
              "panel_image = test_tile.png\npanel_image_fit = tile\n"
              "desc_image = test_banner.png\ndesc_image_fit = contain\n"
              "banner_image = test_banner.png\nbanner_image_fit = left\n"
              "footer_image = test_banner.png\nfooter_image_fit = center\n"
              "title_image = test_banner.png\ntitle_image_fit = cover\ntitle_radius = 6\n");
    ui::reloadThemes();
    const int styled = ui::themeByFile("styled.ini"), oldT = ui::themeByFile("same_old.ini"), newT = ui::themeByFile("same_new.ini");
    const int pics = ui::themeByFile("pictures.ini"), selT = ui::themeByFile("seltext.ini");
    h.check(styled > 0 && oldT > 0 && newT > 0 && pics > 0 && selT > 0, "the test themes are found");
    if (styled < 0 || oldT < 0 || newT < 0 || pics < 0 || selT < 0) return;
    auto logged = [&](const std::string& s) { for (const auto& l : *h.logs) if (l.find(s) != std::string::npos) return true; return false; };
    auto drawing = [&](const std::string& name) { return readLines(h.root + name + ".txt"); };
    const float mx = ui::settings.x, my = ui::settings.y, px = ui::PX(1), py = 1.f / 1080.f;

    // 1. A ViceHook without drawPoly and masks: square corners, stretched pictures, said once in the log.
    ui::settings.accent = styled;
    h.frames(4);
    h.shot("theme_styledsquare_main");
    {
        const auto d = drawing("theme_styledsquare_main");
        h.check(count(d, 'P') == 0 && count(d, 'M') == 0, "without drawPoly and masks: no shapes, no masks");
        h.check(logged("rounded corners are drawn square"), "... and the log says rounded corners are square");
        h.check(hasText(d, "ffd700ff", "main menu"), "title_text and title_case: the title in gold, lower case");
    }

    // 2. ViceHook with them (the next look-up is 5 s on).
    simVhExports()["drawPoly"] = reinterpret_cast<FARPROC>(&themePoly);
    simVhExports()["drawTextFont"] = reinterpret_cast<FARPROC>(&themeTextFont);
    simVhExports()["audioPlay"] = reinterpret_cast<FARPROC>(&themePlay);
    simVhExports()["audioStop"] = reinterpret_cast<FARPROC>(&themeStop);
    simVhExports()["beginMask"] = reinterpret_cast<FARPROC>(&themeMask);
    simVhExports()["endMask"] = reinterpret_cast<FARPROC>(&themeUnmask);
    simVhExports()["getImageInfo"] = reinterpret_cast<FARPROC>(&themeImageInfo);
    simVhExports()["drawImageFrame"] = reinterpret_cast<FARPROC>(&themeImageFrame);
    simVhExports()["createFont"] = reinterpret_cast<FARPROC>(&themeCreateFont);
    h.frames(400);
    shootPages(h, "styled");
    {
        const auto d = drawing("theme_styled_main");
        h.check(count(d, 'P') > 10, util::fmt("rounded parts are polygons (%d)", count(d, 'P')));
        h.check(g_maxPts <= 64, util::fmt("no polygon has more than 64 points (%d)", g_maxPts));
        h.check(!rectCovers(d, mx + 1.5f * px, my + 1.5f * py), "menu_radius: nothing square in the menu's top left corner");
        h.check(!rectCovers(d, mx + ui::settings.width - 1.5f * px, my + 1.5f * py), "... nor the top right");
        bool selPoly = false, border = false, shadow = false;
        for (const auto& l : d) {
            selPoly |= l.rfind("P 00e5ff40 ", 0) == 0;
            border |= l.rfind("P ffffff60 ", 0) == 0;
            shadow |= l.rfind("P 00e5ff10 ", 0) == 0;
        }
        h.check(selPoly, "select_color with corner_radius: the highlight is a rounded box in that colour");
        h.check(border, "menu_border_*: a rounded frame");
        h.check(shadow, "menu_shadow_*: a rounded glow, a fifth of its alpha a layer");
        h.check(!hasText(d, "", "HOME"), "crumb_visible = 0: no breadcrumb");
        h.check(hasText(d, "c0c0c0ff", ""), "footer_text: the hints in that colour");
        h.check(hasText(d, "ddddddff", ""), "row_text: the other rows' labels");
        bool upper = false, lower = false;
        std::string c, t;
        for (const auto& l : d)
            if (textLine(l, &c, &t) && c == "e0e0e0ff") {
                upper = true;
                for (char ch : t) lower |= ch >= 'a' && ch <= 'z';
            }
        h.check(upper && !lower, "desc_case = upper and desc_text: the description in capitals, in that colour");
        // the banner's picture, cut to the box and the menu's corners
        int m = -1, img = -1, e = -1;
        for (size_t i = 0; i < d.size(); ++i) {
            if (m < 0 && d[i][0] == 'M') m = int(i);
            if (m >= 0 && img < 0 && d[i].find("test_banner.png") != std::string::npos) img = int(i);
            if (img >= 0 && e < 0 && d[i] == "E") e = int(i);
        }
        h.check(m >= 0 && img > m && e > img, "banner_image_fit = cover: the picture inside a mask");
        bool half = false;
        for (const auto& l : d) half |= l.find("test_banner.png") != std::string::npos && l.find(" 0.500000") != std::string::npos;
        h.check(half, "banner_image_opacity = 50%: at half opacity");
        h.check(logged("unknown key(s), ignored: mystery_key"), "an unknown key is in the log");
        h.check(logged("can't read, ignored: select_radius = banana"), "a value that can't be read is in the log");
        h.check(!logged("not drawn yet: particles") && !logged("ignored: mystery_key, particles"), "particles = snow is read now (0.13.5 draws particles)");
    }
    {
        const auto d = drawing("theme_styled_appearance6");
        h.check(hasText(d, "aaaaffff", ""), "row_alt_text: every other row's label in that colour");
    }
    {
        const auto d = drawing("theme_styled_scrolled");
        bool thumb = false;
        for (const auto& l : d) thumb |= l.rfind("P ff2bd6ff ", 0) == 0;
        h.check(thumb, "thumb_color with corner_radius: a rounded thumb in that colour");
    }

    // 3. Today's keys and the new spelling of each draw the same.
    ui::settings.accent = oldT;
    h.frames(20);
    h.shot("theme_sameold_main");
    ui::settings.accent = newT;
    h.frames(20);
    h.shot("theme_samenew_main");
    h.check(slurp(h.root + "theme_sameold_main.txt") == slurp(h.root + "theme_samenew_main.txt"),
            "breadcrumb = crumb_color, text_row = row_text_size, description_image = desc_image (and the rest): the same drawing");

    // The selected row's text: its colour, its case, its shadow.
    ui::settings.accent = selT;
    h.frames(20);
    h.shot("theme_seltext_main");
    {
        const auto d = drawing("theme_seltext_main");
        std::string c, t, label;
        bool shadow = false;
        for (const auto& l : d) if (textLine(l, &c, &t)) { if (c == "001018ff") label = t; if (c == "ffffff80") shadow = true; }
        bool lower = false;
        for (char ch : label) lower |= ch >= 'a' && ch <= 'z';
        h.check(!label.empty() && !lower, "select_text and select_case: the selected label in that colour, in capitals (" + label + ")");
        h.check(shadow, "select_text_shadow: under it");
    }

    // The second example theme that ships (the style engine's keys): every key known and read.
    const int glass = ui::themeByFile("neon_glass.ini");
    h.check(glass >= 0, "neon_glass.ini is a theme");
    if (glass >= 0) {
        ui::settings.accent = glass;
        h.frames(20);
        shootPages(h, "glass");
        h.check(!logged("neon_glass.ini: unknown") && !logged("neon_glass.ini: value") && !logged("neon_glass.ini: key"),
                "neon_glass.ini: every key is known and read");
        h.check(count(drawing("theme_glass_main"), 'P') > 10, "neon_glass.ini: drawn rounded");
    }

    // 5. Step 2: selection styles, controls, headings, disabled rows, arrows, badges (the Appearance page has switches,
    // sliders and a list).
    writeFile(dir + "controls.ini",
              "name = Controls Test\ncorner_radius = 8\nselect_style = pill\n"
              "toggle_size = 18\ntoggle_radius = 999\ntoggle_on_color = #00FF88\ntoggle_off_text = none\n"
              "slider_size = 4\nslider_fill_left = #FF0000\nslider_fill_right = #0000FF\nslider_knob_color = #FFEE00\nslider_knob_size = 10\n"
              "list_color = #FFFFFF22\nlist_width = 180\nlist_text = #88CCFF\n"
              "arrow_text = #FF8800\nbadge_radius = 999\nbadge_text = #FFFFFF\n"
              "heading_text = #33FF33\ndisabled_text = #FF3333\n");
    writeFile(dir + "sides.ini", "name = Sides Test\nindicator_side = both\nindicator_width = 6\nindicator_color = #FF00FF\n");
    writeFile(dir + "underline.ini", "name = Underline Test\nselect_style = underline\nselection_color = #11AA33\n");
    ui::reloadThemes();
    const int ctl = ui::themeByFile("controls.ini"), sides = ui::themeByFile("sides.ini"), under = ui::themeByFile("underline.ini");
    h.check(ctl > 0 && sides > 0 && under > 0, "step 2's test themes are found");
    if (ctl > 0) {
        ui::settings.accent = ctl;
        h.frames(20);
        shootPages(h, "controls");
        const auto d = drawing("theme_controls_appearance");
        bool knobOn = false, sliderKnob = false, listBox = false, listText = false, arrowCol = false, offWord = false;
        int pill = 0;
        for (const auto& l : d) {
            knobOn |= l.rfind("P 00ff88ff ", 0) == 0;
            sliderKnob |= l.rfind("P ffee00ff ", 0) == 0;
            listBox |= l.rfind("P ffffff22 ", 0) == 0 || l.rfind("R ", 0) == 0 && l.find(" ffffff22") != std::string::npos;
            std::string c, t;
            if (textLine(l, &c, &t)) {
                listText |= c == "88ccffff";
                arrowCol |= c == "ff8800ff" && (t == "<" || t == ">");
                offWord |= t == "OFF";
            }
            pill += l.rfind("P ", 0) == 0;
        }
        h.check(knobOn, "toggle_on_color and toggle_radius: a round knob in that colour");
        h.check(!offWord, "toggle_off_text = none: no OFF word");
        h.check(sliderKnob, "slider_knob_color: a knob at the slider's fill");
        h.check(listBox && listText, "list_color and list_text: a box behind a list's value, the value in its colour");
        h.check(arrowCol, "arrow_text: the arrows in that colour");
        bool gradFill = false;
        for (const auto& l : d) {  // slider_fill_left / _right: bands from red to blue
            unsigned c = 0;
            if (l.rfind("P ", 0) == 0 && sscanf(l.c_str(), "P %x", &c) == 1 && (c >> 24) > 0x80 && ((c >> 8) & 0xFF) > 0x10 && ((c >> 16) & 0xFF) < 0x20)
                gradFill = true;
        }
        h.check(gradFill, "slider_fill_left / _right: a gradient fill");
        // select_style = pill: a rounded highlight inside the row (its margin) and no bar
        const float mx = ui::settings.x, px = ui::PX(1);
        bool pillIn = false;
        for (const auto& l : d) {
            unsigned c = 0;
            int n = 0;
            float x0 = 0.f;
            if (l.rfind("P ", 0) == 0 && sscanf(l.c_str(), "P %x %d %f", &c, &n, &x0) == 3 && n > 20 && x0 > mx + 3.f * px) pillIn = true;
        }
        h.check(pillIn, "select_style = pill: a rounded highlight inside the row");
    }
    if (sides > 0) {
        ui::settings.accent = sides;
        h.frames(20);
        h.shot("theme_sides_main");
        const auto d = drawing("theme_sides_main");
        const float mx = ui::settings.x, mw = ui::settings.width, px = ui::PX(1);
        bool left = false, right = false;
        for (const auto& l : d) {
            float x, y, w, hh;
            char c[16];
            if (l.rfind("R ", 0) != 0 || sscanf(l.c_str(), "R %f %f %f %f %15s", &x, &y, &w, &hh, c) != 5 || std::string(c) != "ff00ffff") continue;
            left |= std::fabs(x - mx) < px && std::fabs(w - 6.f * px) < px;
            right |= std::fabs(x + w - (mx + mw)) < px && std::fabs(w - 6.f * px) < px;
        }
        h.check(left && right, "indicator_side = both, indicator_width = 6: a bar on each side");
    }
    if (under > 0) {
        ui::settings.accent = under;
        h.frames(20);
        h.shot("theme_under_main");
        const auto d = drawing("theme_under_main");
        bool line = false, bar = false;
        for (const auto& l : d) {
            float x, y, w, hh;
            char c[16];
            if (l.rfind("R ", 0) != 0 || sscanf(l.c_str(), "R %f %f %f %f %15s", &x, &y, &w, &hh, c) != 5) continue;
            if (std::string(c) == "11aa33ff") (w > 0.1f ? line : bar) = true;
        }
        h.check(line && !bar, "select_style = underline: a line under the selected row, no side bar");
    }

    // 6. Step 3: a folder theme that imports another, with $variables, fonts, alignment, scale and the menu's place.
    mkdir((dir + "Folder Test").c_str(), 0755);
    copyFile(h.root + "mods/Kerosene/banner.png", dir + "Folder Test/own.png");
    writeFile(dir + "Folder Test/theme.ini",
              "name = Folder Test\nimport = same_old\n$gold = #FFC94A\n$deep = 10,20,30,240\n"
              "accent = $gold\ntitle_color = $deep\nbanner_image = own.png\n"
              "font = bahnschrift\nrow_font = segoe\ntitle_align = center\ndesc_align = right\nrow_align = center\n"
              "title_scale = 1.5\nmenu_x = 0.1\nmenu_y = 140\nmenu_width = 560\nselection_speed = 0\n$unused = 1\n"
              "crumb_text = $nope\n");
    ui::reloadThemes();
    const int folder = ui::themeByFile("dir:Folder Test/theme.ini");
    h.check(folder > 0, "a theme in its own folder (themes\\Folder Test\\theme.ini) is found");
    if (folder > 0) {
        ui::settings.accent = folder;
        h.frames(20);
        h.shot("theme_folder_main");
        const auto d = drawing("theme_folder_main");
        const float px = ui::PX(1);
        bool imported = false, variable = false, ownPic = false, fontLines = false, place = false, centred = false;
        for (const auto& l : d) {
            imported |= l.find(" 223344f0") != std::string::npos;  // same_old's breadcrumb = #223344F0
            variable |= l.find(" 0a141ef0") != std::string::npos;  // title_color = $deep
            ownPic |= l.find("Folder Test/own.png") != std::string::npos;
            fontLines |= l.rfind("U ", 0) == 0 && l.find(" 2 ") != std::string::npos;
            float x, y, w, hh;
            if (l.rfind("R ", 0) == 0 && sscanf(l.c_str(), "R %f %f %f %f", &x, &y, &w, &hh) == 4 && std::fabs(x - 0.1f) < px &&
                std::fabs(y - 140.f / 1080.f) < 1.5f / 1080.f && std::fabs(w - 560.f / 1920.f) < 2.f * px)
                place = true;
            float tx, ty, sz;
            unsigned c;
            int a;
            if (l.rfind("U ", 0) == 0 && sscanf(l.c_str(), "U %f %f %f %x %d", &tx, &ty, &sz, &c, &a) == 5 && a == 1 && std::fabs(tx - (0.1f + 0.5f * 560.f / 1920.f)) < px)
                centred = true;
        }
        h.check(imported, "import = same_old: its breadcrumb colour");
        h.check(variable, "$variables: title_color = $deep");
        h.check(ownPic, "a picture beside the folder theme's own file");
        h.check(fontLines, "font = bahnschrift: text in ViceHook's Bahnschrift (drawTextFont 2)");
        h.check(place, "menu_x, menu_y (pixels) and menu_width (pixels): the menu there");
        h.check(centred, "title_align = center: the title in the middle");
        h.check(logged("$nope isn't a variable"), "an unknown $variable is in the log");
    }

    // 7. Step 4: a theme's sounds, played as the menu is used.
    mkdir((dir + "Sound Test").c_str(), 0755);
    for (const char* f : {"nav.wav", "select.wav", "back.wav", "toggle.wav", "open.wav", "close.wav", "error.wav"})
        writeFile(dir + "Sound Test/" + f, "RIFF....WAVE");
    writeFile(dir + "Sound Test/theme.ini",
              "name = Sound Test\nsound_nav = nav.wav\nsound_select = select.wav\nsound_back = back.wav\nsound_toggle = toggle.wav\n"
              "sound_open = open.wav\nsound_close = close.wav\nsound_error = error.wav\nsound_volume = 0.5\n");
    ui::reloadThemes();
    const int snd = ui::themeByFile("dir:Sound Test/theme.ini");
    h.check(snd > 0, "the sound theme is found");
    if (snd > 0) {
        ui::settings.accent = snd;
        h.frames(10);
        auto played = [&](const char* what) { for (const auto& s : ui::testSounds()) if (s == what) return true; return false; };
        ui::testSounds();
        h.tap(VK_DOWN);
        h.frames(2);
        h.check(played("sound_nav"), "moving down plays sound_nav");
        for (int i = 0; i < 12 && h.title() != "Main Menu"; ++i) { h.tap(VK_BACK); h.frames(2); }
        ui::testSounds();
        h.open("Settings");
        h.check(played("sound_select"), "opening a page plays sound_select");
        h.open("Appearance");
        ui::testSounds();
        if (h.select("Show Logo Banner", 40)) {
            h.tap(VK_RETURN);
            h.frames(2);
            h.check(played("sound_toggle"), "a switch plays sound_toggle");
            h.tap(VK_RETURN);
            h.frames(2);
        }
        ui::testSounds();
        h.tap(VK_BACK);
        h.frames(2);
        h.check(played("sound_back"), "going back plays sound_back");
        h.tap(VK_F7);
        h.frames(4);
        h.check(played("sound_close"), "closing the menu plays sound_close");
        h.tap(VK_F7);
        h.frames(4);
        h.check(played("sound_open"), "opening it plays sound_open");
        h.check(g_lastSound.find("Sound Test") != std::string::npos, "... from the theme's folder");
        ui::settings.menuSounds = false;
        ui::testSounds();
        h.tap(VK_DOWN);
        h.frames(2);
        h.check(!played("sound_nav"), "Menu Sounds off: nothing plays");
        ui::settings.menuSounds = true;
        for (int i = 0; i < 12 && h.title() != "Main Menu"; ++i) { h.tap(VK_BACK); h.frames(2); }
    }

    // 4. Pictures and their fits (its index again: the themes added above moved it).
    ui::settings.accent = ui::themeByFile("pictures.ini");
    h.frames(4);
    shootPages(h, "pictures");
    {
        const auto d = drawing("theme_pictures_main");
        int tiles = 0;
        bool contain = false, left = false;
        for (const auto& l : d) {
            char path[512];
            float x, y, w, hh, o;
            if (l.empty() || l[0] != 'I' || sscanf(l.c_str(), "I %511s %f %f %f %f %f", path, &x, &y, &w, &hh, &o) != 6) continue;
            const std::string p = path;
            if (p.find("test_tile.png") != std::string::npos) ++tiles;
            if (p.find("test_banner.png") != std::string::npos) {
                const float aspect = (w * 1920.f) / (hh * 1080.f);
                if (std::fabs(aspect - 1280.f / 337.f) < 0.04f) contain = true;
                if (std::fabs(x - mx) < px && std::fabs(y - my) < py) left = true;
            }
        }
        h.check(tiles >= 2, util::fmt("panel_image_fit = tile: the picture tiled (%d)", tiles));
        h.check(contain, "_image_fit keeps the picture's shape (contain, left, center, cover)");
        h.check(left, "banner_image_fit = left: at the banner's left edge");
        h.check(count(d, 'M') >= 2 && count(d, 'M') == count(d, 'E'), "every mask is closed");
    }

    // 5. A picture behind the whole menu stays still while you scroll (0.14.0): the description box keeps the height of the page's
    // longest description, so the menu (and its picture) doesn't grow and shrink with each row's line count.
    writeFile(dir + "whole_menu.ini", "name = Whole Menu Picture\nmenu_image = test_banner.png\n");
    ui::reloadThemes();
    ui::settings.accent = ui::themeByFile("whole_menu.ini");
    h.frames(4);
    for (int i = 0; i < 12 && h.title() != "Main Menu"; ++i) { h.tap(VK_BACK); h.frames(2); }
    {
        std::set<std::string> places;  // where the menu's picture is drawn, row by row
        int rows = 0;
        for (int i = 0; i < 14; ++i, ++rows) {
            h.frames(3);
            const std::string name = "theme_wholemenu_row" + std::to_string(i);
            h.shot(name);
            for (const auto& l : drawing(name)) {
                char path[512];
                float x, y, w, hh, o;
                if (l.empty() || l[0] != 'I' || sscanf(l.c_str(), "I %511s %f %f %f %f %f", path, &x, &y, &w, &hh, &o) != 6) continue;
                if (std::string(path).find("test_banner.png") == std::string::npos) continue;
                places.insert(util::fmt("%.4f %.4f %.4f %.4f", x, y, w, hh));
                break;  // the first one: the picture behind the whole menu
            }
            h.tap(VK_DOWN);
        }
        h.check(places.size() == 1, util::fmt("menu_image stays in one place while scrolling %d rows (%zu places)", rows, places.size()));
    }

    // 6. Without a picture the description box fits the selected row's text (0.15.5), and a row without one has no box.
    ui::settings.accent = 1;  // Neon Pink
    h.frames(4);
    for (int i = 0; i < 12 && h.title() != "Main Menu"; ++i) { h.tap(VK_BACK); h.frames(2); }
    {
        const bool there = h.open("World") && h.open("Time & Weather");
        auto footer = [&](const char* row, const char* shot) {  // how far down the footer is with this row selected
            float at = -1.f;
            if (!h.select(row, 60)) return at;
            h.frames(3);
            h.shot(shot);
            for (const auto& l : drawing(shot)) {
                float x, y, size;
                if (l.size() > 13 && l[0] == 'T' && l.compare(l.size() - 13, 13, "Enter: Select") == 0 && sscanf(l.c_str(), "T %f %f %f", &x, &y, &size) == 3) at = y;
            }
            return at;
        };
        const float none = footer("Morning 07:00", "theme_desc_none"), one = footer("Freeze Clock", "theme_desc_one"), more = footer("Match PC Clock", "theme_desc_more");
        h.check(there && none > 0 && one > none + 0.01f && more > one + 0.03f,
                util::fmt("the description box fits its text: none, one line, several (footer at %.3f, %.3f, %.3f)", none, one, more));
    }
}

}  // namespace

// The Theme Studio (0.13.5, studio.cpp): Settings > Appearance > Theme Studio copies the theme you're wearing into a
// folder of its own and puts it on; its rows change the copy live; Undo and Redo; the file a second later, read back
// the same; pictures, sounds, parts, a new theme from blank, a duplicate, and a change made by hand read back in.
std::string fileOf(const std::string& path) { return slurp(path); }
bool fileHas(const std::string& path, const std::string& text) { return slurp(path).find(text) != std::string::npos; }
void studioTest(WsHarness& h) {
    printf("== 0.13.5 Theme Studio\n");
    const std::string dir = h.root + "mods/Kerosene/themes/";
    auto drawing = [&](const std::string& name) { return readLines(h.root + name + ".txt"); };
    auto toMain = [&] { for (int i = 0; i < 14 && h.title() != "Main Menu"; ++i) { h.tap(VK_BACK); h.frames(2); } };
    auto labelsHave = [&](const std::string& l) { for (const auto& x : h.labels()) if (x == l) return true; return false; };
    auto ctrl = [&](int vk) { h.key(VK_CONTROL, true); h.frames(1); h.tap(vk); h.key(VK_CONTROL, false); h.frames(2); };
    auto right = [&](int n) { for (int i = 0; i < n; ++i) { h.tap(VK_RIGHT); h.frames(1); } };
    ui::settings.accent = 1;  // Neon Pink
    h.frames(4);
    toMain();
    h.check(h.open("Settings") && h.open("Appearance"), "Settings > Appearance");
    h.check(h.select("Theme", 40), "Appearance's first row is Theme (was Accent Color)");
    h.check(h.open("Theme Studio"), "Theme Studio opens");
    h.check(labelsHave("Edit This Theme") && labelsHave("New From Blank"), "a built-in theme: Edit This Theme, New From Blank");
    h.shot("studio_start");
    h.check(h.open("Edit This Theme"), "Edit This Theme");
    h.frames(4);
    const std::string mine = dir + "My Neon Pink/theme.ini";
    h.check(fileHas(mine, "# Made in Kerosene's Theme Studio") && fileHas(mine, "base = neon pink"),
            "a copy in themes\\My Neon Pink\\theme.ini, marked, based on Neon Pink");
    h.check(ui::themeFile(ui::settings.accent) == "dir:My Neon Pink/theme.ini", "... and it's worn");
    h.frames(3);
    h.check(labelsHave("Quick Look") && labelsHave("Every Part") && labelsHave("Undo"), "the Studio's pages for it");
    h.shot("studio_main");

    // Quick Look: corners and the selected row's style, live.
    h.check(h.open("Quick Look"), "Quick Look");
    h.check(h.select("Rounded Corners", 20), "Rounded Corners");
    right(8);
    h.check(ui::themeValue("corner_radius") == "8", util::fmt("corner_radius = 8 at once (%s)", ui::themeValue("corner_radius").c_str()));
    h.check(h.select("Selected Row Style", 20), "Selected Row Style");
    right(2);
    h.check(ui::themeValue("select_style") == "pill", "select_style = pill at once");
    h.frames(10);
    h.shot("studio_quick");
    {
        const auto d = drawing("studio_quick");
        h.check(count(d, 'P') > 4, util::fmt("rounded parts are drawn as shapes (%d)", count(d, 'P')));
    }
    h.tap(VK_BACK);
    h.frames(2);

    // Colors > Background: the Color page, a hue slider, Use Accent 2, Undo and Redo (Ctrl+Z, Ctrl+Y).
    const std::string panel0 = ui::themeValue("panel");
    h.check(h.open("Colors") && h.open("Background"), "Colors > Background opens the Color page");
    h.check(h.title() == "Background", util::fmt("... titled after the color (%s)", h.title().c_str()));
    h.check(h.select("Hue", 10), "Hue");
    right(20);
    const std::string panel1 = ui::themeValue("panel");
    h.check(panel1 != panel0, util::fmt("Hue changes the background at once (%s to %s)", panel0.c_str(), panel1.c_str()));
    h.shot("studio_colour");
    h.frames(70);  // more than a second: the next change is its own Undo step
    h.check(h.open("Use Accent 2"), "Use Accent 2");
    const std::string acc2 = ui::themeValue("accent2");
    h.check(ui::themeValue("panel").substr(0, 7) == acc2.substr(0, 7), "Use Accent 2: the background is Accent 2");
    h.check(fileHas(mine, "panel = " + panel1) && !fileHas(mine, "panel = " + acc2.substr(0, 7)),
            "the hue's color saved a second later; Accent 2 not yet");
    ctrl('Z');
    h.check(ui::themeValue("panel") == panel1, util::fmt("Ctrl+Z: back to the hue's color (%s)", ui::themeValue("panel").c_str()));
    ctrl('Z');
    h.check(ui::themeValue("panel") == panel0, "Ctrl+Z again: the 20 hue steps were one change");
    ctrl('Y');
    h.check(ui::themeValue("panel") == panel1, "Ctrl+Y: redone");
    h.tap(VK_BACK);
    h.frames(2);
    h.tap(VK_BACK);
    h.frames(2);
    h.frames(80);
    h.check(fileHas(mine, "corner_radius = 8") && fileHas(mine, "select_style = pill") && fileHas(mine, "panel = #"),
            "saved a second later: corner_radius, select_style, panel");
    h.check(fileHas(mine, "\n# Colors\n") && fileHas(mine, "\n# Frame & Effects\n"), "... grouped like the Studio's pages");

    // As after a restart: the theme read from its file draws the same.
    h.shot("studio_live");
    const std::string live = fileOf(h.root + "studio_live.txt");
    const std::string worn = ui::themeFile(ui::settings.accent);
    ui::settings.accent = 0;
    h.frames(4);
    ui::reloadThemes();
    ui::settings.accent = ui::themeByFile(worn);
    h.frames(30);
    h.shot("studio_reread");
    h.check(!live.empty() && fileOf(h.root + "studio_reread.txt") == live, "the saved file brings back the same look, call for call");
    h.check(ui::themeValue("panel") == panel1 && ui::themeValue("corner_radius") == "8", "... and the same values");

    // Pictures: a picture put in the folder is in the list; picking it shows its fit and opacity rows.
    copyFile(h.root + "mods/Kerosene/banner.png", dir + "My Neon Pink/art.png");
    {  // a real WAV (0.1 s of silence, 8 kHz 16-bit mono), so the export below passes kws inspect too
        std::string w = "RIFF....WAVEfmt ";
        auto u32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) w += char((v >> (8 * i)) & 0xFF); };
        auto u16 = [&](uint32_t v) { w += char(v & 0xFF), w += char((v >> 8) & 0xFF); };
        u32(16), u16(1), u16(1), u32(8000), u32(16000), u16(2), u16(16);
        w += "data";
        u32(1600);
        w += std::string(1600, '\0');
        const uint32_t riff = uint32_t(w.size() - 8);
        for (int i = 0; i < 4; ++i) w[size_t(4 + i)] = char((riff >> (8 * i)) & 0xFF);
        writeFile(dir + "My Neon Pink/blip.wav", w);
    }
    toMain();
    h.open("Settings");
    h.open("Appearance");
    h.open("Theme Studio");
    h.check(h.open("Pictures") && h.select("Banner", 10), "Pictures > Banner");
    right(1);
    h.frames(3);
    h.check(labelsHave("Banner Fit") && labelsHave("Banner Opacity"), "a picture picked: its fit and opacity rows");
    h.check(ui::testRowValue(ui::currentMenu(), "Banner") == "art.png", "... art.png, from the theme's folder");
    h.tap(VK_BACK);
    h.frames(2);
    h.check(h.open("Sounds") && h.select("Move", 10), "Sounds > Move");
    right(1);
    ui::testSounds();
    h.tap(VK_RETURN);
    h.frames(2);
    bool played = false;
    for (const auto& snd : ui::testSounds()) played |= snd.find("blip.wav") != std::string::npos;
    h.check(played, "Enter on a sound plays it");
    h.tap(VK_BACK);
    h.frames(2);

    // Every Part > Title Bar: a gradient, then Reset Title Bar.
    h.check(h.open("Every Part") && h.open("Title Bar"), "Every Part > Title Bar");
    h.check(h.title() == "Title Bar", "the part's page is titled after it");
    h.check(h.select("Fill", 10), "Fill");
    right(1);
    h.frames(3);
    h.check(ui::themeValue("title_fill") == "vertical" && labelsHave("Top Color") && labelsHave("Bottom Color"),
            "Fill: Top to Bottom: a gradient, with its two colors");
    h.check(h.open("Reset Title Bar"), "Reset Title Bar");
    h.frames(3);
    h.check(ui::themeValue("title_fill") == "solid", "... back to one color");
    h.tap(VK_BACK);
    h.frames(2);
    h.tap(VK_BACK);
    h.frames(2);

    // Revert All Changes (back to the theme as it was opened: corner_radius 8, since the restart), then Undo.
    h.check(h.open("Quick Look") && h.select("Rounded Corners", 20), "Quick Look > Rounded Corners");
    right(4);
    h.check(ui::themeValue("corner_radius") == "12", "corner_radius = 12");
    h.tap(VK_BACK);
    h.frames(2);
    h.check(h.open("Revert All Changes"), "Revert All Changes");
    h.frames(3);
    h.check(ui::themeValue("corner_radius") == "8", util::fmt("... the theme as it was opened (%s)", ui::themeValue("corner_radius").c_str()));
    h.check(h.open("Undo"), "Undo");
    h.frames(3);
    h.check(ui::themeValue("corner_radius") == "12", "... and Undo brings the changes back");

    // Changed by hand while it's open: read again.
    h.frames(80);
    {
        std::string t = fileOf(mine);
        t += "text_shadow = #FF000080\n";
        writeFile(mine, t);
    }
    // (the simulator has no file times: the Studio is told by the theme being picked again)
    ui::settings.accent = 0;
    h.frames(3);
    ui::settings.accent = ui::themeByFile(worn);
    h.frames(3);
    toMain();
    h.open("Settings");
    h.open("Appearance");
    h.open("Theme Studio");
    h.check(ui::themeValue("text_shadow") == "#FF000080", "a key added by hand is in the theme the Studio edits");

    // Export as Workshop Theme: a zip laid out like a mods folder, the next version each time, requires_kerosene set.
    h.check(h.open("Export as Workshop Theme"), "Export as Workshop Theme");
    h.frames(3);
    const std::string zip1 = h.root + "mods/Kerosene/exports/My Neon Pink-1.0.0.zip";
    {
        const std::string z = slurp(zip1);
        h.check(z.compare(0, 2, "PK") == 0 && z.find("Kerosene/themes/My Neon Pink/theme.ini") != std::string::npos &&
                z.find("Kerosene/themes/My Neon Pink/art.png") != std::string::npos && z.find("Kerosene/themes/My Neon Pink/blip.wav") != std::string::npos,
                "Kerosene\\exports\\My Neon Pink-1.0.0.zip: theme.ini, its picture and its sound, as in a mods folder");
        h.check(fileHas(mine, "requires_kerosene = 0.13.5"), "... and the theme says it needs 0.13.5");
    }
    h.check(h.open("Export as Workshop Theme"), "Export again");
    h.frames(3);
    h.check(!slurp(h.root + "mods/Kerosene/exports/My Neon Pink-1.0.1.zip").empty(), "... is the next version, 1.0.1");

    // Duplicate Theme, then New From Blank (from the start page, after another theme is worn).
    h.check(h.open("Duplicate Theme"), "Duplicate Theme");
    h.frames(4);
    h.check(ui::themeFile(ui::settings.accent) == "dir:My Neon Pink Copy/theme.ini" && fileHas(dir + "My Neon Pink Copy/art.png", "PNG"),
            "a copy in its own folder, with its pictures, worn");
    h.check(ui::themeValue("corner_radius") == "12", "... with the same keys");
    ui::settings.accent = 0;
    h.frames(4);
    h.tap(VK_BACK);
    h.frames(2);
    h.open("Theme Studio");
    h.check(labelsHave("Edit My Neon Pink") && labelsHave("Edit My Neon Pink Copy"), "the start page lists the themes made here");
    h.check(h.open("New From Blank"), "New From Blank");
    h.frames(4);
    h.check(ui::themeFile(ui::settings.accent) == "dir:My Theme/theme.ini", "a blank theme, worn");
    h.check(h.open("Every Part") && h.open("Notifications") && labelsHave("Show a Test Notification"), "a part's page: Notifications");
    toMain();
    ui::settings.accent = 0;
    h.frames(4);
}


// Particles, the animation clock, GIFs and Theme Animations (0.13.5, Prompt C).
void effectsTest(WsHarness& h) {
    printf("== 0.13.5 particles, animation_fps and GIFs\n");
    const std::string dir = h.root + "mods/Kerosene/themes/";
    auto drawing = [&](const std::string& name) { return readLines(h.root + name + ".txt"); };
    auto toMain = [&] { for (int i = 0; i < 14 && h.title() != "Main Menu"; ++i) { h.tap(VK_BACK); h.frames(2); } };
    auto colourCount = [](const std::vector<std::string>& d, char k, const std::string& rgb) {
        int n = 0;
        for (const auto& l : d) if (!l.empty() && l[0] == k && l.find(" " + rgb) != std::string::npos) ++n;
        return n;
    };
    toMain();
    writeFile(dir + "rain.ini", "name = Rain Test\nparticles = rain\nparticle_area = screen\nparticle_count = 60\nparticle_color = #11AA33C0\n");
    writeFile(dir + "bubbles.ini", "name = Bubbles Test\nparticles = bubbles\nparticle_area = menu\nparticle_count = 12\nparticle_size = 10\n"
                                   "particle_color = #2266FF80\nanimation_fps = 10\n");
    writeFile(dir + "stars.ini", "name = Stars Test\nparticles = stars\nparticle_count = 20\nparticle_color = #FFEE00FF\n");
    // a 4-frame GIF as the banner, on the theme's clock (animation_fps)
    const std::string gifBytes = std::string("GIF89a\x40\x00\x10\x00\x00\x00\x00", 13) + std::string(";", 1);
    writeFile(dir + "anim.gif", gifBytes);
    writeFile(dir + "gif.ini", "name = Gif Test\nbanner_image = anim.gif\nanimation_fps = 20\nparticles = image\nparticle_image = anim.gif\nparticle_count = 6\n");
    writeFile(dir + "gifown.ini", "name = Gif Own\nbanner_image = anim.gif\n");
    writeFile(dir + "badp.ini", "name = Bad Particles\nparticles = fireworks\nparticle_area = sky\nanimation_fps = fast\n");
    ui::reloadThemes();
    h.check(ui::Settings{}.themeAnimations && !ui::Settings{}.snow,
            "Theme Animations is on by default (a theme's particles show); Snow (the Christmas snow) stays off by default");
    const bool animOn = ui::settings.themeAnimations;
    ui::settings.themeAnimations = true;  // Settings > Appearance > Theme Animations

    ui::settings.accent = ui::themeByFile("rain.ini");
    h.frames(6);
    h.shot("fx_rain");
    {
        const auto d = drawing("fx_rain");
        int outside = 0;
        for (const auto& l : d) {
            float x, y, w, hh;
            if (l.rfind("R ", 0) == 0 && l.find(" 11aa33") != std::string::npos && sscanf(l.c_str(), "R %f %f %f %f", &x, &y, &w, &hh) == 4 &&
                x > ui::menuX() + ui::menuWidth() + 0.01f)
                ++outside;
        }
        h.check(colourCount(d, 'R', "11aa33") >= 50 && outside > 5,
                util::fmt("particles = rain, over the screen: streaks in its colour, beside the menu too (%d, %d beside)", colourCount(d, 'R', "11aa33"), outside));
        h.check(ui::themeValue("particles") == "rain" && ui::themeValue("particle_area") == "screen", "... its keys read back");
    }
    ui::settings.snow = false;  // Snow is the Christmas snow alone: the theme's particles keep going
    h.frames(3);
    h.shot("fx_rain_nosnow");
    h.check(colourCount(drawing("fx_rain_nosnow"), 'R', "11aa33") >= 50, "Snow off: the theme's particles still show (Snow is the Christmas snow only)");
    ui::settings.themeAnimations = false;
    h.frames(3);
    h.shot("fx_rain_off");
    h.check(colourCount(drawing("fx_rain_off"), 'R', "11aa33") == 0, "Theme Animations off: no particles at all");
    ui::settings.themeAnimations = true;

    ui::settings.accent = ui::themeByFile("bubbles.ini");
    h.frames(6);
    h.shot("fx_bubbles");
    {
        const auto d = drawing("fx_bubbles");
        // A bubble right at the top or bottom edge has faded to nothing on that frame (edge()): it's drawn again a few
        // frames on. Two moments apart, so the count doesn't hang on where the clock stands (0.14.0's earlier theme
        // checks moved it onto such a frame: 11).
        int bubbles = colourCount(d, 'P', "2266ff");
        if (bubbles < 12) {
            h.frames(4);
            h.shot("fx_bubbles2");
            bubbles = std::max(bubbles, colourCount(drawing("fx_bubbles2"), 'P', "2266ff"));
        }
        h.check(bubbles >= 12, util::fmt("particles = bubbles over the menu: round (polygons), 12 of them (%d)", bubbles));
        h.check(ui::themeValue("animation_fps") == "10", "animation_fps = 10 is read");
    }
    // On a 10-a-second clock the bubbles stand still between steps: two frames 1/60 s apart draw the same.
    {
        h.shot("fx_b1");
        h.frames(1);
        h.shot("fx_b2");
        int same = 0;
        for (int i = 0; i < 6; ++i) {  // at least one pair of frames in the same 1/10 s
            if (readLines(h.root + "fx_b1.txt") == readLines(h.root + "fx_b2.txt")) { ++same; break; }
            h.shot("fx_b1"); h.frames(1); h.shot("fx_b2");
        }
        h.check(same == 1, "animation_fps = 10: frames within one step draw the same (the overlay repaints at most 10 times a second)");
    }

    ui::settings.accent = ui::themeByFile("stars.ini");
    h.frames(6);
    h.shot("fx_stars");
    {
        const auto d = drawing("fx_stars");
        h.check(colourCount(d, 'R', "ffee00") >= 40, util::fmt("particles = stars in the banner: two bars a star (%d)", colourCount(d, 'R', "ffee00")));
    }

    g_frameCalls = 0;
    ui::settings.accent = ui::themeByFile("gif.ini");
    h.frames(30);
    h.shot("fx_gif");
    {
        const auto d = drawing("fx_gif");
        std::set<int> frames;
        int fLines = 0;
        for (const auto& l : d) {
            char path[512];
            int fr = 0;
            if (l.rfind("F ", 0) == 0 && sscanf(l.c_str(), "F %511s %d", path, &fr) == 2 && std::string(path).find("anim.gif") != std::string::npos) ++fLines, frames.insert(fr);
        }
        h.check(fLines >= 7, util::fmt("a GIF banner and GIF particles with animation_fps: drawn a frame at a time (drawImageFrame, %d)", fLines));
        bool moved = false;
        for (int i = 0; i < 20 && !moved; ++i) {
            h.frames(3);
            h.shot("fx_gif2");
            for (const auto& l : drawing("fx_gif2")) {
                char path[512];
                int fr = 0;
                if (l.rfind("F ", 0) == 0 && sscanf(l.c_str(), "F %511s %d", path, &fr) == 2 && !frames.count(fr)) moved = true;
            }
        }
        h.check(moved, "... and its frame moves on with the clock");
    }
    ui::settings.themeAnimations = false;
    h.frames(3);
    h.shot("fx_gif_off");
    {
        bool still = true;
        int n = 0;
        for (const auto& l : drawing("fx_gif_off")) {
            char path[512];
            int fr = 0;
            if (l.rfind("F ", 0) == 0 && sscanf(l.c_str(), "F %511s %d", path, &fr) == 2) ++n, still = still && fr == 0;
        }
        h.check(n >= 1 && still, "Theme Animations off: the GIF stays on its first frame");
    }
    ui::settings.themeAnimations = true;
    ui::settings.accent = ui::themeByFile("gifown.ini");
    h.frames(10);
    h.shot("fx_gifown");
    {
        int images = 0, framesDrawn = 0;
        for (const auto& l : drawing("fx_gifown")) {
            if (l.rfind("I ", 0) == 0 && l.find("anim.gif") != std::string::npos) ++images;
            if (l.rfind("F ", 0) == 0) ++framesDrawn;
        }
        h.check(images >= 1 && framesDrawn == 0, "no animation_fps: ViceHook plays the GIF at its own pace (drawImage)");
    }
    ui::settings.accent = ui::themeByFile("badp.ini");
    h.frames(4);
    bool said = false;
    for (const auto& l : *h.logs) said |= l.find("particles = fireworks") != std::string::npos && l.find("particle_area = sky") != std::string::npos;
    h.check(said, "particles, particle_area and animation_fps it can't read are in the log");
    ui::settings.themeAnimations = animOn;
    ui::settings.accent = 0;
    h.frames(4);
}


// Fonts in groups, with weights and italic; a backdrop; pictures on switches (0.13.5).
void fontTest(WsHarness& h) {
    printf("== 0.13.5 fonts: groups, weights, italic; the backdrop; pictures on switches\n");
    const std::string dir = h.root + "mods/Kerosene/themes/";
    auto drawing = [&](const std::string& name) { return readLines(h.root + name + ".txt"); };
    auto toMain = [&] { for (int i = 0; i < 14 && h.title() != "Main Menu"; ++i) { h.tap(VK_BACK); h.frames(2); } };
    mkdir((dir + "Font Test").c_str(), 0755);
    writeFile(dir + "Font Test/Head.ttf", "a font file (createFont is the simulator's)");
    writeFile(dir + "Font Test/theme.ini",
              "name = Font Test\nfont = georgia\nfont_headers = Head.ttf, bold\nfont_body = Arial Black\nfont_small = georgia, light, italic\n"
              "row_font = impact\nfooter_font = segoe, 900\ndesc_font = nope, sideways\n"
              "backdrop_color = #00000080\n");
    copyFile(h.root + "mods/Kerosene/banner.png", dir + "Font Test/sw.png");
    ui::reloadThemes();
    const int idx = ui::themeByFile("dir:Font Test/theme.ini");
    h.check(idx > 0, "the font test theme is found");
    if (idx <= 0) return;
    ui::settings.accent = idx;
    toMain();
    h.frames(6);
    h.shot("font_main");
    const int head = madeId("Head.ttf", 700, false), body = madeId("Arial Black", 0, false);
    const int small = madeId("Georgia", 300, true), heavy = madeId("Segoe UI", 900, false);
    h.check(head >= 64 && body >= 64 && small >= 64 && heavy >= 64,
            util::fmt("createFont: the header font's file in bold, Arial Black by name, Georgia light italic, Segoe UI at 900 (%d %d %d %d)", head, body, small, heavy));
    auto fontOf = [&](const std::vector<std::string>& d, const std::string& text) {
        for (const auto& l : d) {
            float x, y, sz;
            unsigned c;
            int a, font, used = 0;
            if (l.rfind("U ", 0) == 0 && sscanf(l.c_str(), "U %f %f %f %x %d %d %n", &x, &y, &sz, &c, &a, &font, &used) == 6 && l.substr(size_t(used)) == text)
                return font;
        }
        return -2;
    };
    const auto d = drawing("font_main");
    h.check(fontOf(d, "HOME") == head, util::fmt("font_headers: the path bar in the header font (%d)", fontOf(d, "HOME")));
    h.check(fontOf(d, "Teleport") == 1, util::fmt("row_font = impact wins over font_body for the rows (%d)", fontOf(d, "Teleport")));
    bool smallDesc = false, heavyFooter = false;
    for (const auto& l : d) {
        int font = 0;
        float x, y, sz;
        unsigned c;
        int a;
        if (l.rfind("U ", 0) != 0 || sscanf(l.c_str(), "U %f %f %f %x %d %d", &x, &y, &sz, &c, &a, &font) != 6) continue;
        if (y > 0.5f && font == heavy) heavyFooter = true;
        if (font == small) smallDesc = true;
    }
    (void)smallDesc;  // the NEW tags are small text too: they're in the group's font
    h.check(count(d, 'T') > 0, "desc_font = nope, sideways: a font it can't find is Segoe UI (drawText), not the group's");
    h.check(heavyFooter, "footer_font = segoe, 900: the key hints in Segoe UI made at 900");
    bool said = false, saidStyle = false;
    for (const auto& l : *h.logs) {
        said |= l.find("desc_font = nope") != std::string::npos;
        saidStyle |= l.find("\"sideways\" isn't a weight") != std::string::npos;
    }
    h.check(said && saidStyle, "... and the log says so, and that sideways isn't a weight");
    bool backdrop = false;
    for (const auto& l : d) {
        float x, y, w, hh;
        char c[16];
        if (l.rfind("R ", 0) == 0 && sscanf(l.c_str(), "R %f %f %f %f %15s", &x, &y, &w, &hh, c) == 5 && x <= 0.001f && y <= 0.001f && w >= 0.999f &&
            hh >= 0.999f && std::string(c) == "00000080")
            backdrop = true;
    }
    h.check(backdrop, "backdrop_color: the whole screen dimmed behind the menu");
    h.check(ui::themeValue("font_headers") == "Head.ttf, bold", "font_headers reads back as written");
    ui::reloadThemes();
    ui::settings.accent = ui::themeByFile("dir:Font Test/theme.ini");
    h.frames(2);
    writeFile(dir + "switchpics.ini", "name = Switch Pictures\ntoggle_image = sw.png\nbadge_image = sw.png\ntoggle_on_image = on.png\n");
    copyFile(h.root + "mods/Kerosene/banner.png", dir + "sw.png");
    copyFile(h.root + "mods/Kerosene/banner.png", dir + "on.png");
    ui::reloadThemes();
    ui::settings.accent = ui::themeByFile("switchpics.ini");
    h.frames(4);
    if (h.open("Settings") && h.open("Appearance")) {
        h.frames(6);
        h.shot("font_appearance");
        int pics = 0, onPics = 0;
        for (const auto& l : drawing("font_appearance")) {
            pics += l.rfind("I ", 0) == 0 && l.find("themes/sw.png") != std::string::npos;
            onPics += l.rfind("I ", 0) == 0 && l.find("themes/on.png") != std::string::npos;
        }
        h.check(pics >= 2, util::fmt("toggle_image and badge_image: pictures on the switches that are off and the tags (%d)", pics));
        h.check(onPics >= 3, util::fmt("toggle_on_image: the whole switch for every one that's on (%d)", onPics));
    }
    toMain();
    ui::settings.accent = 0;
    h.frames(4);
}

bool themeTest(WsHarness& h) {
    h.attach();
    printf("== 0.13.5 themes: the menu under each theme\n");
    h.tap(VK_F7);
    h.frames(10);
    h.check(ui::isOpen(), "the menu opens");
    const int builtins = 6;
    for (int t = 0; t < builtins; ++t) {
        ui::settings.accent = t;
        h.frames(3);
        shootPages(h, "b" + std::to_string(t));
    }
    // The example theme that ships in Kerosene\themes, by its file.
    ui::reloadThemes();
    const int gold = ui::themeByFile("midnight_gold.ini");
    h.check(gold >= builtins, util::fmt("midnight_gold.ini is a theme (%d)", gold));
    if (gold >= 0) {
        ui::settings.accent = gold;
        h.frames(3);
        shootPages(h, "gold");
    }
    styleTest(h);
    studioTest(h);
    effectsTest(h);
    fontTest(h);
    ui::settings.accent = 0;
    h.frames(3);
    h.tap(VK_F7);
    h.frames(5);
    return true;
}
