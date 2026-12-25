// undo_addons_test.cpp: the stand-in ViceHook for Phone Apps, with the game's phone and the player's buttons.
struct PhoneItem { char what; float x, y, w, h; uint32_t color; std::string text; };  // R rect, T text, P poly, I image, G glow, M mask, C clip, m and c their ends
struct PhoneGame {
    bool hooks = true, watches = true, layersWork = true;  // false: this ViceHook can't in this game
    bool drawn = false;                  // the phone's screen is drawn: it's open
    NativeWatcher heard = nullptr;
    int devices = 0;                     // made in vain: ViceHook makes one each time it can't hook the phone's screen
    int asked = 0, tries = 0, watchTries = 0, sets = 0, frees = 0;  // phoneScreenOpen, phoneScreenShow in vain, nativeWatch, phoneScreenShow
    int shown = 0, recording = 0, next = 1, clips = 0;
    std::map<int, std::vector<PhoneItem>> layers;
    std::vector<PhoneItem> now;
    std::vector<uint8_t> mask;           // the last one
    int maskW = 0, maskH = 0;
    // The player: buttons as XInput has them, the layer's stand-in pad, and keys
    int pad = 0, layerPad = 0;
    std::set<int> keys;
    bool typing = false;
    // What Kerosene kept from the game in this frame
    bool kept = false, padKept = false;  // kept: its pad filter is in
    std::set<int> keysKept;
} g_ph;
const PhoneItem* phoneItem(char what, const std::string& text = "") {  // on the phone's screen now
    if (g_ph.shown) for (const PhoneItem& i : g_ph.layers[g_ph.shown]) if (i.what == what && (text.empty() || i.text == text)) return &i;
    return nullptr;
}
void phoneItemAdd(char what, float x, float y, float w, float h, uint32_t color, const char* text = "") {
    if (g_ph.recording) g_ph.now.push_back({what, x, y, w, h, color, text});
}
BOOL fWatch(uint64_t id, NativeWatcher w) {
    mayFault("phone watch");
    ++g_ph.watchTries;
    if (id != 0x0D8086C86FDC8EFCull || !g_ph.watches) return FALSE;
    return g_ph.heard = w, TRUE;
}
BOOL fScreenOpen() {
    mayFault("phone open");
    ++g_ph.asked;
    if (!g_ph.hooks) ++g_ph.devices, Sleep(4);
    return g_ph.hooks && g_ph.drawn;
}
BOOL fScreenShow(int layer) {
    mayFault("phone show");
    if (!g_ph.hooks) ++g_ph.devices;
    if (!g_ph.hooks || (layer && !g_ph.layers.count(layer))) return ++g_ph.tries, FALSE;
    return ++g_ph.sets, g_ph.shown = layer, TRUE;
}
int fLayerBegin(int layer) {
    mayFault("layer begin");
    if (g_ph.recording || !g_ph.layersWork || (layer && !g_ph.layers.count(layer))) return -1;
    if (!layer) layer = g_ph.next++;
    g_ph.now.clear();
    return g_ph.recording = layer;
}
void fLayerEnd() {
    mayFault("layer end");
    if (!g_ph.recording) return;
    g.bad += g_ph.clips != 0;  // each clip that was opened is closed
    g_ph.clips = 0, g_ph.layers[g_ph.recording] = std::move(g_ph.now), g_ph.recording = 0, g_ph.now.clear();
}
void fLayerFree(int layer) { mayFault("layer free"), g.bad += !g_ph.layers.erase(layer), g_ph.shown = g_ph.shown == layer ? 0 : g_ph.shown, ++g_ph.frees; }
void fClipBegin(float x, float y, float w, float h) { mayFault("clip"), phoneItemAdd('C', x, y, w, h, 0), ++g_ph.clips; }
void fClipEnd() { phoneItemAdd('c', 0, 0, 0, 0, 0), --g_ph.clips; }
void standInPhone(vhx::Calls& c) {
    c.nativeWatch = fWatch, c.phoneScreenOpen = fScreenOpen, c.phoneScreenShow = fScreenShow;
    c.layerBegin = fLayerBegin, c.layerEnd = fLayerEnd, c.layerFree = fLayerFree, c.clipBegin = fClipBegin, c.clipEnd = fClipEnd;
}
std::string phoneNow() { return g_ph.shown ? "a picture on the phone. " : ""; }
