/* The user's experimental Minigunner. Included after livery and billboard helpers. */
#ifndef OPENCNC3D_NEW_SPRITES_MOD_H
#define OPENCNC3D_NEW_SPRITES_MOD_H
#include "new_sprites_data.h"
#include "new_sprites_colour.h"
extern NsPack g_nsPack;
extern bool g_nsTried,g_nsReady;
struct NsCachedStrip { int slot; NsGrade grade; };
extern std::map<int,NsCachedStrip> g_nsStrips;
bool new_sprite_active(const SimObject& o);
static void new_sprites_close()
{
    NsPack empty;g_nsPack=std::move(empty);g_nsStrips.clear();g_nsReady=g_nsTried=false;
    /* GL textures belong to g_dosStrips and are released by dosinf_free. */
}
int new_sprite_strip(int action,int livery);
#endif
