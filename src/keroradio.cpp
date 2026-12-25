// Kerosene - KERO Radio (0.15.0, Vehicle > KERO Radio): the songs in mods\Kerosene\radio as a station of the car's radio.
//
// The station is one like an addon's: made through the undo list (undo.h), its songs played by radio_songs.h, with a volume and
// an order of its own. It's there while the folder has songs. The folder is looked at every few seconds, and what's new is only taken
// once two looks in a row are the same: a file that's still being copied isn't a song yet.
//
// Its icon: the radio wheel only shows pictures of the game's own picture file. So one that the game has no use for, a test picture
// of triangles as big as the stations' icons, becomes ours when the game reads it (ViceHook's textureSwapAdd). The file stays as it is.
#include "kerosene.h"
#include "radio_songs.h"
#include "ttpf.h"
#include "undo.h"
#include "vhx.h"

namespace keroradio {
namespace {
constexpr char kId[] = "radio_kerosene";
bool g_on = true, g_shuffle = false;
int g_volume = 100;
double g_next = 0, g_played = 0;
uint64_t g_seen = 0, g_in = 0;  // the songs there: as last seen, and on the station now. 0: none

constexpr uint64_t kTestPicture = 0xDFD63CE6E25FE092ull;
constexpr uint64_t kIcon[] = {
#include "kero_radio_icon.inl"
};
static_assert(std::size(kIcon) == 64 * 64 + 32 * 32, "256 x 256 and 128 x 128");
uint64_t g_icon = 0;        // 0: Symphony FM's
bool g_iconDone = false;    // it is there, or can't be
double g_iconSince = 0;
constexpr double kIconWait = 20;  // the station comes without it then

void iconIn(double now) {
    if (!g_iconSince) g_iconSince = now;
    if (!vhx::ready(vhx::Feature::Textures)) return void(g_iconDone = true);
    if (!vpreview::lookForPictures()) return void(g_iconDone = now > g_iconSince + kIconWait);
    g_iconDone = true;
    std::vector<ttpf::Piece> pieces;
    std::string why;
    bool ok = ttpf::repaint(kTestPicture, 256, 256, 2, kIcon, &pieces, &why);
    for (const ttpf::Piece& p : pieces) {
        const auto add = [&p](uint32_t stored) { return vhx::calls().textureSwapAdd("ttdb_ui.ttpf", p.offset, stored, uint32_t(p.bytes.size()), p.bytes.data()) > 0; };
        ok = ok && add(p.stored) && (!p.padding || add(p.stored - p.padding));  // whichever the game asks for
    }
    if (ok) g_icon = kTestPicture;
    util::log("kero radio: %s", ok ? "its icon is in" : ("no icon of its own: " + (why.empty() ? std::string("ViceHook can't swap pictures here") : why)).c_str());
}

std::wstring folder() { return util::dataDir() + L"radio"; }
undo::Key key() { return undo::station(kId); }
uint32_t station() { return uint32_t(key().a); }
bool isUp() { return undo::onTop(undo::kKerosene, key()); }
void apply() { songs::own(station(), float(g_volume) / 100, g_shuffle); }
void take() {
    undo::unset(undo::kKerosene, undo::radioTune());
    undo::unset(undo::kKerosene, key());
    g_in = 0;
}
void play() {
    if (const std::string why = vhx::why(vhx::Feature::Radio); !why.empty()) return util::notify("%s", why.c_str());
    if (!g_on) return util::notify("KERO Radio is off");
    if (!isUp()) return util::notify("Put some songs in mods\\Aerosine\\radio first");
    undo::Value v;
    v.u = station();
    if (!vhx::calls().radioStationNow() || !undo::set(undo::kKerosene, undo::radioTune(), v)) return util::notify("Get in a vehicle with a radio first");
    g_played = util::now();
    util::notify("This car's radio is on KERO Radio");
}
}  // namespace

void read(const util::Ini& ini) {
    g_on = ini.geti("kero_radio", 1) != 0;
    g_shuffle = ini.geti("kero_radio_shuffle", 0) != 0;
    g_volume = std::clamp(ini.geti("kero_radio_volume", 100), 0, 100);
}
void write(util::Ini& ini) {
    ini.seti("kero_radio", g_on);
    ini.seti("kero_radio_shuffle", g_shuffle);
    ini.seti("kero_radio_volume", g_volume);
}

void switchOff() {
    g_on = false;
    take();
}
void off() {  // Unload Kerosene: the rest of its frame still comes here
    take();
    g_next = util::now() + 5;
}

void tick(double now) {
    if (now < g_next) return;
    g_next = now + 3;
    if (!g_on || !vhx::ready(vhx::Feature::Radio) || !game::me().valid()) return;
    // Play KERO Radio was for that car then: another station since is the player's choice.
    if (now > g_played + 5)
        if (const uint32_t plays = vhx::calls().radioStationNow(); plays && plays != station()) undo::tuneOver(undo::kKerosene);
    static bool s_made = false;
    if (!s_made) s_made = true, CreateDirectoryW(folder().c_str(), nullptr);
    if (const uint64_t is = songs::look(folder()); is != g_seen) {
        g_seen = is;
        return;
    }
    const bool up = isUp();
    if (up && g_seen == g_in) return;
    if (!g_seen) return take();
    if (up) {
        songs::reread(station(), folder());
    } else {
        if (!g_iconDone) iconIn(now);
        if (!g_iconDone) return;
        undo::Value v;
        v.u = g_icon, v.id = kId, v.name = "KERO Radio", v.path = folder();
        if (!undo::set(undo::kKerosene, key(), v)) {  // the game's radio isn't there yet
            g_next = now + 10;
            return;
        }
        apply();
    }
    g_in = g_seen;
    util::log("kero radio: %d song(s)", songs::count(station()));
}

int buildMenu() {
    const int id = ui::create("KERO Radio");
    const std::string why = vhx::why(vhx::Feature::Radio);
    ui::get(id)
        .toggle("KERO Radio", &g_on, "Your own station on the car radio, with the songs you put in mods\\Aerosine\\radio (MP3, WAV, FLAC, M4A, WMA, AAC). It's on the radio wheel with the others.", [] {
            if (!g_on) take();
            g_next = 0;
            settingsm::save();
        })
        .noSave().markNew("0.15.0").offIf(why)
        .action("Play KERO Radio", "Puts the radio of the car you're in on KERO Radio. If it stays quiet, turn the car's radio on.", [] { play(); })
        .markNew("0.15.0").offIf(why)
        .info("Songs", "How many songs are on it. New ones in the folder are found within a few seconds. Songs over about 12 minutes are left out.",
              [] { return isUp() ? std::to_string(songs::count(station())) : i18n::tr("None yet"); })
        .integer("Volume", &g_volume, 0, 100, 5, "%d%%", "How loud KERO Radio is. The game's own volume settings don't change it.", [] { apply(); settingsm::save(); })
        .noSave().markNew("0.15.0").offIf(why)
        .toggle("Shuffle", &g_shuffle, "On: a new order each time. Off: by file name.", [] { apply(); settingsm::save(); })
        .noSave().markNew("0.15.0").offIf(why);
    return id;
}
}  // namespace keroradio
