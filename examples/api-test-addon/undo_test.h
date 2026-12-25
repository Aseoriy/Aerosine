/* PRIVATE: for API Test and its partner only (0.15.0). Not part of the addon API, and not for your addon.
 *
 * Kerosene undoes what an addon changed when it stops (src\undo.h). The calls that will let every addon make such changes
 * come with addon API 1.4, and a call in kerosene_addon.h can never be taken back, so until they're there this table lets
 * API Test try the undo for real: get_interface("kerosene.undotest") gives it to kerosene.apitest and
 * kerosene.apitest.partner and NULL to anyone else, and nothing lists it. It changes without notice, and it goes away when
 * the real 1.4 calls exist. Handling, siren traffic, map markers and messages have theirs, so here they can only be asked about.
 *
 * Plain C types, included by Kerosene (src\addons.cpp) and by the addon. Every call takes api->context first and runs on
 * Kerosene's menu fiber or in a job; none waits. Each returns a KeroResult unless it says otherwise:
 *   KEROSENE_BAD_ARG     a null pointer, a number that isn't one, a kind that can't be used there
 *   KEROSENE_BAD_HANDLE  that car or ped is gone, or that change isn't yours
 *   KEROSENE_LIMIT       your share, or everyone's, is used up (share): nothing changed
 *   KEROSENE_ERROR       ViceHook or the game refused: nothing changed
 * No include guard on purpose: the tests build both addons into one program, each in a namespace of its own. */

/* The kinds, in the order of undo::Kind (addons.cpp checks that). */
enum {
    UNDOTEST_MARKER, UNDOTEST_SOUND,                               /* things: sound, remove. Marker: only ready and count */
    UNDOTEST_HANDLING, UNDOTEST_BONE_TURN, UNDOTEST_BONE_MOVE,     /* values: set, unset, on_top, read. Handling: only ready, on_top and count */
    UNDOTEST_PICTURE_VALUE, UNDOTEST_PRESET, UNDOTEST_TUNE, UNDOTEST_STATION,
    UNDOTEST_TILE, UNDOTEST_LABEL,
    UNDOTEST_SIREN,                                                /* only ready, on_top and count */
    UNDOTEST_OBJECTIVE, UNDOTEST_PROMPT,                           /* only ready, on_top and count. Prompt: sub is the control's hash */
    UNDOTEST_HINT, UNDOTEST_SUBTITLE, UNDOTEST_NOTICE, UNDOTEST_ALERT, /* things: only ready and count */
    UNDOTEST_OWNED,                                                /* only ready and count */
    UNDOTEST_BODY_PART, UNDOTEST_WORN, UNDOTEST_GAME_VALUE,        /* only ready and count */
    UNDOTEST_WEAPON_STAT, UNDOTEST_WHEEL_ITEM,                     /* only ready and count */
    UNDOTEST_KINDS
};

/* What all addons share (share): of each, one addon may have only so many. */
enum { UNDOTEST_SHARE_BONES, UNDOTEST_SHARE_TILES, UNDOTEST_SHARE_LABELS, UNDOTEST_SHARE_MARKERS, UNDOTEST_SHARE_CHANGED_CARS,
       UNDOTEST_SHARE_SOUNDS, UNDOTEST_SHARE_STATIONS, UNDOTEST_SHARE_PICTURES, UNDOTEST_SHARE_OWNED,
       UNDOTEST_SHARE_BODIES, UNDOTEST_SHARE_WORN, UNDOTEST_SHARE_VALUES,
       UNDOTEST_SHARE_WEAPON_STATS, UNDOTEST_SHARE_WHEEL_ITEMS,
       UNDOTEST_SHARE_VEHICLES, UNDOTEST_SHARE_PEDS, UNDOTEST_SHARES,
       UNDOTEST_SHARE_OWN = 0x100 /* added to one: only your own number (used is -1), which is quick for cars and peds too */ };
typedef struct UndoTestShare {
    int32_t mine, share; /* what you have now, and the most you may have */
    int32_t used, most;  /* what everyone has now, and where addons are stopped */
} UndoTestShare;

/* What is changed. */
typedef struct UndoTestKey {
    int32_t kind;
    uint32_t sub;       /* handling: the field (VH_HANDLING_*). Bones: the bone's tag. Picture value: joaat of its name.
                           Tile: its id, the joaat of a name of yours. Label: its hash */
    uint64_t entity[2]; /* handling, siren: the car. Bones: the ped */
    const char* id;     /* station: its id, which nobody else's station has */
} UndoTestKey;

/* What it is changed to. */
typedef struct UndoTestValue {
    float f[6];         /* picture value: [0]. Turn: x, y, z degrees. Move: x, y, z metres, then three scales (1: as it is).
                           Preset: [0] its strength, [1] the seconds it fades in over */
    uint64_t hash;      /* preset: joaat of its name. Tune: joaat of the station's id. Station: its icon, 0 for the usual one.
                           Tile: its icon, a UI picture's name64 (never 0) */
    const char* name;   /* station: what the radio shows. Label: its text, up to 511 bytes (both UTF-8) */
    const char* folder; /* station: the folder its sound files are in (UTF-8) */
} UndoTestValue;

typedef struct UndoTestV1 {
    uint32_t size; /* sizeof(UndoTestV1) */

    /* 1 when this ViceHook can change that kind in this game, else 0 with the reason in WHY (which may be NULL). */
    int32_t(KEROSENE_CALL* ready)(void* ctx, int32_t kind, char* why, uint32_t cap);
    int32_t(KEROSENE_CALL* player)(void* ctx, uint64_t out[2]);
    /* The car you're in (*inside 1), or the nearest within 40 m (0). KEROSENE_NOT_FOUND: there is none. */
    int32_t(KEROSENE_CALL* car)(void* ctx, uint64_t out[2], int32_t* inside);

    int32_t(KEROSENE_CALL* sound)(void* ctx, const char* path, const float at[3], float range, float volume, int32_t loop, int32_t* id);
    int32_t(KEROSENE_CALL* sound_playing)(void* ctx, int32_t id); /* 1 playing, 0 ended, -1 no such sound. Anyone's, so a sound from before a stop too */
    int32_t(KEROSENE_CALL* remove)(void* ctx, int32_t kind, int32_t id);

    int32_t(KEROSENE_CALL* set)(void* ctx, const UndoTestKey* key, const UndoTestValue* value);
    int32_t(KEROSENE_CALL* unset)(void* ctx, const UndoTestKey* key);
    int32_t(KEROSENE_CALL* on_top)(void* ctx, const UndoTestKey* key); /* 1: yours is the one in the game now, else 0 */
    /* What the game has now, whoever set it: a picture value, the preset's index (-1: none is on), the
     * station the radio is on (its hash, 0: none). The other kinds can't be read. */
    int32_t(KEROSENE_CALL* read)(void* ctx, const UndoTestKey* key, double* out);

    int32_t(KEROSENE_CALL* clear)(void* ctx);                          /* everything of yours undone */
    int32_t(KEROSENE_CALL* count)(void* ctx, int32_t kind);            /* yours of that kind; -1 for a kind there isn't */
    int32_t(KEROSENE_CALL* report)(void* ctx, char* out, uint32_t cap); /* "2 markers, handling on 1 car", "" for nothing */

    int32_t(KEROSENE_CALL* share)(void* ctx, int32_t which, UndoTestShare* out); /* UNDOTEST_SHARE_*: the numbers now */
    /* ViceHook's half of has_feature's answer: what it will say for NAME once those calls are in kerosene_addon.h. -1: no such name. */
    int32_t(KEROSENE_CALL* feature)(void* ctx, const char* name, char* why, uint32_t cap);
} UndoTestV1;
