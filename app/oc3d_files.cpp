/* oc3d_files.cpp -- part of the program in opencnc3d.cpp.
 *  The log, and the files an earlier version left: carried over once, never changed. */
#include "oc3d_internal.h"

namespace oc3d {

/* ---------------------------------------------------------------------------------- */

/* WHAT A CRASH SAYS BEFORE IT GOES.
 *
 * This program contains no try/catch anywhere, so any exception that escapes ends the
 * process through std::terminate, which calls abort. On a double-clicked console binary the
 * console window closes with the process, and the whole event reaches the player as the game
 * vanishing and reaches a report as "it crashes".
 *
 * A terminate handler cannot prevent any of that and is not meant to. It buys one line in
 * the log naming what happened, which is the difference between a report that can be worked
 * and one that cannot. It costs nothing when nothing throws.
 *
 * Installed before anything else runs, and it deliberately does not try to continue: the
 * default behaviour follows immediately. */
void opencnc3d_terminate_handler(void)
{
    const char* what = "unknown";
    try {
        std::exception_ptr e = std::current_exception();
        if (e) std::rethrow_exception(e);
    } catch (const std::exception& ex) {
        what = ex.what();
    } catch (...) {
        what = "a non-standard exception";
    }
    fprintf(stderr, "FATAL: terminating on an unhandled exception: %s\n", what);
    fflush(stderr);
    abort();
}

/* ==== THE LAST SESSION'S LOG ==============================================================
 * main rotates the log before opening it (game/log_keep.h): the old one becomes
 * opencnc3d-log-previous.txt, and a session that crashed is also kept as a dated
 * opencnc3d-crash-... copy. What was found is said in the new log's first lines, and a
 * crash is shown to the player once, in a notice on the way into the main menu, naming
 * the file to send. */
LogKeep g_logKeep;
int g_logKept = 0;                     /* the rotation ran before this log opened  */
static int g_crashNoticeDone = 0;
const char* g_crashNoticeShot = NULL;  /* --crashnoticeshot FILE: draw it once there */

/* A gate's scratch folder in place of the real log folder, so a test never rotates, or
   leaves crash copies in, the log of the person at the machine. Honoured only in a
   background run (OPENCNC3D_BACKGROUND=1), never in a game a player starts. */
const char* app_log_dir_override(void)
{
    const char* d = getenv("OPENCNC3D_LOG_DIR");
    return (d && *d && fs_background_only()) ? d : NULL;
}

/* Registered once the log is open. abort() and a re-raised signal, which is how every
   fatal end leaves, run no atexit hook, so this line is what a clean ending looks like. */
static void app_log_exit_note(void)
{
    fprintf(stderr, "%s\n", LOG_KEEP_EXIT_LINE);
    /* on disk, so a stop after this line (a driver's own unload, past the end of main)
       is told apart from one before it */
    game_log_commit();
}

static int g_logOpen = 0;

void app_log_opened(void)
{
    g_logOpen = 1;
    fprintf(stderr, "%s\n", LOG_KEEP_MARK_LINE);
    const LogKeep& k = g_logKeep;
    if (!g_logKept || !k.had_previous)
        fprintf(stderr, "APP|previous-session|none\n");
    else if (k.crashed && (k.copied || k.moved))
        fprintf(stderr, "APP|previous-session|crashed|%s|%s\n", k.copied ? k.crash_copy : k.previous,
                k.fatal ? k.fatal_line : "no clean exit line");
    else if (k.crashed)
        fprintf(stderr, "APP|previous-session|crashed|not kept: the log folder could not be written|%s\n",
                k.fatal ? k.fatal_line : "no clean exit line");
    else
        fprintf(stderr, "APP|previous-session|%s|%s\n", k.marked ? "clean" : "unmarked", k.previous);
    atexit(app_log_exit_note);
}

/* Once per process, on the way into the main menu (and in --menushot, where the run ends
   before the menu loop). A test run draws it only into --crashnoticeshot's picture; it
   never waits for a click. Returns -2 when the window was closed from the box. */
int app_crash_notice(SDL_Window* win, const char* dospack)
{
    const LogKeep& k = g_logKeep;
    if (g_crashNoticeDone || !g_logKept || !k.crashed || !(k.copied || k.moved)) return 0;
    g_crashNoticeDone = 1;
    char where[1100];
    log_keep_absolute(k.copied ? k.crash_copy : k.previous, where, sizeof where);
#ifndef _WIN32
    /* the home folder as ~, which is how the Finder's Go to Folder takes it, and it keeps
       the path inside the box */
    const char* home = getenv("HOME");
    const size_t hl = home ? strlen(home) : 0;
    if (hl > 1 && !strncmp(where, home, hl) && where[hl] == '/') {
        char shorter[1100];
        snprintf(shorter, sizeof shorter, "~%s", where + hl);
        snprintf(where, sizeof where, "%s", shorter);
    }
#endif
    if ((shell_automated() || fs_background_only()) && !g_crashNoticeShot) {
        printf("APP|crash-notice|not drawn in an automated run|%s\n", where);
        fflush(stdout);
        return 0;
    }
    char text[1400];
    snprintf(text, sizeof text, "%s the last time it ran. Its log was kept for a bug report: %s",
             k.fatal ? "OpenCNC3D crashed" : "OpenCNC3D did not close normally", where);
    printf("APP|crash-notice|shown|%s\n", where);
    fflush(stdout);
    return game_notice_open(win, dospack, "LAST SESSION", text, g_crashNoticeShot);
}

/* THE TEMPORARY NAME A COPY IS WRITTEN UNDER before it is given its own: the target's
   name, then this, then the process id. Nothing the game reads is ever named so. */
static const char kCarryTemp[] = ".carry-";

static unsigned long carry_pid(void)
{
#ifdef _WIN32
    return (unsigned long)_getpid();
#else
    return (unsigned long)getpid();
#endif
}

static int carry_exists(const char* path)
{
    struct stat sb;
    return stat(path, &sb) == 0;
}

/* Written without a trailing separator: msvcrt's stat refuses a folder written "dir\". */
static int carry_is_dir(const char* path)
{
    struct stat sb;
    return stat(path, &sb) == 0 && S_ISDIR(sb.st_mode);
}

void carry_mkdir(const char* path)
{
#ifdef _WIN32
    _mkdir(path);
#else
    mkdir(path, 0700);   /* the mode SDL gives the per-user folder itself */
#endif
}

/* GIVE A FINISHED COPY ITS NAME, NEVER OVER A FILE ALREADY THERE. A plain rename()
   replaces on POSIX, so there the copy is hard-linked to its name, which fails when the
   name is taken, and the temporary name is then removed. On a file system without hard
   links the rename follows a fresh check instead, which narrows the race to those two
   calls. The Windows C library's rename() never replaces an existing file, so it is
   the no-replace rename there. Returns 1 when the name was given, and removes the
   temporary file either way. */
static int carry_publish(const char* tmp, const char* to)
{
#ifdef _WIN32
    if (rename(tmp, to) == 0) return 1;
#else
    if (link(tmp, to) == 0) {
        remove(tmp);
        return 1;
    }
    if (errno != EEXIST && !carry_exists(to) && rename(tmp, to) == 0) return 1;
#endif
    remove(tmp);
    return 0;
}

/* ONE FILE COPIED, and never over a file that is already there.

   The bytes go to a temporary name beside the target first ("<to>.carry-<pid>"), and
   only a whole copy is then given the target's name, by carry_publish, which refuses
   to replace. So half a file can never pass for a whole one, and two copies of the game
   started together cannot truncate each other's work: each writes its own temporary
   file, and whichever publishes second finds the name taken and drops its copy.
   Returns 1 for a file copied, 0 otherwise. */
static int carry_copy(const char* from, const char* to)
{
    static char buf[1 << 16];
    char tmp[1200];
    if (carry_exists(to)) return 0;
    if (snprintf(tmp, sizeof tmp, "%s%s%lu", to, kCarryTemp, carry_pid()) >= (int)sizeof tmp)
        return 0;
    FILE* in = fopen(from, "rb");
    if (!in) return 0;
    FILE* out = fopen(tmp, "wb");
    if (!out) { fclose(in); return 0; }
    int ok = 1;
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, in)) > 0)
        if (fwrite(buf, 1, n, out) != n) { ok = 0; break; }
    if (ferror(in)) ok = 0;
    fclose(in);
    if (fclose(out) != 0) ok = 0;
    if (!ok) {
        remove(tmp);
        return 0;
    }
    return carry_publish(tmp, to);
}

/* TEMPORARY FILES LEFT BY A COPY THAT WAS CUT SHORT (the game killed mid-copy) are
   removed from `dir`, which ends in a separator, once they are ten minutes old. A
   younger one may belong to a copy of the game running right now, so it is left alone.
   Nothing reads them either way: a slot or an index is only looked up by its own name. */
static void carry_sweep(const char* dir)
{
    char path[1200];
    const size_t n = strlen(dir);
    if (n < 2 || n >= sizeof path) return;
    snprintf(path, sizeof path, "%.*s", (int)(n - 1), dir);
    DIR* d = opendir(path);
    if (!d) return;
    const time_t now = time(NULL);
    while (struct dirent* e = readdir(d)) {
        if (!strstr(e->d_name, kCarryTemp)) continue;
        if (snprintf(path, sizeof path, "%s%s", dir, e->d_name) >= (int)sizeof path) continue;
        struct stat sb;
        if (stat(path, &sb) == 0 && S_ISREG(sb.st_mode) && difftime(now, sb.st_mtime) > 600.0)
            remove(path);
    }
    closedir(d);
}

/* A FILE THAT IS PART OF A SAVED SLOT, by game/dossave.c's names: the payload
   savegame.NNN and its sidecar savegame.NNN.enh. Nothing else in a save folder is
   carried: not a log, not a crash copy, not a scratch or temporary file. */
static int carry_slot_name(const char* name)
{
    if (strncasecmp(name, "savegame.", 9) != 0) return 0;
    for (int i = 9; i < 12; i++)
        if (name[i] < '0' || name[i] > '9') return 0;
    return name[12] == 0 || !strcasecmp(name + 12, ".enh");
}

/* Every slot file in the folder `from` (no trailing separator) copied into `to`
   (ending in one). Returns how many were copied. */
static int carry_slots(const char* from, char sep, const char* to)
{
    char a[1200], b[1200];
    int copied = 0;
    DIR* d = opendir(from);
    if (!d) return 0;
    while (struct dirent* e = readdir(d)) {
        if (!carry_slot_name(e->d_name)) continue;
        if (snprintf(a, sizeof a, "%s%c%s", from, sep, e->d_name) >= (int)sizeof a) continue;
        if (snprintf(b, sizeof b, "%s%s", to, e->d_name) >= (int)sizeof b) continue;
        copied += carry_copy(a, b);
    }
    closedir(d);
    return copied;
}

/* COPY A PLAYER'S SAVES AND HALLS OF FAME OUT OF THE FOLDERS EARLIER BUILDS USED.

   `pref` is the per-user folder, SDL_GetPrefPath's answer for app/userdir.h's names,
   ending in a separator. Earlier builds kept the same files in
   <base>/<OPENCNC3D_PREF_ORG_EARLIER>/OpenCNC3D and, before that, in
   <base>/<OPENCNC3D_PREF_ORG_EARLIER>/CNC3D, where <base> is the folder `pref` sits in
   once its own names are taken off. The first of the two that exists is the source.
   Both are found by cutting `pref` down and looking with stat() alone: asking SDL for
   them would create them for every player who never had one.

   The source is only read. Nothing in it is written, renamed or deleted: it stays as
   the player's backup, and an older build still reads it. Nothing in this folder is
   written over either. Each kind of file is its own set, decided by what this folder
   already holds, so a player who has started one game here still gets the other's:
     - Tiberian Dawn's slots, then its index, only while this folder has no index;
     - HALLFAME.DAT and RAHALLFAME.DAT, each only while absent;
     - Red Alert's slots in ra3d/, then that folder's index, only while this folder's
       ra3d/ has no index.
   An index is copied LAST in its set, so a copy cut short leaves it missing and the
   next start finishes the job. The earliest folder's index was named CNC3DSAV.IDX and
   is copied under today's name.

   Returns how many files were copied, and names the source in `source`, "none" when
   there was no earlier folder. */
int userdir_carry_over(const char* pref, char* source, size_t source_size)
{
    static const struct { const char* app; const char* index; } kEarlier[] = {
        { "OpenCNC3D", "OPENCNC.IDX" },
        { "CNC3D",     "CNC3DSAV.IDX" },
    };
    static const char* const kFame[] = { "HALLFAME.DAT", "RAHALLFAME.DAT" };
    snprintf(source, source_size, "none");

    /* <base>: `pref` with "<app><sep>" and then, when the organisation is not empty,
       "<org><sep>" cut off its end, each cut checked against the name it removes. */
    const size_t n = strlen(pref);
    if (n < 2) return 0;
    const char sep = pref[n - 1];
    if (sep != '/' && sep != '\\') return 0;
    static const char* const kOwn[] = { OPENCNC3D_PREF_APP, OPENCNC3D_PREF_ORG };
    size_t end = n - 1;                        /* the separator after the name to cut */
    for (size_t i = 0; i < sizeof kOwn / sizeof kOwn[0]; i++) {
        const size_t len = strlen(kOwn[i]);
        if (!len) continue;
        if (end < len + 1) return 0;
        const size_t start = end - len;
        if (strncmp(pref + start, kOwn[i], len) != 0) return 0;
        if (pref[start - 1] != '/' && pref[start - 1] != '\\') return 0;
        end = start - 1;
    }
    const int base = (int)end + 1;             /* <base>, its separator included */

    char from[1200], to[1200], earlier[1100];
    size_t which = 0;
    const size_t kinds = sizeof kEarlier / sizeof kEarlier[0];
    for (; which < kinds; which++) {
        if (snprintf(earlier, sizeof earlier, "%.*s%s%c%s", base, pref,
                     OPENCNC3D_PREF_ORG_EARLIER, sep, kEarlier[which].app)
            >= (int)sizeof earlier)
            return 0;
        if (strlen(earlier) == n - 1 && !strncmp(earlier, pref, n - 1)) continue;  /* never this folder */
        if (carry_is_dir(earlier)) break;
    }
    if (which == kinds) return 0;
    snprintf(source, source_size, "%s", earlier);

    int copied = 0;
    carry_sweep(pref);
    snprintf(to, sizeof to, "%sOPENCNC.IDX", pref);
    if (!carry_exists(to)) {
        copied += carry_slots(earlier, sep, pref);
        snprintf(from, sizeof from, "%s%c%s", earlier, sep, kEarlier[which].index);
        copied += carry_copy(from, to);
    }
    for (size_t i = 0; i < sizeof kFame / sizeof kFame[0]; i++) {
        snprintf(from, sizeof from, "%s%c%s", earlier, sep, kFame[i]);
        snprintf(to, sizeof to, "%s%s", pref, kFame[i]);
        copied += carry_copy(from, to);
    }

    char earlier_ra[1200], ra[1200];
    snprintf(earlier_ra, sizeof earlier_ra, "%s%cra3d", earlier, sep);
    if (carry_is_dir(earlier_ra)) {
        snprintf(ra, sizeof ra, "%sra3d", pref);
        carry_mkdir(ra);
        snprintf(ra, sizeof ra, "%sra3d%c", pref, sep);
        carry_sweep(ra);
        snprintf(to, sizeof to, "%sOPENCNC.IDX", ra);
        if (!carry_exists(to)) {
            copied += carry_slots(earlier_ra, sep, ra);
            snprintf(from, sizeof from, "%s%cOPENCNC.IDX", earlier_ra, sep);
            copied += carry_copy(from, to);
        }
    }
    return copied;
}

/* --userdircarrytest BASE: userdir_carry_over with BASE standing in for the folder the
   per-user one sits in; prints its APP|userdir line and exits. The per-user folder is
   made inside BASE the way SDL makes it (BASE/<org>/<app>/, the organisation left out
   while it is empty), and nothing outside BASE is read or written: the real per-user
   folder is never asked for. Gate G469 drives it. */
int userdir_carry_test(const char* base_arg)
{
#ifdef _WIN32
    const char sep = '\\';
#else
    const char sep = '/';
#endif
    char pref[1000];
    if (snprintf(pref, sizeof pref, "%s", base_arg) >= (int)sizeof pref - 64) {
        fprintf(stderr, "--userdircarrytest: the folder name is too long\n");
        return 2;
    }
    size_t n = strlen(pref);
    while (n > 1 && (pref[n - 1] == '/' || pref[n - 1] == '\\')) pref[--n] = 0;
    if (!n || !carry_is_dir(pref)) {
        fprintf(stderr, "--userdircarrytest: %s is not a folder\n", pref);
        return 2;
    }
    static const char* const kOwn[] = { OPENCNC3D_PREF_ORG, OPENCNC3D_PREF_APP };
    for (size_t i = 0; i < sizeof kOwn / sizeof kOwn[0]; i++) {
        if (!kOwn[i][0]) continue;
        snprintf(pref + n, sizeof pref - n, "%c%s", sep, kOwn[i]);
        n = strlen(pref);
        carry_mkdir(pref);
    }
    snprintf(pref + n, sizeof pref - n, "%c", sep);
    char source[1200];
    const int copied = userdir_carry_over(pref, source, sizeof source);
    printf("APP|userdir|copied=%d|from=%s\n", copied, source);
    return 0;
}

/* RED ALERT SLOTS SAVED BEFORE THE MODULE HAD A FOLDER OF ITS OWN. They sit in the
   per-user folder beside Tiberian Dawn's, and dossave.c already tells them apart (their
   pack is the module's, "ra3d/..."), so Tiberian Dawn never offers them; this copies them
   into the module's folder once, the first time it has no index of its own, under the
   same slot numbers. The originals are left where they are. Returns how many slots. */
int ra_saves_carry_over(const char* pref, const char* radir)
{
    char to[1100], from[1100];
    struct stat sb;
    snprintf(to, sizeof to, "%sOPENCNC.IDX", radir);
    if (stat(to, &sb) == 0) return 0;
    DS_Slot all[DS_SLOTS], mine[DS_SLOTS];
    ds_set_dir(pref);
    if (ds_read_index(all) <= 0) return 0;
    memset(mine, 0, sizeof mine);
    int n = 0;
    for (int i = 0; i < DS_SLOTS; i++) {
        if (!all[i].used || all[i].game != DS_GAME_RA) continue;
        snprintf(from, sizeof from, "%s", ds_payload_path(all[i].slot));
        snprintf(to, sizeof to, "%ssavegame.%03d", radir, all[i].slot);
        if (carry_copy(from, to) <= 0) continue;
        mine[i] = all[i];
        n++;
    }
    if (n) {
        ds_set_dir(radir);
        ds_write_index(mine);
    }
    ds_set_dir("");
    return n;
}

/* COPY SETTINGS FROM THE EARLIER FILE NAMES WHEN THE GAME FOLDER HAS NONE. Beside the
   game, where every settings file lives; copied once, while the new name is absent,
   and the earlier file is left where it is. Runs before anything reads a setting. */
int settings_carry_over(void)
{
    static const char* const kPairs[][2] = {
        { "cnc3d-fx.cfg",          "opencnc3d-fx.cfg" },
        { "cnc3d-controls.cfg",    "opencnc3d-controls.cfg" },
        { "cnc3d-multiplayer.cfg", "opencnc3d-multiplayer.cfg" },
    };
    int copied = 0;
    for (size_t i = 0; i < sizeof kPairs / sizeof kPairs[0]; i++)
        copied += carry_copy(kPairs[i][0], kPairs[i][1]);
    return copied;
}

/* The RA module lives one level below its installation. When its game is
   opened directly, find that root and use the same module as the launcher. */
bool shell_direct_ra_install(int argc, char** argv)
{
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--module")) return false;
    }
    char* base = SDL_GetBasePath();
    if (!base) return false;
    std::string folder(base);
    SDL_free(base);
    const size_t end = folder.find_last_not_of("/\\");
    if (end == std::string::npos) return false;
    const size_t separator = folder.find_last_of("/\\", end);
    if (separator == std::string::npos ||
        strcasecmp(folder.substr(separator + 1, end - separator).c_str(), "ra3d"))
        return false;
    const std::string root = folder.substr(0, separator + 1);
#ifdef _WIN32
    const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, root.c_str(), -1, NULL, 0);
    if (length <= 0) return false;
    std::vector<wchar_t> wide(static_cast<size_t>(length));
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, root.c_str(), -1, wide.data(), length) > 0
        && _wchdir(wide.data()) == 0;
#else
    return chdir(root.c_str()) == 0;
#endif
}

void shell_select_ra(DMS_Config& mcfg, const char*& intro_file)
{
    g_ra3dPreview = 1;
    g_wantClassic = 1;
    mcfg.pack = "ra3d/dosmenu.pack";
    mcfg.version = "RA3D";
    mcfg.copyright = ""; /* the original RA title plate carries its own */
    mcfg.red_alert = 1;
    mcfg.music = "INTRO"; /* menus.cpp plays THEME_INTRO in the RA menu */
    mcfg.logo = "ra3d/movies/REDINTRO.VQA";
    intro_file = mcfg.intro = "ra3d/movies/PROLOG.VQA";
    /* RED ALERT'S ENHANCED KIT (ra3d/enhanced-menu.pack) for every Enhanced
       screen this process draws, title and mission alike. The 1996 menu state
       above keeps its "RA3D" line and its empty notice for Classic. */
    em_set_red_alert("OpenCNC3D " OPENCNC3D_BUILD, RA_ENHANCED_LEGAL);
    /* Its saves are its own (ds_set_game below): Load opens the slot dialog;
       its skirmish starts through ra_skirmish_apply. */
    em_set_route_ready(EM_ROUTE_SAVES, 1);
    em_set_route_ready(EM_ROUTE_SKIRMISH, 1);
    em_set_route_ready(EM_ROUTE_USERMAPS, 1);
    /* and its network room: the shared host, join, browser and lobby screens
       on Red Alert's maps and countries (the multiplayer arm below) */
    em_set_route_ready(EM_ROUTE_NETWORK, 1);
}

}  // namespace oc3d
