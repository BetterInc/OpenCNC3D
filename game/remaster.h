/* ==================================================================================== *
 *  remaster.h -- find a Command & Conquer Remastered Collection install, if the player
 *  has one, so Enhanced Visuals can offer its terrain art as a third choice.
 *
 *  WE SHIP NONE OF THAT ART AND WE NEVER WILL. It is Electronic Arts' work in a product
 *  they sell. This reads it out of the player's OWN installation at runtime, which is the
 *  same footing as data/dosdata: your copy, your machine. If the install is not there the
 *  option is greyed out and says why, and nothing is substituted, which is the standing
 *  rule for anything this project cannot reproduce faithfully.
 *
 *  HOW IT LOOKS, and the ordering is deliberate:
 *
 *    1. OPENCNC3D_REMASTER_DIR in the environment. An explicit answer always wins, which is
 *       also what makes this testable without owning the game.
 *    2. Every Steam library this machine can see. Steam records its extra libraries in
 *       steamapps/libraryfolders.vdf, and each library records what is installed in
 *       steamapps/appmanifest_<appid>.acf, whose "installdir" names the folder under
 *       steamapps/common. Both files are the same trivial quoted-token format.
 *    3. The EA App / Origin default folders on Windows.
 *
 *  A ROOT IS NOT TRUSTED UNTIL IT IS PROBED. rm_looks_like_install() is what decides,
 *  and it tests for what we are actually going to READ -- a data folder with .MEG
 *  archives in it -- rather than for an executable name. That is on purpose: the exact
 *  archive names are the part of this that documentation could not pin down, so the code
 *  looks for the shape and not for a filename somebody remembered.
 *
 *  CROSS-MOUNTED LIBRARIES ARE EXPECTED, not an edge case. A Steam library can be a
 *  Windows install on a mounted volume read from another operating system, and its
 *  libraryfolders.vdf then records a drive letter that means nothing where it is being
 *  read. So a recorded path that does not resolve is not a failure: the directory the
 *  .vdf was FOUND in is always searched too, and every mounted volume is a candidate
 *  root. Verified against exactly such a library.
 * ==================================================================================== */
#ifndef OPENCNC3D_REMASTER_H
#define OPENCNC3D_REMASTER_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#if defined(_WIN32)
#include <windows.h>
#else
#include <dirent.h>
#include <unistd.h>
#endif

#if defined(__GNUC__) || defined(__clang__)
#define RM_MAYBE_UNUSED __attribute__((unused))
#else
#define RM_MAYBE_UNUSED
#endif

#define RM_PATH_MAX 1024

/* The Steam application id of the Remastered Collection. Confirmed three ways (the live
   Steam store API, OpenRA's TiberianDawnHD mod.yaml, and the map editor's Program.cs).
   Still only a FAST PATH: when the manifest is not found by id, rm_scan_library falls
   back to matching the folder name, so even a wrong id costs a directory listing rather
   than the feature. */
#define RM_STEAM_APPID "1213210"

static int rm_is_dir(const char* p)
{
    struct stat st;
    return p && *p && stat(p, &st) == 0 && (st.st_mode & S_IFMT) == S_IFDIR;
}

static int rm_is_file(const char* p)
{
    struct stat st;
    return p && *p && stat(p, &st) == 0 && (st.st_mode & S_IFMT) == S_IFREG;
}

void rm_join(char* out, size_t n, const char* a, const char* b);

int rm_icontains(const char* hay, const char* needle);

int rm_kv_lookup(const char* path, const char* key, char* out, size_t n);

int rm_find_entry(const char* dir, const char* want, char* out, size_t n);

int rm_has_meg(const char* dir);

int rm_has_matching(const char* dir, const char* pre, const char* suf);

RM_MAYBE_UNUSED int rm_looks_like_install(const char* dir);

/* The data directory of a confirmed install, spelled the way the disk spells it. The
   archive mounter will want this; nothing else here does. */
RM_MAYBE_UNUSED static int rm_data_dir(const char* root, char* out, size_t n)
{
    char real[256];
    if (!rm_find_entry(root, "DATA", real, sizeof real)) return 0;
    rm_join(out, n, root, real);
    return rm_is_dir(out);
}

int rm_accept(const char* cand, char* out, size_t n);

int rm_scan_library(const char* lib, char* out, size_t n);

int rm_scan_steam_root(const char* root, char* out, size_t n);

RM_MAYBE_UNUSED int rm_find_install(char* out, size_t n);

#endif /* OPENCNC3D_REMASTER_H */
