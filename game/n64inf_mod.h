/* ================================================================================== *
 *  n64inf_mod.h -- the cartridge's infantry COMBAT strips (n64infantry.pack, "N64INF01")
 *
 *  The cartridge infantry art (FX_INF_N64) draws from the scenario pack's strips, and a
 *  scenario pack carries three per set: stand, run and the first death. A soldier who
 *  fired, lay down or crawled therefore stayed on his feet in his standing frame, and
 *  since the rifle's muzzle flash is painted into the firing frames rather than being an
 *  effect of its own, a firefight drawn with the cartridge art showed nobody shooting.
 *
 *  This pack holds the rest of the cartridge's combat art: SHOOT, CSHOT (prone fire),
 *  CRAWL, and PANIC for the two doctors. game/bake_n64infantry.py reads which strip the
 *  cartridge draws for which engine Do out of the cartridge's own table (RAM 0x802102C4,
 *  read by the sprite accessor at RAM 0x801FB600), so the slot below is chosen the way
 *  the console chose it, and a slot the console draws standing is -1 here: the draw keeps
 *  its own stand/run pick for it.
 *
 *  The strips are laid out exactly as the scenario pack's own (facing-major, the five
 *  stored western facings, frames stacked down the texture), so draw_sprite's facing
 *  and mirror rules apply to them unchanged.
 *
 *  OpenGL 1.1 only: glGenTextures/glTexImage2D, no extensions.
 * ================================================================================== */

#ifndef N64INF_MOD_H
#define N64INF_MOD_H

/* The four combat Dos, in pack order. */
enum N64InfSlot { N64A_PRONE = 0, N64A_FIRE, N64A_CRAWL, N64A_FIRE_PRONE, N64A_COUNT };

int n64inf_slot(int doing);

struct N64InfStrip { char name[17]; int frames, facings, fw, fh, texw, texh; GLuint gl;
                     GLuint gl_livery[7] = {};
                     std::vector<unsigned char> rgba; };
/* lift: the cartridge's own anchor byte for the slot, read with it from the ROM (RAM
   0x80212250): the console lowers the card's ground point by lift/2 and brings it lift
   nearer the camera, in a world of 256 units to the cell, which is how a frame with
   empty rows under the body still lies on the ground. 0 for a -1 slot. */
struct N64InfType { int strip[2][N64A_COUNT]; int lift[N64A_COUNT]; };   /* rows: 0 GDI, 1 Nod */

extern std::vector<N64InfStrip> g_n64Strips;
extern std::map<std::string, N64InfType> g_n64InfTypes;

static bool n64inf_read(FILE* f, void* dst, size_t n, const char* path)
{
    if (fread(dst, 1, n, f) == n) return true;
    fprintf(stderr, "n64inf: %s is short\n", path);
    fclose(f);
    return false;
}

void n64inf_free(void);

bool n64inf_load(const char* path);

const N64InfStrip* n64inf_strip(const char* type, int row, int doing, int* lift);

#endif /* N64INF_MOD_H */
