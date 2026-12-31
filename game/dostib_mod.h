/* ================================================================================== *
 *  dostib_mod.h -- the REAL tiberium overlay art, from dostib.pack.
 *
 *  The pack is bake_dostiberium.py's output: the cartridge's own ANY_TI01..12
 *  filmstrips (12 patch types x 12 growth frames of 24x24, one theaterless set --
 *  the "ANY_" prefix is the cartridge's own statement) packed onto RGBA sheets.
 *  The engine side is already truthful: the brain's TIB| lines carry kind (which
 *  of the twelve overlays) and stage (OverlayData, which cell.cpp:1041 uses as the
 *  SHP frame index VERBATIM), so drawing is a straight lookup:
 *
 *      slot = kind * frames + stage    ->  (sheet, x0, y0)
 *
 *  RENDER RULES (Voodoo2-safe): GL 1.1 immediate mode, one ground quad per cell a
 *  hair above the terrain (y = 0.010, same idea as the shroud's layering), alpha
 *  test rather than blending (the baked alpha is a hard 0/255 cutout), depth WRITES
 *  off so the flat decal never occludes anything, depth TEST on so hills still hide
 *  distant fields. Shroud culling is the caller's cell_shown, same as every other
 *  cell-space draw.
 *
 *  A missing or malformed pack is announced loudly ONCE and the caller falls back
 *  to the old procedural crystals -- absent art must never look like working art.
 * ================================================================================== */

#ifndef OPENCNC3D_DOSTIB_MOD_H
#define OPENCNC3D_DOSTIB_MOD_H

struct DostibSlot { unsigned short sheet, x0, y0; };

extern std::vector<GLuint>     g_dostibTex;      /* one GL texture per sheet */
extern std::vector<DostibSlot> g_dostibSlot;     /* types * frames entries   */
extern int  g_dostibTexW, g_dostibTexH;
extern int  g_dostibFW, g_dostibFH;
extern int  g_dostibTypes, g_dostibFrames;
extern bool g_dostibHave;

bool dostib_load(const char* path);

void dostib_free(void);

#endif /* OPENCNC3D_DOSTIB_MOD_H */
