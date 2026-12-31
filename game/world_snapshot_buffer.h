#ifndef CNC3D_WORLD_SNAPSHOT_BUFFER_H
#define CNC3D_WORLD_SNAPSHOT_BUFFER_H
/* The old capture remains available for older brains, memory refusal and diagnostics.
   Every field still reaches the same parser, on the same simulation heartbeat. */
extern std::vector<char> g_worldSnapshot;
extern size_t g_worldSnapshotOffset,g_worldSnapshotLength;
extern bool g_worldSnapshotMemory;
extern unsigned long long g_worldSnapshotHits,g_worldSnapshotFallbacks;
extern unsigned long long g_worldSnapshotVerified,g_worldSnapshotBad;
inline int world_snapshot_buffer_mode() {
    static const int mode=[](){const char* p=getenv("OPENCNC3D_WORLD_SNAPSHOT_BUFFER");
        return !p?1:!strcmp(p,"0")?0:!strcmp(p,"verify")?2:1;}();return mode;
}
static void world_snapshot_dump() {
    printf("WORLDSNAPSHOT|hits=%llu|fallbacks=%llu|verified=%llu|bad=%llu|capacity=%zu\n",
        g_worldSnapshotHits,g_worldSnapshotFallbacks,g_worldSnapshotVerified,g_worldSnapshotBad,g_worldSnapshot.capacity());
}
char* world_snapshot_line(char* line,size_t size);
bool world_snapshot_begin();
#endif
