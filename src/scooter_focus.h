// Read-only ScooterBros list and service focus, Xbox build 1794606036. The app copies the
// highlighted record on focus, before the separate "request vehicle" screen.
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace scooter {
struct Arena {
    uintptr_t base, size;
    bool valid() const {
        return base && !(base & 7) && size >= 4096 && size <= 64 * 1024 * 1024 && base <= UINTPTR_MAX - size;
    }
    bool contains(uintptr_t p, size_t n) const { return !(p & 7) && p >= base && n <= size && p - base <= size - n; }
};

struct Identity {
    uint64_t model = 0;
    uint32_t serial = 0, variant = 0, saveKey = 0;
    bool valid() const { return model && serial && serial != UINT32_MAX && saveKey && saveKey != UINT32_MAX; }
};
class Focus {
    Identity current{};
    static constexpr uint32_t appId = 0xbb08193c, phoneId = 0xc44a10d7, listId = 0xb05c3242, serviceId = 0x3d4d7e7b;
    struct Header {
        uint64_t type;
        uint32_t flags, tag;
        bool active(uint32_t id) const { return (flags & 255) == 1 && tag == id; }
    };
    struct Screen {
        Header header;
        uint32_t page;
    };
    struct App {
        Header header;
        uint8_t pad0[0xc0 - sizeof(Header)];
        uintptr_t list;
        uint8_t pad1[8];
        uint32_t record;
        uint8_t pad2[0xe8 - 0xd4];
        uint64_t model;
        uint8_t pad3[0x100 - 0xf0];
        uint32_t variant, saveKey;
        uint8_t pad3b[0x114 - 0x108];
        uint32_t area, row;
        uint8_t pad4[0x180 - 0x11c];
        uintptr_t phone, screen;
    };
    static_assert(offsetof(App, variant) == 0x100 && offsetof(App, saveKey) == 0x104 && offsetof(App, record) == 0xd0 &&
                  offsetof(App, model) == 0xe8 && offsetof(App, area) == 0x114 && offsetof(App, screen) == 0x188 &&
                  sizeof(App) == 0x190 && offsetof(Screen, page) == 0x10);
    Arena arena{};
    uintptr_t owner = 0, offset = 0;
    double next = 0;
    bool wasUp = false;
    uint32_t chunk[32768]{}; // single reusable 128 KiB buffer, kept off the script stack

    // phone_app_vehicle_management_main and ..._service share the selected car.
    // The actions on the service page are not vehicle rows. Read the record again
    // even there; never pin a previous texture after the screen or phone closes.
    template <class Read> bool inspect(Read read, uintptr_t p, uint64_t& key) {
        App a;
        Header phone;
        Screen screen;
        if (!arena.contains(p, sizeof(a)) || !read(p, &a, sizeof(a)) || !a.header.active(appId) ||
            !arena.contains(a.phone, sizeof(phone)) || !read(a.phone, &phone, sizeof(phone)) ||
            !phone.active(phoneId) || !arena.contains(a.screen, sizeof(screen)) ||
            !read(a.screen, &screen, sizeof(screen)) || !screen.header.active(appId))
            return false;
        if ((screen.page != listId && screen.page != serviceId) || !a.record || a.record == UINT32_MAX || !a.model ||
            a.model == UINT64_MAX)
            return true;
        if (screen.page == listId) {
            uint32_t count = 0;
            if (a.area > 2 || !arena.contains(a.list, 0x14) || !read(a.list + 0x10, &count, sizeof(count)) ||
                a.row >= count || count > 1024)
                return true;
        }
        key = a.model;
        current = {key, a.record, a.variant, a.saveKey};
        return true;
    }

  public:
    Identity identity() const { return current; }
    void reset() {
        current = {};
        arena = {};
        owner = offset = 0;
        next = 0;
        wasUp = false;
    }
    bool bound() const { return owner != 0; }
    template <class Read> uint64_t poll(Arena live, Read read, double now, bool phoneUp) {
        current = {};
        if (!live.valid()) {
            reset();
            return 0;
        }
        if (live.base != arena.base || live.size != arena.size) {
            reset();
            arena = live;
        }
        uint64_t key = 0;
        if (owner) {
            if (inspect(read, owner, key))
                return key;
            owner = 0;
            offset = 0;
            next = 0;
        }
        // The ped task is only a wake-up hint: it need not stay active in a vehicle.
        if (phoneUp && !wasUp)
            next = 0;
        wasUp = phoneUp;
        if (now < next)
            return 0;
        for (int n = 0; n < (phoneUp ? 8 : 4) && offset < arena.size; ++n) {
            const size_t bytes = std::min<size_t>(sizeof(chunk), arena.size - offset);
            const uintptr_t start = arena.base + offset;
            offset += bytes;
            if (!read(start, chunk, bytes))
                continue;
            // Tag at +12 in an 8-aligned object. Its header can straddle two chunks.
            for (size_t i = 1; i < bytes / sizeof(uint32_t); i += 2) {
                if (chunk[i] != appId)
                    continue;
                const uintptr_t tag = start + i * 4;
                if (tag >= arena.base + 12 && inspect(read, tag - 12, key)) {
                    owner = tag - 12;
                    return key;
                }
            }
        }
        if (offset >= arena.size) {
            offset = 0;
            next = now + (phoneUp ? .12 : .60);
        } else
            next = now + (phoneUp ? 0 : .05);
        return 0;
    }
};
} // namespace scooter
