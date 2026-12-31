/* ---------------------------------------------------------------------------------- *
 *  THE LEDGER'S COUNT OF THE TEXTURES ON THE CARD, and its line at a mission's end.
 *
 *  The memory ledger (memledger.h, memledger_scene.h) reads named amounts off the
 *  structures that hold them. Two more readings live here:
 *
 *    water_gl      what the water's mission caches hold on the card (water_mod.h);
 *                  always in the line
 *    gl_tex_live   every texture the GL context holds, summed over every level (and
 *    gl_tex_bytes  the same in bytes, exactly), and
 *    gl_tex_count  how many there are: every texture name the context answers for is
 *                  asked its levels' sizes and formats. A texel is counted at the size
 *                  the format asks the card for (four bytes for RGB, as everywhere in the
 *                  ledger); render buffers and vertex buffers are not textures and are
 *                  not counted. Only with OPENCNC3D_MEMLEDGER_GLSCAN=1, or at a mission's
 *                  end below, because asking every name costs a few tenths of a second.
 *
 *  OPENCNC3D_MEMLEDGER_SHUTDOWN=1 (read once) prints the whole ledger, with the texture
 *  count, as the last thing game_shutdown does: MEM|ledger|shutdown<N>|..., N counting
 *  the missions this process has ended. That is the one moment between two missions in
 *  every way a process runs them (the menu shell's round trips, a script's `remission`,
 *  a renderer's own exit), so what one mission leaves behind for the next can be read.
 *
 *  Both are test switches; neither draws anything or changes what is drawn.
 * ---------------------------------------------------------------------------------- */
#ifndef OPENCNC3D_MEMLEDGER_GL_H
#define OPENCNC3D_MEMLEDGER_GL_H

void memledger_collect(void);   /* memledger_scene.h */

int memledger_gl_texel_bytes(GLint f);

long long memledger_gl_bound_bytes(GLenum target);

long long memledger_gl_scan(long long* count);

void memledger_gl_note(bool scan);

void memledger_shutdown_note(void);

#endif
