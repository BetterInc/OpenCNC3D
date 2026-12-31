/* Read-only counters for the opt-in frame trace. No output or allocation here.
   Includes only after all building/model/effect types exist. Fragment run counts
   are actual submitted glDrawArrays calls; vertices and bytes include late-culled
   commands, whose data was uploaded before visibility was tested. */
static int destruction_trace_pass_kind() {
    if(g_m3CasterDepth) return 1;
    if(g_m3NormalPass) return 2;
    if(g_meshBakePass) return 3;
    return 0;
}
static void destruction_trace_frame_begin() {
    if(perf_trace_frame_active()) memset(g_destructTrace,0,sizeof g_destructTrace);
}
void destruction_trace_gather();
