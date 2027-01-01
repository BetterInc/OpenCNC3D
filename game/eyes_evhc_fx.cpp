/* eyes_evhc_fx.cpp -- enhanced vehicles: deaths, lamps and missiles.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

/* The MCV unfolding, drawn for the Construction Yard `o` while its deploy rig plays. True:
   the MCV was drawn here, and the rig's own MCV parts (1 to 5) must not be. */
bool evhc_deploy_draw(const SimObject& o, int pass, int rig, float rigT)
{
    if (o.kind != K_BUILDING || strcmp(o.type, "FACT") != 0 || !evhc_rule_now()) return false;
    const int m = evhc_model_of("MCV");
    if (m < 0 || rig < 0) return false;
    EvhcModel& V = g_evhc[m];
    if (!V.rigOk) return false;
    if (pass == MODE_SHADOW) return true;
    if (!evhc_resident(V, false)) return false;
    const EbldSet& S = V.m.set[EBS_INTACT];
    const std::vector<int>& rg = V.m.rng[EBM_INTACT];
    if (pass == MODE_OPAQUE && !ebld_aux_pass()) V.rigDrawn++;
    float F[12];
    ev_yaw_about(0.0f, 0.0f, V.rigYaw, F);
    F[3] += V.rigX;
    F[11] += V.rigZ;
    for (size_t k = 0; k < S.piece.size(); k++) {
        const int* r = &rg[k * EBR];
        if (r[EBR_B] <= r[EBR_A]) continue;
        const int rp = (k < V.rigPart.size()) ? V.rigPart[k] : -1;
        if (rp < 0) continue;
        float A0[12], A0i[12], A[12], T1[12], T2[12];
        bool vis = true;
        evhc_anim_mat(rig, rp, rigT, A, &vis);
        if (!vis) continue;
        /* the rig's matrices are deltas from ITS first frame, which is where the fit put
           the remaster: frame 0's own delta is taken back out */
        evhc_anim_mat(rig, rp, 0.0f, A0, NULL);
        {
            /* the inverse of a rigid 3x4 (a scale in it is kept: it is the rig's own) */
            float R[9] = { A0[0], A0[1], A0[2], A0[4], A0[5], A0[6], A0[8], A0[9], A0[10] };
            const float det = R[0] * (R[4] * R[8] - R[5] * R[7]) - R[1] * (R[3] * R[8] - R[5] * R[6])
                            + R[2] * (R[3] * R[7] - R[4] * R[6]);
            if (fabsf(det) < 1e-8f) { ev_ident(A0i); }
            else {
                const float id = 1.0f / det;
                float I[9];
                I[0] = (R[4] * R[8] - R[5] * R[7]) * id; I[1] = (R[2] * R[7] - R[1] * R[8]) * id;
                I[2] = (R[1] * R[5] - R[2] * R[4]) * id; I[3] = (R[5] * R[6] - R[3] * R[8]) * id;
                I[4] = (R[0] * R[8] - R[2] * R[6]) * id; I[5] = (R[2] * R[3] - R[0] * R[5]) * id;
                I[6] = (R[3] * R[7] - R[4] * R[6]) * id; I[7] = (R[1] * R[6] - R[0] * R[7]) * id;
                I[8] = (R[0] * R[4] - R[1] * R[3]) * id;
                for (int i = 0; i < 3; i++) {
                    for (int j = 0; j < 3; j++) A0i[i * 4 + j] = I[i * 3 + j];
                    A0i[i * 4 + 3] = -(I[i * 3] * A0[3] + I[i * 3 + 1] * A0[7] + I[i * 3 + 2] * A0[11]);
                }
            }
        }
        ev_mul(A, A0i, T1);
        ev_mul(T1, F, T2);
        draw_mesh(V.m.mesh[EBM_INTACT], o.wx, o.wz, draw_facing(o), pass, 0, 0.0f,
                  mesh_house(o), 1.0f, 0.0f, false, WOBBLE_NONE, -1.0f, T2, (size_t)r[EBR_A],
                  (size_t)r[EBR_B]);
    }
    return true;
}

void ev_q_mul(const float* a, const float* b, float* o)
{
    const float r[4] = {
        a[0] * b[0] - a[1] * b[1] - a[2] * b[2] - a[3] * b[3],
        a[0] * b[1] + a[1] * b[0] + a[2] * b[3] - a[3] * b[2],
        a[0] * b[2] - a[1] * b[3] + a[2] * b[0] + a[3] * b[1],
        a[0] * b[3] + a[1] * b[2] - a[2] * b[1] + a[3] * b[0] };
    memcpy(o, r, sizeof r);
}

/* A rotation matrix (the 3x3 of a 3x4) as a quaternion. */
void ev_q_of(const float* M, float* q)
{
    const float m00 = M[0], m01 = M[1], m02 = M[2], m10 = M[4], m11 = M[5], m12 = M[6];
    const float m20 = M[8], m21 = M[9], m22 = M[10];
    const float tr = m00 + m11 + m22;
    if (tr > 0.0f) {
        const float s = sqrtf(tr + 1.0f) * 2.0f;
        q[0] = 0.25f * s; q[1] = (m21 - m12) / s; q[2] = (m02 - m20) / s; q[3] = (m10 - m01) / s;
    } else if (m00 > m11 && m00 > m22) {
        const float s = sqrtf(1.0f + m00 - m11 - m22) * 2.0f;
        q[0] = (m21 - m12) / s; q[1] = 0.25f * s; q[2] = (m01 + m10) / s; q[3] = (m02 + m20) / s;
    } else if (m11 > m22) {
        const float s = sqrtf(1.0f + m11 - m00 - m22) * 2.0f;
        q[0] = (m02 - m20) / s; q[1] = (m01 + m10) / s; q[2] = 0.25f * s; q[3] = (m12 + m21) / s;
    } else {
        const float s = sqrtf(1.0f + m22 - m00 - m11) * 2.0f;
        q[0] = (m10 - m01) / s; q[1] = (m02 + m20) / s; q[2] = (m12 + m21) / s; q[3] = 0.25f * s;
    }
    eb_qnorm(q);
}

/* A wreck piece's launch: up and out as the lab's blast for its role gives them, and a
   spin, from two hashes. */
void evhc_blast(const EvhcModel& V, size_t i, unsigned h1, unsigned h2, float* up,
                       float* out, float* spin)
{
    float b[5] = { 0.9f, 1.5f, 0.3f, 0.7f, 3.0f };
    if (V.blast.size() >= (i + 1) * 5)
        for (int c = 0; c < 5; c++) b[c] = V.blast[i * 5 + c];
    *up = b[0] + (b[1] - b[0]) * eb_r(h1, 1);
    *out = b[2] + (b[3] - b[2]) * eb_r(h1, 0);
    *spin = b[4];
    (void)h2;
}

void evhc_note_death(const EvhcDeathIn& d, int key, int frame)
{
    const int m = evhc_model_of(d.type);
    if (m < 0) return;
    const EvhcModel& V = g_evhc[m];
    const EbldSet& W = V.m.set[EBS_DESTROYED];
    if (W.piece.empty()) return;
    /* the pose it died in: last tick's motion state, if it had one */
    std::map<int, EvhcUnit>::iterator ui = g_evhcUnit.find(key);
    const EvhcUnit* U = (ui != g_evhcUnit.end() && ui->second.model == m) ? &ui->second : NULL;
    SimObject o;
    memset(&o, 0, sizeof o);
    o.kind = (ObjKind)d.kind;
    snprintf(o.type, sizeof o.type, "%s", d.type);
    o.face = U ? U->face : -1;
    o.tface = -1;
    o.alt = d.lift > 0.01f ? 24 : 0;
    EvhcPose P;
    evhc_pose_of(V, o, U, P);
    P.td = U ? U->td : 0;
    std::vector<float> mats;
    evhc_pose_all(V, P, U, mats);
    const float ground = terrain_y(d.ex, d.ez);
    /* the hull's facing as this system drew it (the sweep's is the cartridge draw's, which
       turns a turretless rocket launcher's whole body to its launcher) */
    int face = d.face;
    if (U && (d.kind == K_UNIT || d.kind == K_VESSEL) && U->face >= 0)
        face = (U->face + (g_nofacefix ? (((int)g_faceBias) & 255) : model_face_bias(d.type))) & 255;
    const float fa = face >= 0 ? -(float)face * (2.0f * 3.14159265f / 256.0f) : 0.0f;
    float qf[4];
    ev_q_yaw(fa, qf);
    const float cf = cosf(fa), sf = sinf(fa);
    const unsigned hk = (unsigned)key;
    EvhcWreck E;
    E.model = m; E.id = d.id; E.kind = d.kind; E.house = d.house;
    snprintf(E.type, sizeof E.type, "%s", d.type);
    E.deathTick = frame; E.impactTick = -1;
    E.air = d.lift > 0.05f;
    E.falling = E.air;
    E.sinking = E.dropped = false;
    E.wx = d.ex; E.wz = d.ez; E.ground = ground;
    E.wet = !E.air && evhc_cell_wet(E.wx, E.wz);
    E.body.resize(W.piece.size());
    E.off.assign(W.piece.size() * 3, 0.0f);
    E.qoff.assign(W.piece.size() * 4, 0.0f);
    memset(&E.carrier, 0, sizeof E.carrier);
    const float base[3] = { d.ex, ground + d.lift, d.ez };
    for (size_t i = 0; i < W.piece.size(); i++) {
        const EbldPiece& Pc = W.piece[i];
        const int par = Pc.parent;
        const int pi = (par >= 0 && par < (int)V.partOf.size()) ? V.partOf[par] : -1;
        float Mx[12];
        const float* posed = evhc_piece_pose(V, mats, par);
        if (posed) memcpy(Mx, posed, sizeof Mx); else ev_ident(Mx);
        float lc[3];
        ev_apply(Mx, Pc.c, lc);                  /* its centre, posed, pack units */
        /* into the world: the facing, the model scale, the anchor */
        float p[3];
        p[0] = base[0] + (lc[0] * cf + lc[2] * sf) * MODEL_SCALE;
        p[1] = base[1] + lc[1] * MODEL_SCALE;
        p[2] = base[2] + (-lc[0] * sf + lc[2] * cf) * MODEL_SCALE;
        float qp[4], q[4];
        ev_q_of(Mx, qp);
        ev_q_mul(qf, qp, q);
        EbldBody& B = E.body[i];
        ebld_body_at(B, p, q);
        const unsigned h1 = efx_hash(0x45564844u, hk, (unsigned)frame, (unsigned)i);
        const unsigned h2 = efx_hash(h1, 0x2545F491u, (unsigned)i, hk);
        const float ivx = d.vx * 15.0f, ivz = d.vz * 15.0f;
        if (E.air) {
            /* riding the falling craft: its offset and turn inside the carrier */
            for (int c = 0; c < 3; c++) E.off[i * 3 + c] = p[c] - base[c];
            for (int c = 0; c < 4; c++) E.qoff[i * 4 + c] = q[c];
            B.v[0] = ivx; B.v[2] = ivz;
            continue;
        }
        float dx = p[0] - d.ex, dz = p[2] - d.ez;
        float dl = sqrtf(dx * dx + dz * dz);
        if (dl < 0.03f) {
            dx = eb_r(h2, 3) - 0.5f; dz = eb_r(h1, 3) - 0.5f;
            dl = sqrtf(dx * dx + dz * dz);
            if (dl < 1e-4f) { dx = 1.0f; dz = 0.0f; dl = 1.0f; }
        }
        dx /= dl; dz /= dl;
        /* THE BLAST, by the piece's role as the lab gave it: a turret leaps highest (the
           shot everyone expects of a tank killed), shards fly furthest and spin fastest */
        float up, out, spin;
        evhc_blast(V, i, h1, h2, &up, &out, &spin);
        B.v[0] = ivx + dx * out; B.v[1] = up; B.v[2] = ivz + dz * out;
        for (int c = 0; c < 3; c++) B.w[c] = (eb_r(h2, c) - 0.5f) * 2.0f * spin;
    }
    if (E.air) {
        /* THE CARRIER: the craft's origin in the air, its forward speed, a little sink, and
           a turn: a helicopter spins down about its mast, a plane rolls and noses over */
        const float q0[4] = { 1.0f, 0.0f, 0.0f, 0.0f };
        ebld_body_at(E.carrier, base, q0);
        const unsigned h = efx_hash(0x45564341u, hk, (unsigned)frame, 7u);
        E.carrier.v[0] = d.vx * 15.0f;
        E.carrier.v[2] = d.vz * 15.0f;
        E.carrier.v[1] = -0.2f;
        const bool heli = V.cls == EVC_HELI;
        const float spinDir = (h & 1) ? 1.0f : -1.0f;
        E.carrier.w[1] = heli ? spinDir * (3.0f + 2.0f * eb_r(h, 1)) : 0.4f * spinDir;
        /* roll about the direction of flight, pitch the nose down */
        E.carrier.w[0] = (eb_r(h, 2) - 0.5f) * (heli ? 1.2f : 2.0f);
        E.carrier.w[2] = (eb_r(h, 3) - 0.5f) * (heli ? 1.2f : 2.0f);
    }
    const long long wk = ++g_evhcWreckSerial;
    if(vehicle_budget_enabled()) {
        destruction_view_refresh();
        if(evhc_wreck_in_local_view(E,V))E.physicsTicket=vehicle_budget_begin(wk,"evhc",frame);
        else vehicle_budget_effects_only(wk,"evhc",frame,"offscreen");
        if(!E.physicsTicket) {
            printf("EVHC|death|key=%d|type=%s|air=%d|pieces=0|lift=%.3f|frame=%d|effects_only=1\n",key,d.type,E.air?1:0,d.lift,frame);
            return; /* the engine explosion/scorch and the sweep's sound/jolt remain */
        }
    }
    g_evhcWreck[wk] = E;
    printf("EVHC|death|key=%d|type=%s|air=%d|pieces=%d|lift=%.3f|frame=%d\n", key, d.type,
           E.air ? 1 : 0, (int)W.piece.size(), d.lift, frame);
}

/* THE SWEEP'S ENTRY, declared far above where the death is observed: true when this
   system takes the death (and the old unit shatter must not). */
bool evhc_take_death(const char* type, int kind, int id, int house, int face,
                            float ex, float ez, float vx, float vz, float lift, int key,
                            int frame)
{
    if (!evhc_claims_death(type, kind)) return false;
    EvhcDeathIn d;
    snprintf(d.type, sizeof d.type, "%s", type);
    d.kind = kind; d.id = id; d.house = house; d.face = face;
    d.ex = ex; d.ez = ez; d.vx = vx; d.vz = vz; d.lift = lift;
    evhc_note_death(d, key, frame);
    return true;
}

/* The impact: the craft breaks where it came down. Fire and smoke there, and a jolt. */
void evhc_impact(EvhcWreck& E, const EvhcModel& V, int frame, long long key)
{
    E.falling = false;
    E.impactTick = frame;
    if (evhc_finite(E.carrier.p[0]) && evhc_finite(E.carrier.p[2])) {
        E.wx = E.carrier.p[0]; E.wz = E.carrier.p[2];
    }
    E.wet = evhc_cell_wet(E.wx, E.wz);
    float R[9];
    eb_qmat(E.carrier.q, R);
    const EbldSet& W = V.m.set[EBS_DESTROYED];
    const unsigned hk = (unsigned)key;
    for (size_t i = 0; i < E.body.size() && i < W.piece.size(); i++) {
        EbldBody& B = E.body[i];
        float ro[3];
        eb_mulv(R, &E.off[i * 3], ro);
        float p[3], q[4];
        for (int c = 0; c < 3; c++) p[c] = E.carrier.p[c] + ro[c];
        ev_q_mul(E.carrier.q, &E.qoff[i * 4], q);
        eb_qnorm(q);
        ebld_body_at(B, p, q);
        /* the carrier's velocity at the piece (v + w x r), then thrown out of the impact */
        float wr[3];
        eb_cross(E.carrier.w, ro, wr);
        const unsigned h1 = efx_hash(0x45564958u, hk, (unsigned)frame, (unsigned)i);
        const unsigned h2 = efx_hash(h1, 0x7F4A7C15u, (unsigned)i, hk);
        float dx = ro[0], dz = ro[2];
        float dl = sqrtf(dx * dx + dz * dz);
        if (dl < 0.03f) { dx = eb_r(h2, 3) - 0.5f; dz = eb_r(h1, 3) - 0.5f; dl = sqrtf(dx * dx + dz * dz) + 1e-4f; }
        dx /= dl; dz /= dl;
        float up, out, spin;
        evhc_blast(V, i, h1, h2, &up, &out, &spin);
        B.v[0] = E.carrier.v[0] * 0.6f + wr[0] + dx * out;
        B.v[1] = up * 0.8f;
        B.v[2] = E.carrier.v[2] * 0.6f + wr[2] + dz * out;
        for (int c = 0; c < 3; c++) B.w[c] = (eb_r(h2, c) - 0.5f) * 2.0f * spin;
    }
    /* fire and black smoke where it hit, into the effects pool */
    if (g_efxPoolLive) {
        for (int n = 0; n < 18; n++) {
            const unsigned h = efx_hash(0x45564650u, hk, (unsigned)frame, (unsigned)n);
            EfxPart p;
            memset(&p, 0, sizeof p);
            const float a = 6.2831853f * eb_r(h, 0), rr = 0.35f * sqrtf(eb_r(h, 1));
            p.x = E.carrier.p[0] + rr * cosf(a);
            p.z = E.carrier.p[2] + rr * sinf(a);
            p.y = efx_ground(p.x, p.z) + 0.05f;
            p.sx = p.x; p.sy = p.y; p.sz = p.z;
            const bool fire = n < 10;
            p.vx = (eb_r(h, 2) - 0.5f) * 0.03f;
            p.vz = (eb_r(h, 3) - 0.5f) * 0.03f;
            p.vy = fire ? 0.02f + 0.02f * eb_r(h, 1) : 0.015f + 0.01f * eb_r(h, 2);
            p.ay = fire ? 0.0006f : 0.0004f;
            p.hw = fire ? 0.18f + 0.12f * eb_r(h, 3) : 0.22f;
            const int life = fire ? 14 + (int)(10 * eb_r(h, 0)) : 40 + (int)(30 * eb_r(h, 1));
            p.grow = (fire ? 0.004f : 0.012f);
            p.life = (short)life;
            p.sys = fire ? 5 : 6;
            p.r = p.g = p.b = 255;
            p.a = fire ? 255 : 200;
            int ar = (int)((float)p.a / (0.4f * (float)life) + 0.5f);
            p.arate = (unsigned char)(ar < 1 ? 1 : ar > 255 ? 255 : ar);
            p.seed = h;
            efx_push(p);
        }
    }
    shake_tap(SHAKE_VEHICLE * 2.0f);
    printf("EVHC|impact|key=%lld|type=%s|frame=%d|at=%.3f,%.3f\n", key, E.type, frame,
           E.carrier.p[0], E.carrier.p[2]);
}

/* The wrecks' physics and timeline, on the tick edge. */
void evhc_wreck_step(int frame)
{
    for (std::map<long long, EvhcWreck>::iterator it = g_evhcWreck.begin(); it != g_evhcWreck.end(); ) {
        EvhcWreck& E = it->second;
        const long long key = it->first;
        if (E.model < 0 || E.model >= (int)g_evhc.size()) {vehicle_budget_end(E.physicsTicket);g_evhcWreck.erase(it++);continue;}
        const EvhcModel& V = g_evhc[E.model];
        const EbldSet& W = V.m.set[EBS_DESTROYED];
        const float sinkAfter = V.m.param[EVQ_SINK_AFTER], sinkTime = V.m.param[EVQ_SINK_TIME];
        if (E.falling) {
            /* the carrier: integrated as the engine's chunks are (position, then speed) */
            EbldBody& C = E.carrier;
            for (int c = 0; c < 3; c++) C.pp[c] = C.p[c];
            for (int c = 0; c < 4; c++) C.pq[c] = C.q[c];
            const float h = 1.0f / 15.0f;
            for (int c = 0; c < 3; c++) C.p[c] += C.v[c] * h;
            C.v[1] -= EVHC_FALL_G * h;
            eb_qspin(C.q, C.w, h);
            /* the pieces ride it (their last pose kept for the draw's lerp) */
            float R[9];
            eb_qmat(C.q, R);
            bool hit = false;
            for (size_t i = 0; i < E.body.size() && i < W.piece.size(); i++) {
                EbldBody& B = E.body[i];
                for (int c = 0; c < 3; c++) B.pp[c] = B.p[c];
                for (int c = 0; c < 4; c++) B.pq[c] = B.q[c];
                float ro[3];
                eb_mulv(R, &E.off[i * 3], ro);
                for (int c = 0; c < 3; c++) B.p[c] = C.p[c] + ro[c];
                ev_q_mul(C.q, &E.qoff[i * 4], B.q);
                eb_qnorm(B.q);
                /* touching: any contact point of any piece at or under the ground */
                const EbldPiece& P = W.piece[i];
                float Rb[9];
                eb_qmat(B.q, Rb);
                for (int k = 0; k < P.nhull && !hit; k++) {
                    float hp[3] = { P.hull[k][0] * MODEL_SCALE, P.hull[k][1] * MODEL_SCALE,
                                    P.hull[k][2] * MODEL_SCALE }, r[3];
                    eb_mulv(Rb, hp, r);
                    if (B.p[1] + r[1] <= efx_ground(B.p[0] + r[0], B.p[2] + r[2])) hit = true;
                }
            }
            /* and a fall that never lands (off the map, into water under the terrain) is
               ended by the clock */
            if (hit || frame - E.deathTick > 120) evhc_impact(E, V, frame, key);
            ++it;
            continue;
        }
        const int t0 = E.impactTick >= 0 ? E.impactTick : E.deathTick;
        const int t = frame - t0;
        int sinkAt = (int)(sinkAfter * 15.0f + 0.5f);
        int sinkEnd = sinkAt + (int)(sinkTime * 15.0f + 0.5f);
        /* A WRECK ON WATER GOES DOWN WHERE IT CAME TO REST: the pieces would otherwise
           lie on the seabed the ground height describes. They are thrown, then sink
           within the second as they fade. */
        if (evhc_on_water(E)) { sinkAt = 8; sinkEnd = sinkAt + 30; }
        if (!E.sinking) {
            EbldGround G;
            memset(&G, 0, sizeof G);
            for (size_t i = 0; i < E.body.size() && i < W.piece.size(); i++)
                ebld_body_tick(E.body[i], W.piece[i], NULL, G);
            if (t >= sinkAt) {
                E.sinking = true;
                for (size_t i = 0; i < E.body.size(); i++) {
                    EbldBody& B = E.body[i];
                    for (int c = 0; c < 3; c++) B.pp[c] = B.p[c];
                    for (int c = 0; c < 4; c++) B.pq[c] = B.q[c];
                    B.y0 = B.p[1];
                }
                printf("EVHC|sink|key=%lld|type=%s|frame=%d|wet=%d\n", key, E.type, frame, E.wet ? 1 : 0);
            }
        }
        if (E.sinking && t >= sinkEnd) {
            printf("EVHC|gone|key=%lld|type=%s|frame=%d\n", key, E.type, frame);
            vehicle_budget_end(E.physicsTicket);
            g_evhcWreck.erase(it++);
            continue;
        }
        ++it;
    }
}

/* A wreck's piece pose, lerped between the last two ticks (not while sinking: the sink is
   the draw's own clock), as the 3x4 draw_mesh takes and the world point it stands at. */
void evhc_body_pose(const EbldBody& B, const EbldPiece& P, bool sinking, float sink,
                           float* Mx, float* p)
{
    const float a = sinking ? 0.0f : g_tickAlpha;
    float q[4];
    for (int c = 0; c < 3; c++) p[c] = B.pp[c] + (B.p[c] - B.pp[c]) * a;
    const float dd = B.pq[0] * B.q[0] + B.pq[1] * B.q[1] + B.pq[2] * B.q[2] + B.pq[3] * B.q[3];
    const float sg = dd < 0.0f ? -1.0f : 1.0f;
    for (int c = 0; c < 4; c++) q[c] = B.pq[c] + (sg * B.q[c] - B.pq[c]) * a;
    eb_qnorm(q);
    if (sinking) p[1] = B.y0 - sink;
    float R[9];
    eb_qmat(q, R);
    for (int i = 0; i < 3; i++) {
        for (int c = 0; c < 3; c++) Mx[i * 4 + c] = R[i * 3 + c];
        Mx[i * 4 + 3] = -(R[i * 3] * P.c[0] + R[i * 3 + 1] * P.c[1] + R[i * 3 + 2] * P.c[2]);
    }
}

/* How far a wreck has sunk: e 0..1 over the sink time, the depth on a smoothstep. */
void evhc_sink(const EvhcWreck& E, const EvhcModel& V, float now, float* e, float* sink)
{
    *e = 0.0f;
    *sink = 0.0f;
    if (!E.sinking) return;
    const int t0 = E.impactTick >= 0 ? E.impactTick : E.deathTick;
    const float after = evhc_on_water(E) ? 8.0f / 15.0f : V.m.param[EVQ_SINK_AFTER];
    const float time = evhc_on_water(E) ? 2.0f : V.m.param[EVQ_SINK_TIME];
    float k = ((now - (float)t0) / 15.0f - after) / (time > 0.01f ? time : 0.01f);
    if (k < 0.0f) k = 0.0f;
    if (k > 1.0f) k = 1.0f;
    *e = k;
    *sink = (evhc_on_water(E) ? 0.6f : V.m.param[EVQ_SINK_DEPTH]) * k * k * (3.0f - 2.0f * k);
}

void evhc_draw_wrecks(int pass, bool fading)
{
    /* the V2's rockets in flight go down in every pass the wrecks do (they outlive the
       launcher's own draw as the wrecks outlive their vehicle) */
    if (!fading) { evhc_draw_flights(pass); evhc_draw_ssml_flights(pass); }
    /* (`evhc 0` in a run takes the wrecks out of the picture with the models: --noevhc never
       makes one) */
    if (g_evhcWreck.empty() || pass == MODE_SHADOW || !evhc_rule_now()) return;
    const bool aux = ebld_aux_pass();
    if (aux && fading) return;
    MeshArrayScope arrays(evhc_array_scope_enabled());
    const float now = engine_time();
    bool began = false;
    EbldGL st;
    memset(&st, 0, sizeof st);
    for (std::map<long long, EvhcWreck>::const_iterator it = g_evhcWreck.begin();
         it != g_evhcWreck.end(); ++it) {
        const EvhcWreck& E = it->second;
        if (E.model < 0 || E.model >= (int)g_evhc.size()) continue;
        EvhcModel& V = g_evhc[E.model];
        if (!evhc_meshes_ok(V) || V.m.nset != 2 || !evhc_wreck_shown(E)) continue;
        if (!evhc_resident(V, true)) continue;
        float e = 0.0f, sink = 0.0f;
        evhc_sink(E, V, now, &e, &sink);
        int as = (int)(255.0f * (1.0f - e) + 0.5f);
        if (as <= 0) continue;
        if (aux) { if (as < (g_evhcNrmPass ? 255 : 128)) continue; as = 255; }
        else if ((as < 255) != fading) continue;
        if (!began) { st = ebld_gl_begin(aux); began = true; }
        if (g_evhcNrmPass && pass == MODE_OPAQUE) g_evhcNrmWrecks++;
        const int mi = V.m.mesh[EBM_WRECK];
        const EbldSet& W = V.m.set[EBS_DESTROYED];
        const std::vector<int>& rg = V.m.rng[EBM_WRECK];
        g_meshAlphaScale = (unsigned char)as;
        for (size_t k = 0; k < W.piece.size() && k < E.body.size(); k++) {
            const int* r = &rg[k * EBR];
            if (r[EBR_B] <= r[EBR_A] && r[EBR_RB] <= r[EBR_RA]) continue;
            const bool restWas=g_meshBatchRestPose;
            g_meshBatchRestPose=(E.body[k].asleep||E.body[k].pinned)&&!E.sinking;
            const EbldPiece& P = W.piece[k];
            float Mx[12], p[3];
            evhc_body_pose(E.body[k], P, E.sinking, sink, Mx, p);
            const float lift = p[1] - terrain_y(p[0], p[2]);
            const bool two = (P.flags & EBF_DOUBLE) != 0;
            if (two) ebld_gl_sides(st, true);
            for (int blk = 0; blk < 2; blk++) {
                const int r0 = blk ? r[EBR_RA] : r[EBR_A], r1 = blk ? r[EBR_RB] : r[EBR_B];
                if (r1 <= r0) continue;
                ebld_gl_broken(st, blk == 1);
                draw_mesh(mi, p[0], p[2], -1, pass, 0, 0.0f, E.house, 1.0f, lift, false,
                          WOBBLE_NONE, -1.0f, Mx, (size_t)r0, (size_t)r1);
            }
            ebld_gl_broken(st, false);
            if (two) ebld_gl_sides(st, false);
            g_meshBatchRestPose=restWas;
        }
        g_meshAlphaScale = 255;
    }
    if (began) ebld_gl_end(st);
}

/* THE WRECKS' EMBER GLOW: the destroyed model's emit maps, added over the pieces in the
   colour picture only, flickering on two sines of the engine clock phased per wreck and
   fading with the wreck, as the remastered buildings' glow does. */
void evhc_draw_glow(void)
{
    if (g_evhcWreck.empty() || ebld_aux_pass() || !evhc_rule_now()) return;
    MeshArrayScope arrays(evhc_array_scope_enabled());
    const bool transientWas=g_meshTransientColor;
    g_meshTransientColor=mesh_perf_switch("OPENCNC3D_MESH_GLOW_DYNAMIC");
    MeshGeometrySharingScope geometrySharing(!mesh_vehicle_glow_single_pass());
    const float now = engine_time();
    GLint depthFunc = GL_LEQUAL;
    GLboolean depthMask = GL_FALSE;
    bool began = false;
    EbldGL st;
    memset(&st, 0, sizeof st);
    for (std::map<long long, EvhcWreck>::const_iterator it = g_evhcWreck.begin();
         it != g_evhcWreck.end(); ++it) {
        const EvhcWreck& E = it->second;
        if (E.model < 0 || E.model >= (int)g_evhc.size()) continue;
        EvhcModel& V = g_evhc[E.model];
        if (!evhc_meshes_ok(V) || V.m.nset != 2) continue;
        const int mi = V.m.mesh[EBM_GLOWX];
        if (mi < 0 || mi >= (int)g_pack.mesh.size() || g_pack.mesh[mi].tris.empty()) continue;
        if (!evhc_wreck_shown(E) || !evhc_resident(V, true)) continue;
        float e = 0.0f, sink = 0.0f;
        evhc_sink(E, V, now, &e, &sink);
        const unsigned ph = efx_hash(0x4556474Cu, (unsigned)it->first, 0u, 0u);
        const float t = now / 15.0f;
        float fl = 0.5f + 0.3f * sinf(t * 2.3f + 6.2831853f * eb_r(ph, 0))
                        + 0.2f * sinf(t * 5.7f + 6.2831853f * eb_r(ph, 1));
        if (fl < 0.0f) fl = 0.0f;
        if (fl > 1.0f) fl = 1.0f;
        const float k = (0.45f + 0.55f * fl) * (1.0f - e);
        if (k <= 0.0f) continue;
        if (!began) {
            began = true;
            glGetIntegerv(GL_DEPTH_FUNC, &depthFunc);
            glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
            st = ebld_gl_begin(false);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE);
            glDepthMask(GL_FALSE);
            glDepthFunc(GL_LEQUAL);
        }
        const EbldSet& W = V.m.set[EBS_DESTROYED];
        const std::vector<int>& rg = V.m.rng[EBM_GLOWX];
        g_meshAlphaScale = (unsigned char)(255.0f * k + 0.5f);
        for (size_t i = 0; i < W.piece.size() && i < E.body.size(); i++) {
            const int* r = &rg[i * EBR];
            if (r[EBR_B] <= r[EBR_A] && r[EBR_RB] <= r[EBR_RA]) continue;
            float Mx[12], p[3];
            evhc_body_pose(E.body[i], W.piece[i], E.sinking, sink, Mx, p);
            const float lift = p[1] - terrain_y(p[0], p[2]);
            for (int blk = 0; blk < 2; blk++) {
                const int r0 = blk ? r[EBR_RA] : r[EBR_A], r1 = blk ? r[EBR_RB] : r[EBR_B];
                if (r1 <= r0) continue;
                ebld_gl_broken(st, blk == 1);
                draw_mesh(mi, p[0], p[2], -1, MODE_OPAQUE, 0, 0.0f, E.house, 1.0f, lift, false,
                          WOBBLE_NONE, -1.0f, Mx, (size_t)r0, (size_t)r1);
            }
            ebld_gl_broken(st, false);
        }
    }
    g_meshAlphaScale = 255;g_meshTransientColor=transientWas;
    if (began) {
        ebld_gl_end(st);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(depthMask);
        glDepthFunc((GLenum)depthFunc);
    }
}

bool g_evhcNrmOn = true;

void evhc_draw_normals(void)
{
    g_evhcNrmObjs = g_evhcNrmRigs = g_evhcNrmWrecks = 0;
    /* (Red Alert's 3D modes reach it for the types its module stages a file for; every other
       Red Alert object is a sprite card, which has no normal to draw) */
    if (g_evhc.empty() || !evhc_rule_now() || !g_evhcNrmOn) return;
    const GLuint prog = ebld_nrm_prog();
    if (!prog) return;
    GLint was = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &was);
    fx_glUseProgram(prog);
    fx_set1i(prog, "uTex", 0);
    fx_set1f(prog, "uClass", fx_vehicle_active(&g_fx) ? 0.34f : EVHC_NORMAL_CLASS);
    fx_set1f(prog, "uEmitClass", fx_vehicle_active(&g_fx) ? 0.22f : EBLD_SELFLIT_CLASS);
    const int was3 = g_m3NormalPass;
    g_m3NormalPass = 1;                       /* an auxiliary pass for every check here */
    g_meshNrmOut = 1;
    g_evhcNrmPass = true;
    for (int pi = 0; pi < 2; pi++) {
        const int pass = pi ? MODE_CUTOUT : MODE_OPAQUE;
        fx_set1i(prog, "uCut", pi);
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (o.kind == K_INFANTRY || !visible(o) || dosmake_strip_for(o) >= 0) continue;
            if (o.kind == K_BUILDING) {
                /* the MCV in the Construction Yard's deploy rig, the harvester in the
                   refinery's dock: where the colour picture reaches them */
                float rigT = -1.0f;
                const int rig = mcvrig_for(o, &rigT);
                if (rig >= 0) {
                    if (evhc_deploy_draw(o, pass, rig, rigT) && !pi) g_evhcNrmRigs++;
                    continue;
                }
                if (mesh_for(o) < 0 || shatter_owns(o)) continue;
                if (evhc_dock_draw(o, pass) && !pi) g_evhcNrmRigs++;
                continue;
            }
            if (!evhc_kind(o.kind)) continue;
            if (shatter_owns(o)) continue;
            const int m = evhc_for(o);
            if (m < 0 || (!g_raModule && !g_evhc[m].gunRa && mesh_for(o) < 0)) continue;
            if (evhc_draw_object(o, pass) && !pi) g_evhcNrmObjs++;
        }
        /* the riders on a hovercraft's deck */
        for (size_t k = 0; g_ridersDraw && k < g_riders.size(); k++) {
            const SimObject& r = g_riders[k];
            if (!visible(r)) continue;
            if (evhc_draw_object(r, pass) && !pi) g_evhcNrmObjs++;
        }
        evhc_draw_wrecks(pass, false);
    }
    g_evhcNrmPass = false;
    g_meshNrmOut = 0;
    g_m3NormalPass = was3;
    fx_glUseProgram(0);
    evhc_mark_lit_lenses();   /* a lit lens's glow is light, not paint */
    fx_glUseProgram((GLuint)was);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
}

/* ================================================================================
 * THE SPECULAR MAPS. A vehicle whose export carries one (<TYPE>.spec beside its file)
 * is drawn a second time, after the normals, into the light pass's specular target
 * (fx_post.h, g_fxSpec): the same walk, poses and matrices as the normal target, against
 * the scene's own depth, with every texture bind answering the texture's specular map
 * (g_meshSpecPass, livery_texture). The target then holds, per pixel of such a vehicle,
 * how strongly it reflects (red) and how tight its highlight is (green), alpha 1 where
 * one drew; the light pass adds the sun's highlight on the normal the normal target holds,
 * outside the sun's shadow, and a sheen of the sky at grazing angles. Because the normal
 * turns with the hull, the highlight slides over the tank as the vehicle turns, which a
 * painted highlight cannot do.
 *
 * Only the vehicles that carry a map are drawn here: a vehicle in front of one has
 * already won the scene's depth, so the one behind it writes nothing where it is hidden.
 * Wrecks carry none. Tier 2 only: the target and its shader do not exist on the Win98
 * build, where a vehicle keeps the highlights its texture has painted in.
 * ============================================================================== */
const char* EVHC_SPEC_FS =
    "#version 120\n"
    "varying vec3 vN;\n"
    "varying vec2 vUV;\n"
    "varying float vEmit;\n"
    "uniform sampler2D uTex;\n"
    "uniform int uCut;\n"
    CLOAK_DOOR_GLSL
    "void main() {\n"
    "    if (cloakDoorShut()) discard;\n"
    "    vec4 s = texture2D(uTex, vUV);\n"
    "    if (uCut == 1 && s.a <= 0.5) discard;\n"
    /* a self-lit texel (a lit lens) makes its own light and takes no highlight */
    /* (blue, the upright sheen, 0 on every map but the ones that ask for it) */
    "    gl_FragColor = vEmit > 0.5 ? vec4(0.0, 0.0, 0.0, 1.0) : vec4(s.rgb, 1.0);\n"
    "}\n";

GLuint g_evhcSpecProg = 0;
bool g_evhcSpecTried = false;

GLuint evhc_spec_prog(void)
{
    if (g_evhcSpecProg || g_evhcSpecTried) return g_evhcSpecProg;
    g_evhcSpecTried = true;
    if (!fx_gl_ready) return 0;
    GLuint vs = fx_compile(GL_VERTEX_SHADER, EBLD_NRM_VS, "evhc-specular");
    if (!vs) return 0;
    GLuint fs = fx_compile(GL_FRAGMENT_SHADER, EVHC_SPEC_FS, "evhc-specular");
    if (!fs) { fx_glDeleteShader(vs); return 0; }
    GLuint p = fx_glCreateProgram();
    fx_glAttachShader(p, vs);
    fx_glAttachShader(p, fs);
    fx_glLinkProgram(p);
    GLint ok = 0;
    fx_glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        fprintf(stderr, "evhc: the specular target's program FAILED TO LINK\n");
        fx_glDeleteProgram(p);
        p = 0;
    }
    fx_glDeleteShader(vs);
    fx_glDeleteShader(fs);
    g_evhcSpecProg = p;
    ebld_pose_identity(p);
    return p;
}

/* Whether this frame wants the specular target: the rule, both switches, and a vehicle
   with a map in view (a frame without one allocates and draws nothing, and the light pass
   is the picture it was). */
bool evhc_spec_want(void)
{
    if (!g_fx.enabled || !g_evhcSpecOn || !g_fx.vspec_on) return false;
    /* (Red Alert's ore and gems carry maps of their own: ra3d_ore_mod.h) */
    if (g_raModule && ra3d_ore_spec_want()) return evhc_spec_prog() != 0;
    if (g_evhc.empty() && g_ebld.empty()) return false;
    for (size_t i = 0; i < g_evhc.size(); i++)
        if (g_evhc[i].m.hasSpec && g_evhc[i].m.attached) return evhc_spec_prog() != 0;
    for (size_t i = 0; i < g_ebld.size(); i++)
        if (g_ebld[i].hasSpec && g_ebld[i].attached) return evhc_spec_prog() != 0;
    return false;
}

void evhc_draw_spec(void)
{
    MeshArrayScope arrays(ant_perf_switch("OPENCNC3D_AUX_ARRAY_SCOPE"));
    g_evhcSpecObjs = g_evhcSpecRigs = 0;
    const GLuint prog = evhc_spec_prog();
    if (!prog) return;
    GLint was = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &was);
    fx_glUseProgram(prog);
    fx_set1i(prog, "uTex", 0);
    const int was3 = g_m3NormalPass;
    g_m3NormalPass = 1;
    g_meshNrmOut = 1;
    g_meshSpecPass = 1;
    const int harv = evhc_model_of("HARV");
    const bool dockSpec = harv >= 0 && g_evhc[harv].m.hasSpec && evhc_rule_now() && g_evhcNrmOn;
    const bool vehSpec = evhc_rule_now() && g_evhcNrmOn;
    g_ebldSpecObjs = 0;
    for (int pi = 0; pi < 2; pi++) {
        const int pass = pi ? MODE_CUTOUT : MODE_OPAQUE;
        fx_set1i(prog, "uCut", pi);
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (o.kind == K_INFANTRY || !visible(o) || dosmake_strip_for(o) >= 0) continue;
            if (o.kind == K_BUILDING) {
                /* a remastered building that carries a map, drawn as its normals are */
                const int bm = ebld_model_of(o.type);
                if (bm >= 0 && g_ebld[bm].hasSpec && ebld_rule_now() && g_ebldNrmOn
                    && ebld_draw_object(mesh_for(o), o, pass) && !pi) g_ebldSpecObjs++;
                if (!dockSpec || mesh_for(o) < 0 || shatter_owns(o)) continue;
                if (evhc_dock_draw(o, pass) && !pi) g_evhcSpecRigs++;
                continue;
            }
            if (o.kind==K_TERRAIN && !strncmp(o.type,"ROCK",4)) {
                const int bm=ebld_model_of(o.type);
                if(bm>=0 && g_ebld[bm].hasSpec && ebld_rule_now() && g_ebldNrmOn
                    && ebld_draw_object(mesh_for(o),o,pass) && !pi)g_ebldSpecObjs++;
                continue;
            }
            if (!vehSpec || !evhc_kind(o.kind)) continue;
            if (shatter_owns(o)) continue;
            const int m = evhc_for(o);
            if (m < 0 || !g_evhc[m].m.hasSpec
                || (!g_raModule && !g_evhc[m].gunRa && mesh_for(o) < 0)) continue;
            if (evhc_draw_object(o, pass) && !pi) g_evhcSpecObjs++;
        }
    }
    g_meshSpecPass = 0;
    g_meshNrmOut = 0;
    g_m3NormalPass = was3;
    if (g_raModule) ra3d_ore_draw_spec();   /* the ore's and the gems' shine */
    fx_glUseProgram((GLuint)was);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    g_evhcSpecFrames++;
}

bool  g_evhcLampsOn = true;
float g_evhcLampClock = -1.0f;
int   g_evhcLampLit = 0, g_evhcLampShadowed = 0, g_evhcLampGlows = 0;

/* A point (or, with point false, a direction) of a piece posed by `M` (the part's 3x4,
   NULL for none) into the world, as draw_mesh places that piece's corners. */
void evhc_lamp_world(const SimObject& o, const float* M, const float* v, bool point,
                            float* out)
{
    float l[3] = { v[0], v[1], v[2] };
    if (M) {
        l[0] = M[0] * v[0] + M[1] * v[1] + M[2] * v[2] + (point ? M[3] : 0.0f);
        l[1] = M[4] * v[0] + M[5] * v[1] + M[6] * v[2] + (point ? M[7] : 0.0f);
        l[2] = M[8] * v[0] + M[9] * v[1] + M[10] * v[2] + (point ? M[11] : 0.0f);
    }
    float rs, rc;
    facing_rot(evhc_draw_face(o), &rs, &rc);
    const float mx = l[0] * rc + l[2] * rs, mz = -l[0] * rs + l[2] * rc;
    const float sc = point ? MODEL_SCALE : 1.0f;
    const float lx = mx * sc, lz = mz * sc;
    float lift = alt_lift(o) + o.ylift, ground = terrain_y(o.wx, o.wz);
    /* a racer's lift and anchor height, as draw_mesh takes them (rally_mod.h) */
    if (g_rlyDraw && wobble_of(o) != WOBBLE_NONE) rly_draw_at(o.wx, o.wz, &lift, &ground);
    const float ly = l[1] * sc + (point ? lift : 0.0f);
    float wax = 0.0f, waz = 0.0f;
    mesh_wobble(wobble_of(o), o.wx, o.wz, &wax, &waz);
    const float wsx = sinf(wax), wcx = cosf(wax), wsz = sinf(waz), wcz = cosf(waz);
    const float y1 = ly * wcx - lz * wsx, z1 = ly * wsx + lz * wcx;
    const float x2 = lx * wcz - y1 * wsz, y2 = lx * wsz + y1 * wcz;
    if (point) {
        out[0] = o.wx + x2; out[1] = ground + y2; out[2] = o.wz + z1;
    } else {
        const float L = sqrtf(x2 * x2 + y2 * y2 + z1 * z1);
        const float k = L > 1e-9f ? 1.0f / L : 0.0f;
        out[0] = x2 * k; out[1] = y2 * k; out[2] = z1 * k;
    }
}

/* The Dawn MLRS mouth belongs to the elevation hinge, not the hull's engine
   Fire_Coord. Measure its front plane along the authored rest bore, then use the
   same complete hinge/turret/hull/terrain transform as the preserved mesh. */
bool evhc_msam_launch(const EfxFire& fire, float out[3])
{
    if (g_raModule || !g_fx.enabled || strcmp(fire.type, "MSAM")) return false;
    for (size_t oi = 0; oi < g_objects.size(); oi++) {
        const SimObject& o = g_objects[oi];
        if (o.kind != K_UNIT || o.id != fire.id || strcmp(o.type, "MSAM") || o.limbo) continue;
        const int model = evhc_for(o);
        if (model < 0) return false;
        const EvhcModel& V = g_evhc[model];
        const EbldSet& S = V.m.set[EBS_INTACT];
        for (size_t pi = 0; pi < V.part.size(); pi++) {
            const EvhcPart& part = V.part[pi];
            if (part.kind != EVP_HINGE || part.driver != EVD_ELEVATION
                || part.piece < 0 || part.piece >= (int)S.piece.size()) continue;
            const EbldPiece& piece = S.piece[part.piece];
            const float rest = part.a[7] * (3.14159265f / 180.0f);
            const float axis[3] = { 0, sinf(rest), cosf(rest) };
            float front = -1e9f;
            for (int ti = piece.tri0; ti < piece.tri0 + piece.ntri; ti++)
                for (int c = 0; c < 3; c++) {
                    const EbldVert& v = S.tri[ti].v[c];
                    front = fmaxf(front, v.y * axis[1] + v.z * axis[2]);
                }
            float lo[3] = {1e9f,1e9f,1e9f}, hi[3] = {-1e9f,-1e9f,-1e9f};
            int count = 0;
            for (int ti = piece.tri0; ti < piece.tri0 + piece.ntri; ti++)
                for (int c = 0; c < 3; c++) {
                    const EbldVert& v = S.tri[ti].v[c];
                    if (v.y * axis[1] + v.z * axis[2] < front - 1.0f) continue;
                    const float p[3] = {v.x,v.y,v.z};
                    for (int k = 0; k < 3; k++) {lo[k]=fminf(lo[k],p[k]);hi[k]=fmaxf(hi[k],p[k]);}
                    count++;
                }
            if (!count) return false;
            const float mouth[3] = {(lo[0]+hi[0])*0.5f,(lo[1]+hi[1])*0.5f,(lo[2]+hi[2])*0.5f};
            const auto it = g_evhcUnit.find(smooth_key(o));
            const EvhcUnit* U = it != g_evhcUnit.end() && it->second.model == model ? &it->second : NULL;
            EvhcPose pose; evhc_pose_of(V,o,U,pose);
            std::vector<float> matrices; evhc_pose_all(V,pose,U,matrices);
            evhc_lamp_world(o,&matrices[pi*12],mouth,true,out);
            printf("MSAMLAUNCH|id=%d|bullet=%d|piece=%s|rest=%.2f|local=%.2f,%.2f,%.2f|world=%.4f,%.4f,%.4f\n",
                o.id,fire.bullet,piece.name,part.a[7],mouth[0],mouth[1],mouth[2],out[0],out[1],out[2]);
            return true;
        }
    }
    return false;
}

void (*g_evhcFirePrev)(const EfxFire& f) = NULL;

bool evhc_v2_rocket_line(const EvhcModel& V, int rp, float* n0, float* a0, float* len)
{
    const EbldSet& S = V.m.set[EBS_INTACT];
    if (rp < 0 || V.part[rp].piece < 0 || V.part[rp].piece >= (int)S.piece.size()) return false;
    const EbldPiece& Pc = S.piece[V.part[rp].piece];
    float zmin = 1e9f, zmax = -1e9f;
    for (int t = Pc.tri0; t < Pc.tri0 + Pc.ntri && t < (int)S.tri.size(); t++)
        for (int c = 0; c < 3; c++) {
            zmin = fminf(zmin, S.tri[t].v[c].z);
            zmax = fmaxf(zmax, S.tri[t].v[c].z);
        }
    if (zmax <= zmin) return false;
    const float band = 0.125f * (zmax - zmin);
    float f[3] = { 0, 0, 0 }, b[3] = { 0, 0, 0 };
    int nf = 0, nb = 0;
    for (int t = Pc.tri0; t < Pc.tri0 + Pc.ntri && t < (int)S.tri.size(); t++)
        for (int c = 0; c < 3; c++) {
            const EbldVert& v = S.tri[t].v[c];
            if (v.z >= zmax - band) { f[0] += v.x; f[1] += v.y; f[2] += v.z; nf++; }
            if (v.z <= zmin + band) { b[0] += v.x; b[1] += v.y; b[2] += v.z; nb++; }
        }
    if (!nf || !nb) return false;
    for (int k = 0; k < 3; k++) { f[k] /= (float)nf; b[k] /= (float)nb; a0[k] = f[k] - b[k]; }
    const float l = sqrtf(a0[0] * a0[0] + a0[1] * a0[1] + a0[2] * a0[2]);
    if (l < 1e-3f) return false;
    for (int k = 0; k < 3; k++) a0[k] /= l;
    float lo = 1e9f, hi = -1e9f;
    for (int t = Pc.tri0; t < Pc.tri0 + Pc.ntri && t < (int)S.tri.size(); t++)
        for (int c = 0; c < 3; c++) {
            const EbldVert& v = S.tri[t].v[c];
            const float u = (v.x - b[0]) * a0[0] + (v.y - b[1]) * a0[1] + (v.z - b[2]) * a0[2];
            lo = fminf(lo, u); hi = fmaxf(hi, u);
        }
    for (int k = 0; k < 3; k++) n0[k] = b[k] + a0[k] * hi;
    *len = hi - lo;
    return true;
}

int g_evhcV2Cards = 0, g_evhcV2StandDown = 0;

void evhc_v2_launch(const SimObject& o, int m, const EvhcUnit* U, int frame)
{
    const EvhcModel& V = g_evhc[m];
    const int rp = evhc_v2_rocket_part(V);
    if (rp < 0) return;
    /* the rocket's nose and line at rest */
    float nose[3], axis[3], rlen = 0.0f;
    if (!evhc_v2_rocket_line(V, rp, nose, axis, &rlen)) return;
    /* posed as the last tick left it, before this tick began to lower it: the section at
       the top of its lift when the raise was in time for the shot */
    EvhcPose P;
    evhc_pose_of(V, o, U, P);
    const float e = U ? U->erectP : 1.0f;
    P.erect = e * e * (3.0f - 2.0f * e);
    std::vector<float> mats;
    evhc_pose_all(V, P, U, mats);
    const float* M = &mats[rp * 12];
    EvhcLaunch L;
    memset(&L, 0, sizeof L);
    L.key = smooth_key(o);
    L.frame = frame;
    L.bullet = -1;
    for (size_t i = 0; i < g_evhcV2Fires.size(); i++)
        if (g_evhcV2Fires[i].first == L.key) L.bullet = g_evhcV2Fires[i].second;
    L.face = o.face;
    evhc_lamp_world(o, M, nose, true, L.tip);
    evhc_lamp_world(o, M, axis, false, L.dir);
    g_evhcLaunch.push_back(L);
    g_evhcLaunches[L.key]++;
    /* the rocket that flies, from the rail's nose along the rail's line */
    if (L.bullet >= 0) {
        for (size_t i = 0; i < g_evhcFlight.size(); )
            if (g_evhcFlight[i].bullet == L.bullet) g_evhcFlight.erase(g_evhcFlight.begin() + i);
            else i++;
        EvhcFlight F;
        memset(&F, 0, sizeof F);
        F.bullet = L.bullet; F.key = L.key; F.model = m; F.house = mesh_house(o);
        F.frame = frame; F.ended = -1; F.curTick = frame;
        for (int k = 0; k < 3; k++) {
            F.tip[k] = L.tip[k]; F.dir0[k] = L.dir[k]; F.n0[k] = nose[k]; F.a0[k] = axis[k];
        }
        F.len = rlen;
        F.pitchMax = -90.0f; F.pitchMin = 90.0f;
        g_evhcFlight.push_back(F);
    }
    printf("EVHC|launch|key=%d|type=%s|bullet=%d|tip=%.3f,%.3f,%.3f|dir=%.3f,%.3f,%.3f"
           "|ground=%.3f|frame=%d\n", L.key, o.type, L.bullet, L.tip[0], L.tip[1], L.tip[2],
           L.dir[0], L.dir[1], L.dir[2], terrain_y(o.wx, o.wz), frame);
}

/* The launch's flash and smoke, tick by tick, on the effects' own emitters: OpenCNC3D's
   cannon flash (Enhanced's CannonFlash) at the nose and the SAM site's launch smoke for
   the rocket's heading, the cartridge's Sam_N .. Sam_NW, each over its own burst. Enhanced
   effects only; the records go when their projectile has been eased onto its path. */
void evhc_v2_launch_step(int frame)
{
    if (!g_raModule) return;
    evhc_fire_hook();
    for (size_t i = 0; i < g_evhcLaunch.size(); ) {
        EvhcLaunch& L = g_evhcLaunch[i];
        const int k = frame - L.frame;
        if (k > EVHC_LAUNCH_EASE + 2 || k < 0) { g_evhcLaunch.erase(g_evhcLaunch.begin() + i); continue; }
        if (g_efxEnhOn) {
            const unsigned key = 0x56324C00u ^ (unsigned)L.key;
            const EfxSourceRec* flash = NULL;
            for (int j = 0; j < EFX_ENH_NEXTRA; j++)
                if (!strcmp(EFX_ENH_EXTRA[j].recipe, "MUZZLE_FLASH")) flash = &EFX_ENH_EXTRA[j].src;
            const int f8 = ((((L.face < 0 ? 0 : L.face) + 16) & 255) >> 5) & 7;
            const EfxSourceRec& smoke = EFX_SRC[1 + f8];
            const EfxSourceRec* src[2] = { flash, &smoke };
            for (int s = 0; s < 2; s++) {
                if (!src[s]) continue;
                const EfxSourceRec& r = *src[s];
                const int burst = r.burst > 0 ? r.burst : 5;
                if (k >= burst) continue;
                float count = r.ppt;
                for (int j = 0; j < k && r.burst > 0; j++) count *= r.mult;
                if ((int)count > 0)
                    efx_emit(r, L.tip[0], L.tip[1], L.tip[2], (int)count, key, L.frame, s, k);
            }
        }
        i++;
    }
    g_evhcV2Fires.clear();
    evhc_v2_flight_step(frame);
}

/* WHERE A V2'S PROJECTILE IS DRAWN in its first ticks: from the rocket's nose on the
   raised rail, eased onto the engine's own path (the offset from the nose to where the
   engine had it at first sight shrinks to nothing over EVHC_LAUNCH_EASE ticks). `c` is the
   card's centre in the world, changed in place; false for any other projectile. */
bool evhc_v2_bullet_from(int bullet, float* c)
{
    for (size_t i = 0; i < g_evhcLaunch.size(); i++) {
        EvhcLaunch& L = g_evhcLaunch[i];
        if (L.bullet != bullet || bullet < 0) continue;
        if (!L.seen) { L.seen = true; for (int k = 0; k < 3; k++) L.first[k] = c[k]; }
        float u = ((float)(g_engineFrame - L.frame) + g_tickAlpha) / (float)EVHC_LAUNCH_EASE;
        u = u < 0.0f ? 0.0f : u > 1.0f ? 1.0f : u;
        const float w = 1.0f - u * u * (3.0f - 2.0f * u);
        for (int k = 0; k < 3; k++) c[k] += (L.tip[k] - L.first[k]) * w;
        return true;
    }
    return false;
}

/* WHERE THE FLYING ROCKET IS, at `alpha` into the tick after the engine's last (carried
   on from the engine's last point at its last step, so it moves smoothly between the
   engine's points and stands on each as its tick comes): its nose and the way it points,
   world. Across the ground it follows the engine's projectile, eased off the rail's nose
   as the card is; in height it flies its own arc, from the rail's nose on the rail's
   slope (the launch section's 45 degrees) over a bulge of at most EVHC_V2_ARC cells down
   to the ground where the engine's fuse is set to go off, by how far across the ground it
   has come: pitched up as it leaves, levelling over the top, nosing down onto the target.
   The engine's own projectile flies level at its flight height and bursts within a step
   of that point, so the arc comes down a step short of it and the burst comes as it
   reaches the ground. A projectile whose fuse point the brain does not give flies at the
   engine's height. */
/* The flight's arc over a ground point: its height there and its slope, and the way
   across the ground it runs (from the rail's nose toward the fuse point). */
void evhc_v2_arc(const EvhcFlight& F, float hx, float hz, float* y, float* slope,
                        float* ux_, float* uz_)
{
    float ux = F.tx - F.tip[0], uz = F.tz - F.tip[2];
    float D = sqrtf(ux * ux + uz * uz);
    if (D < 1e-3f) { ux = F.dir0[0]; uz = F.dir0[2]; D = sqrtf(ux * ux + uz * uz); }
    if (D < 1e-3f) { ux = 0.0f; uz = -1.0f; D = 1.0f; }
    ux /= D; uz /= D;
    D = sqrtf((F.tx - F.tip[0]) * (F.tx - F.tip[0]) + (F.tz - F.tip[2]) * (F.tz - F.tip[2]))
        - F.step;
    if (D < 0.5f) D = 0.5f;
    float x = (hx - F.tip[0]) * ux + (hz - F.tip[2]) * uz;
    x = x < 0.0f ? 0.0f : x > D ? D : x;
    const float s = x / D;
    const float y0 = F.tip[1], y1 = terrain_y(F.tx, F.tz) + 0.02f;
    const float run = sqrtf(F.dir0[0] * F.dir0[0] + F.dir0[2] * F.dir0[2]);
    const float k0 = run > 1e-3f ? F.dir0[1] / run : 1.0f;
    float P = (k0 * D - (y1 - y0)) * 0.25f;
    P = P < 0.0f ? 0.0f : P > EVHC_V2_ARC ? EVHC_V2_ARC : P;
    *y = y0 + (y1 - y0) * s + 4.0f * P * s * (1.0f - s);
    *slope = ((y1 - y0) + 4.0f * P * (1.0f - 2.0f * s)) / D;
    *ux_ = ux; *uz_ = uz;
}

void evhc_v2_flight_pose(const EvhcFlight& F, float alpha, float* nose, float* dir)
{
    const float e[2] = { F.cur[0] + (F.cur[0] - F.prev[0]) * alpha,
                         F.cur[1] + (F.cur[1] - F.prev[1]) * alpha };
    float u = ((float)(F.curTick - F.frame) + alpha) / (float)EVHC_LAUNCH_EASE;
    u = u < 0.0f ? 0.0f : u > 1.0f ? 1.0f : u;
    const float w = 1.0f - u * u * (3.0f - 2.0f * u);
    const float hx = e[0] + (F.tip[0] - F.first[0]) * w;
    const float hz = e[1] + (F.tip[2] - F.first[2]) * w;
    float tan_[3];
    float y;
    if (F.target) {
        float slope, ux, uz;
        evhc_v2_arc(F, hx, hz, &y, &slope, &ux, &uz);
        tan_[0] = ux; tan_[1] = slope; tan_[2] = uz;
    } else {
        y = terrain_y(e[0], e[1]) + F.alt + 0.05f + (F.tip[1] - F.first[1]) * w;
        tan_[0] = F.cur[0] - F.prev[0]; tan_[1] = 0.0f; tan_[2] = F.cur[1] - F.prev[1];
        if (tan_[0] * tan_[0] + tan_[2] * tan_[2] < 1e-8f) { tan_[0] = F.dir0[0]; tan_[2] = F.dir0[2]; }
    }
    float tl = sqrtf(tan_[0] * tan_[0] + tan_[1] * tan_[1] + tan_[2] * tan_[2]);
    if (tl < 1e-6f) tl = 1.0f;
    for (int k = 0; k < 3; k++) dir[k] = F.dir0[k] * w + tan_[k] / tl * (1.0f - w);
    float dl = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    if (dl < 1e-6f) { dir[0] = F.dir0[0]; dir[1] = F.dir0[1]; dir[2] = F.dir0[2]; dl = 1.0f; }
    for (int k = 0; k < 3; k++) dir[k] /= dl;
    nose[0] = hx; nose[1] = y; nose[2] = hz;
}

/* The flights' tick: each projectile's point from the engine, and the record ended a tick
   after the engine's projectile has gone (it burst). The trail is the engine's own: the
   V2's projectile lays its smoke puffs as it flies, drawn as OpenCNC3D's SMOKEY, and each
   is laid on the flight's arc over its ground point (evhc_v2_trail_y) rather than at the
   engine's flight height. */
void evhc_v2_flight_step(int frame)
{
    for (size_t i = 0; i < g_evhcFlight.size(); ) {
        EvhcFlight& F = g_evhcFlight[i];
        const EfxBullet* b = NULL;
        for (size_t k = 0; k < g_efxBullets.size(); k++)
            if (g_efxBullets[k].id == F.bullet) b = &g_efxBullets[k];
        if (b && F.ended < 0) {
            const float alt = efx_bullet_lift(*b);
            if (!F.seen) {
                F.seen = true;
                F.first[0] = b->wx; F.first[2] = b->wz;
                F.first[1] = terrain_y(b->wx, b->wz) + alt + 0.05f;
                F.prev[0] = F.cur[0] = b->wx; F.prev[1] = F.cur[1] = b->wz;
            } else if (frame != F.curTick) {
                F.prev[0] = F.cur[0]; F.prev[1] = F.cur[1];
                F.cur[0] = b->wx; F.cur[1] = b->wz;
                const float dx = F.cur[0] - F.prev[0], dz = F.cur[1] - F.prev[1];
                F.step = fmaxf(F.step, sqrtf(dx * dx + dz * dz));
            }
            F.curTick = frame;
            F.alt = alt;
            if (!F.target && b->tx == b->tx && b->tz == b->tz) {
                F.target = true; F.tx = b->tx; F.tz = b->tz;
            }
        } else if ((F.seen || frame - F.frame > 4) && F.ended < 0) {
            F.ended = frame;
        }
        if (F.ended >= 0 && frame - F.ended > 60) { g_evhcFlight.erase(g_evhcFlight.begin() + i); continue; }
        i++;
    }
}

/* A trail puff's height when the projectile that laid it is a V2's rocket drawn on its arc:
   the arc's height over the puff's ground point. False for any other projectile. */
bool evhc_v2_trail_y(int bullet, float wx, float wz, float* y)
{
    if (!evhc_rule_now()) return false;
    for (size_t i = 0; i < g_evhcFlight.size(); i++) {
        const EvhcFlight& F = g_evhcFlight[i];
        if (F.bullet != bullet || !F.seen || F.ended >= 0 || !F.target) continue;
        float slope, ux, uz;
        evhc_v2_arc(F, wx, wz, y, &slope, &ux, &uz);
        return true;
    }
    return false;
}

/* Whether a projectile is drawn as its V2's rocket now (its card then stands down). */
bool evhc_v2_flight_has(int bullet)
{
    if (!evhc_rule_now() || bullet < 0) return false;
    for (size_t i = 0; i < g_evhcFlight.size(); i++) {
        const EvhcFlight& F = g_evhcFlight[i];
        if (F.bullet != bullet || !F.seen || F.ended >= 0) continue;
        if (F.model < 0 || F.model >= (int)g_evhc.size()) return false;
        return evhc_meshes_ok(g_evhc[F.model]);
    }
    return false;
}

/* Align the detached piece's authored axis and anchor to the live flight. */
bool evhc_rocket_matrix(const float* a, const float* d, const float* anchor, float* Mx)
{
    /* the rotation taking the rocket's rest frame (its line, up off it, the side) onto
       the flight's */
    float u0[3] = { -a[1] * a[0], 1.0f - a[1] * a[1], -a[1] * a[2] };
    float u1[3] = { -d[1] * d[0], 1.0f - d[1] * d[1], -d[1] * d[2] };
    float l0 = sqrtf(u0[0] * u0[0] + u0[1] * u0[1] + u0[2] * u0[2]);
    float l1 = sqrtf(u1[0] * u1[0] + u1[1] * u1[1] + u1[2] * u1[2]);
    if (l0 < 1e-4f || l1 < 1e-4f) return false;
    for (int k = 0; k < 3; k++) { u0[k] /= l0; u1[k] /= l1; }
    const float s0[3] = { u0[1] * a[2] - u0[2] * a[1], u0[2] * a[0] - u0[0] * a[2],
                          u0[0] * a[1] - u0[1] * a[0] };
    const float s1[3] = { u1[1] * d[2] - u1[2] * d[1], u1[2] * d[0] - u1[0] * d[2],
                          u1[0] * d[1] - u1[1] * d[0] };
    for (int row = 0; row < 3; row++) {
        for (int col = 0; col < 3; col++)
            Mx[row * 4 + col] = s1[row] * s0[col] + u1[row] * u0[col] + d[row] * a[col];
        Mx[row * 4 + 3] = -(Mx[row * 4] * anchor[0] + Mx[row * 4 + 1] * anchor[1]
                            + Mx[row * 4 + 2] * anchor[2]);
    }
    return true;
}

int g_evhcSSMLTick = -1;

/* the stretches of the model an unmoving launcher shows with `ammo` rounds left, as
   [first, last) triangles; how many there are, or 0 for the whole of it */
int evhc_ssml_still_parts(const EvhcModel& V, int ammo, size_t out[][2], int max)
{
    const size_t all = g_pack.mesh[V.m.mesh[EBM_INTACT]].tris.size();
    std::vector<std::pair<size_t, size_t> > gone;
    if (ammo < 0) return 0;
    for (size_t pi = 0; pi < V.part.size(); pi++) {
        const EvhcPart& part = V.part[pi];
        if (part.kind != EVP_HINGE || part.driver != EVD_SSML_ROUND || ammo > part.side) continue;
        const int* r = &V.m.rng[EBM_INTACT][part.piece * EBR];
        if (r[EBR_B] > r[EBR_A]) gone.push_back(std::make_pair((size_t)r[EBR_A], (size_t)r[EBR_B]));
    }
    if (gone.empty()) return 0;
    std::sort(gone.begin(), gone.end());
    int n = 0;
    size_t at = 0;
    for (size_t i = 0; i <= gone.size() && n < max; i++) {
        const size_t to = i < gone.size() ? gone[i].first : all;
        if (to > at) { out[n][0] = at; out[n][1] = to; n++; }
        if (i < gone.size()) at = gone[i].second;
    }
    return n;
}

const EvhcPart* evhc_ssml_part(const EvhcSsmlFlight& flight)
{
    if (!evhc_ssml_rule_now() || flight.model < 0 || flight.model >= (int)g_evhc.size())
        return NULL;
    const EvhcModel& model = g_evhc[flight.model];
    if (model.m.type != "MLRS" || !evhc_meshes_ok(model)
        || flight.part < 0 || flight.part >= (int)model.part.size()) return NULL;
    const EvhcPart& part = model.part[flight.part];
    return part.kind == EVP_HINGE && part.driver == EVD_SSML_ROUND ? &part : NULL;
}

void evhc_ssml_pose(const EvhcSsmlFlight& flight, float alpha, float* nose, float* axis)
{
    const float age = fmaxf(0.0f, (float)(flight.lastLive - flight.launchTick) - 1.0f + alpha);
    const float blend = fminf(1.0f, age / (float)SSML_RAIL_BLEND);
    float length2 = 0.0f;
    for (int k = 0; k < 3; k++) {
        nose[k] = flight.previous[k] + (flight.current[k] - flight.previous[k]) * alpha
                  + (flight.arc ? 0.0f : flight.offset[k] * (1.0f - blend));
        axis[k] = flight.launchDir[k] * (1.0f - blend) + flight.direction[k] * blend;
        length2 += axis[k] * axis[k];
    }
    const float length = sqrtf(length2);
    for (int k = 0; k < 3; k++)
        axis[k] = length > 1e-5f ? axis[k] / length : flight.direction[k];
}

void evhc_ssml_tail_fx(const EvhcSsmlFlight& flight, const EvhcPart& part, int id, int frame)
{
    if (!g_efxEnhOn) return;
    float nose[3], axis[3];
    evhc_ssml_pose(flight, 1.0f, nose, axis);
    const bool ignition = frame == flight.launchTick;
    const unsigned key = 0x53534d00u ^ (unsigned)id;
    EfxSourceRec smoke = EFX_SRC[5];
    smoke.sys = 6;  // Use the blended smoke pass and its soft sheet.
    smoke.spd = 0.0f; smoke.spdR = 0.0f;
    smoke.yacc = 0.16f;
    smoke.size = 20.0f; smoke.sizeR = 4.0f; smoke.grow = 1.4f;
    smoke.life = 22; smoke.lifeR = 5;
    smoke.r = 216; smoke.g = 213; smoke.b = 203; smoke.a = 210;
    float tail[3];
    for (int k = 0; k < 3; k++)
        tail[k] = ignition ? flight.launchNose[k] - flight.launchDir[k] * part.a[6] * MODEL_SCALE
                          : nose[k] - axis[k] * part.a[6] * MODEL_SCALE;
    efx_emit(smoke, tail[0], tail[1], tail[2], 1, key, frame, 0, 0,
             0, efx_sheet_slot("LZSMOKE", smoke.sys));
    if (!ignition) return;
    for (int i = 0; i < EFX_ENH_NEXTRA; i++) {
        if (strcmp(EFX_ENH_EXTRA[i].recipe, "MUZZLE_FLASH")) continue;
        EfxSourceRec flash = EFX_ENH_EXTRA[i].src;
        flash.name = "SSML_Exhaust";
        flash.size = 19.0f; flash.sizeR = 0.0f;
        flash.life = 5; flash.lifeR = 0;
        flash.r = 255; flash.g = 220; flash.b = 128;
        for (int k = 0; k < 3; k++) {
            const float rear = 0.025f + 0.041f * (float)k;
            efx_emit(flash, tail[0] - flight.launchDir[0] * rear,
                     tail[1] - flight.launchDir[1] * rear,
                     tail[2] - flight.launchDir[2] * rear, 1, key, frame, 1, k,
                     0, -1, false, true);
        }
        break;
    }
    printf("SSML|ignition|bullet=%d|tail=%.3f,%.3f,%.3f|frame=%d\n",
           id, tail[0], tail[1], tail[2], frame);
}

void evhc_ssml_step(int frame)
{
    if (g_raModule || !evhc_ssml_rule_now() || frame < g_evhcSSMLTick) g_evhcSSML.clear();
    g_evhcSSMLTick = frame;
    if (g_raModule || !evhc_ssml_rule_now()) return;
    for (const EfxFire& fire : g_efxFiresNow) {
        if (efx_att_objkind(fire.kind) != K_UNIT || strcmp(fire.type, "MLRS") || strcmp(fire.bname, "MISSILE")) continue;
        g_evhcSSML.erase(fire.bullet);     /* the engine can reuse a projectile slot */
        for (const SimObject& o : g_objects) {
            if (o.kind != K_UNIT || o.id != fire.id || strcmp(o.type, fire.type)
                || o.limbo || o.ammo < 0 || o.ammo > 1) continue;
            const bool still = evhc_ssml_stands_in();
            const int m = still ? evhc_model_of(o.type) : evhc_for(o);
            if (m < 0 || !evhc_meshes_ok(g_evhc[m])) break;
            const EvhcModel& V = g_evhc[m];
            for (size_t pi = 0; pi < V.part.size(); pi++) {
                const EvhcPart& part = V.part[pi];
                if (part.kind != EVP_HINGE || part.driver != EVD_SSML_ROUND || part.side != o.ammo)
                    continue;
                EvhcSsmlFlight f = {};
                f.model = m; f.part = (int)pi; f.house = mesh_house(o); f.type = fire.btype;
                f.launchTick = frame; f.lastLive = -1;
                EvhcPose pose;
                std::vector<float> mats;
                const float* M = NULL;             /* the model at rest */
                if (!still) {
                    const auto unit = g_evhcUnit.find(smooth_key(o));
                    const EvhcUnit* U = unit == g_evhcUnit.end() ? NULL : &unit->second;
                    evhc_pose_of(V, o, U, pose);
                    evhc_pose_all(V, pose, U, mats);
                    M = &mats[pi * 12];
                }
                float localNose[3];
                for (int k = 0; k < 3; k++) localNose[k] = part.a[k] + part.a[k + 3] * part.a[6];
                evhc_lamp_world(o, M, localNose, true, f.launchNose);
                evhc_lamp_world(o, M, part.a + 3, false, f.launchDir);
                std::copy(f.launchDir, f.launchDir + 3, f.direction);
                g_evhcSSML[fire.bullet] = f;
                printf("SSML|fire|id=%d|bullet=%d|rail=%d|ammo=%d|frame=%d\n",
                       o.id, fire.bullet, part.side, o.ammo, frame);
                break;
            }
            break;
        }
    }
    for (const EfxBullet& b : g_efxBullets) {
        const auto it = g_evhcSSML.find(b.id);
        if (it == g_evhcSSML.end() || b.type != it->second.type) continue;
        EvhcSsmlFlight& f = it->second;
        if (f.lastLive >= 0 && f.lastLive != frame - 1) continue;
        const EvhcPart* part = evhc_ssml_part(f);
        if (!part || b.invis) continue;
        float p[3] = {b.wx, 0.0f, b.wz};
        f.arc = b.arcTicks > 0 && std::isfinite(b.tx) && std::isfinite(b.tz);
        if (f.arc) {
            if (f.lastLive < 0) f.impactY = terrain_y(b.tx, b.tz);
            const float t = (float)b.arcStep / (float)b.arcTicks;
            // The engine supplies flight progress, height and the impact point.
            // Interpolate between the visible rail and impact, sampling the terrain
            // only at impact. The missile never follows the contours below it.
            p[0] = f.launchNose[0] + (b.tx - f.launchNose[0]) * t;
            p[1] = f.launchNose[1] + (f.impactY - f.launchNose[1]) * t + efx_bullet_lift(b);
            p[2] = f.launchNose[2] + (b.tz - f.launchNose[2]) * t;
        } else {
            p[1] = terrain_y(b.wx, b.wz) + efx_bullet_lift(b) + 0.065f;
        }
        if (f.lastLive < 0) {
            for (int k = 0; k < 3; k++) {
                f.offset[k] = f.launchNose[k] - p[k];
                f.previous[k] = p[k];
            }
        } else {
            const float delta[3] = {p[0] - f.current[0], p[1] - f.current[1], p[2] - f.current[2]};
            const float travel = sqrtf(delta[0] * delta[0] + delta[1] * delta[1] + delta[2] * delta[2]);
            for (int k = 0; k < 3; k++) {
                f.previous[k] = f.current[k];
                if (travel > 1e-5f) f.direction[k] = delta[k] / travel;
            }
        }
        std::copy(p, p + 3, f.current);
        f.lastLive = frame;
        evhc_ssml_tail_fx(f, *part, b.id, frame);
    }
    for (auto it = g_evhcSSML.begin(); it != g_evhcSSML.end(); ) {
        const EvhcSsmlFlight& f = it->second;
        if (f.lastLive == frame - 1)
            printf("SSML|end|bullet=%d|frame=%d\n", it->first, frame);
        if (frame - std::max(f.lastLive, f.launchTick) > 30) it = g_evhcSSML.erase(it);
        else ++it;
    }
}

void evhc_draw_ssml_flights(int pass)
{
    if (pass != MODE_OPAQUE || g_evhcSSML.empty() || !evhc_ssml_rule_now()) return;
    MeshArrayScope arrays(evhc_array_scope_enabled());
    for (const auto& entry : g_evhcSSML) {
        const EvhcSsmlFlight& f = entry.second;
        if (f.lastLive != g_evhcSSMLTick) continue;
        const EvhcPart* part = evhc_ssml_part(f);
        if (!part) continue;
        EvhcModel& V = g_evhc[f.model];
        if (!evhc_resident(V, false)) continue;
        const int* r = &V.m.rng[EBM_INTACT][part->piece * EBR];
        float nose[3], axis[3], anchor[3], M[12];
        evhc_ssml_pose(f, g_tickAlpha, nose, axis);
        if (efx_hidden(nose[0], nose[2])) continue;
        for (int k = 0; k < 3; k++) anchor[k] = part->a[k] + part->a[k + 3] * part->a[6];
        if (!evhc_rocket_matrix(part->a + 3, axis, anchor, M)) continue;
        const float lift = nose[1] - terrain_y(nose[0], nose[2]);
        draw_mesh(V.m.mesh[EBM_INTACT], nose[0], nose[2], -1, pass, 0, 0.0f, f.house,
                  1.0f, lift, false, WOBBLE_NONE, -1.0f, M, (size_t)r[EBR_A], (size_t)r[EBR_B]);
    }
}

/* THE FLYING ROCKET DRAWN: the model's own rocket piece, in its paint and at its size,
   its nose at the flight's point and its line along the flight's, kept upright about its
   line (no roll), in every pass the wrecks are drawn in. */
void evhc_draw_flights(int pass)
{
    if (g_evhcFlight.empty() || pass == MODE_SHADOW || !evhc_rule_now()) return;
    MeshArrayScope arrays(evhc_array_scope_enabled());
    for (size_t i = 0; i < g_evhcFlight.size(); i++) {
        EvhcFlight& F = g_evhcFlight[i];
        if (!F.seen || F.ended >= 0 || F.model < 0 || F.model >= (int)g_evhc.size()) continue;
        EvhcModel& V = g_evhc[F.model];
        if (!evhc_meshes_ok(V) || !evhc_resident(V, false)) continue;
        const int mi = V.m.mesh[EBM_INTACT];
        if (pass != MODE_OPAQUE && pass >= 0 && pass < 32
            && !(g_pack.mesh[mi].modeMask & (1u << pass)))
            continue;
        const int rp = evhc_v2_rocket_part(V);
        if (rp < 0) continue;
        const int* r = &V.m.rng[EBM_INTACT][V.part[rp].piece * EBR];
        if (r[EBR_B] <= r[EBR_A]) continue;
        float nose[3], d[3];
        evhc_v2_flight_pose(F, g_tickAlpha, nose, d);
        float Mx[12];
        if (!evhc_rocket_matrix(F.a0, d, F.n0, Mx)) continue;
        const float lift = nose[1] - terrain_y(nose[0], nose[2]);
        draw_mesh(mi, nose[0], nose[2], -1, pass, 0, 0.0f, F.house, 1.0f, lift, false,
                  WOBBLE_NONE, -1.0f, Mx, (size_t)r[EBR_A], (size_t)r[EBR_B]);
        if (pass == MODE_OPAQUE && !ebld_aux_pass()) {
            F.drawn = true;
            F.drawnN++;
            for (int k = 0; k < 3; k++) { F.nose[k] = nose[k]; F.dir[k] = d[k]; }
            const float pitch = asinf(d[1] < -1.0f ? -1.0f : d[1] > 1.0f ? 1.0f : d[1])
                                * (180.0f / 3.14159265f);
            F.pitchMax = fmaxf(F.pitchMax, pitch);
            F.pitchMin = fminf(F.pitchMin, pitch);
        }
    }
}

/* Whether a lamp's beam reaches into the view: its lens or the middle and end of its
   beam projected inside the picture, with a margin. */
bool evhc_lamp_in_view(const float* p, const float* d, float range)
{
    const int W = g_fbW > 0 ? g_fbW : 1280, H = g_fbH > 0 ? g_fbH : 720;
    for (int k = 0; k < 3; k++) {
        const float t = 0.5f * (float)k * range;
        float c = 0.0f, r = 0.0f;
        world_to_screen(p[0] + d[0] * t, p[1] + d[1] * t, p[2] + d[2] * t, W, H, &c, &r);
        if (c > -0.2f * W && c < 1.2f * W && r > -0.2f * H && r < 1.2f * H) return true;
    }
    return false;
}

/* THE GATHER, once a frame before the light pass: every lamp posed, ranked, faded, and
   the chosen ones handed to the light pass's spot slots. */
void evhc_gather_lamps(void)
{
    g_fxNSpot = 0;
    g_evhcLamp.clear();
    g_evhcLampLit = g_evhcLampShadowed = 0;
    const bool on = g_evhcLampsOn && g_fx.vlight_on && evhc_rule_now() && !g_evhc.empty();
    const float now = engine_time();
    if (g_evhcLampClock < 0.0f || now < g_evhcLampClock) g_evhcLampW.clear();
    const float dt = g_evhcLampW.empty() ? 0.0f : (now - g_evhcLampClock) / 15.0f;
    g_evhcLampClock = now;
    if (!on) { g_evhcLampW.clear(); return; }
    g_fxSpotSteps = g_fx.vlight_shadows ? 10.0f : 0.0f;
    const float camX = g_camX, camZ = g_camZ;
    std::vector<float> mats;
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        const int m = evhc_for(o);
        if (m < 0 || !visible(o) || o.limbo) continue;
        const EvhcModel& V = g_evhc[m];
        if (V.light.empty()) continue;
        /* out from half strength down, as the lab's damaged model */
        if (o.maxstr > 0 && 2 * o.str <= o.maxstr) continue;
        std::map<int, EvhcUnit>::iterator ui = g_evhcUnit.find(smooth_key(o));
        const EvhcUnit* U = (ui != g_evhcUnit.end() && ui->second.model == m) ? &ui->second : NULL;
        EvhcPose P;
        evhc_pose_of(V, o, U, P);
        evhc_pose_all(V, P, U, mats);
        /* a cloaking vehicle's lamps show what its body shows (cloak_light_share) */
        float cw[3];
        const bool cloaking = cloak_light_share(o, cw);
        for (size_t li = 0; li < V.light.size() && li < 64; li++) {
            const EvhcLight& L = V.light[li];
            const int pi = (L.piece >= 0 && L.piece < (int)V.partOf.size()) ? V.partOf[L.piece] : -1;
            const float* M = evhc_piece_pose(V, mats, L.piece);
            EvhcLamp E;
            E.key = (long long)smooth_key(o) * 64 + (long long)li;
            E.model = m; E.light = (int)li;
            E.obj = (int)i;
            E.cw[0] = cw[0]; E.cw[1] = cw[1]; E.cw[2] = cw[2];
            E.cloaking = cloaking;
            evhc_lamp_world(o, M, L.pos, true, E.p);
            evhc_lamp_world(o, M, L.dir, false, E.d);
            evhc_lamp_world(o, M, L.lensN, false, E.n);
            const bool head = L.kind == EVL_HEAD;
            const float dial = head ? g_fx.vlight_head : g_fx.vlight_tail;
            const float s = L.intensity * dial;
            for (int c = 0; c < 3; c++) E.col[c] = L.col[c] * s * EVHC_LAMP_GAIN * cw[c];
            const float cs = g_fx.vlight_cone > 0.0f ? g_fx.vlight_cone : 1.0f;
            float ao = L.cone[1] * cs, ai = L.cone[0] * cs;
            if (ao > 89.0f) ao = 89.0f;
            if (ai > ao) ai = ao;
            E.cosO = cosf(ao * (3.14159265f / 180.0f));
            E.cosI = cosf(ai * (3.14159265f / 180.0f));
            if (E.cosI - E.cosO < 1e-4f) E.cosI = E.cosO + 1e-4f;
            E.range = L.range * (g_fx.vlight_range > 0.0f ? g_fx.vlight_range : 1.0f);
            E.shadows = head && (L.flags & EVLF_SHADOWS) != 0;
            E.lensR = L.lensR;
            E.opacity = fminf(1.0f, 0.55f + 0.45f * sqrtf(L.intensity));
            E.view = evhc_lamp_in_view(E.p, E.d, E.range);
            const float dx = E.p[0] - camX, dz = E.p[2] - camZ;
            /* a cloaking vehicle's faint lamps give their slots up to brighter ones */
            E.score = s * E.range / (1.0f + sqrtf(dx * dx + dz * dz))
                    * fmaxf(cw[0], fmaxf(cw[1], cw[2]));
            g_evhcLamp.push_back(E);
        }
    }
    /* THE RANK: the lamps in view, best first (ties to the lower key, so every run picks
       the same) */
    std::vector<size_t> rank;
    for (size_t k = 0; k < g_evhcLamp.size(); k++)
        if (g_evhcLamp[k].view && g_evhcLamp[k].score > 0.0f) rank.push_back(k);
    struct ByScore {
        static bool less(const EvhcLamp& a, const EvhcLamp& b)
        { return a.score > b.score || (a.score == b.score && a.key < b.key); }
    };
    for (size_t a = 1; a < rank.size(); a++)
        for (size_t b = a; b > 0 && ByScore::less(g_evhcLamp[rank[b]], g_evhcLamp[rank[b - 1]]); b--) {
            const size_t t = rank[b]; rank[b] = rank[b - 1]; rank[b - 1] = t;
        }
    const size_t want = (size_t)(FX_MAX_SPOTS - EVHC_LAMP_SPARE);
    std::map<long long, float> next;
    const float step = dt / EVHC_LAMP_FADE;
    for (size_t k = 0; k < g_evhcLamp.size(); k++) {
        const EvhcLamp& E = g_evhcLamp[k];
        bool chosen = false;
        for (size_t r = 0; r < rank.size() && r < want; r++) if (rank[r] == k) { chosen = true; break; }
        if (!E.view) continue;
        std::map<long long, float>::const_iterator wi = g_evhcLampW.find(E.key);
        /* a lamp coming into view takes its rank's weight at once (its beam comes in from
           past the picture's edge); one already in view fades toward it. Kept at 0 while
           in view, so a lamp that later wins a slot fades in rather than popping. */
        float w = chosen ? 1.0f : 0.0f;
        if (wi != g_evhcLampW.end())
            w = chosen ? fminf(1.0f, wi->second + step) : fmaxf(0.0f, wi->second - step);
        next[E.key] = w;
    }
    g_evhcLampW.swap(next);
    /* THE SLOTS: every lamp with any weight, the strongest first */
    std::vector<std::pair<float, size_t> > lit;
    for (size_t k = 0; k < g_evhcLamp.size(); k++) {
        std::map<long long, float>::const_iterator wi = g_evhcLampW.find(g_evhcLamp[k].key);
        if (wi != g_evhcLampW.end() && wi->second > 0.0f)
            lit.push_back(std::make_pair(-wi->second * g_evhcLamp[k].score, k));
    }
    std::sort(lit.begin(), lit.end());
    for (size_t r = 0; r < lit.size() && g_fxNSpot < FX_MAX_SPOTS; r++) {
        const EvhcLamp& E = g_evhcLamp[lit[r].second];
        const float w = g_evhcLampW[E.key];
        FxSpot& S = g_fxSpot[g_fxNSpot++];
        S.x = E.p[0]; S.y = E.p[1]; S.z = E.p[2]; S.range = E.range;
        S.dx = E.d[0]; S.dy = E.d[1]; S.dz = E.d[2];
        S.cosOuter = E.cosO; S.cosInner = E.cosI;
        S.r = E.col[0] * w; S.g = E.col[1] * w; S.b = E.col[2] * w;
        S.shadows = E.shadows ? 1 : 0;
        g_evhcLampLit++;
        if (E.shadows) g_evhcLampShadowed++;
    }
}

GLuint g_evhcGlowTex = 0;

GLuint evhc_glow_tex(void)
{
    if (g_evhcGlowTex) return g_evhcGlowTex;
    const int n = 64;
    std::vector<unsigned char> d((size_t)n * n * 4);
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            const float r = sqrtf((x + 0.5f - n / 2) * (x + 0.5f - n / 2)
                                  + (y + 0.5f - n / 2) * (y + 0.5f - n / 2)) / (n / 2);
            const float f = r < 1.0f ? 1.0f - r : 0.0f;
            float v = (r < 0.45f ? 0.55f : 0.0f) + f * f * 0.9f;
            if (v > 1.0f) v = 1.0f;
            unsigned char* p = &d[((size_t)y * n + x) * 4];
            p[0] = p[1] = p[2] = (unsigned char)(255.0f * v + 0.5f);
            p[3] = 255;
        }
    GLint bound = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    glGenTextures(1, &g_evhcGlowTex);
    glBindTexture(GL_TEXTURE_2D, g_evhcGlowTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, n, n, 0, GL_RGBA, GL_UNSIGNED_BYTE, &d[0]);
    glBindTexture(GL_TEXTURE_2D, (GLuint)bound);
    return g_evhcGlowTex;
}

void evhc_draw_lamp_glows(void)
{
    g_evhcLampGlows = 0;
    if (g_evhcLamp.empty() || ebld_aux_pass() || g_fx.vlight_glow <= 0.0f) return;
    GLint depthFunc = GL_LEQUAL, bsrc = GL_SRC_ALPHA, bdst = GL_ONE_MINUS_SRC_ALPHA;
    GLboolean depthMask = GL_FALSE;
    glGetIntegerv(GL_DEPTH_FUNC, &depthFunc);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
    glGetIntegerv(GL_BLEND_SRC, &bsrc);
    glGetIntegerv(GL_BLEND_DST, &bdst);
    const GLboolean blendWas = glIsEnabled(GL_BLEND), cullWas = glIsEnabled(GL_CULL_FACE);
    const GLboolean alphaWas = glIsEnabled(GL_ALPHA_TEST), texWas = glIsEnabled(GL_TEXTURE_2D);
    GLint bound = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, evhc_glow_tex());
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glDepthMask(GL_FALSE);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_CULL_FACE);
    glDisable(GL_ALPHA_TEST);
    glBegin(GL_QUADS);
    for (size_t k = 0; k < g_evhcLamp.size(); k++) {
        const EvhcLamp& E = g_evhcLamp[k];
        if (!E.view) continue;
        const EvhcLight& L = g_evhc[E.model].light[E.light];
        const float* n = E.n;
        /* two directions across the lens */
        float a[3] = { 0.0f, 1.0f, 0.0f };
        if (fabsf(n[1]) > 0.9f) { a[0] = 1.0f; a[1] = 0.0f; }
        float u[3] = { a[1] * n[2] - a[2] * n[1], a[2] * n[0] - a[0] * n[2], a[0] * n[1] - a[1] * n[0] };
        float ul = sqrtf(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
        if (ul < 1e-6f) continue;
        for (int c = 0; c < 3; c++) u[c] /= ul;
        const float v[3] = { n[1] * u[2] - n[2] * u[1], n[2] * u[0] - n[0] * u[2], n[0] * u[1] - n[1] * u[0] };
        const float h = (E.lensR > 0.006f ? E.lensR : 0.006f) * 1.8f * EVHC_GLOW_SIZE;
        float c0[3];
        for (int c = 0; c < 3; c++) c0[c] = E.p[c] + n[c] * 0.0015f;
        const float g = g_fx.vlight_glow;
        glColor4f(fminf(1.0f, L.col[0] * g) * E.cw[0], fminf(1.0f, L.col[1] * g) * E.cw[1],
                  fminf(1.0f, L.col[2] * g) * E.cw[2], E.opacity);
        glTexCoord2f(0.0f, 0.0f);
        glVertex3f(c0[0] - u[0] * h - v[0] * h, c0[1] - u[1] * h - v[1] * h, c0[2] - u[2] * h - v[2] * h);
        glTexCoord2f(1.0f, 0.0f);
        glVertex3f(c0[0] + u[0] * h - v[0] * h, c0[1] + u[1] * h - v[1] * h, c0[2] + u[2] * h - v[2] * h);
        glTexCoord2f(1.0f, 1.0f);
        glVertex3f(c0[0] + u[0] * h + v[0] * h, c0[1] + u[1] * h + v[1] * h, c0[2] + u[2] * h + v[2] * h);
        glTexCoord2f(0.0f, 1.0f);
        glVertex3f(c0[0] - u[0] * h + v[0] * h, c0[1] - u[1] * h + v[1] * h, c0[2] - u[2] * h + v[2] * h);
        g_evhcLampGlows++;
    }
    glEnd();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glBindTexture(GL_TEXTURE_2D, (GLuint)bound);
    if (!texWas) glDisable(GL_TEXTURE_2D);
    if (alphaWas) glEnable(GL_ALPHA_TEST);
    if (cullWas) glEnable(GL_CULL_FACE);
    if (!blendWas) glDisable(GL_BLEND);
    glBlendFunc((GLenum)bsrc, (GLenum)bdst);
    glDepthMask(depthMask);
    glDepthFunc((GLenum)depthFunc);
}

/* A LIT LENS'S GLOW IS LIGHT, NOT PAINT. The glow above is added to the colour picture
   before the light pass, which relights every vehicle pixel from what the normal target
   says it is; on a lens whose specular map makes it a mirror (Red Alert's Ranger among
   them) the material model took most of its diffuse away, glow and all, and a lit
   headlight came out as a dark disc in a ring. So the core of each glowing disc (the 0.45 of its
   radius the glow paints solid) is written into the normal target as self-lit, the class
   a remastered model gives its own lit lenses, which the light pass leaves as it is.
   Called at the end of the vehicles' normal pass, with its matrices and depth test, and no
   program.
   ON A CLOAKING VEHICLE the glow is as faint as the body (cloak_light_share), and the mark
   goes down through the body's own screen door (CloakScreen), so the pixels where the
   ground shows through the vehicle stay ground for the light pass. Once the glow is under
   half its strength (the player's own cloaked tank wears about a fifteenth of it) the lens
   is left to be lit as the rest of the darkened body is, and not marked at all. */
void evhc_mark_lit_lenses(void)
{
    if (g_evhcLamp.empty() || g_fx.vlight_glow <= 0.0f) return;
    const float cls = fx_vehicle_active(&g_fx) ? 0.22f : EBLD_SELFLIT_CLASS;
    const GLboolean texWas = glIsEnabled(GL_TEXTURE_2D), cullWas = glIsEnabled(GL_CULL_FACE);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_CULL_FACE);
    for (size_t k = 0; k < g_evhcLamp.size(); k++) {
        const EvhcLamp& E = g_evhcLamp[k];
        if (!E.view || E.opacity < 0.5f) continue;
        if (E.cloaking && (E.cw[0] + E.cw[1] + E.cw[2]) < 1.5f) continue;
        if (E.obj < 0 || E.obj >= (int)g_objects.size()) continue;
        const float* n = E.n;
        float a[3] = { 0.0f, 1.0f, 0.0f };
        if (fabsf(n[1]) > 0.9f) { a[0] = 1.0f; a[1] = 0.0f; }
        float u[3] = { a[1] * n[2] - a[2] * n[1], a[2] * n[0] - a[0] * n[2], a[0] * n[1] - a[1] * n[0] };
        const float ul = sqrtf(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
        if (ul < 1e-6f) continue;
        for (int c = 0; c < 3; c++) u[c] /= ul;
        const float v[3] = { n[1] * u[2] - n[2] * u[1], n[2] * u[0] - n[0] * u[2], n[0] * u[1] - n[1] * u[0] };
        const float r = (E.lensR > 0.006f ? E.lensR : 0.006f) * 1.8f * EVHC_GLOW_SIZE * 0.45f;
        float c0[3];
        for (int c = 0; c < 3; c++) c0[c] = E.p[c] + n[c] * 0.0015f;
        /* the door, for a cloaking vehicle under the light pass (nothing otherwise); its
           stand-in program draws the vertex colour alone, at the scale of one */
        const CloakScreen door(g_objects[E.obj], MODE_OPAQUE);
        cloak_door_textured(false);
        cloak_door_scale(1.0f);
        glColor4f(n[0] * 0.5f + 0.5f, n[1] * 0.5f + 0.5f, n[2] * 0.5f + 0.5f, cls);
        glBegin(GL_TRIANGLE_FAN);
        glVertex3f(c0[0], c0[1], c0[2]);
        for (int i = 0; i <= 16; i++) {
            const float t = (float)i * (6.2831853f / 16.0f), cs = cosf(t) * r, sn = sinf(t) * r;
            glVertex3f(c0[0] + u[0] * cs + v[0] * sn, c0[1] + u[1] * cs + v[1] * sn,
                       c0[2] + u[2] * cs + v[2] * sn);
        }
        glEnd();
    }
    if (texWas) glEnable(GL_TEXTURE_2D);
    if (cullWas) glEnable(GL_CULL_FACE);
}

/* evhclamps: the lamps of the last frame: EVHCLAMP the switch and the counts, EVHCLAMPL
   each lamp (its world position, beam, slot weight, whether it is in view). */
void evhc_lamp_dump(void)
{
    printf("EVHCLAMP|on=%d|lamps=%d|lit=%d|shadowed=%d|glows=%d|slots=%d\n",
           (g_evhcLampsOn && g_fx.vlight_on && evhc_rule_now()) ? 1 : 0, (int)g_evhcLamp.size(),
           g_evhcLampLit, g_evhcLampShadowed, g_evhcLampGlows, FX_MAX_SPOTS);
    for (size_t k = 0; k < g_evhcLamp.size(); k++) {
        const EvhcLamp& E = g_evhcLamp[k];
        const EvhcLight& L = g_evhc[E.model].light[E.light];
        std::map<long long, float>::const_iterator wi = g_evhcLampW.find(E.key);
        printf("EVHCLAMPL|%s|key=%lld|name=%s|kind=%d|at=%.3f,%.3f,%.3f|dir=%.3f,%.3f,%.3f"
               "|ground=%.3f|w=%.3f|view=%d|shadows=%d\n", g_evhc[E.model].m.type.c_str(),
               E.key / 64, L.name, L.kind, E.p[0], E.p[1], E.p[2], E.d[0], E.d[1], E.d[2],
               terrain_y(E.p[0], E.p[2]), wi != g_evhcLampW.end() ? wi->second : 0.0f,
               E.view ? 1 : 0, E.shadows ? 1 : 0);
    }
    fflush(stdout);
}

/* Mission boundary and shutdown. */
void evhc_reset(void)
{
    g_evhcSSML.clear();
    g_evhcSSMLTick = -1;
    g_actorDepthSources.clear();
    g_evhcUnit.clear();
    for(const auto& e:g_evhcWreck)vehicle_budget_end(e.second.physicsTicket);
    g_evhcWreck.clear();
    g_evhcLastTick = -1;
    g_evhcWreckSerial = 0;
    g_evhcLamp.clear();
    g_evhcLampW.clear();
    g_evhcLampClock = -1.0f;
}

/* ================================================================================
 * THE DUMP. evhcdump: the models, every unit this system holds and what the colour
 * picture last drew of it. The event lines (fire, death, impact, sink, gone) print as
 * they happen.
 * ============================================================================== */
/* Corners of the standing model whose normal is not their face's own: the smooth
   normals the file carries, counted for the dump (0 for a version 1 file). */
int evhc_smooth_corners(const EvhcModel& V)
{
    const EbldSet& S = V.m.set[EBS_INTACT];
    int n = 0;
    for (size_t t = 0; t < S.tri.size(); t++) {
        const EbldTri& T = S.tri[t];
        const float e1[3] = { T.v[1].x - T.v[0].x, T.v[1].y - T.v[0].y, T.v[1].z - T.v[0].z };
        const float e2[3] = { T.v[2].x - T.v[0].x, T.v[2].y - T.v[0].y, T.v[2].z - T.v[0].z };
        float f[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2],
                       e1[0] * e2[1] - e1[1] * e2[0] };
        const float L = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
        if (!(L > 1e-12f)) continue;
        for (int k = 0; k < 3; k++) {
            const float d = (T.v[k].nx * f[0] + T.v[k].ny * f[1] + T.v[k].nz * f[2]) / L;
            if (d < 0.9995f) n++;              /* more than about 1.8 degrees off its face */
        }
    }
    return n;
}

void evhc_dump(void)
{
    int attached = 0;
    for (size_t i = 0; i < g_evhc.size(); i++) if (g_evhc[i].m.attached) attached++;
    printf("EVHC|loaded=%d|attached=%d|on=%d|enhanced=%d\n", (int)g_evhc.size(), attached,
           evhc_rule_now() ? 1 : 0, g_fx.enabled ? 1 : 0);
    /* what the last frame drew into the normal target: units and aircraft (riders among
       them), vehicles in a rig, wrecks */
    printf("EVHCNRM|on=%d|objects=%ld|rigs=%ld|wrecks=%ld\n",
           (g_evhcNrmOn && evhc_rule_now()) ? 1 : 0, g_evhcNrmObjs, g_evhcNrmRigs,
           g_evhcNrmWrecks);
    /* which types carry a specular map, and what the last frame drew into its target */
    {
        std::string types;
        for (size_t i = 0; i < g_evhc.size(); i++)
            if (g_evhc[i].m.hasSpec) types += (types.empty() ? "" : ",") + g_evhc[i].m.type;
        int bt = 0;
        for (size_t i = 0; i < g_ebld.size(); i++) if (g_ebld[i].hasSpec) bt++;
        printf("EVHCSPEC|on=%d|panel=%d|types=%s|objects=%ld|rigs=%ld|frames=%d|buildingtypes=%d|buildings=%ld\n",
               g_evhcSpecOn ? 1 : 0, g_fx.vspec_on, types.empty() ? "-" : types.c_str(),
               g_evhcSpecObjs, g_evhcSpecRigs, g_evhcSpecFrames, bt, g_ebldSpecObjs);
    }
    static const char* const CLS[7] = { "tracked", "wheeled", "half-track", "helicopter",
                                        "fixed-wing", "hovercraft", "boat" };
    for (size_t i = 0; i < g_evhc.size(); i++) {
        EvhcModel& V = g_evhc[i];
        const EbldModel& M = V.m;
        int nk[EVP_N];
        for (int k = 0; k < EVP_N; k++) nk[k] = 0;
        for (size_t k = 0; k < V.part.size(); k++) nk[V.part[k].kind]++;
        /* where the remaster lies against the cartridge model it stands in for, pack units:
           x west to east, z north to south, and the highest y */
        float b[2][5];
        for (int w = 0; w < 2; w++) { b[w][0] = b[w][2] = b[w][4] = -1e9f; b[w][1] = b[w][3] = 1e9f; }
        if (M.attached) {
            const EbldSet& S = M.set[EBS_INTACT];
            for (size_t t = 0; t < S.tri.size(); t++)
                for (int q = 0; q < 3; q++) {
                    const EbldVert& v = S.tri[t].v[q];
                    if (v.x < b[0][1]) b[0][1] = v.x;
                    if (v.x > b[0][0]) b[0][0] = v.x;
                    if (v.z < b[0][3]) b[0][3] = v.z;
                    if (v.z > b[0][2]) b[0][2] = v.z;
                    if (v.y > b[0][4]) b[0][4] = v.y;
                }
            std::map<std::string, PackType>::const_iterator ct = g_pack.type.find(M.type);
            if (ct != g_pack.type.end() && ct->second.mesh >= 0
                && ct->second.mesh < (int)g_pack.mesh.size()) {
                const PackMesh& cm = g_pack.mesh[ct->second.mesh];
                for (size_t t = 0; t < cm.tris.size(); t++) {
                    if (cm.tris[t].mode == MODE_SHADOW) continue;
                    for (int q = 0; q < 3; q++) {
                        const PackVert& v = cm.tris[t].v[q];
                        if (v.x < b[1][1]) b[1][1] = v.x;
                        if (v.x > b[1][0]) b[1][0] = v.x;
                        if (v.z < b[1][3]) b[1][3] = v.z;
                        if (v.z > b[1][2]) b[1][2] = v.z;
                        if (v.y > b[1][4]) b[1][4] = v.y;
                    }
                }
            }
        }
        printf("EVHCART|%s|class=%s|pieces=%d|wreck=%d|turret=%d|belt=%d|wflip=%d|wheel=%d"
               "|rotor=%d|spin=%d|hinge=%d|clip=%d|deploy=%d|recoil=%d|tex=%d|drawn=%ld"
               "|x=%.0f,%.0f|z=%.0f,%.0f|top=%.0f|cartx=%.0f,%.0f|cartz=%.0f,%.0f|carttop=%.0f"
               "|rig=%d|rigdrawn=%ld|fmt=%d|smooth=%d|lights=%d|riglift=%.1f"
               "|hoop=%d|righoop=%.3f|rigtank=%.1f|hoopmid=%ld|hoopfull=%ld|hoopbad=%ld\n",
               M.type.c_str(), CLS[V.cls >= 0 && V.cls < 7 ? V.cls : 0],
               (int)M.set[EBS_INTACT].piece.size(), (int)M.set[EBS_DESTROYED].piece.size(),
               nk[EVP_TURRET], nk[EVP_BELT], nk[EVP_WFLIP], nk[EVP_WHEEL], nk[EVP_ROTOR],
               nk[EVP_SPIN], nk[EVP_HINGE], nk[EVP_CLIP], nk[EVP_DEPLOY], nk[EVP_RECOIL],
               (int)M.tex.size(), V.drawn, b[0][1], b[0][0], b[0][3], b[0][2], b[0][4],
               b[1][1], b[1][0], b[1][3], b[1][2], b[1][4], V.rigOk ? 1 : 0, V.rigDrawn,
               V.fileVer, evhc_smooth_corners(V), (int)V.light.size(), V.rigLift,
               V.hoopPart >= 0 ? 1 : 0, V.rigHoop, V.rigTank, V.rigHoopMid, V.rigHoopFull,
               V.rigHoopBad);
        V.drawn = 0;
        V.rigDrawn = 0;
        V.rigLift = -1.0f;
        V.rigHoop = V.rigTank = -1.0f;
        V.rigHoopMid = V.rigHoopFull = V.rigHoopBad = 0;
    }
    if (!g_raModule) {
        for (const SimObject& o : g_objects) {
            if (strcmp(o.type, "MLRS") || o.limbo) continue;
            printf("SSML|rails|id=%d|ammo=%d|frame=%d\n", o.id, o.ammo, g_engineFrame);
        }
        for (const auto& entry : g_evhcSSML) {
            const EvhcSsmlFlight& f = entry.second;
            if (!f.arc || f.lastLive != g_engineFrame) continue;
            printf("SSML|pose|bullet=%d|xyz=%.4f,%.4f,%.4f|frame=%d\n",
                   entry.first, f.current[0], f.current[1], f.current[2], g_engineFrame);
        }
    }
    for (std::map<int, EvhcUnit>::iterator it = g_evhcUnit.begin(); it != g_evhcUnit.end(); ++it) {
        EvhcUnit& U = it->second;
        printf("EVHCOBJ|%s|key=%d|id=%d|drawn=%d|tur=%d|trav=%.4f,%.4f|frame=%d,%d|turn=%.3f"
               "|rotor=%.4f|disc=%.2f|duct=%.1f|elev=%.1f|door=%.2f|shots=%d|kick=%.3f|clip=%.1f"
               "|wob=%.4f,%.4f\n",
               U.type, it->first, U.id, U.drawnNow ? 1 : 0, U.dTur, U.dTrav[1], U.dTrav[0],
               U.dFrame[1], U.dFrame[0], U.dTurn, U.dRotor, U.dDisc, U.dDuct, U.dElev,
               U.dDoor, U.shots, U.dKick, U.dClip, U.dWob[0], U.dWob[1]);
        if (!g_raModule && !strcmp(U.type, "HARV"))
            printf("EVHCSUSP|HARV|on=%d|heave=%.6f|pitch=%.6f|roll=%.6f|speed=%.5f\n",
                   g_evhcHarvSuspOn ? 1 : 0, U.dSuspension[0], U.dSuspension[1],
                   U.dSuspension[2], U.suspension.speed);
        /* A SUBMARINE'S DIVE: the engine's cloak state and stage it was last drawn at, and
           how far under the sea that put it */
        if (U.model >= 0 && U.model < (int)g_evhc.size()
            && g_evhc[U.model].m.param.size() >= (size_t)EVQ_N_DIVE)
            printf("EVHCDIVE|%s|key=%d|id=%d|drawn=%d|cloak=%d|cstage=%d|dive=%.4f|ghosts=%ld\n",
                   U.type, it->first, U.id, U.drawnNow ? 1 : 0, U.dCloak, U.dCstage, U.dDive,
                   g_evhcGhosts);
        /* THE HARVESTER'S CLAWS: whether it was harvesting on the last tick, the phase then
           (0 lowered .. 1 raised) and the lift and lower jaw it gives, degrees; the same as
           last drawn; how far each lift ram's rod eye stood from the boom's pin it rides,
           pack units, at the drawn pose (the rams follow the booms, so it stays near 0);
           and the first hub cap's roll, radians, from its side's travel */
        if (U.model >= 0 && U.model < (int)g_evhc.size() && g_evhc[U.model].liftPart >= 0) {
            const EvhcModel& V = g_evhc[U.model];
            const EvhcPart& lp = V.part[V.liftPart];
            const EvhcPart* jp = NULL;
            for (size_t k = 0; k < V.part.size(); k++)
                if (V.part[k].kind == EVP_HINGE && V.part[k].driver == EVD_HARV_JAW)
                    jp = &V.part[k];
            EvhcPose P;
            memset(&P, 0, sizeof P);
            P.clipT = -1.0f;
            P.cartMi = -1;
            P.claw = U.dClaw;
            std::vector<float> mats;
            evhc_pose_all(V, P, NULL, mats);
            float gap = 0.0f;
            int rams = 0;
            for (size_t k = 0; k < V.part.size(); k++) {
                const EvhcPart& rp = V.part[k];
                if (rp.kind != EVP_HINGE || rp.driver != EVD_HARV_ROD) continue;
                float a[3], b[3];
                ev_apply(&mats[k * 12], rp.a + 8, a);
                ev_apply(&mats[V.liftPart * 12], rp.a + 8, b);
                const float d = sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1])
                                      + (a[2] - b[2]) * (a[2] - b[2]));
                if (d > gap) gap = d;
                rams++;
            }
            float roll = 0.0f;
            for (size_t k = 0; k < V.part.size(); k++)
                if (V.part[k].kind == EVP_WHEEL) {
                    const float r = V.part[k].a[6] > 1.0f ? V.part[k].a[6] * MODEL_SCALE : 0.05f;
                    roll = U.dTrav[V.part[k].side == 0 ? 0 : 1] / r;
                    break;
                }
            printf("EVHCHARV|%s|key=%d|id=%d|on=%d|harvesting=%d|claw=%.3f|lift=%.1f|jaw=%.1f"
                   "|drawnclaw=%.3f|drawnlift=%.1f|drawnjaw=%.1f|rams=%d|ramgap=%.3f|roll=%.3f\n",
                   U.type, it->first, U.id, g_evhcHarvLiftOn ? 1 : 0, U.clawHarv ? 1 : 0, U.claw,
                   evhc_claw_lift(lp, U.claw), jp ? evhc_claw_jaw(*jp, U.claw) : -1.0f, U.dClaw,
                   evhc_claw_lift(lp, U.dClaw), jp ? evhc_claw_jaw(*jp, U.dClaw) : -1.0f, rams,
                   gap, roll);
        }
        /* Red Alert's Ore Truck: what the engine said (doing 1 lifting, 2 dumping, the 1996
           frame) and where the scoop and the body stand; how full its bed is drawn and the
           fill its pips ask for */
        bool ore = false, v2 = false, lst = false;
        if (g_raModule && U.model >= 0 && U.model < (int)g_evhc.size())
            for (size_t k = 0; k < g_evhc[U.model].part.size(); k++) {
                const EvhcPart& p = g_evhc[U.model].part[k];
                if (p.kind != EVP_HINGE) continue;
                if (p.driver >= EVD_ORE_SCOOP && p.driver <= EVD_ORE_LOAD) ore = true;
                if (p.driver >= EVD_V2_ERECTOR && p.driver <= EVD_V2_ROD) v2 = true;
                if (p.driver == EVD_RA_RAMP) lst = true;
            }
        if (ore)
            printf("EVHCORE|%s|key=%d|doing=%d|frame=%d|scoop=%.3f|lift=%.3f|tip=%.3f"
                   "|fill=%.3f|fillwant=%.3f\n",
                   U.type, it->first, U.oreDoing, U.oreFrame, U.scoop, U.lift, U.tip,
                   U.fillSet ? U.fill : -1.0f, U.fillSet ? U.fillWant : -1.0f);
        /* Red Alert's V2 Rocket: what the engine said (doing 3 while it stands to fire, its
           ammo) and where the erector stood and whether the rocket was on it as last drawn */
        if (v2)
            printf("EVHCV2|%s|key=%d|doing=%d|firein=%d|ammo=%d|erect=%.3f|drawnerect=%.3f"
                   "|lift=%.1f|rocket=%d|launches=%d\n",
                   U.type, it->first, U.v2Doing, U.v2FireIn, U.v2Ammo, U.erect, U.dErect,
                   evhc_v2_lift_of(g_evhc[U.model]) * U.dErect, U.dRocket ? 1 : 0,
                   evhc_v2_launches_of(it->first));
        /* Red Alert's Transport: the engine's door, the heading it is drawn at and where each
           ramp stands */
        if (lst)
            printf("EVHCLST|%s|key=%d|door=%d|far=%d|face=%d|ramps=%.1f,%.1f,%.1f,%.1f\n",
                   U.type, it->first, U.lstDoor, U.lstFar, U.lstFace, U.ramp[0], U.ramp[1],
                   U.ramp[2], U.ramp[3]);
        /* Red Alert's landing gear: the altitude the engine said on the last tick, how far
           the gear stood stowed then and as last drawn (0 down .. 1 up), and the angle that
           drew each gear hinge at, degrees, in the file's order */
        if (g_raModule && U.model >= 0 && U.model < (int)g_evhc.size() && g_evhc[U.model].gear) {
            const EvhcModel& GV = g_evhc[U.model];
            char angs[160] = "";
            size_t n = 0;
            for (size_t k = 0; k < GV.part.size() && n + 12 < sizeof angs; k++) {
                const EvhcPart& p = GV.part[k];
                if (p.kind != EVP_HINGE || p.driver != EVD_GEAR) continue;
                n += (size_t)snprintf(angs + n, sizeof angs - n, "%s%.1f", n ? "," : "",
                                      p.a[6] * evhc_ease01(U.dGear));
            }
            printf("EVHCGEAR|%s|key=%d|id=%d|alt=%d|gear=%.3f|drawngear=%.3f|angles=%s\n",
                   U.type, it->first, U.id, U.gearAlt, U.gear, U.dGear, angs);
        }
        /* each part turning at its own rate (a radar dish, the Gap Generator's fork): its
           rate, the engine time it stands at now, and how far it is turned from its rest,
           degrees counterclockwise seen from above (the draw's turn of -rpm about its axis,
           projected on the upright), with the hull's engine facing */
        if (U.model >= 0 && U.model < (int)g_evhc.size()) {
            const EvhcModel& V = g_evhc[U.model];
            const float now = engine_time();
            for (size_t k = 0; k < V.part.size(); k++) {
                const EvhcPart& p = V.part[k];
                if (p.kind != EVP_SPIN || p.a[7] > 0.0f) continue;
                double turns = (double)now / 15.0 * (double)p.a[6] / 60.0;
                turns -= floor(turns);
                double ccw = -turns * 360.0 * (double)p.a[4];
                ccw -= 360.0 * floor(ccw / 360.0);
                printf("EVHCSPIN|%s|key=%d|id=%d|part=%d|rpm=%.3f|t=%.3f|ccw=%.3f|face=%d\n",
                       U.type, it->first, U.id, (int)k, p.a[6], now, ccw, U.face);
            }
        }
        U.drawnNow = false;
    }
    /* the V2's rockets in flight: drawn since the last dump, where and how pitched, and the
       V2 projectile cards drawn under Enhanced against those stood down for a rocket */
    for (size_t i = 0; i < g_evhcFlight.size(); i++) {
        EvhcFlight& F = g_evhcFlight[i];
        const float pitch = asinf(F.dir[1] < -1.0f ? -1.0f : F.dir[1] > 1.0f ? 1.0f : F.dir[1])
                            * (180.0f / 3.14159265f);
        printf("EVHCFLY|bullet=%d|key=%d|launch=%d|seen=%d|ended=%d|drawn=%d|frames=%d"
               "|nose=%.3f,%.3f,%.3f|ground=%.3f|pitch=%.1f|pitchmax=%.1f|pitchmin=%.1f"
               "|target=%d|tip=%.3f,%.3f,%.3f\n",
               F.bullet, F.key, F.frame, F.seen ? 1 : 0, F.ended, F.drawn ? 1 : 0, F.drawnN,
               F.nose[0], F.nose[1], F.nose[2], terrain_y(F.nose[0], F.nose[2]), pitch,
               F.pitchMax, F.pitchMin, F.target ? 1 : 0, F.tip[0], F.tip[1], F.tip[2]);
        F.drawn = false;
    }
    if (g_raModule)
        printf("EVHCFLYCARDS|v2cards=%d|standdown=%d\n", g_evhcV2Cards, g_evhcV2StandDown);
    for (std::map<long long, EvhcWreck>::const_iterator it = g_evhcWreck.begin();
         it != g_evhcWreck.end(); ++it) {
        const EvhcWreck& E = it->second;
        int asleep = 0;
        float top = -1e9f, low = 1e9f;
        for (size_t i = 0; i < E.body.size(); i++) {
            if (E.body[i].asleep) asleep++;
            if (E.body[i].p[1] > top) top = E.body[i].p[1];
            if (E.body[i].p[1] < low) low = E.body[i].p[1];
        }
        printf("EVHCWRECK|%s|key=%lld|air=%d|falling=%d|sinking=%d|pieces=%d|asleep=%d"
               "|high=%.3f|low=%.3f|ground=%.3f|wet=%d|at=%.2f,%.2f\n", E.type, it->first,
               E.air ? 1 : 0, E.falling ? 1 : 0, E.sinking ? 1 : 0, (int)E.body.size(), asleep,
               top, low, E.ground, E.wet ? 1 : 0, E.wx, E.wz);
    }
    fflush(stdout);
}
