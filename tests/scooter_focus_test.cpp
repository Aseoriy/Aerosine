// g++ -std=c++17 tests/scooter_focus_test.cpp -o ... && ...
#include "../src/scooter_focus.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

int main() {
    constexpr uint64_t tempesta = 0xc5dfeb180225a12aULL, another = 0x2134ab298adf9564ULL;
    scooter::Focus focus;
    scooter::Arena vm{0x10000000, 0xd00000};
    std::vector<uint8_t> mem(vm.size);
    size_t off = 0x53b330, phone = 0x400, screen = 0x500, list = 0x600;
    auto put = [&](size_t p, auto v) { std::memcpy(&mem.at(p), &v, sizeof(v)); };
    size_t copied = 0;
    auto read = [&](uintptr_t p, void* dest, size_t n) {
        assert(vm.contains(p, n));
        copied += n;
        std::memcpy(dest, &mem.at(p - vm.base), n);
        return true;
    };
    auto populate = [&]() {
        put(off+8, 0x101u); put(off+12, 0xbb08193cu);
        put(phone+8, 1u); put(phone+12, 0xc44a10d7u);
        put(screen+8, 1u); put(screen+12, 0xbb08193cu); put(screen+16, 0xb05c3242u);
        put(off+0xc0, vm.base+list); put(list+16, 17u);
        put(off+0x100, 17u); put(off+0x104, 234u);
        put(off+0xd0, 98u); put(off+0xe8, tempesta); put(off+0x114, 2u); put(off+0x118, 3u);
        put(off+0x180, vm.base+phone); put(off+0x188, vm.base+screen);
    };
    double time = 0;
    auto poll = [&](bool up=true) { copied=0; time += 1./60; return focus.poll(vm, read, time, up); };
    auto find = [&](bool up=true) { for (int i=0; i<180; ++i) if (auto key=poll(up)) return key; return uint64_t(0); };
    populate();
    assert(find()==tempesta);
    for (unsigned i=0; i<10000; ++i) {
        put(off+0x114, i%3); put(off+0x118, i%17); put(off+0xe8, i%2 ? tempesta : another);
        assert(poll(i%2)==(i%2 ? tempesta : another) && copied<512);
    }
    put(screen+16, 0x3d4d7e7bu); assert(poll()==tempesta && focus.bound());
    put(off+0x118, 0xffffffffu); assert(poll()==tempesta); // action index not a row
    put(off+0xe8, another); assert(poll()==another);
    put(off+0xd0, 0u); assert(!poll());
    populate();
    for (auto page : {0xe73ebaecu, 0x9004aaedu, 0x3dae7908u, 0x2dcd125bu, 0xe8516845u}) {
        put(screen+16, page); assert(!poll() && focus.bound());
    }
    put(screen+16, 0x3d4d7e7bu); assert(poll()==tempesta);
    put(off+0x188, uint64_t(0)); assert(!poll());
    populate(); put(screen+16, 0x3d4d7e7bu); assert(find()==tempesta); // trainer reloaded on detail screen
    put(screen+16, 0xb05c3242u); assert(poll()==tempesta);
    put(off+0xd0, 0u); assert(!poll());
    populate(); assert(poll()==tempesta);
    const auto selected=focus.identity();
    assert(selected.valid() && selected.serial==98 && selected.variant==17 && selected.saveKey==234);
    put(off+0x104, 235u); assert(poll()==tempesta && focus.identity().saveKey==235);
    put(off+0x104, 0u); assert(poll()==tempesta && !focus.identity().valid()); // stock picture still OK
    populate(); put(off+0xd0, ~0u); assert(!poll() && !focus.identity().valid());
    populate(); put(off+0x118, 17u); assert(!poll());
    populate(); put(off+0x114, 3u); assert(!poll());
    populate(); put(off+0xc0, vm.base+vm.size-8); assert(!poll());
    populate(); put(off+0x188, uint64_t(0)); assert(!poll() && !focus.bound());
    populate(); assert(find()==tempesta);
    put(phone+8, 0u); assert(!poll() && !focus.bound());
    populate(); put(screen+12, 0x1234u); assert(!find());
    populate(); put(off+0x180, ~uint64_t(7)); assert(!find());
    populate(); assert(find()==tempesta);
    vm.base += 0x2000000; assert(!poll());
    std::fill(mem.begin(), mem.end(), uint8_t(0));
    off = 128*1024-8;
    populate();
    assert(find(false)==tempesta);
    assert(!focus.poll(vm, [](uintptr_t,void*,size_t){return false;}, time+1, true));
    assert(!focus.poll({~uintptr_t(7), 8192},read,time+2,true));
    assert(!focus.poll({0, 8192},read,time+3,true));
    std::puts("PASS: focus x10000, details, close, invalid IDs, pointers, changed arena, chunk boundary, inactive ped hint");
}
