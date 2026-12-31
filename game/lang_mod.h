/* lang_mod.h -- THE LANGUAGE PACKS: a language other than English, chosen in Settings,
 * downloaded when it is chosen, and used wherever the game speaks or writes.
 *
 * WHAT A PACK IS. A folder of the language's own 1995 or 1996 files, in the install next to
 * the English ones (Tiberian Dawn's under dosdata/lang/<code>/), every file taken straight
 * out of the language's retail disc images by HTTP byte range and checked against the
 * SHA-256 pinned in game/lang_manifest.h (made by tools/media/make-language-manifest.py,
 * which also says why each file is in it). Nothing is decoded or rebuilt on the player's
 * machine: the bytes that land are the disc's bytes.
 *
 * WHAT IT CHANGES, and only while its language is the one chosen and every one of its
 * files is on the disk:
 *   - the announcer and the unit voices: the pack's SPEECH.MIX and SOUNDS.MIX are searched
 *     before the English ones, their death sounds never used (bank_add_language);
 *   - the briefings: the pack's MISSION.INI, ahead of a mission file's own English block
 *     (brief_mod.h);
 *   - the movies: a movie the pack carries plays from it; the ones its release cut or
 *     edited are not in it, and play in English;
 *   - the names of what can be built, from the pack's string table (lang_txt).
 * The sprites are never touched: the German release's infantry are censored cyborgs and
 * the 1995 English soldiers stay.
 *
 * FILE PRESENCE IS THE SWITCH, as it is for the movies and the score: a pack with any file
 * missing is not used at all, so a half-finished download cannot mix two languages.
 *
 * THE DOWNLOAD runs on a worker thread in the game application only (the headless
 * renderer has no HTTP client); the Settings screen reads its progress (lang_progress).
 * Each file lands under a temporary name, is checked whole, and only then is renamed into
 * place; an interrupted file resumes where it stopped.
 */
#ifndef LANG_MOD_H
#define LANG_MOD_H

#include "lang_manifest.h"
#include <string>
#include <vector>
#include <map>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#endif

/* head: bytes written ahead of the disc's range (a Red Alert archive's index rewritten
   plain, the way the Red Alert score is fetched); empty for every other file */
struct LangFile { std::string code, game, rel, disc, sha, head; long long size, off; };
struct LangPack { std::string code, game, name; long long bytes; int files; };
extern std::vector<LangFile> g_langFiles;
extern std::vector<LangPack> g_langPacks;
extern std::map<std::string, std::vector<std::pair<std::string, long long> > > g_langMirrors;
extern bool g_langParsed;
/* THE INSTALL'S ROOT, the folder the manifest's paths are relative to: the parent of the
   folder the sound engine reads dosdata from (lang_set_root), "." until told. */
extern char g_langRoot[512];
void lang_set_root(const char* dosdata);
static std::string lang_full(const std::string& rel) { return std::string(g_langRoot) + "/" + rel; }
/* the language chosen ("en" for English) and the game this process is (td or ra) */
extern char g_langCode[8];
static const char* lang_game(void);

void lang_parse(void);

static long long lang_file_size(const std::string& path)
{
    struct stat st;
    return stat(path.c_str(), &st) == 0 ? (long long)st.st_size : -1;
}

bool lang_installed(const char* code, const char* game);

const char* lang_dir(void);

/* A file of the chosen pack by its name in the pack's folder ("MISSION.INI",
   "movies/GDI1.VQA"), into `out`; false when there is no such file to use. */
static bool lang_path(const char* name, char* out, size_t outn)
{
    const char* d = lang_dir();
    if (!d) return false;
    snprintf(out, outn, "%s/%s", d, name);
    return lang_file_size(out) > 0;
}

/* THE STRING TABLE. CONQUER.ENG on every language's disc: a u16 offset per string, from
   the start of the file, then the strings, each NUL-terminated (Text_String reads it the
   same way). Loaded on first use and again when the language changes. */
extern std::vector<char> g_langTxtBuf;
extern std::string g_langTxtFor;
const char* lang_txt(int index);

/* ---- the download ---------------------------------------------------------------- */
enum { LANG_IDLE = 0, LANG_RUNNING, LANG_DONE, LANG_FAILED, LANG_CANCELLED };
extern SDL_mutex* g_langLock;
extern volatile int g_langState;
extern volatile int g_langCancel;
extern long long g_langDone, g_langTotal;
extern char g_langMsg[256];
extern std::string g_langJob;          /* the code being fetched */

static void lang_say(const char* m)
{
    if (g_langLock) SDL_LockMutex(g_langLock);
    snprintf(g_langMsg, sizeof g_langMsg, "%s", m);
    if (g_langLock) SDL_UnlockMutex(g_langLock);
}

/* SHA-256, for checking what landed (FIPS 180-4, the one routine this needs). */
struct LangSha { unsigned int h[8]; unsigned char buf[64]; unsigned long long len; size_t n; };
void lang_sha_block(LangSha& s, const unsigned char* p);
bool lang_sha_file(const std::string& path, char* hex65);

void lang_mkdirs(const std::string& path);

long long lang_pack_missing(const std::string& code, const std::string& game);

#ifdef OPENCNC3D_NO_MAIN
extern "C" {
#include "../launcher/lnet.h"
}
int lang_tick(void* user, long long have, long long total);
int lang_worker(void*);
#endif

bool lang_download(const char* code);

int lang_progress(long long* done, long long* total, char* msg, int msglen);

#endif /* LANG_MOD_H */
