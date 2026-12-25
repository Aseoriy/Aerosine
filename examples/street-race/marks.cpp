// Teaches: one marker that moves from gate to gate.
// What each function is for is in the .h file of the same name.
#include "marks.h"

#include "kero.h"

namespace marks {
namespace {
using kero::api;
using kero::ctx;

struct Mark { uint32_t kind, color; KeroMarker id; };
Mark g_next = {KEROSENE_MARKER_KIND_OBJECTIVE, KEROSENE_MARKER_COLOR_KEEP, 0};
Mark g_after = {KEROSENE_MARKER_KIND_DOT, KEROSENE_MARKER_COLOR_PURPLE, 0};
Mark g_ghost = {KEROSENE_MARKER_KIND_DOT, KEROSENE_MARKER_COLOR_WHITE, 0};

// One marker that moves is better than a new one for each gate: it keeps its look, and there's only a small number to go round.
void put(Mark& m, float x, float y, float z) {
    if (!kero::can(kero::Marker)) return;
    if (m.id && api->marker_move(ctx, m.id, x, y, z) == KEROSENE_OK) return;
    m.id = 0;  // there was none yet, or it's gone: a new one
    if (api->marker_add(ctx, x, y, z, m.kind, &m.id) == KEROSENE_OK && m.color && kero::can(kero::MarkerLook))
        api->marker_look(ctx, m.id, KEROSENE_MARKER_ICON_KEEP, m.color, 0);
}
void take(Mark& m) {
    if (m.id) api->marker_remove(ctx, m.id);
    m.id = 0;
}
}  // namespace

void show(const Gate& next, const Gate* after) {
    put(g_next, next.x, next.y, next.z);
    if (after) put(g_after, after->x, after->y, after->z);
    else take(g_after);
}
void ghost(P3 p) { put(g_ghost, p.x, p.y, p.z); }
void hideGhost() { take(g_ghost); }
void hide() { take(g_next), take(g_after), take(g_ghost); }
void forget() { g_next.id = g_after.id = g_ghost.id = 0; }
}  // namespace marks
