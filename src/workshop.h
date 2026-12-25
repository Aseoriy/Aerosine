// Kerosene - the Workshop (0.13.5): themes and addons from kerosene.gg, browsed, installed, updated and removed in the
// menu. docs/WORKSHOP.md has the whole design; this header has the four small layers it stands on and its own calls.
//
//   wcrypto.cpp   SHA-256 (every file is checked against the catalog) and Ed25519 signature checks (the catalog)
//   json.cpp      a small, strict JSON reader and writer (the catalog, installed.json)
//   net.cpp       one HTTPS GET through Windows' own WinHTTP, shared with the update check (updates.cpp)
//   workshop.cpp  the catalog, installs, updates, removal, thumbnails, and the Workshop's pages
//
// Nothing here starts a process, loads a library, writes outside mods\ (the Workshop's own files and the .asi files it
// installed), or touches the network before the player has turned the Workshop on.
#pragma once

#include "core.h"

#include <atomic>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace wcrypto {
// SHA-256, streamed (a download is hashed as it arrives).
struct Sha256 {
    uint32_t h[8];
    uint64_t total = 0;
    uint8_t buf[64];
    size_t fill = 0;
    Sha256();
    void update(const void* data, size_t n);
    void final(uint8_t out[32]);
};
void sha256(const void* data, size_t n, uint8_t out[32]);
bool sha256File(const std::wstring& path, uint8_t out[32], uint64_t* size);  // false: can't be read
std::string hex(const uint8_t* p, size_t n);                                // lowercase
bool unhex(const std::string& s, uint8_t* out, size_t n);                   // exactly 2n hex digits
// Ed25519 (RFC 8032) verification: sig is R || S, pub the 32-byte public key. Strict: S must be below the group order.
bool ed25519Verify(const uint8_t sig[64], const uint8_t* msg, size_t n, const uint8_t pub[32]);
}  // namespace wcrypto

namespace json {
struct Value {
    enum Type : uint8_t { Null, Bool, Number, String, Array, Object };
    Type type = Null;
    bool b = false;
    double num = 0;
    std::string str;
    std::vector<Value> arr;
    std::vector<std::pair<std::string, Value>> obj;

    const Value* get(const char* key) const;  // an object's member, or null
    std::string s(const char* key, const std::string& def = "") const;  // a string member
    double n(const char* key, double def = 0) const;                    // a number member
    bool flag(const char* key, bool def = false) const;                 // a bool member
    const std::vector<Value>& list(const char* key) const;              // an array member (empty if none)
    Value& set(const std::string& key, Value v);                         // add or replace a member (an object)
    static Value string(std::string s);
    static Value number(double d);
    static Value boolean(bool v);
    static Value object();
    static Value array();
};
// Strict RFC 8259 JSON, UTF-8. At most 64 levels deep. false: *err says where and why.
bool parse(const std::string& text, Value* out, std::string* err = nullptr);
std::string write(const Value& v, bool pretty = true);
}  // namespace json

namespace net {
struct Request {
    std::wstring host;                   // only hosts the caller allows (the Workshop: kerosene.gg and its subdomains)
    std::wstring path;                   // "/workshop/v1/index.json"
    std::string etag;                    // If-None-Match (304: nothing to read)
    uint64_t maxBytes = 1u << 20;        // the answer is cut off (and the request fails) past this
    std::wstring saveTo;                 // stream the body into this file instead of memory (hashed on the way)
    const std::atomic<bool>* cancel = nullptr;
    std::atomic<uint64_t>* progress = nullptr;  // bytes read so far
    const char* accept = "*/*";
    const char* purpose = "workshop";    // in the User-Agent: what the request is for
    int readTimeoutMs = 15000;
};
struct Answer {
    int status = 0;                      // HTTP status (0: no answer)
    std::string body;                    // when not saved to a file
    std::string etag, location;
    uint8_t sha256[32] = {};             // of the body as received
    uint64_t bytes = 0;
    std::string error;                   // why it failed, in plain words (for the log)
};
// One HTTPS GET, blocking: background threads only, never the game's. Redirects aren't followed. True: an answer came
// (any status); false: none (offline, refused, cut off, cancelled), with a->error.
bool fetch(const Request& r, Answer* a);
std::wstring userAgent(const char* purpose);
}  // namespace net

namespace workshop {
int buildMenu();                      // Main Menu > Workshop (after the other pages exist: Search All indexes it)
int settingsMenu();                   // Settings > Advanced > Workshop
void tick(double now);                // UI fiber, every frame
int updateCount();                    // installed items with a newer version in the catalog
void readSettings(const util::Ini& ini);
void writeSettings(util::Ini& ini);
void shutdown();                      // DllMain detach: the download thread is told to stop (no natives)

// Themes (ui.cpp): installed themes, and the one being previewed. key: "ws:<id>" (installed) or "wsp:<id>" (preview).
struct ThemeDir {
    std::string key, name;
    std::wstring dir;
};
std::vector<ThemeDir> themeDirs();
std::wstring themeDirFor(const std::string& key);  // "" when there's no such theme

// Addon API 1.3 (addons.cpp).
struct AddonInfo {
    bool fromWorkshop = false, updateAvailable = false, updateStaged = false, revoked = false;
    std::string installed, latest;
};
std::string itemForFile(const std::string& asiFile);    // the Workshop item an addon's .asi (its file name) belongs to; "" if none
bool addonInfo(const std::string& asiFile, AddonInfo* out);  // by the addon's .asi; false: the Workshop has never heard of it
bool openItem(const std::string& id);                    // opens the menu on its page; false: not in the catalog
bool lists(const std::string& addonId, std::string* name = nullptr, std::string* item = nullptr);  // (API 1.3) an addon the catalog lists, by its addon id: its name and item id
bool active();                                           // the player turned the Workshop on, and it's on
void openMain();                                         // opens the menu on the Workshop's first page
std::string diagnosticSummary();                         // plain-text summary for diagnostic log export
}  // namespace workshop
