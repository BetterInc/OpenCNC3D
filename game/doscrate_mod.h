/* ================================================================================== *
 *  doscrate_mod.h -- the DOS world overlays, from doscrate.pack: the two bonus crates
 *  and the repair wrench.
 *
 *  The pack is game/bake_doscrate.py's output: WCRATE.SHP, SCRATE.SHP and SELECT.SHP
 *  frame 2 out of the shipped CONQUER.MIX, coloured through the palette that already
 *  sits inside dossidebar.pack, so the bake needs no 1995 CD mounted. The crates are one
 *  10x11 frame each; the wrench is 24x21, exactly one DOS cell wide.
 *
 *  TWO OR THREE ENTRIES, and the difference is not an error. The wrench was appended to
 *  a pack that had shipped with two, so a pack baked before it still loads and still
 *  draws its crates. What must not happen is the wrench being drawn from a slot that was
 *  never filled, which is what g_doswrenchHave is for.
 *
 *  WHY THERE IS A MODULE FOR TWO LITTLE SPRITES. Tiberian Dawn has had the whole crate
 *  feature all along -- MapClass::Place_Random_Crate scatters them when MPlayerGoodies is
 *  on, and cell.cpp's pickup gives money, a unit, a nuclear missile piece or a change of
 *  shroud. What was missing was the picture: the brain's dump carried tiberium and walls
 *  and nothing else, so a crate was an INVISIBLE pickup and a bonus arrived from nowhere.
 *  The brain's CRATE| line closes the first half of that and this closes the second.
 *
 *  RENDER RULES, the same ones dostib_mod.h lays down and for the same reasons
 *  (Voodoo2-safe, GL 1.1 immediate mode): one flat quad a hair above the terrain,
 *  alpha-tested cutout rather than blending because the baked alpha is a hard 0/255,
 *  depth WRITES off so a ground decal never occludes, depth TEST on so hills still hide
 *  distant ones, and the caller's cell_shown does the shroud culling.
 *
 *  A CRATE IS NOT A WHOLE CELL, which is the one way this differs from tiberium. The DOS
 *  cell is 24 pixels and the sprite is 10x11, so the quad is that fraction of a cell and
 *  is CENTRED in it. Drawing it cell-sized would put a crate the size of a Construction
 *  Yard pad on the ground.
 *
 *  A missing or malformed pack is announced loudly ONCE and nothing is drawn -- absent
 *  art must never look like working art, and here it would look like the crate feature
 *  being off rather than the art being missing.
 * ================================================================================== */

#ifndef OPENCNC3D_DOSCRATE_MOD_H
#define OPENCNC3D_DOSCRATE_MOD_H

/* The DOS cell, in pixels. The sprite's size over this is its size in cells. */
#define DOSCRATE_CELL_PX 24.0f

/* Slots 0 and 1 are the wire order the brain's CRATE| line ends in: 0 = wood,
   1 = steel. Slot 2 is the repair wrench, which carries no wire value at all. */
#define DOSCRATE_WRENCH 2
#define DOSCRATE_SLOTS  3

extern GLuint g_doscrateTex[DOSCRATE_SLOTS];
extern int    g_doscrateW[DOSCRATE_SLOTS], g_doscrateH[DOSCRATE_SLOTS];
extern bool   g_doscrateHave;    /* the two crates are loaded            */
extern bool   g_doswrenchHave;   /* slot 2 is loaded as well             */

bool doscrate_load(const char* path);

void doscrate_free(void);

#endif /* OPENCNC3D_DOSCRATE_MOD_H */
