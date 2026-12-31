/* ---------------------------------------------------------------------------------- *
 *  HOW MUCH MEMORY THE GAME MAY STILL ASK FOR, measured in one place.
 *
 *  Every test that decides whether optional work fits (the building preparation, the soft
 *  water) used to read the machine on its own. This header is the one reading they share,
 *  and the one admission helper they call before a large allocation.
 *
 *  THE ROOM. On Windows it is the smaller of two numbers:
 *
 *    job room     the memory cap of a job object the process runs in, minus what this
 *                 process has committed (PrivateUsage). A capped process can have no
 *                 commit left while the machine has gigabytes free, and the machine's
 *                 numbers do not show the cap.
 *    system room  the machine's free commit (commit limit minus commit total) plus what
 *                 the page file can still grow by. A page file Windows manages, or one
 *                 given a maximum above its current size, grows by itself when commit
 *                 runs short, so its free commit alone understates the room (measured:
 *                 a commit limit of about 24 GB grew to 29 GB during one Red Alert
 *                 mission, and shrank back after it). The growth is the page file's
 *                 maximum minus its current size, capped by its volume's free space minus
 *                 2 GB; it is 0 for a page file of fixed size, for no page file, and
 *                 whenever it cannot be read.
 *
 *  OPTIONAL WORK SEES HALF THE GROWTH. Work the current picture does not need (the building
 *  preparation's other damage stages and cut meshes) is tested against the optional room:
 *  the free commit plus only half of what the page file can still grow by, and never more
 *  than the job room. It is not known yet whether an allocation that makes the page file
 *  grow succeeds at once, and work that can wait should not be what finds out. Required
 *  work sees the whole room. With a page file of fixed size the two are the same, and both
 *  are at least what was tested before the growth was counted at all.
 *
 *  Off Windows the room is unlimited: there the system grows its swap by itself and no
 *  admission test ran before this header existed, so none runs now.
 *
 *  THE COST OF A READING. The cheap calls only: GlobalMemoryStatusEx, the job object query
 *  and K32GetProcessMemoryInfo. The page file's size and maximum are read once (the first
 *  reading), and later growth is taken from the change in the commit limit, which moves
 *  only when a page file does. Its volume's free space is read at most once a second. A
 *  reading is kept for the rest of a frame unless something has been admitted since (an
 *  admitted allocation is exactly what changes it) or it is more than 16 ms old (a long
 *  load draws no frames). The MEM|budget line at each mission start gives the measured
 *  time of one reading (probe_us) and of the volume query (disk_us).
 *
 *  ADMISSION. lowmem_fits(need, site) asks whether a piece of work fits; lowmem_charge(need)
 *  records it once its memory is taken; lowmem_admit does both for a single allocation.
 *  A need is given by kind, and each kind is charged what a 64-bit Windows graphics driver
 *  was measured to charge the process per byte: textures 1.05, render targets 1.02,
 *  buffers 2.1, system memory 1.0. Physical memory is tested only against the system-memory and
 *  transient bytes, never against the driver's charge, which is a reservation, not memory
 *  in use. A refusal prints one LOWMEM|refused line per site per mission and is counted.
 *
 *  THE TEST SWITCHES. OPENCNC3D_TEST_COMMIT_ROOM_MB=N (read once, every platform, for tests
 *  only) makes the free commit N MB at each mission start, falling by every admitted byte
 *  and by nothing else, so the paths a short machine takes run the same way on every
 *  machine and in every run. OPENCNC3D_TEST_PAGEFILE_GROWTH_MB=G, only beside it, adds a
 *  page file that can grow by G MB: admitted bytes take the free commit first and then the
 *  growth, as a real page file's do, so the room is N + G and the optional room is the free
 *  commit plus half the growth left. On macOS they test the logic only: what the driver
 *  really charges, and whether a page file grows in time, are Windows measurements.
 *
 *  The memory ledger (memledger.h) carries lowmem_room, lowmem_room_optional,
 *  lowmem_charged (admitted this mission) and lowmem_refusals.
 * ---------------------------------------------------------------------------------- */
#ifndef OPENCNC3D_LOWMEM_H
#define OPENCNC3D_LOWMEM_H

#ifdef _WIN32
#include <psapi.h>
#endif

static const unsigned long long LOWMEM_UNLIMITED = ~0ull;
/* what required work keeps free: the driver holds about 256 MB of freed memory for a few
   seconds before it returns, and the building preparation always kept this much */
static const unsigned long long LOWMEM_RESERVE_REQUIRED = 256ull << 20;

enum LowmemKind { LOWMEM_TEXTURE = 0, LOWMEM_TARGET = 1, LOWMEM_BUFFER = 2, LOWMEM_HEAP = 3 };

/* bytes of each kind a piece of work allocates and keeps, plus what it holds only while
   it runs (transient: tested against the room, never charged) */
struct LowmemNeed {
    unsigned long long texture, target, buffer, heap, transient;
    LowmemNeed() : texture(0), target(0), buffer(0), heap(0), transient(0) {}
};

struct LowmemReading {
    bool ok;                          /* false: the system could not be read (Windows) */
    unsigned long long room;          /* LOWMEM_UNLIMITED off Windows without the switch */
    unsigned long long jobRoom, sysRoom, commitFree, commitLimit, physFree, cap, privateUsage, growable;
    const char* source;               /* "job", "system", "test", "unlimited", "unknown" */
};

/* g_drawFrameSerial, which is defined further down cnc_eyes.cpp */
static unsigned lowmem_frame_serial(void);

unsigned long long lowmem_sat_add(unsigned long long a, unsigned long long b);
unsigned long long lowmem_scaled(unsigned long long bytes, unsigned long long num, unsigned long long den);
unsigned long long lowmem_charge_of(const LowmemNeed& n);

struct LowmemState {
    int testRead;                     /* the switch has been read */
    bool testOn;
    unsigned long long testRoom;      /* bytes of free commit, at each mission start */
    unsigned long long testGrowth;    /* bytes the test's page file can grow by, at each mission start */
    unsigned long long charged;       /* admitted since the mission began */
    unsigned long long refusals;
    std::set<std::string> refusedSites;
    bool have;                        /* a reading is kept */
    unsigned readFrame;
    Uint64 readAt;
    unsigned long long chargedAtRead;
    LowmemReading r;
    double probeUs, diskUs, initUs;
};
LowmemState& lowmem_state(void);
bool lowmem_test_on(void);
void lowmem_test_left(unsigned long long* commitFree, unsigned long long* growable);
bool lowmem_limited(void);

void lowmem_take_reading(void);
const LowmemReading& lowmem_reading(bool fresh);
unsigned long long lowmem_room(void);
unsigned long long lowmem_optional_of(const LowmemReading& r);
unsigned long long lowmem_room_optional(void);

void lowmem_ledger_room(void);

bool lowmem_fits(const LowmemNeed& n, const char* site,
                        unsigned long long reserve = LOWMEM_RESERVE_REQUIRED, bool optional = false);
void lowmem_charge(const LowmemNeed& n);
bool lowmem_admit(unsigned long long bytes, int kind, const char* site,
                         unsigned long long transient = 0);

void lowmem_mission_begin(void);

unsigned long long lowmem_last_growable(void);

#endif
