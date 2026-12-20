// Build 1794606036, ePedScriptConfigFlags. The locomotion profile selector
// and the interior sprint test both check bit 7 at byte 0x52 of the flag
// component (base 0x10). This is (0x52 - 0x10) * 8 + 7 = 535.
// Let the game map the stick and the user's sprint binding through its
// Default profile. No controller polling, camera change or gait injection.
namespace indoorSprint {
constexpr int kUseDefaultGait = 535;
// These two groups of four floats are the controlled ped's own derived
// values. Never edit shared records, the action map, stamina, or the actor's
// original animation profile. The game's movement task retains its own copy.
namespace speed {
#include "indoor_gait.inl"
using Address=uintptr_t;
static Ped owner{};
static uint32_t entity=0;
static BandState state{};
static int logCount=0;
#if defined(_WIN32) && defined(_MSC_VER)
template<class T> T read(Address p) { T v; std::memcpy(&v,(const void*)p,sizeof v); return v; }
static bool layout(Address image) {
    __try {
        return image && !std::memcmp((const void*)(image+0x4d9f7c0),"\x89\xc8\x25\x00\x00\x3e\x00\x3d\x00\x00\x06\x00",12)
            && !std::memcmp((const void*)(image+0x575910),"\x56\x57\x48\x83\xec\x28\x48\x8d\x7c\x24\x24\x48\x89\xce\x48\x89\xf9",17)
            && !std::memcmp((const void*)(image+0x5759c9),"\x0f\xb6\x05\xf9\xb1\xa9\x07\x48\x8b\x8e\x58\x01\x00\x00",14)
            && !std::memcmp((const void*)(image+0x5759e1),"\x48\x8b\x0d\xc8\xb1\xa9\x07",7)
            && !std::memcmp((const void*)(image+0x2fd13),"\x48\x8d\x54\x24\x34\x48\x8d\x8e\x38\x14\x00\x00",12)
            && !std::memcmp((const void*)(image+0x309b8),"\xc4\xc2\x79\x18\xd0\xc5\xf8\x5c\xc1\xc4\xe2\x79\xa8\xd1",14);
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static Address outdoorTable(Address image, Address model) {
    if (!model) return 0;
    const auto id=read<unsigned char>(image+0x8010bc9);
    const auto indices=read<Address>(model+0x158), registry=read<Address>(image+0x8010bb0);
    if (!indices || !registry) return 0;
    auto index=read<uint16_t>(indices+2u*id);
    if (index==0xffff) return 0;
    return read<Address>(registry+8u*index);
}
static Bands curve(Address record,float fitness) {
    Bands out{};
    if (record && fitness>=0.f && fitness<=1.f) {
        for (int j=0;j<4;j++) {
            const Address slot=record+0xd0*j;
            const float a=read<float>(slot+0x84), b=read<float>(slot+0x94);
            out.low[j]=read<float>(slot+0x54);
            out.high[j]=std::fma(fitness,b-a,a);
        }
    }
    return out;
}
static int updateGuarded(Address image,Address ped,bool full,bool restore) {
    __try {
        const auto id=read<uint32_t>(ped+0x9c);
        if ((id&0x3e0000)!=0x60000 || (restore && entity!=id)) return 0;
        const auto mover=reinterpret_cast<Address(*)(uint32_t)>(image+0x4d9f7c0)(id);
        if (!mover || read<Address>(mover+0x14b0)!=ped) return 0;
        if (read<unsigned char>(mover+0x148c) || read<unsigned char>(mover+0x1476) ||
            read<unsigned char>(mover+0x1474)!=1 || read<int>(mover+0x1434)!=4 || read<int>(mover+0x1448)!=4)
            return 0;
        if (entity!=id) { state={};entity=id; }
        // Only the standard human scale. Different rigs keep their own rates.
        const auto type=read<Address>(ped+0x20);
        if (!type) return 0;
        const auto modelClass=read<uint32_t>(type+0x264);
        if (modelClass && modelClass!=0xf6a70676u) return 0;
        Bands current{};
        std::memcpy(current.low,(const void*)(mover+0x1424),16);
        std::memcpy(current.high,(const void*)(mover+0x1438),16);
        const float factor=full?1.f:read<float>(mover+0x6ea0);
        const Address primary=read<Address>(mover+0x6300), fallback=read<Address>(mover+0x2150);
        const auto resolve=reinterpret_cast<Address(*)(Address,uint32_t)>(image+0x575910);
        Address selected=read<Address>(mover+0x2a80);
        if (!selected && primary) selected=resolve(primary,id);
        if (!selected && fallback) selected=resolve(fallback,id);
        if (!selected) return 0;
        const Bands local=curve(selected,factor);
        if (restore) {
            if (!state.restore(current,local)) return 0;
        } else {
            auto normal=outdoorTable(image,primary);
            if (!normal) normal=outdoorTable(image,fallback);
            if (!normal) return 0;
            const Bands target=curve(normal,factor);
            if (!state.apply(current,local,target)) return 0;
        }
        if (read<uint32_t>(ped+0x9c)!=id || read<Address>(mover+0x14b0)!=ped) return 0;
        std::memcpy((void*)(mover+0x1424),current.low,16);
        std::memcpy((void*)(mover+0x1438),current.high,16);
        return 1;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
static void sync(const Ped& p,bool restore) {
    static const Address image=Address(getGameBase());
    static bool ok=layout(image);
    if (!ok) return;
    Address ped=metaped::pedObject(p);
    if (!ped) return;
    const bool full=PED::GET_PED_CONFIG_FLAG(p,505)!=FALSE;
    int result=updateGuarded(image,ped,full,restore);
    if (result<0) {
        ok=false;
        util::log("Indoor sprint: speed table unavailable, disabled for this session");
    } else if (result && !restore && logCount++<6) {
        util::log("Indoor sprint: speed curve %.2f -> %.2f, sprint %.2f -> %.2f m/s",
                  state.previous.high[2],state.applied.high[2],state.previous.high[3],state.applied.high[3]);
    }
}
#else
static void sync(const Ped&,bool) {}
#endif
// Some walk zones use the same local movement curves as shops but are
// outdoors. Consult the profile feeding both native selectors BEFORE the
// player flag is considered. Reading the final input profile here would
// cancel our own change on the next tick.
static bool areaProfile(uint32_t profile) {
    switch (profile) {
        case 0x823aad82u: // Walk-only zone observed at the hotel pool and inside
        case 0x7748019au: // RestrictedArea
        case 0xdbe4bf79u: // Shop
        case 0xe2906fc5u: // Apartment
        case 0x216993eau: // Interior
        case 0xe9091537u: // Indoors
            return true;
        default: return false;
    }
}
#if defined(_WIN32) && defined(_MSC_VER)
static bool rawProfileLayout(Address image) {
    __try {
        return layout(image)
            && !std::memcmp((const void*)(image+0x575921),"\xe8\xfa\x00\x00\x00",5)
            && !std::memcmp((const void*)(image+0x575a20),"\x56\x48\x83\xec\x20\x48\x89\xce\x89\xd1\xe8\x11\x90\x8f\x04",15)
            && !std::memcmp((const void*)(image+0x575a3c),"\xba\xde\xa4\xce\xea\x48\x89\xc1\x49\x89\xf0\xc7\x06\x00\x00\x00\x00",17)
            && !std::memcmp((const void*)(image+0x575a56),"\xc7\x06\xd5\x46\xdf\xe4\x48\x83\xc4\x20\x5e\xc3",12);
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static uint32_t readZoneGuarded(Address image,Address ped,bool& ok) {
    __try {
        const auto id=read<uint32_t>(ped+0x9c);
        if ((id&0x3e0000)!=0x60000) return 0;
        const auto mover=reinterpret_cast<Address(*)(uint32_t)>(image+0x4d9f7c0)(id);
        if (!mover || read<Address>(mover+0x14b0)!=ped) return 0;
        uint32_t value=0;
        reinterpret_cast<void(*)(uint32_t*,uint32_t)>(image+0x575a20)(&value,id);
        return (read<uint32_t>(ped+0x9c)==id) ? value : 0;
    } __except(EXCEPTION_EXECUTE_HANDLER) { ok=false;return 0; }
}
static uint32_t zoneProfile(const Ped& p) {
    static const Address image=Address(getGameBase());
    static bool ok=rawProfileLayout(image);
    if (!ok) return 0;
    Address ped=metaped::pedObject(p);
    if (!ped) return 0;
    return readZoneGuarded(image,ped,ok);
}
#else
static uint32_t zoneProfile(const Ped&) { return 0; }
#endif
static void release() {
    if (state.active && owner.valid() && game::exists(owner)) sync(owner,true);
    owner={};entity=0;state={};
}
static void apply(const Ped& p) {
    owner=p;
    sync(p,false);
}
} // namespace speed

static Ped held{};
static bool supported = false;
static double nextCheck = 0;
static unsigned reports = 0;

void release() {
    speed::release();
    const Ped p = held;
    held = Ped{};
    nextCheck = 0;
    if (p.valid() && game::exists(p) && PED::GET_PED_CONFIG_FLAG(p, kUseDefaultGait))
        PED::SET_PED_CONFIG_FLAG(p, kUseDefaultGait, FALSE);
}
void tick(const Ped& p, double now) {
    if (!supported) return;
    if ((held.valid() && held != p) || (speed::owner.valid() && speed::owner != p)) release();
    if (!S.indoorSprint || !p.valid() || S.freeze || noclip::active() || teleport::busy() ||
        !PED::IS_PED_ON_FOOT(p) || PED::IS_PED_DEAD_OR_DYING(p, TRUE) ||
        STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS() || CAM::IS_SCREEN_FADED_OUT() ||
        PED::IS_PED_USING_ANY_SCENARIO(p, FALSE)) {
        if (held.valid() || speed::owner.valid()) release();
        return;
    }
    if (now < nextCheck) return;
    const bool inside=INTERIOR::GET_INTERIOR_FROM_ENTITY(p)!=0;
    const auto area=speed::zoneProfile(p);
    // A robbery can take place inside a shop. Leave its own movement rules alone.
    constexpr uint32_t robbery=0xc44a908au;
    if (area==robbery || (!inside && !speed::areaProfile(area))) {
        if (held.valid() || speed::owner.valid()) release();
        nextCheck=now+.06;
        return;
    }
    nextCheck=now+.06;
    speed::apply(p);
    // A pre-existing flag belongs to the game or another mod, never clear it.
    if (PED::GET_PED_CONFIG_FLAG(p, kUseDefaultGait)) return;
    PED::SET_PED_CONFIG_FLAG(p, kUseDefaultGait, TRUE);
    const bool set = PED::GET_PED_CONFIG_FLAG(p, kUseDefaultGait) != FALSE;
    if (set) held = p;
    if (reports++ < 10) util::log("Indoor sprint: native default movement profile %s (%s %08X)", set ? "requested" : "flag not accepted", inside ? "interior" : "zone", area);
}
} // namespace indoorSprint

// Only with an unload handler: the movement flag and the speed curve go back before a reload unloads Kerosene, so a
// reload never leaves you sprinting indoors (util::onPluginUnload).
void initIndoorSprint(HMODULE) {
    if (getGameVersion() != KEROSENE_GAME_BUILD || !game::nativeOk(0x376D4AEC811ACEE7ull) ||
        !game::nativeOk(0x40BE3B9CE6EC01B3ull) || !game::nativeOk(0xA89B909E4BE89767ull)) return;
    indoorSprint::supported = util::onPluginUnload(indoorSprint::release);
}
