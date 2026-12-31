/* ================================================================================== *
 *  dosmake_mod.h -- the 1995 MS-DOS construction animations (dosmake.pack, "DOSMAKE1")
 *
 *  The ENGINE has run the construction state machine since the 21-entry CONQUER.MIX
 *  shipped (it is why selling works); this module is the missing ART pass. While a
 *  building's BState is BSTATE_CONSTRUCTION the renderer suppresses its mesh and
 *  draws the 1995 scaffold instead, on the building's own footprint.
 *
 *  Frame selection is BuildingClass::Draw_It (tiberiandawn/building.cpp:500):
 *      frame = Fetch_Stage()                    -- exported per tick as OBJ dostage
 *      if Mission == MISSION_DECONSTRUCTION:    -- selling: play it backwards
 *          frame = count - 1 - frame
 *  The count used for the reversal is the ENGINE's own (OBJ makecnt, from
 *  Anims[BSTATE_CONSTRUCTION].Count), clamped into the pack's frames so a pack that
 *  disagrees with the engine can garble a frame but never read out of bounds.
 *
 *  House colours were applied at bake time (house.cpp:2186: Nod BUILDINGS remap
 *  through RemapRed in single player; everyone else identity). Index 0 is
 *  transparent and index 4 the DOS shadow ghost; both become alpha 0.
 *
 *  Strips bigger than one Voodoo 2 texture are PAGED across several 256x256 sheets
 *  (frame f -> sheet f / per_sheet), not subsampled: a 5-second one-shot can afford
 *  the extra binds, and TMPL's 36 frames stay 36 frames.
 *
 *  OpenGL 1.1 only: glGenTextures/glTexImage2D/glBegin quads, no extensions.
 * ================================================================================== */

#ifndef DOSMAKE_MOD_H
#define DOSMAKE_MOD_H

#define DOSMAKE_MAX_SHEETS 8

struct DosMakeStrip {
    char name[17];
    int frames, fw, fh, cols, rows, texw, texh, nsheets;
    GLuint gl[DOSMAKE_MAX_SHEETS];
};

struct DosMakeType { int strip[2]; };  /* rows: 0 gold/identity, 1 RemapRed (Nod) */

extern std::vector<DosMakeStrip> g_dosMakeStrips;
extern std::map<std::string, DosMakeType> g_dosMakeTypes;
extern bool g_dosmakeOn;

/* defines.h:528: BSTATE_CONSTRUCTION == 0. The OBJ dump exports a building's BState
   in the `doing` field (a building has no DoType; the field is reused, same idea). */
#define DOSMAKE_BSTATE_CONSTRUCTION 0

static bool dosmake_read(FILE* f, void* p, size_t n, const char* path)
{
    if (fread(p, 1, n, f) == n) return true;
    fprintf(stderr, "dosmake: %s ends early at byte %ld -- truncated?\n", path, ftell(f));
    fclose(f);
    return false;
}

bool dosmake_load(const char* path);

void dosmake_free(void);

#endif /* DOSMAKE_MOD_H */
