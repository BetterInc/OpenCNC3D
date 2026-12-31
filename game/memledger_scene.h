/* ---------------------------------------------------------------------------------- *
 *  THE MEMORY LEDGER'S SCENE READINGS, and the `memledger` script verb's body.
 *
 *  memledger.h holds the table and the counters that code sets as it goes. This half
 *  reads what the scene holds NOW off the structures that hold it, just before the
 *  table is printed, so a value is right whichever route loaded (or did not load) it:
 *
 *    unity_gl         Unity explosion flipbooks on the card, every mip level
 *    unity_seed       their recorded particle seeds in system memory (unity_seed_n of
 *                     them, in unity_packs packs)
 *    m3exp_tex        texture bytes on the card of the experimental 3D models (models3d/)
 *    m3enh_tex        the same for the remastered soldiers (einf/)
 *    decal_gl         Enhanced crater and scorch sheets on the card, every level
 *    decal_sets       which theater's sheets those are: "<theaterId>:body+soot[+snowsoot]"
 *    painted_decodes  remastered building decodes kept in system memory to paint house
 *                     colours from later (the GDI-look decode, its paint mask, any second
 *                     decode), for every texture that carries a paint mask
 *                     (painted_textures of them)
 *    painted_buildings  the part of painted_decodes a Red Alert building texture holds,
 *                     which it lets go once its liveries are painted when memory is
 *                     short (ebld_mod.h ebld_decodes_let_go; painted_buildings_n textures)
 *    house_decodes    the same kept for a cartridge house texture (no paint mask)
 *    readback_sites   where each counted whole-texture readback was asked, file:line*n
 *
 *  Counted elsewhere as they happen: mottle_gl (mottle_mod.h) and readbacks
 *  (memledger.h); and for Red Alert's building decodes (ebld_mod.h, cnc_eyes.cpp
 *  livery_build_one), present once something happened: painted_let_go (bytes let go),
 *  letgo_calls, redecodes, redecode_us and redecode_us_max (textures decoded again, and
 *  how long that took in microseconds), late_liveries (liveries painted after their
 *  texture's upload, for a colour first seen later), redecode_liveries (liveries painted
 *  from a decode made again), and with OPENCNC3D_EBLD_REDECODE_CHECK=1 redecode_checked
 *  and redecode_mismatch. A texel the driver stores in four bytes is counted as four, an RGB
 *  sheet included, since that is what the card is asked to hold for it.
 *
 *  On Windows the line also carries this process's committed bytes (private_usage), the
 *  memory cap of a job object it runs in (job_cap, 0 for none) and the commit room the
 *  game's own admission tests see (process_commit_room).
 *
 *  With OPENCNC3D_MEMDEBUG_TEXHASH=1 the verb then prints a TEXHASH| line for each large
 *  ground and water texture the scene holds (memledger.h texhash_gl), and for the two
 *  coast arrays the ground surface derives from a readback.
 * ---------------------------------------------------------------------------------- */
#ifndef OPENCNC3D_MEMLEDGER_SCENE_H
#define OPENCNC3D_MEMLEDGER_SCENE_H

long long memledger_chain_bytes(int w, int h, int texelBytes, bool chain);

void memledger_texhash_scene(void);

void memledger_script(const char* label);

#endif
