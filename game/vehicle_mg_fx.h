/* Enhanced machine guns use the existing infantry flash/casing effects, placed on
   the actual posed enhanced vehicle gun. Native firing events are the only trigger. */
extern std::vector<EfxFire> g_vehicleMgPending;
extern unsigned g_vehicleMgShots;
static void vehicle_mg_fx_queue(const EfxFire& f)
{
    if (!g_fx.enabled || f.which != 0) return;
    if (strcmp(f.type,"JEEP") && strcmp(f.type,"BGGY") && strcmp(f.type,"APC")) return;
    if (g_vehicleMgPending.size()<128) g_vehicleMgPending.push_back(f);
}
void vehicle_mg_fx_draw_step();
