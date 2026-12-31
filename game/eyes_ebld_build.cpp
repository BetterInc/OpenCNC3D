/* eyes_ebld_build.cpp -- enhanced buildings: movement and damage.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

/* The job, once the worker is done with it: joined, or NULL while it still runs (or there
   is none). */
EbldAsyncJob* ebld_async_finished(void)
{
    if (!g_ebldAsyncJob) return NULL;
    if (g_ebldAsyncThread) {
        if (!SDL_AtomicGet(&g_ebldAsyncDone)) return NULL;
        SDL_WaitThread(g_ebldAsyncThread, NULL);
        g_ebldAsyncThread = NULL;
    }
    return g_ebldAsyncJob;
}

bool ebld_resident_load(EbldModel& M, bool all, size_t maxTextures,
                               size_t onlyTexture, uint64_t wantedTextures)
{
    /* (whatever the worker painted and this call did not use goes with it) */
    struct LiveryPreClear { ~LiveryPreClear() { std::vector<LiveryPre>().swap(g_liveryPre); } } liveryPreClear;
    (void)liveryPreClear;
    /* a wall mask's stage model draws with its wall's textures */
    if (M.texOwner >= 0 && M.texOwner < (int)g_ebld.size() && &g_ebld[M.texOwner] != &M) {
        EbldModel& O = g_ebld[M.texOwner];
        const bool ok = ebld_resident(O, all, maxTextures, onlyTexture, wantedTextures);
        M.resident = O.resident;
        M.residentAll = O.residentAll;
        if (!O.attached && M.attached) { M.attached = false; g_ebldResolveGen++; }
        return ok;
    }
    if (M.resident && (M.residentAll || !all)) return true;
    if (!M.attached) return false;
    const bool requestedReady = ebld_texture_ready_mode() && onlyTexture < M.tex.size()
        && M.tex0 >= 0 && (size_t)M.tex0 <= g_pack.tex.size()
        && onlyTexture < g_pack.tex.size()-(size_t)M.tex0
        && g_pack.tex[(size_t)M.tex0+onlyTexture].gl;
    const GLuint readyGL = requestedReady ? g_pack.tex[(size_t)M.tex0+onlyTexture].gl : 0;
    if (requestedReady && ebld_texture_ready_mode()==1) {
        g_ebldTextureReadyHits++;
        return true;
    }
    const bool selective = wantedTextures != ~uint64_t(0);
    if (selective) {
        bool ready = true;
        for (size_t texture = 0; texture < M.tex.size() && texture < 64; texture++)
            if ((wantedTextures & (uint64_t(1) << texture))
                && ((size_t)M.tex0 + texture >= g_pack.tex.size()
                    || !g_pack.tex[(size_t)M.tex0 + texture].gl)) {
                ready = false;
                break;
            }
        if (ready) return true;
    }
    const bool first = !M.resident;
    const Uint64 t0 = SDL_GetPerformanceCounter();
    const char* profileSetting = getenv("OPENCNC3D_EBLD_TEXTURE_PROFILE");
    const bool profileTextures = profileSetting && profileSetting[0] && strcmp(profileSetting, "0");
    /* the caller's texture binding is handed back: this can run in the middle of a pass */
    GLint bound = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    FILE* tf = fopen(M.path.c_str(), "rb");
    if (tf) {
        fseek(tf, 0, SEEK_END);
        if (ftell(tf) != M.fileSize) { fclose(tf); tf = NULL; }
    }
    /* (the file closed and the binding handed back on the way out of a refused allocation
       too; on every other way out tf is already closed and this does nothing) */
    struct Unwind {
        FILE*& f; GLint b;
        ~Unwind() { if (f) { fclose(f); f = NULL; glBindTexture(GL_TEXTURE_2D, (GLuint)b); } }
    } unwind = { tf, bound };
    bool readOk = (tf != NULL);
    int64_t bytes = 0;
    int n = 0, shared = 0;
    const size_t tex0 = (size_t)M.tex0;
    std::vector<size_t> done;
    for (size_t t = 0; t < M.tex.size() && readOk && (size_t)n < maxTextures; t++) {
        if (onlyTexture != (size_t)-1 && t != onlyTexture) continue;
        if (selective && (t >= 64 || !(wantedTextures & (uint64_t(1) << t)))) continue;
        /* the whole model's textures first; the cut's, the damage's and the wreck's with
           the first draw of a building that has been hit */
        if (!(M.texIntact[t] ? first : all)) continue;
        if (tex0 + t < g_pack.tex.size() && g_pack.tex[tex0 + t].gl) continue;
        /* (OPENCNC3D_EBLD_DEMAND_ALLOC_OK=0 refuses every upload in play, to test the
           refusal ebld_resident catches; the loading-time preparation is left alone) */
        if (maxTextures == (size_t)-1 && !mesh_perf_switch("OPENCNC3D_EBLD_DEMAND_ALLOC_OK"))
            throw std::bad_alloc();
        const EbldTex& T = M.tex[t];
        const size_t sz = (size_t)T.w * T.h * 4;
        const Uint64 textureBegin = profileTextures ? SDL_GetPerformanceCounter() : 0;
        /* (a texture another tree's or clump's file already put on the card: shared) */
        uint64_t shareKey = 0;
        if (g_ebldShareOn && T.csize > 0 && T.house == 0 && ebld_share_type(M.type.c_str())
            && M.service.tex.find((int)t) == M.service.tex.end()) {
            std::vector<unsigned char> comp((size_t)T.csize);
            fseek(tf, T.off, SEEK_SET);
            if (fread(comp.data(), 1, comp.size(), tf) != comp.size()) { readOk = false; break; }
            shareKey = ebld_share_key(comp, T, M.version >= 5 && T.role != 6);
            const auto hit = g_ebldShare.find(shareKey);
            if (hit != g_ebldShare.end() && hit->second.w == T.w && hit->second.h == T.h
                && tex0 + t < g_pack.tex.size()) {
                PackTex& pt = g_pack.tex[tex0 + t];
                pt.gl = hit->second.gl;
                pt.mips = hit->second.mips;
                g_ebldShareRefs[pt.gl]++;
                g_ebldShareHits++;
                g_ebldShareSaved += (int64_t)sz * (pt.mips ? 4 : 3) / 3;
                shared++;
                n++;
                continue;
            }
        }
        std::vector<unsigned char> rgba, nod, mask;
        /* (the worker's decode of this very texture, when it has one: ebld_async_run) */
        struct PreHeld { EbldAsyncJob* j; ~PreHeld() { delete j; } } preHeld = { ebld_async_take(M, t) };
        EbldAsyncJob* const pre = preHeld.j;
        if (pre) {
            rgba.swap(pre->rgba); nod.swap(pre->nod); mask.swap(pre->mask);
            readOk = rgba.size() == sz;
        } else {
            rgba.resize(sz);
            readOk = ebld_decode_texture(M, t, tf, rgba, nod, mask);
        }
        if (!readOk || tex0 + t >= g_pack.tex.size()) { readOk = false; break; }
        const Uint64 decodeEnd = profileTextures ? SDL_GetPerformanceCounter() : 0;
        bytes += bservice_upload(M,(int)t,rgba);
        const Uint64 serviceEnd = profileTextures ? SDL_GetPerformanceCounter() : 0;
        PackTex& pt = g_pack.tex[tex0 + t];
        if (!strncmp(M.type.c_str(),"ROCK",4) && !pt.gl_stone)
            pt.gl_stone=stone_map_for_rgba(rgba,T.w,T.h);
        if (!g_raModule && !nod.empty() && !mask.empty())
            livery_faction_load(pt, M.path.c_str(), (unsigned)t, rgba, nod, mask);
        const Uint64 factionEnd = profileTextures ? SDL_GetPerformanceCounter() : 0;
        /* VERSION 5 MIPMAPS every texture but the zone overlays, whose alpha is the
           patch noise the overlay blends by (a mipmap would average it to a flat half) */
        if (g_raModule && !nod.empty()) {
            if (pre && pre->nodDone) nod.swap(pre->nodPainted);
            else {
                nod = rgba;
                for (size_t q = 0; q < mask.size(); q++)
                    if (mask[q]) livery_recolour(&rgba[q * 4], mask[q], 1, &nod[q * 4]);
            }
        }
        const bool mips = (M.version >= 5 && T.role != 6);
        /* its specular map, made as the texture is (mipmapped with it), before the pixels
           are handed on below */
        if (M.hasSpec && !pt.gl_spec) {
            std::vector<unsigned char> sp;
            if (pre && pre->spec ? (pre->specDone && (sp.swap(pre->specPx), true))
                                 : ebld_spec_pixels(M, t, rgba, sp))
                pt.gl_spec = mips ? ebld_upload_mips(sp, T.w, T.h, false) : n64fix_upload(sp, T.w, T.h);
        }
        const bool reusePixels = !g_raModule && T.bled
                                 && mesh_perf_switch("OPENCNC3D_EBLD_UPLOAD_REUSE");
        pt.mips = mips;
        if (mips) {
            pt.gl = T.cover ? ebld_upload_cover(nod.empty() ? rgba : nod, T.w, T.h, T.bled)
                            : ebld_upload_mips(nod.empty() ? rgba : nod, T.w, T.h, T.bled);
            if (!nod.empty()) {
                pt.gl_gdi = T.cover ? ebld_upload_cover(rgba, T.w, T.h, T.bled)
                                    : ebld_upload_mips(rgba, T.w, T.h, T.bled);
                pt.gdi.swap(rgba);
                pt.mask.swap(mask);
            }
            bytes += (int64_t)sz * (nod.empty() ? 1 : 2) * 4 / 3;
        } else if (nod.empty()) {
            pt.gl = n64fix_upload(rgba, T.w, T.h, reusePixels);
            bytes += (int64_t)sz;
        } else {
            /* HOUSE PAINT: a two-decode texture exactly like a cartridge house texture,
               so draw_mesh's house slot picks it with no help from here. gl is the Nod
               decode (Nod, and every house that is not GDI outside a skirmish), gl_gdi
               the GDI look, and the unbled GDI decode is kept with the mask for the
               skirmish liveries to be painted from. The Nod decode is not kept: a
               masked texture is painted from the GDI look and the mask alone. */
            pt.gl = n64fix_upload(nod, T.w, T.h, reusePixels);
            pt.gl_gdi = n64fix_upload(rgba, T.w, T.h, reusePixels);
            pt.gdi.swap(rgba);
            pt.mask.swap(mask);
            bytes += 2 * (int64_t)sz;
        }
        if (shareKey && pt.gl) {
            EbldShared S;
            S.gl = pt.gl; S.w = T.w; S.h = T.h; S.mips = pt.mips;
            g_ebldShare[shareKey] = S;
            g_ebldShareRefs[pt.gl]++;
        }
        /* (where a Red Alert texture's kept decodes are made again from, livery_copies_release) */
        if (g_raModule && !pt.mask.empty()) {
            pt.redecodeModel = ebld_model_index(M);
            pt.redecodeTexture = (int)t;
            pt.redecodable = pt.redecodeModel >= 0;
        }
        done.push_back(tex0 + t);
        /* (the liveries the worker painted for it, for livery_build_range below) */
        if (pre)
            for (int c = 0; c < LIVERY_COUNT; c++)
                if (!pre->livery[c].empty()) {
                    LiveryPre L;
                    L.tx = &g_pack.tex[tex0 + t]; L.colour = c; L.n = pre->liveryPx[c];
                    L.px.swap(pre->livery[c]);
                    g_liveryPre.push_back(std::move(L));
                }
        n++;
        if (profileTextures) {
            const Uint64 uploadEnd = SDL_GetPerformanceCounter();
            const double microseconds = 1000000.0 / (double)SDL_GetPerformanceFrequency();
            /* intact: the whole model draws with this texture (1), or only a stage of it
               such as damage, a cut or a wreck (0). copies: its colour copies on the card
               at this point, the main look and the GDI look; the house liveries are made
               after the loop and counted on the model's line below. */
            fprintf(stderr, "EBLDTEXPROFILE|type=%s|texture=%zu|role=%d|width=%d|height=%d"
                            "|compressed=%ld|bled=%d|cover=%d|prepare=%d|reuse=%d"
                            "|decode_us=%.3f|service_us=%.3f|faction_us=%.3f|upload_us=%.3f"
                            "|intact=%d|copies=%d\n",
                    M.type.c_str(), t, T.role, T.w, T.h, T.csize, T.bled ? 1 : 0,
                    T.cover ? 1 : 0, maxTextures != (size_t)-1 ? 1 : 0, reusePixels ? 1 : 0,
                    (decodeEnd-textureBegin)*microseconds, (serviceEnd-decodeEnd)*microseconds,
                    (factionEnd-serviceEnd)*microseconds, (uploadEnd-factionEnd)*microseconds,
                    M.texIntact[t] ? 1 : 0, (pt.gl ? 1 : 0) + (pt.gl_gdi ? 1 : 0));
        }
    }
    if (tf) { fclose(tf); tf = NULL; }
    glBindTexture(GL_TEXTURE_2D, (GLuint)bound);
    if (!readOk) {
        if (requestedReady) g_ebldTextureReadyBad++;
        fprintf(stderr, "%s: %s changed, went away or could not be read back -- %s is "
                        "drawn by the cartridge from here on\n",
                M.tag.empty() ? "ebld" : M.tag.c_str(), M.path.c_str(), M.type.c_str());
        M.attached = false; g_ebldResolveGen++;
        if (maxTextures == (size_t)-1) g_ebldPrepareMetrics.demandFailures++;
        return false;
    }
    /* A bounded preparation call may stop after one texture. Only publish whole-model
       readiness once all corresponding slots exist; an early draw finishes the missing
       textures through the ordinary demand path. */
    M.resident = M.residentAll = true;
    for (size_t t = 0; t < M.tex.size(); t++)
        if (tex0 + t >= g_pack.tex.size() || !g_pack.tex[tex0 + t].gl) {
            M.residentAll = false;
            if (M.texIntact[t]) M.resident = false;
        }
    /* the liveries of exactly the textures just uploaded: a texture's are made once */
    const Uint64 liveryBegin = profileTextures ? SDL_GetPerformanceCounter() : 0;
    /* (OPENCNC3D_EBLD_REDECODE_ALL=1, a test: a Red Alert texture's decodes go before its
       liveries are painted, so each is painted from a decode made again) */
    if (g_raModule && ebld_redecode_all_on() && g_ebldLetGo && ebld_decodes_may_let_go())
        for (size_t i = 0; i < done.size(); i++)
            if (g_pack.tex[done[i]].redecodable) livery_copies_let_go(g_pack.tex[done[i]]);
    g_liveryAtUpload = true;
    for (size_t i = 0; i < done.size(); i++) livery_build_range(done[i], done[i] + 1);
    g_liveryAtUpload = false;
    if (g_raModule && ebld_redecode_check_on())
        for (size_t i = 0; i < done.size(); i++) ebld_redecode_check(g_pack.tex[done[i]]);
    for (size_t i = 0; i < done.size(); i++) livery_copies_release(g_pack.tex[done[i]]);
    if (profileTextures && !done.empty()) {
        const double liveryUs = (SDL_GetPerformanceCounter()-liveryBegin)*1000000.0
                               / (double)SDL_GetPerformanceFrequency();
        /* intact: how many of these textures the whole model draws with; copies: their
           colour copies on the card once the liveries are made (main look, GDI look, each
           house livery and each faction variant) */
        int intactN = 0, copiesN = 0;
        for (size_t i = 0; i < done.size(); i++) {
            const size_t t = done[i] - tex0;
            if (t < M.texIntact.size() && M.texIntact[t]) intactN++;
            const PackTex& pt = g_pack.tex[done[i]];
            copiesN += (pt.gl ? 1 : 0) + (pt.gl_gdi ? 1 : 0);
            for (int k = 0; k < 7; k++) copiesN += pt.gl_extra[k] ? 1 : 0;
            for (int k = 0; k < 8; k++) copiesN += pt.gl_faction[k] ? 1 : 0;
        }
        fprintf(stderr, "EBLDTEXPROFILE|type=%s|textures=%zu|prepare=%d|livery_us=%.3f"
                        "|intact=%d|copies=%d\n",
                M.type.c_str(), done.size(), maxTextures != (size_t)-1 ? 1 : 0, liveryUs,
                intactN, copiesN);
    }
    glBindTexture(GL_TEXTURE_2D, (GLuint)bound);
    if (requestedReady) {
        g_ebldTextureReadyVerified++;
        if (n || bytes || g_pack.tex[tex0+onlyTexture].gl!=readyGL)
            g_ebldTextureReadyBad++;
    }
    g_ebldResidentBytes += bytes;
    if (n && perf_trace_frame_active()) {
        g_destructTrace[17]++;
        g_destructTrace[18] += (Uint64)bytes;
        g_destructTrace[20] += (SDL_GetPerformanceCounter()-t0)*1000000u/SDL_GetPerformanceFrequency();
    }
    if (n && maxTextures == (size_t)-1) {
        g_ebldPrepareMetrics.demandTextures += (unsigned)n;
        g_ebldPrepareMetrics.demandTextureUs += (SDL_GetPerformanceCounter() - t0)
                                               * 1000000u / SDL_GetPerformanceFrequency();
    }
    if (n)
        fprintf(stderr, "%s: %s textures on the card%s, %d textures, %.1f MB (%.1f MB in "
                "all), %.1f ms%s\n", M.tag.empty() ? "ebld" : M.tag.c_str(), M.type.c_str(),
                first ? "" : " (its damage)", n,
                (double)bytes / 1048576.0, (double)g_ebldResidentBytes / 1048576.0,
                (double)(SDL_GetPerformanceCounter() - t0) * 1000.0
                    / (double)SDL_GetPerformanceFrequency(),
                shared ? (" (" + std::to_string(shared) + " of them already on the card from "
                          "another tree's file, shared)").c_str() : "");
    return true;
}

/* A REFUSED ALLOCATION DETACHES THE MODEL INSTEAD OF ENDING THE GAME. Decoding a 2048
   atlas asks for several 16 MB blocks in one piece, the largest requests the renderer
   makes in play, and they are the first to be refused when memory runs short. Uncaught,
   the refusal ended the process through std::terminate. Here it is what a file that
   cannot be read back already is: the type is drawn by the cartridge from here on, and
   the line says how much room was left. A texture half made when the refusal came stays
   with the detached model, which nothing draws. The loading-time preparation passes a
   texture limit and rolls its own refusals back (ebld_prepare_texture_safe), so it is
   left to catch them. */
bool ebld_resident(EbldModel& M, bool all, size_t maxTextures, size_t onlyTexture,
                          uint64_t wantedTextures)
{
    if (maxTextures != (size_t)-1)
        return ebld_resident_load(M, all, maxTextures, onlyTexture, wantedTextures);
    try {
        return ebld_resident_load(M, all, maxTextures, onlyTexture, wantedTextures);
    } catch (const std::bad_alloc&) {
        const char* tag = M.tag.empty() ? "ebld" : M.tag.c_str();
        fprintf(stderr, "%s: no memory left for %s's textures -- %s is drawn by the "
                        "cartridge from here on\n", tag, M.type.c_str(), M.type.c_str());
        address_space_note(tag);
        M.attached = false; g_ebldResolveGen++;
        g_ebldPrepareMetrics.demandFailures++;
        return false;
    }
}

/* A TYPE READ AT FIRST SIGHT (ebld_type_lazy): the first time the game asks for it, its
   file (the plain one, or this theater's look) is read and attached to the pack now
   loaded, wall masks and all. Each file is tried once a process. True: something was
   read and attached. */
bool ebld_ensure(const char* type, size_t maxSourceBytes, bool boundedStages)
{
    if (!type || !*type || !ebld_type_lazy(type)) return false;
    const int th = ebld_pack_theater();
    bool any = false;
    /* this theater's own look first; the plain file only where there is none */
    for (int pass = 0; pass < 2; pass++)
    for (size_t i = 0; i < g_ebldFiles.size(); i++) {
        EbldFile& F = g_ebldFiles[i];
        if (F.tried || !F.lazy || strcmp(EBLD_TYPES[F.ti], type)) continue;
        if (pass == 0 ? (F.th < 0 || F.th != th) : F.th >= 0) continue;
        if (pass == 1) {
            bool own = false;
            for (size_t mI = 0; mI < g_ebld.size() && !own; mI++)
                own = g_ebld[mI].type == type && g_ebld[mI].theater == th && th >= 0;
            if (own) continue;
        }
        if (!g_raModule && !ebld_packless_type(type)
            && g_pack.type.find(type) == g_pack.type.end()) continue;
        F.tried = true;
        const Uint64 t0 = SDL_GetPerformanceCounter();
        const size_t m0 = g_ebld.size();
        if (!ebld_read_file(F, maxSourceBytes, boundedStages)) {
            if (maxSourceBytes) return false;
            continue;
        }
        /* (a theater's look stands in for the plain file, which stays detached) */
        std::set<std::string> ownLook;
        for (size_t mI = 0; mI < g_ebld.size(); mI++)
            if (g_ebld[mI].theater >= 0 && g_ebld[mI].theater == th)
                ownLook.insert(g_ebld[mI].type);
        for (size_t mI = 0; mI < m0; mI++)
            if (g_ebld[mI].type == type && g_ebld[mI].theater < 0 && ownLook.count(type))
                g_ebld[mI].attached = false;
        for (size_t mI = m0; mI < g_ebld.size(); mI++) ebld_attach_one(mI, th, ownLook);
        g_ebldPackSerial++;
        any = true;
        fprintf(stderr, "ebld: %s read at first sight and attached to %s, %.1f ms\n",
                F.path.c_str(), g_pack.scen,
                (double)(SDL_GetPerformanceCounter() - t0) * 1000.0
                    / (double)SDL_GetPerformanceFrequency());
    }
    return any;
}

/* Whether the pack meshes the whole model draws from are in the current pack: the intact
   mesh and the scorch (if it has one). The cut's are made on the first hit
   (ebld_cut_ok). */
bool ebld_meshes_ok(const EbldModel& M)
{
    if (!M.attached) return false;
    for (int k = 0; k < EBM_N; k++) {
        const bool need = k == EBM_INTACT
                        || (k == EBM_SCORCH && M.param[EBP_SCORCH_TEX] >= 0.0f);
        if (!need) continue;
        if (M.mesh[k] < 0 || M.mesh[k] >= (int)g_pack.mesh.size()) return false;
    }
    return true;
}

/* Whether the cut's meshes (and the wreck's, where there is a DESTROYED set) are made and
   in the current pack. */
bool ebld_cut_ok(const EbldModel& M)
{
    if (M.nset < 2) return true;
    if (!M.cutBuilt) return false;
    const int last = (M.nset == EBS_N) ? EBM_GLOWX : EBM_OVER0 + 7;
    for (int k = EBM_CUT; k <= last; k++)
        if (M.mesh[k] < 0 || M.mesh[k] >= (int)g_pack.mesh.size()) return false;
    return true;
}

/* The building model standing in for this type in the current pack, or -1. A wall's
   model is never a building's. */
int ebld_model_of_scan(const char* type)
{
    type = ebld_alias(type);
    for (int pass = 0; pass < 2; pass++) {
        for (size_t i = 0; i < g_ebld.size(); i++) {
            const EbldModel& M = g_ebld[i];
            if (!M.attached || M.type != type || (M.flags & EBX_WALL) || M.wallMask >= 0)
                continue;
            return ebld_meshes_ok(M) ? (int)i : -1;
        }
        /* a type read at first sight: now */
        if (pass || !ebld_rule_now() || !ebld_ensure(type)) break;
    }
    return -1;
}

unsigned long g_ebldResolveHits = 0, g_ebldResolveScans = 0;

int ebld_model_of(const char* type)
{
    static const bool memo = mesh_perf_switch("OPENCNC3D_RESOLVE_MEMO");
    static const bool verify = [](){ const char* v = getenv("OPENCNC3D_RESOLVE_VERIFY"); return v && !strcmp(v, "1"); }();
    if (!memo || !type) { g_ebldResolveScans++; return ebld_model_of_scan(type); }
    size_t n = 0;
    while (n < 16 && type[n]) n++;
    if (n >= 16) { g_ebldResolveScans++; return ebld_model_of_scan(type); }
    struct Sig {
        unsigned frame, gen; int serial; size_t models, meshes, types, files; bool rule, ra; char theater[sizeof g_pack.theater];
        bool operator==(const Sig& o) const {
            return frame == o.frame && gen == o.gen && serial == o.serial && models == o.models
                && meshes == o.meshes && types == o.types && files == o.files && rule == o.rule && ra == o.ra
                && !memcmp(theater, o.theater, sizeof theater);
        }
    };
    /* (the theater picks a type's own look and its aliases) */
    const auto signature = [](void) {
        Sig s = { g_drawFrameSerial, g_ebldResolveGen, g_ebldPackSerial, g_ebld.size(), g_pack.mesh.size(),
                  g_pack.type.size(), g_ebldFiles.size(), ebld_rule_now(), g_raModule != 0, {0} };
        strncpy(s.theater, g_pack.theater, sizeof s.theater);
        return s;
    };
    struct Slot { char name[16]; int model; bool used; };
    enum { SLOTS = 128 };
    static Slot slots[SLOTS];
    static Sig held = {};
    static bool heldValid = false;
    const Sig now = signature();
    if (!heldValid || !(now == held)) {
        for (int k = 0; k < SLOTS; k++) slots[k].used = false;
        held = now; heldValid = true;
    }
    uint32_t h = 2166136261u;
    for (size_t k = 0; k < n; k++) h = (h ^ (unsigned char)type[k]) * 16777619u;
    for (int probe = 0, at = (int)(h & (SLOTS - 1)); probe < SLOTS; probe++, at = (at + 1) & (SLOTS - 1)) {
        Slot& S = slots[at];
        if (S.used) {
            if (memcmp(S.name, type, n + 1)) continue;
            g_ebldResolveHits++;
            if (verify) {
                const int fresh = ebld_model_of_scan(type);
                if (fresh != S.model) {
                    fprintf(stderr, "RESOLVE|ebld_model_of|MISMATCH|type=%s|memo=%d|scan=%d\n", type, S.model, fresh);
                    fflush(stderr); abort();
                }
            }
            return S.model;
        }
        g_ebldResolveScans++;
        const int model = ebld_model_of_scan(type);
        /* a walk that read or attached a model has moved what the memo was keyed on */
        const Sig after = signature();
        if (after == held) { memcpy(S.name, type, n + 1); S.model = model; S.used = true; }
        return model;
    }
    g_ebldResolveScans++;
    return ebld_model_of_scan(type);
}

/* AND AHEAD OF ENHANCED. ebld_model_of reads a type's file at first sight only while
   Enhanced is on, so a mission started in another mode read every one of them on the first
   Enhanced tick after a switch (36 files under Red Alert). While enh_ahead_on holds, a type
   on the map is read when it is first met instead, once a mission, so the tick that shows
   it has nothing to read. The answer is the same model ebld_model_of gives once Enhanced is
   on. */
int ebld_model_ahead(const char* type)
{
    int m = ebld_model_of(type);
    if (m >= 0 || !type || ebld_rule_now() || !enh_ahead_on()) return m;
    const char* t = ebld_alias(type);
    if (!g_ebldAheadAsked.insert(t).second) return m;
    if (ebld_ensure(t)) m = ebld_model_of(type);
    return m;
}

bool ebld_ra_ready(const SimObject& o)
{
    if (!g_raModule || !ebld_rule_now() || g_fx.dos_classic) return false;
    /* A STRUCTURE ITS PLACEMENT OWNS (ebld_place.h: Red Alert's Construction Yard deploying
       out of its MCV, a structure built from the sidebar, or one being sold) is its
       remastered model's while it goes up, as Tiberian Dawn's are: its 1996 build-up card
       stands down and the placement draws it */
    if (o.kind == K_BUILDING && !o.limbo && o.str > 0 && eplc_owns(o)) {
        const int m = ebld_model_of(o.type);
        if (m < 0 || !ebld_resident(g_ebld[m])) return false;
        livery_build_range(g_ebld[m].tex0, g_ebld[m].tex0 + g_ebld[m].tex.size());
        return true;
    }
    if (o.kind == K_TERRAIN) {
        /* (Red Alert's own props stood as terrain objects: the crate stacks, the ice floes,
           and the cell decorations drawn through here, ra3d_props_mod.h) */
        if (ra3d_prop_claims(o)) return true;
        /* (the ore mine, ra3d_ore_mod.h) */
        if (ra3d_ore_mine_claims(o)) return true;
        if (!eterr_tree_claims(o) || (o.str <= 0 && etree_stage_model(o, 2) < 0)) return false;
        const int m = ebld_model_of(o.type);
        return m >= 0 && ebld_resident(g_ebld[m]);
    }
    if (o.kind != K_BUILDING
        || o.str <= 0 || building_constructing(o)
        || construction_frac(o) < 1.0f || o.limbo)
        return false;
    /* (a mine another side laid: the 1996 engine never shows it to the player) */
    if (ra3d_mine_hidden(o)) return false;
    /* (Red Alert's props, the barrels and the mines, off for an A/B: ra3d_props_mod.h) */
    if (!ra3d_props_on() && (!strcmp(o.type, "BARL") || !strcmp(o.type, "BRL3")
                             || !strcmp(o.type, "MINV") || !strcmp(o.type, "MINP")))
        return false;
    /* (sold: the 1996 card plays the sale backwards, unless the type's placement does, which
       takes it over on the tick the engine starts it; until then the model stands) */
    if (!strcmp(o.mission, "Selling") && !eplc_has_type(o.type)) return false;
    const int m = ebld_model_of(o.type);
    if (m < 0 || !ebld_resident(g_ebld[m])) return false;
    /* THE WAR FACTORY'S DOOR: the 1996 card's while it is open, unless the model's own door
       clip opens with it (RA_DRIVE) */
    if ((!strcmp(o.type, "WEAP") || !strcmp(o.type, "WEAF")) && o.doorstage > 0
        && !(g_ebld[m].raDrive >= 0 && g_ebld[m].clipIntact >= 0))
        return false;
    livery_build_range(g_ebld[m].tex0, g_ebld[m].tex0 + g_ebld[m].tex.size());
    return true;
}

/* BSTATE (redalert/defines.h): 1 IDLE, 2 ACTIVE, 3 FULL, 4 AUX1, 5 AUX2 */
const EbldRaDrive RA_DRIVE[] = {
    /* War Factory: its door, Open_Door(8, 5) in BuildingClass::Mission_Unload: the stage runs
       0 to 3 at eight ticks, 3 standing open; its 1996 door overlay (WEAP2) draws the stage
       itself, frame for frame (a 5-frame clip: frame n the stage n) */
    { "WEAP", ERD_DOOR,  { -1, -1 }, NULL, 32, 32, 5, NULL, false },
    /* Missile Silo: the cover opens (ACTIVE, 5 stages at rate 2), is held (AUX1) through
       the launch, and closes (AUX2, 3 stages at rate 2) */
    { "MSLO", ERD_RAMP,  {  2,  4 }, NULL, 10, 6, 8, NULL, false },
    /* Allied Tech Center: its launch door, for the GPS satellite (Mission_Missile; the 1996
       game draws it as an anim of its own, SPUTDOOR, of 35 frames, over the building) */
    { "ATEK", ERD_ANIM,  { -1, -1 }, NULL, 0, 0, 35, "SPUTDOOR", false },
    /* Tesla Coil: its charge (Charging_AI: 10 stages at rate 3, frame 3 held charged) */
    { "TSLA", ERD_CHARGE, { -1, -1 }, NULL, 3, 3, 10, NULL, true },
    /* Iron Curtain: the sphere (its 11-frame ACTIVE row at rate 3, played when it is used) */
    { "IRON", ERD_FIRED, { -1, -1 }, "SW_IronCurtain", 3, 3, 11, NULL, true },
    /* Chronosphere: the portal (IDLE 4 stages, ACTIVE 16 stages at rate 3 after them) */
    { "PDOX", ERD_STAGE, {  2, -1 }, NULL, 45, 15, 20, NULL, true },
    /* Camo Pillbox: its hatch and slits (ACTIVE, 2 stages at rate 1) */
    { "HBOX", ERD_STAGE, {  2, -1 }, NULL, 2, 4, 2, NULL, false },
    /* Construction Yard: the crane while it builds (ACTIVE, 26 stages at rate 3: one turn
       of the loop is 78 ticks, `out`) */
    { "FACT", ERD_CYCLE, {  2, -1 }, NULL, 78, 0, 26, NULL, false },
    /* Service Depot: while it repairs (ACTIVE, 7 stages at rate 2: 14 ticks a turn) */
    { "FIX",  ERD_CYCLE, {  2, -1 }, NULL, 14, 0, 7, NULL, false },
    /* Airfield: its beacon (IDLE and AUX1, 8 stages at rate 3: bdata.cpp's later IDLE row
       is the one Init_Anim keeps) */
    { "AFLD", ERD_CYCLE, {  4, -1 }, NULL, 0, 0, 8, NULL, true },
};

/* How far frame f of the intact clip has moved its parts from frame 0 (pack units and
   matrix terms alike: a turn of a part far from its pivot is a long way). */
float ebld_ra_drive_dist(const EbldClip& C, int f)
{
    float d = 0.0f;
    for (int p = 0; p < C.nparts; p++) {
        const float* a = &C.mat[((size_t)f * C.nparts + p) * 12];
        const float* z = &C.mat[(size_t)p * 12];
        for (int k = 0; k < 12; k++) {
            const float e = fabsf(a[k] - z[k]) * ((k & 3) == 3 ? 1.0f : 64.0f);
            if (e > d) d = e;
        }
    }
    return d;
}

/* At load, under Red Alert: whether the model's type is driven, and where in its clip the
   motion lies. A driven clip never runs on its own clock, whatever the lab played it as. */
void ebld_ra_drive_prepare(EbldModel& m)
{
    m.raDrive = -1;
    if (m.clipIntact < 0 || m.stageOf >= 0) return;
    const int r = ebld_ra_drive_row(m.type.c_str());
    if (r < 0) return;
    m.raDrive = r;
    for (size_t c = 0; c < m.clip.size(); c++) m.clip[c].idle = false;
    const EbldClip& C = m.clip[m.clipIntact];
    const int n = C.frames;
    m.drvSeg[0] = 0; m.drvSeg[1] = n - 1; m.drvSeg[2] = n - 1; m.drvSeg[3] = -1;
    m.drvSprite = RA_DRIVE[r].flash && RA_DRIVE[r].sprites > 0 && n == RA_DRIVE[r].sprites;
    if (m.drvSprite || RA_DRIVE[r].kind == ERD_CYCLE || RA_DRIVE[r].kind >= ERD_ANIM || n < 2) return;
    float top = 0.0f;
    std::vector<float> d((size_t)n);
    for (int f = 0; f < n; f++) { d[(size_t)f] = ebld_ra_drive_dist(C, f); if (d[(size_t)f] > top) top = d[(size_t)f]; }
    if (!(top > 0.0f)) return;
    const float still = top * 0.002f, full = top * 0.998f;
    int first = 0;
    while (first < n && d[(size_t)first] <= still) first++;
    m.drvSeg[0] = first > 0 ? first - 1 : 0;
    int s1 = m.drvSeg[0];
    while (s1 < n - 1 && d[(size_t)s1] < full) s1++;
    m.drvSeg[1] = s1;
    int s2 = s1;
    while (s2 + 1 < n && d[(size_t)s2 + 1] >= full) s2++;
    m.drvSeg[2] = s2;
    int s3 = s2;
    while (s3 + 1 < n && d[(size_t)s3] > still) s3++;
    m.drvSeg[3] = (d[(size_t)s3] <= still && s3 > s2) ? s3 : -1;
    /* (a clip whose last frames come back toward rest without reaching it, as a clip of the
       1996 pictures does: its return runs on into frame 0, written as frame n) */
    if (m.drvSeg[3] < 0 && s2 < n - 1 && d[(size_t)n - 1] < d[(size_t)s2]) m.drvSeg[3] = n;
}

/* ONE ENGINE TICK of a driven clip (ebld_step), from the building's state this tick. */
void ebld_ra_drive_step(EbldBld& E, const EbldModel& M, const SimObject& o)
{
    E.drvPrev = E.drvCur;
    E.cycPrev = E.cycCur;
    if (M.raDrive < 0 || M.clipIntact < 0) return;
    const EbldRaDrive& R = RA_DRIVE[M.raDrive];
    const bool alive = o.str > 0;
    if (R.kind == ERD_ANIM) {
        /* the anim's stage, where one of its name stands on the building's plot */
        float f = 0.0f;
        const float hx = 0.5f * (float)(o.fw > 0 ? o.fw : 1) + 0.5f;
        const float hz = 0.5f * (float)(o.fh > 0 ? o.fh : 1) + 0.5f;
        for (size_t i = 0; alive && i < g_efxAnims.size(); i++) {
            const EfxAnim& an = g_efxAnims[i];
            if (strcmp(an.name, R.anim) || fabsf(an.wx - o.ex) > hx || fabsf(an.wz - o.ez) > hz)
                continue;
            f = (float)(an.stage > 0 ? an.stage : 0);
            break;
        }
        const int n = M.clip[M.clipIntact].frames;
        if (!M.drvSprite && R.sprites > 1) f = f * (float)(n - 1) / (float)(R.sprites - 1);
        E.cycCur = f > (float)(n - 1) ? (float)(n - 1) : f;
        E.drvCur = E.cycCur > 0.0f ? 1.0f : 0.0f;
        return;
    }
    if (R.kind == ERD_CHARGE || R.kind == ERD_FIRED) {
        const int n = M.clip[M.clipIntact].frames, last = R.sprites > 0 ? R.sprites - 1 : n - 1;
        int f = 0;
        if (alive && R.kind == ERD_CHARGE) {
            f = o.dostage >= last ? 3 : (o.dostage > 0 ? o.dostage : 0);
        } else if (alive && R.mission && !strcmp(g_sbSuperFiredName, R.mission)
                   && g_playerHouse[0] && !strcmp(o.house, g_playerHouse)) {
            /* (the tick the fire was first seen here) */
            static int seen = 0, at = -1000000;
            if (seen != g_sbSuperFiredSerial) { seen = g_sbSuperFiredSerial; at = g_engineFrame; }
            const int k = (g_engineFrame - at) / (R.out > 0 ? R.out : 1);
            f = (k >= 0 && k <= last) ? k : 0;
        }
        /* (a clip of another length: the same moment, scaled onto it) */
        float ff = (float)f;
        if (!M.drvSprite && last > 0) ff = ff * (float)(n - 1) / (float)last;
        E.cycCur = ff > (float)(n - 1) ? (float)(n - 1) : ff;
        E.drvCur = E.cycCur > 0.0f ? 1.0f : 0.0f;
        return;
    }
    if (M.drvSprite) {
        /* the frame the 1996 game draws this tick */
        int f = 0;
        if (alive && R.kind == ERD_DOOR) {
            f = o.doorstage > 0 ? o.doorstage : 0;
        } else if (alive && o.doing >= 1 && o.dostage > 0) {
            /* (the stage IS the picture: Begin_Mode and AI set it to the row's first frame,
               and Shape_Number draws Fetch_Stage() as it is) */
            f = o.dostage;
        }
        const int top = M.clip[M.clipIntact].frames - 1;
        E.cycCur = (float)(f > top ? top : f);
        E.drvCur = E.cycCur > 0.0f ? 1.0f : 0.0f;
        return;
    }
    if (R.kind == ERD_CYCLE) {
        const EbldClip& C = M.clip[M.clipIntact];
        const bool on = alive && o.doing == R.on[0];
        if (on || E.cycCur > 0.0f) {
            /* (one turn of the clip over the 1996 loop's own ticks, `out`; or at the clip's
               own rate) */
            E.cycCur += R.out > 0 ? (float)C.frames / (float)R.out : C.fps / 15.0f;
            if (E.cycCur >= (float)C.frames) E.cycCur = on ? fmodf(E.cycCur, (float)C.frames) : 0.0f;
        }
        return;
    }
    float want = 0.0f;
    if (alive) {
        if (R.kind == ERD_DOOR) {
            /* (DoorClass runs its stage 0 to DOOR_STAGES - 2: the War Factory's opens 0, 1, 2
               and stands open at 3) */
            const int top = 3;
            want = o.doorstage <= 0 ? 0.0f : (float)(o.doorstage > top ? top : o.doorstage) / (float)top;
        } else if (R.kind == ERD_RAMP) {
            want = ((R.on[0] >= 0 && o.doing == R.on[0]) || (R.on[1] >= 0 && o.doing == R.on[1])
                    || (R.mission && !strcmp(o.mission, R.mission))) ? 1.0f : 0.0f;
        } else if (o.doing == R.on[0] && o.dostage >= 0) {
            want = 1.0f;
        }
    }
    if (want > E.drvCur) {
        E.drvCur += 1.0f / (float)(R.out > 0 ? R.out : 1);
        if (E.drvCur > want) E.drvCur = want;
        E.drvClosing = false;
    } else if (want < E.drvCur) {
        E.drvCur -= 1.0f / (float)(R.back > 0 ? R.back : 1);
        if (E.drvCur < want) E.drvCur = want;
        E.drvClosing = true;
    }
    if (E.drvCur <= 0.0f) E.drvClosing = false;
}

/* The intact clip's frame a driven building shows, `alpha` of the way from the last tick
   to this one (the draw's g_tickAlpha; 1 on the tick itself). */
float ebld_ra_drive_frame(const EbldBld& E, const EbldModel& M, float alpha)
{
    if (M.raDrive < 0 || M.clipIntact < 0) return -1.0f;
    const EbldClip& C = M.clip[M.clipIntact];
    if (M.drvSprite || RA_DRIVE[M.raDrive].kind >= ERD_ANIM) return E.cycCur;
    if (RA_DRIVE[M.raDrive].kind == ERD_CYCLE) {
        float d = E.cycCur - E.cycPrev;
        if (d < 0.0f) d = E.cycCur > 0.0f ? d + (float)C.frames : (float)C.frames - E.cycPrev;
        const float f = E.cycPrev + d * alpha;
        return f >= (float)C.frames ? (E.cycCur > 0.0f ? fmodf(f, (float)C.frames) : 0.0f) : f;
    }
    float k = E.drvPrev + (E.drvCur - E.drvPrev) * alpha;
    k = k < 0.0f ? 0.0f : (k > 1.0f ? 1.0f : k);
    if (E.drvClosing && M.drvSeg[3] >= 0)
        return (float)M.drvSeg[2] + (1.0f - k) * (float)(M.drvSeg[3] - M.drvSeg[2]);
    return (float)M.drvSeg[0] + k * (float)(M.drvSeg[1] - M.drvSeg[0]);
}

/* Whether an engine anim is one a structure's model plays itself (an ANIM row of RA_DRIVE whose
   model carries the clip, standing on the building's plot): its 1996 card stands down. */
bool ebld_ra_anim_played(const EfxAnim& an)
{
    if (!g_raModule || !ebld_rule_now() || g_fx.dos_classic) return false;
    for (size_t r = 0; r < sizeof RA_DRIVE / sizeof RA_DRIVE[0]; r++) {
        if (RA_DRIVE[r].kind != ERD_ANIM || strcmp(an.name, RA_DRIVE[r].anim)) continue;
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (o.kind != K_BUILDING || strcmp(ebld_alias(o.type), RA_DRIVE[r].type)) continue;
            const float hx = 0.5f * (float)(o.fw > 0 ? o.fw : 1) + 0.5f;
            const float hz = 0.5f * (float)(o.fh > 0 ? o.fh : 1) + 0.5f;
            if (fabsf(an.wx - o.ex) > hx || fabsf(an.wz - o.ez) > hz || !ebld_ra_ready(o)) continue;
            const int m = ebld_model_of(o.type);
            if (m >= 0 && g_ebld[m].raDrive == (int)r && g_ebld[m].clipIntact >= 0) return true;
        }
    }
    return false;
}

/* THE FRAME OF A MODEL'S CLIP UNDER RED ALERT. A reused civilian model: Tiberian Dawn reads
   a clip that follows the cartridge's (the Oil Pump's linkage) off the cartridge model's
   own clock, object_anim_t; Red Alert's scenes have no cartridge model to read. The same
   arm turns the engine's own idle stage into that clip's frame (structure_anim_frame), and
   Red Alert's bdata.cpp runs the pump's idle as Tiberian Dawn's does (STRUCT_PUMP,
   BSTATE_IDLE, 14 stages at rate 4), so its walking beam keeps the 1996 sprite's pace.
   A Red Alert structure's driven clip: the frame its state has it at (RA_DRIVE), its rest
   before it has an entry. -1 for a model with no such clip (an idle clip plays on the
   engine clock). */
float ebld_ra_clip_at(const EbldModel& M, const SimObject& o)
{
    if (M.clipIntact < 0) return -1.0f;
    if (M.raDrive >= 0) {
        const EbldBld* E = ebld_find(o);
        return E ? ebld_ra_drive_frame(*E, M, g_tickAlpha) : (float)M.drvSeg[0];
    }
    if (!ebld_ra_civil(o.type)) return -1.0f;
    const EbldClip& C = M.clip[M.clipIntact];
    return C.idle ? -1.0f : structure_anim_frame(o, C.frames);
}

EbldBld* ebld_entry(const SimObject& o, bool create)
{
    const long long key = (long long)smooth_key(o);
    std::map<long long, EbldBld>::iterator it = g_ebldBld.find(key);
    if (it != g_ebldBld.end()) {
        EbldBld& E = it->second;
        const bool same = !strcmp(E.type, o.type) && E.cx == o.cx && E.cy == o.cy
                        && !(E.stage == EB_WRECKED && o.str > 0);
        if (same) return &E;
        if (E.stage == EB_WRECKED) {
            EbldBld keep = E;
            g_ebldBld.erase(it);
            g_ebldBld[-(++g_ebldOrphan)] = keep;
        } else {
            g_ebldBld.erase(it);
        }
    }
    if (!create) return NULL;
    const int m = ebld_model_of(o.type);
    if (m < 0) return NULL;
    EbldBld& E = g_ebldBld[key];
    ebld_entry_init(E, m, o.type, o.cx, o.cy, o.wx, o.wz, o.fw > 0 ? o.fw : 1,
                    o.fh > 0 ? o.fh : 1);
    E.id = o.id;
    E.kind = (int)o.kind;
    E.house = mesh_house(o);
    E.str = o.str; E.maxstr = o.maxstr;
    E.face = o.face;
    return &E;
}

/* A NEW ENTRY for model m standing at (wx, wz): whole, at rest, nothing launched. */
void ebld_entry_init(EbldBld& E, int m, const char* type, int cx, int cy, float wx,
                            float wz, int fw, int fh)
{
    const EbldModel& M = g_ebld[m];
    E.model = m;
    E.stage = EB_INTACT;
    E.id = -1;
    E.kind = -1;
    snprintf(E.type, sizeof E.type, "%s", type);
    E.cx = cx; E.cy = cy;
    E.wx = wx; E.wz = wz;
    E.ground = terrain_y(wx, wz);
    E.fw = fw;
    E.fh = fh;
    E.house = 0;
    E.str = E.maxstr = 1;
    E.applied = 0;
    for (int z = 0; z < 8; z++) E.want[z] = E.cur[z] = E.curPrev[z] = 0.0f;
    E.lastZone = -1;
    E.chips = 0;
    E.launched.assign(M.set[EBS_CUT].piece.size(), 0);
    EbldBody none;
    memset(&none, 0, sizeof none);
    none.q[0] = none.pq[0] = 1.0f;
    E.cut.assign(M.set[EBS_CUT].piece.size(), none);
    E.wreck.clear();
    E.stageTick = g_engineFrame;
    E.drainTick = E.damagedTick = E.blastTick = 0;
    E.heldTick = g_engineFrame;
    E.face = 0;
    E.fillF = -1.0f;
    E.fillH0 = E.fillWreck = 0.0f;
    E.fresh = true;
    E.deathClaimed = E.sinking = E.dropped = E.seen = E.standDown = E.blush = false;
    E.effectsOnly=false; E.physicsTicket=0;
    E.rose = false;
    E.hurt = false;
    E.animF = -1.0f;
    E.clipI0 = 0;
    E.idlePhase = 0.0f;
    E.doorF = -1.0f;
    E.doorStage = -1;
    E.drvCur = E.drvPrev = 0.0f;
    E.drvClosing = false;
    E.cycCur = E.cycPrev = 0.0f;
    E.treeStage = 0;
    E.treeTick = g_engineFrame;
    E.fireTick = -1000000;
    E.orphan = false;
    E.acc.assign(M.emit.size(), 0.0f);
    ebld_emit_reset(E, M);
    E.boomBorn = E.boomLast = E.deathTick = -1;
    E.boomHouse = 0;
    E.boomX = wx; E.boomY = 0.0f; E.boomZ = wz;
    E.boomParts = E.boomChunks = 0;
    EbldLoopCache lc0 = { 0, -1.0 };
    E.lc.assign((size_t)M.nmotion, lc0);
}

/* The draw's lookup: never creates, never moves anything. */
const EbldBld* ebld_find(const SimObject& o)
{
    if (g_ebldBld.empty()) return NULL;
    std::map<long long, EbldBld>::const_iterator it =
        g_ebldBld.find((long long)smooth_key(o));
    if (it == g_ebldBld.end()) return NULL;
    const EbldBld& E = it->second;
    if (strcmp(E.type, o.type) || E.cx != o.cx || E.cy != o.cy) return NULL;
    if (E.stage == EB_WRECKED && o.str > 0) return NULL;
    return &E;
}

bool ebld_claims_death(const SimObject& o)
{
    if (g_raModule && !ebld_ra_stages(o)) return false;
    if (o.kind != K_BUILDING || o.id < 0 || g_ebld.empty()) return false;
    if (!ebld_rule_now() || ebld_model_of(o.type) < 0) return false;
    if (building_constructing(o)) return false;
    EbldBld* E = ebld_entry(o, true);
    if (!E) return false;
    E->deathClaimed = true;
    /* AND THE LAB'S EXPLOSION IS ARMED, from the same observation: it goes off on the next
       particle tick (ebld_boom_step, inside efx_step), the one this death's tick runs, at
       the death's centre: the footprint's, or the blocked cells' (blast_x, blast_z) */
    if (E->boomBorn == -1) {
        const EbldModel& M = g_ebld[E->model];
        E->boomBorn = -2;
        E->boomHouse = obj_is_gdi(o);
        E->boomX = o.wx + M.param[EBP_BLAST_X] * MODEL_SCALE;
        E->boomZ = o.wz + M.param[EBP_BLAST_Z] * MODEL_SCALE;
    }
    return true;
}

/* q = rotation by angle |w| h about w, applied AFTER q (w is in world axes) */
void eb_qspin(float* q, const float* w, float h)
{
    const float wl = sqrtf(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
    if (wl < 1e-7f) return;
    const float a = 0.5f * wl * h, s = sinf(a) / wl;
    const float d[4] = { cosf(a), w[0] * s, w[1] * s, w[2] * s };
    const float r[4] = {
        d[0] * q[0] - d[1] * q[1] - d[2] * q[2] - d[3] * q[3],
        d[0] * q[1] + d[1] * q[0] + d[2] * q[3] - d[3] * q[2],
        d[0] * q[2] - d[1] * q[3] + d[2] * q[0] + d[3] * q[1],
        d[0] * q[3] + d[1] * q[2] - d[2] * q[1] + d[3] * q[0] };
    for (int i = 0; i < 4; i++) q[i] = r[i];
    eb_qnorm(q);
}

void ebld_body_at(EbldBody& B, const float* p, const float* q)
{
    for (int i = 0; i < 3; i++) { B.p[i] = B.pp[i] = p[i]; B.v[i] = B.w[i] = 0.0f; }
    for (int i = 0; i < 4; i++) B.q[i] = B.pq[i] = q[i];
    B.y0 = p[1];
    B.still = 0;
    B.ghost = 0;
    B.live = true;
    B.asleep = false;
    B.pinned = false;
    B.tore = g_engineFrame;
    B.wet = 0;
    B.sunk = false;
}

/* A rotation matrix (row-major 3x3) as a unit quaternion (w, x, y, z). */
void eb_matq(const float* R, float* q)
{
    const float tr = R[0] + R[4] + R[8];
    if (tr > 0.0f) {
        const float s = sqrtf(tr + 1.0f) * 2.0f;
        q[0] = 0.25f * s;
        q[1] = (R[7] - R[5]) / s; q[2] = (R[2] - R[6]) / s; q[3] = (R[3] - R[1]) / s;
    } else if (R[0] > R[4] && R[0] > R[8]) {
        const float s = sqrtf(1.0f + R[0] - R[4] - R[8]) * 2.0f;
        q[0] = (R[7] - R[5]) / s;
        q[1] = 0.25f * s; q[2] = (R[1] + R[3]) / s; q[3] = (R[2] + R[6]) / s;
    } else if (R[4] > R[8]) {
        const float s = sqrtf(1.0f + R[4] - R[0] - R[8]) * 2.0f;
        q[0] = (R[2] - R[6]) / s;
        q[1] = (R[1] + R[3]) / s; q[2] = 0.25f * s; q[3] = (R[5] + R[7]) / s;
    } else {
        const float s = sqrtf(1.0f + R[8] - R[0] - R[4]) * 2.0f;
        q[0] = (R[3] - R[1]) / s;
        q[1] = (R[2] + R[6]) / s; q[2] = (R[5] + R[7]) / s; q[3] = 0.25f * s;
    }
    eb_qnorm(q);
}

/* A after B: x -> A(B x) */
EbXf ebxf_mul(const EbXf& A, const EbXf& B)
{
    EbXf C;
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++)
            C.R[i * 3 + j] = A.R[i * 3] * B.R[j] + A.R[i * 3 + 1] * B.R[3 + j]
                           + A.R[i * 3 + 2] * B.R[6 + j];
        C.t[i] = A.R[i * 3] * B.t[0] + A.R[i * 3 + 1] * B.t[1] + A.R[i * 3 + 2] * B.t[2]
               + A.t[i];
    }
    return C;
}

/* A turn of `ang` radians about the unit axis k through the point c: the right-handed
   rotation, x -> R (x - c) + c. */
void ebxf_turn(EbXf& X, const float* c, const float* k, float ang)
{
    const float cs = cosf(ang), sn = sinf(ang), t = 1.0f - cs;
    const float x = k[0], y = k[1], z = k[2];
    const float R[9] = {
        t * x * x + cs,     t * x * y - sn * z, t * x * z + sn * y,
        t * x * y + sn * z, t * y * y + cs,     t * y * z - sn * x,
        t * x * z - sn * y, t * y * z + sn * x, t * z * z + cs };
    for (int i = 0; i < 9; i++) X.R[i] = R[i];
    for (int i = 0; i < 3; i++)
        X.t[i] = c[i] - (R[i * 3] * c[0] + R[i * 3 + 1] * c[1] + R[i * 3 + 2] * c[2]);
}

/* ---- the moving parts of the intact model, and the cut pieces that turn with them ---- */
/* How full the owning house's store is, 0..1, for a fill; the file's own rest level when
   the engine has not said (no house line yet, or a house with no storage at all). The
   same two numbers the cartridge's Silo readout reads (texbook_state_slot), taken whole
   rather than in its five steps, since the remaster's fill is continuous. -1: not known. */
float ebld_store_level(const char* house)
{
    std::map<std::string, HouseStore>::const_iterator it = g_houseStore.find(house);
    /* (Red Alert's house with no store yet, as its capacity is counted a moment into the
       mission: empty, as the 1996 silo is, rather than the model's own rest level) */
    if (g_raModule && it != g_houseStore.end() && it->second.capacity <= 0 && it->second.tiberium >= 0)
        return 0.0f;
    if (it == g_houseStore.end() || it->second.capacity <= 0 || it->second.tiberium < 0)
        return -1.0f;
    float f = (float)it->second.tiberium / (float)it->second.capacity;
    if (f < 0.0f) f = 0.0f;
    if (f > 1.0f) f = 1.0f;
    /* RED ALERT'S SILO SHOWS FIVE LEVELS, as its 1996 picture does (BuildingClass::Shape_Number:
       the house's stored ore times five over its whole capacity, the refinery's included,
       bounded to 0..4): empty, a quarter, half, three quarters, full, the same in every silo
       of the house */
    if (g_raModule) {
        int level = (int)((long long)it->second.tiberium * 5 / it->second.capacity);
        level = level < 0 ? 0 : (level > 4 ? 4 : level);
        f = (float)level / 4.0f;
    }
    return f;
}

/* How far a turning or aiming part is turned this frame, radians. A SPIN turns by -rpm/60
   turns a second about its axis, or swings to and fro `swing` degrees either side of rest
   at rpm swings a minute, exactly as the viewer turns it, on the engine clock (so two
   --shot runs agree). A TURRET faces the building's own facing: its offset from the way
   it was modelled, turned in the sense draw_mesh turns a cartridge turret part
   (turret_delta's rule). */
float ebld_move_angle(const EbldMove& mv, int face, float now)
{
    if (mv.kind == EBV_SPIN) {
        double turns = (double)now / 15.0 * (double)mv.a[6] / 60.0;
        turns -= floor(turns);
        const float ph = (float)(turns * 2.0 * 3.14159265358979);
        return (mv.a[7] > 0.0f) ? -mv.a[7] * (EBLD_PI / 180.0f) * sinf(ph) : -ph;
    }
    const int fwd = (int)mv.a[8];
    const int d = (face >= 0 && !g_legacy) ? ((face - fwd) & 255) : 0;
    return -(float)d * (2.0f * EBLD_PI / 256.0f);
}

/* Where a moving part is this frame. A FILL is a level, not a matrix (fillY). False: draw
   nothing of it this frame. */
bool ebld_move_pose(const EbldMove& mv, const SimObject& o, float* Mx, float* fillY,
                           float* seen)
{
    if (mv.kind == EBV_FILL) {
        const float f = ebld_fill_level(o, mv);
        *seen = f;
        if (f <= 0.0f) return false;                   /* empty: nothing to see */
        *fillY = mv.a[0] + (mv.a[1] - mv.a[0]) * f;
        return true;
    }
    const float ang = ebld_move_angle(mv, o.face, engine_time());
    *seen = ang * (180.0f / EBLD_PI);
    ebld_pivot_matrix(mv.a, mv.a + 3, ang, Mx);
    return true;
}

/* ================================================================================
 * CLIPS (version 6): per-frame part animation. A clip is a 3x4 matrix per frame and part,
 * in the pack frame, applied to the part's vertices where they rest in the model (the
 * lab's pose(): the matrix moves the model-space vertex). An INTACT clip shows, per
 * frame, either the frame the cartridge's own model of the object shows (object_anim_t,
 * the Oil Pump's nodding, so the remaster and the cartridge's pump keep the same time),
 * or, flagged IDLE, an idle loop of its own on the engine clock (the Blossom Trees). The
 * CUT clip is the damaged stage's own loop (the pump struggling), played from the
 * damaged switch on the engine clock, starting at the tick whose phase is nearest the
 * intact frame shown at the switch, so the switch shows no jump. All of it is the lab's
 * CLIPS and idle loop, number for number; matrices on the CPU, nothing a Voodoo 2 could
 * not draw.
 * ============================================================================== */
/* The frame an INTACT clip shows: IDLE, floor(T * fps) mod frames at idle clock T
   (seconds); otherwise the cartridge's frame `cartF` (-1 when the cartridge shows none:
   then -1 here too, the model's rest pose). */
int ebld_clip_frame(const EbldClip& C, float cartF, double idleT)
{
    if (C.idle) {
        /* (a whole engine tick lands on its frame, not a hair below it: now / 15 * fps
           in floating point can fall short of the integer it means) */
        double f = floor(idleT * (double)C.fps + 1e-6);
        f = fmod(f, (double)C.frames);
        if (f < 0.0) f += (double)C.frames;
        return (int)f;
    }
    if (cartF < 0.0f) return -1;
    int f = (int)floorf(cartF);
    if (f >= C.frames) f = C.frames - 1;
    return f < 0 ? 0 : f;
}

/* Part `part` of a clip at frame f as a placement (identity for f < 0). */
void ebld_clip_xf(const EbldClip& C, int f, int part, EbXf* X)
{
    ebxf_id(*X);
    if (f < 0 || f >= C.frames || part < 0 || part >= C.nparts) return;
    const float* m = &C.mat[((size_t)f * C.nparts + part) * 12];
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) X->R[i * 3 + j] = m[i * 4 + j];
        X->t[i] = m[i * 4 + 3];
    }
}

/* Part `part` of a clip at a fractional frame `at`, blended between the two frames either
   side (the one past the last is frame 0: a loop's turn, or a door's return to rest), so a
   motion played by time moves on every picture drawn and not only on each new frame. */
void ebld_clip_xf_at(const EbldClip& C, float at, int part, EbXf* X)
{
    ebxf_id(*X);
    if (at < 0.0f || C.frames < 1 || part < 0 || part >= C.nparts) return;
    int f0 = (int)floorf(at);
    float t = at - (float)f0;
    if (f0 >= C.frames) { f0 = C.frames - 1; t = 0.0f; }
    const int f1 = f0 + 1 >= C.frames ? 0 : f0 + 1;
    const float* a = &C.mat[((size_t)f0 * C.nparts + part) * 12];
    const float* b = &C.mat[((size_t)f1 * C.nparts + part) * 12];
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) X->R[i * 3 + j] = a[i * 4 + j] + (b[i * 4 + j] - a[i * 4 + j]) * t;
        X->t[i] = a[i * 4 + 3] + (b[i * 4 + 3] - a[i * 4 + 3]) * t;
    }
}

/* The tick of the damaged loop the switch starts on: the one whose phase is nearest the
   intact frame f0 on show (0 at rest), measured round the intact clip's turn (the lab's
   clipSetup). */
int ebld_clip_start(const EbldClip& C, float f0)
{
    const double turn = C.turn > 0 ? (double)C.turn : (double)C.frames;
    int i0 = 0;
    double best = 1e9;
    for (int i = 0; i < (int)C.phase.size(); i++) {
        const double e = fabs(fmod(fmod((double)C.phase[i] - (double)f0, turn) + turn * 1.5,
                                   turn) - turn / 2.0);
        if (e < best - 1e-9) { best = e; i0 = i; }
    }
    return i0;
}

/* One motion's offset (degrees or pack units) at T seconds since its switch, and its
   current stroke fraction, shudder weight and try. */
float ebld_loop_value(const EbldMotion& m, double T, double seed, EbldLoopCache* c,
                             float* f, float* w, int* tryk)
{
    const double settle = m.settle;
    double k = T < 0.0 ? 0.0 : T / settle;
    if (k > 1.0) k = 1.0;
    const double v = (double)m.rest
                   * (1.0 - exp(-6.0 * k) * cos(3.0 * 3.14159265358979 * k) * (1.0 - k));
    *f = 0.0f; *w = 0.0f; *tryk = -1;
    const double first = settle + 0.5;
    const int ns = (int)m.tries.size();
    if (!ns || T < first) return (float)v;
    if (c->t < 0.0 || T < c->t) { c->k = 0; c->t = first; }
    for (;;) {
        const std::vector<float>& S = m.tries[(int)floor(eb_loophash(seed, c->k + 0.5) * ns) % ns];
        double gap = (double)m.period[0]
                   + (double)(m.period[1] - m.period[0]) * eb_loophash(seed, c->k);
        const double last = S[S.size() - 3];
        if (last > gap) gap = last;
        if (T < c->t + gap) break;
        c->t += gap;
        c->k++;
    }
    const std::vector<float>& S = m.tries[(int)floor(eb_loophash(seed, c->k + 0.5) * ns) % ns];
    const double u = T - c->t;
    const double st = (double)m.stroke[0]
                    + (double)(m.stroke[1] - m.stroke[0]) * eb_loophash(seed, c->k + 0.25);
    double ff = 0.0, ww = 0.0;
    const int nk = (int)S.size() / 3;
    for (int i = 0; i + 1 < nk; i++) {
        const double t0 = S[i * 3], f0 = S[i * 3 + 1], w0 = S[i * 3 + 2];
        const double t1 = S[i * 3 + 3], f1 = S[i * 3 + 4], w1 = S[i * 3 + 5];
        if (u < t0 || u > t1) continue;
        const double e = t1 > t0 ? (u - t0) / (t1 - t0) : 1.0, sm = e * e * (3.0 - 2.0 * e);
        ff = f0 + (f1 - f0) * sm;
        ww = w0 + (w1 - w0) * e;
        break;
    }
    const double hz = m.shudder[1];
    const double sh = (double)m.shudder[0] * ww
                    * (0.6 * sin(2.0 * 3.14159265358979 * hz * T)
                       + 0.4 * sin(2.0 * 3.14159265358979 * hz * 1.618 * T + 1.3));
    *f = (float)ff; *w = (float)ww; *tryk = c->k;
    return (float)(v + st * ff + sh);
}

/* A piece's own loops at its T, applied at its rest pose in the order listed. */
EbXf ebld_loop_own(const EbldBld& E, const EbldModel& M, int k, float now)
{
    EbXf X;
    ebxf_id(X);
    const EbldPX& P = M.px[k];
    const double T = ebld_loop_T(E, M, k, now);
    for (size_t i = 0; i < P.mo.size(); i++) {
        const EbldMotion& m = P.mo[i];
        float f, w;
        int tk;
        EbldLoopCache* c = &E.lc[(size_t)M.motion0[k] + i];
        const float v = ebld_loop_value(m, T, (double)P.seed + (double)i * 17.0, c, &f, &w, &tk);
        EbXf D;
        if (m.type == 0) {
            ebxf_turn(D, m.pivot, m.axis, v * (EBLD_PI / 180.0f));
        } else {
            ebxf_id(D);
            for (int c3 = 0; c3 < 3; c3++) D.t[c3] = m.axis[c3] * v;
        }
        X = ebxf_mul(D, X);                   /* this motion after those before it */
    }
    return X;
}

/* WHERE A HAND OF NOD'S GATE OPENS, in world cells at ground level: the middle of the
   pieces its intact door clip moves (the gate's two leaves) under the remastered model
   standing on building `b`, which is centred on its footprint. A trained soldier is drawn
   coming out of it (hand_exit_*). False when the Hand of Nod draws no remastered model with
   a door (Classic, the cartridge's look, --noebld, an authored model3d): the soldier is
   then drawn where the engine puts him. */
bool ebld_gate_of(const EbldModel& M, float wx, float wz, float* x, float* z)
{
    if (M.clipIntact < 0 || M.clip[M.clipIntact].idle) return false;
    const EbldSet& S = M.set[EBS_INTACT];
    double sx = 0.0, sz = 0.0;
    int n = 0;
    for (size_t k = 0; k < S.piece.size() && k < M.moveOf.size(); k++) {
        const int mv = M.moveOf[k];
        if (mv < 0 || M.move[mv].kind != EBV_CLIP) continue;
        sx += S.piece[k].c[0];
        sz += S.piece[k].c[2];
        n++;
    }
    if (!n) return false;
    *x = wx + (float)(sx / n) * MODEL_SCALE;
    *z = wz + (float)(sz / n) * MODEL_SCALE;
    return true;
}

/* WHERE A STANDING CUT PIECE IS, as a placement of its rest pose: turned with its turning
   part, moved by its loops (and those carrying it), or bent about its hinge, in the stage
   the building is in. False: it stands at rest, unmoved. The turn is the intact model's
   own at the same moment, so the switch to the cut model shows no jump. */
bool ebld_stand_xf(const EbldBld& E, const EbldModel& M, int k, float now, EbXf* out)
{
    if (k < 0 || k >= (int)M.px.size()) return false;
    const EbldPX& P = M.px[k];
    bool moved = false;
    EbXf X;
    ebxf_id(X);
    /* THE WEAPONS FACTORY'S DAMAGED DOOR: a door piece on the cut's clip at the door's
       frame, after its own loops (no turning part carries either panel) */
    if (ebld_door_piece(E, M, k)) {
        const EbldClip& C = M.clip[M.clipCut];
        if (ebld_ra_motion(M))
            ebld_clip_xf_at(C, ebld_ra_drive_frame(E, M, g_tickAlpha), M.clipPart[k], &X);
        else
            ebld_clip_xf(C, ebld_clip_frame(C, E.doorF, 0.0), M.clipPart[k], &X);
        if (ebld_loops_now(E, M, k)) X = ebxf_mul(X, ebld_loop_chain(E, M, k, now, 0));
        *out = X;
        return true;
    }
    /* A PIECE OF A CLIP'S PART (version 6): held, its INTACT part at the intact frame on
       show, so the first hit shows no jump; damaged, its part of the cut's own loop */
    if (k < (int)M.clipPart.size() && M.clipPart[k] >= 0
        && (E.stage == EB_HELD || E.stage == EB_DAMAGED)) {
        if (ebld_hand_door(E, M) && M.clipIPart[k] >= 0) {
            /* A HAND OF NOD'S GATE, hit or damaged: its leaves are the intact door clip's
               parts at the frame its door shows (hand_door_at), as the intact model draws
               them, so a soldier trained in the damaged building still comes out through
               an open gate. The cut clip's own loop is the lab's demonstration only. */
            const EbldClip& C = M.clip[M.clipIntact];
            ebld_clip_xf(C, ebld_clip_frame(C, hand_door_at(E.id, now) * (float)(C.frames - 1),
                                            0.0),
                         M.clipIPart[k], &X);
        } else if (E.stage == EB_DAMAGED && M.clipCut >= 0) {
            const EbldClip& C = M.clip[M.clipCut];
            ebld_clip_xf(C, ebld_clip_tick(C, E.clipI0, E.damagedTick, now), M.clipPart[k], &X);
        } else if (M.clipIntact >= 0) {
            const EbldClip& C = M.clip[M.clipIntact];
            ebld_clip_xf(C, ebld_clip_frame(C, E.animF, ebld_idle_t(now, E.idlePhase)),
                         M.clipIPart[k], &X);
        }
        *out = X;
        return true;
    }
    if (ebld_loops_now(E, M, k)) {
        X = ebld_loop_chain(E, M, k, now, 0);
        moved = true;
    } else if ((P.flags & EBQ_BEND) && E.stage == EB_DAMAGED) {
        /* quickly, then settling: 1 - (1 - k)^3 of its angle over its seconds */
        float kk = ((now - (float)E.damagedTick) / 15.0f) / P.bend[7];
        if (kk < 0.0f) kk = 0.0f;
        if (kk > 1.0f) kk = 1.0f;
        const float e = 1.0f - (1.0f - kk) * (1.0f - kk) * (1.0f - kk);
        ebxf_turn(X, P.bend, P.bend + 3, P.bend[6] * (EBLD_PI / 180.0f) * e);
        moved = true;
    }
    const int sp = ebld_turn_of(M, k);
    if (sp >= 0) {
        const EbldMove& mv = M.move[sp];
        EbXf S;
        ebxf_turn(S, mv.a, mv.a + 3, ebld_move_angle(mv, E.face, now));
        X = ebxf_mul(S, X);
        moved = true;
    }
    if (moved) *out = X;
    return moved;
}

/* Whether a piece moves while it stands in this stage (so it cannot join a run). */
bool ebld_stand_moves(const EbldBld& E, const EbldModel& M, int k)
{
    const EbldPX& P = M.px[k];
    if (k < (int)M.clipPart.size() && M.clipPart[k] >= 0
        && (E.stage == EB_HELD || E.stage == EB_DAMAGED))
        return true;
    return P.spin >= 0 || ebld_loops_now(E, M, k)
        || ((P.flags & EBQ_BEND) && E.stage == EB_DAMAGED) || ebld_turn_of(M, k) >= 0;
}

/* A standing piece's centre and turn in the world: where a body taking it over starts,
   and where an emitter riding it is. */
void ebld_stand_world(const EbldBld& E, const EbldModel& M, int k, float now,
                             float* p, float* R)
{
    const EbldPiece& P = M.set[EBS_CUT].piece[k];
    EbXf X;
    if (!ebld_stand_xf(E, M, k, now, &X)) {
        ebld_rest_pos(E, P, p);
        for (int i = 0; i < 9; i++) R[i] = (i % 4 == 0) ? 1.0f : 0.0f;
        return;
    }
    float c[3];
    for (int i = 0; i < 3; i++)
        c[i] = X.R[i * 3] * P.c[0] + X.R[i * 3 + 1] * P.c[1] + X.R[i * 3 + 2] * P.c[2] + X.t[i];
    p[0] = E.wx + c[0] * MODEL_SCALE;
    p[1] = E.ground + c[1] * MODEL_SCALE;
    p[2] = E.wz + c[2] * MODEL_SCALE;
    for (int i = 0; i < 9; i++) R[i] = X.R[i];
}

/* The ground at (x, z) for a point at height yq (world cells): its height, the normal to
   use (n, when it is not the terrain's) and which ground it is, 0 terrain, 1 slab, 2 the
   standing building. */
float ebld_ground_at(const EbldGround& G, float x, float z, float yq, bool support,
                            float* n, int* kind)
{
    float g = efx_ground(x, z);
    *kind = 0;
    if (G.slab && x >= G.x0 && x <= G.x1 && z >= G.z0 && z <= G.z1 && G.top > g) {
        g = G.top;
        *kind = 1;
    }
    if (support && G.sup) {
        float sy = 0.0f;
        if (ebld_support_at(*G.sup, (x - G.ax) / MODEL_SCALE, (z - G.az) / MODEL_SCALE,
                            (yq - G.ay) / MODEL_SCALE, &sy, n)) {
            sy = G.ay + sy * MODEL_SCALE;
            if (sy > g) { g = sy; *kind = 2; }
        }
    }
    return g;
}

void ebld_ground_of(const EbldBld& E, const EbldModel& M, EbldGround& G)
{
    const bool shards = (E.stage == EB_WRECKED && M.nset == EBS_N);
    const int set = shards ? EBS_DESTROYED : EBS_CUT;
    const EbldSet& S = M.set[set];
    const bool rest = (M.flags & EBX_REST) != 0;
    /* THE WRECK'S SHARDS land on the terrain and on what of the wreck stays (its slab, a
       floor), never on the standing building, which is gone: it became the shards */
    G.slab = (shards || !rest) && S.hasSlab && !(E.stage == EB_WRECKED && E.sinking);
    const float hw = 0.5f * M.param[EBP_FOOT_W], hh = 0.5f * M.param[EBP_FOOT_H];
    G.x0 = E.wx - hw; G.x1 = E.wx + hw;
    G.z0 = E.wz - hh; G.z1 = E.wz + hh;
    G.top = E.ground + S.slabTop * MODEL_SCALE;
    G.sup = (rest && M.sup.on && !shards) ? &M.sup : NULL;
    G.ax = E.wx; G.az = E.wz; G.ay = E.ground;
}

void ebld_body_tick(EbldBody& B, const EbldPiece& P, const EbldPX* X,
                           const EbldGround& G)
{
    for (int i = 0; i < 3; i++) B.pp[i] = B.p[i];
    for (int i = 0; i < 4; i++) B.pq[i] = B.q[i];
    if (!B.live || B.asleep || B.pinned) return;
    const float h = 1.0f / (15.0f * 4.0f);
    float sz = P.size * MODEL_SCALE;
    if (sz < 0.02f) sz = 0.02f;
    const bool ball = X && (X->flags & EBQ_BALL);
    const float br = ball ? X->ball[0] : 0.0f;
    const float invI = ball ? 1.0f / (0.4f * br * br) : 6.0f / (sz * sz);
    const float rest = ball ? X->ball[1] : 0.2f;
    const float mu = ball ? 0.7f : 0.6f;
    const float angDamp = ball ? X->ball[2] : 0.3f;
    const bool support = (B.ghost <= 0);
    /* a piece the file gave no hull still touches the ground at its centre */
    const int nh = ball ? 1 : (P.nhull > 0 ? P.nhull : 1);
    for (int sub = 0; sub < 4; sub++) {
        B.v[1] += -6.0f * h;
        for (int i = 0; i < 3; i++) B.p[i] += B.v[i] * h;
        eb_qspin(B.q, B.w, h);
        float R[9];
        eb_qmat(B.q, R);
        float r[16][3], pen[16], sn[16][3];
        int gk[16];
        float maxPen = 0.0f;
        const float fell = 0.02f + (B.v[1] < 0.0f ? -B.v[1] * h : 0.0f);
        for (int k = 0; k < nh; k++) {
            float hp[3] = { 0.0f, 0.0f, 0.0f };
            if (ball) {
                r[k][0] = 0.0f; r[k][1] = -br; r[k][2] = 0.0f;
            } else {
                if (P.nhull > 0)
                    for (int c = 0; c < 3; c++) hp[c] = P.hull[k][c] * MODEL_SCALE;
                eb_mulv(R, hp, r[k]);
            }
            const float wx = B.p[0] + r[k][0], wy = B.p[1] + r[k][1], wz = B.p[2] + r[k][2];
            pen[k] = ebld_ground_at(G, wx, wz, wy + fell, support, sn[k], &gk[k]) - wy;
            if (pen[k] > maxPen) maxPen = pen[k];
        }
        if (maxPen > 0.0f) {
            B.p[1] += maxPen;
            /* the contact set: every point that was in the ground, with its normal, its
               effective mass along it, the velocity it arrived with (for the bounce) and
               the impulses it has taken so far */
            int nc = 0;
            float cr[16][3], cn[16][3], ck[16], cv0[16], cl[16], cf[16][3];
            for (int k = 0; k < nh; k++) {
                if (pen[k] <= 0.0f) continue;
                float* n = cn[nc];
                n[0] = 0.0f; n[1] = 1.0f; n[2] = 0.0f;
                if (gk[k] == 0) {
                    const float px = B.p[0] + r[k][0], pz = B.p[2] + r[k][2], e = 0.25f;
                    const float gx = (efx_ground(px + e, pz) - efx_ground(px - e, pz)) / (2 * e);
                    const float gz = (efx_ground(px, pz + e) - efx_ground(px, pz - e)) / (2 * e);
                    const float L = sqrtf(gx * gx + 1.0f + gz * gz);
                    n[0] = -gx / L; n[1] = 1.0f / L; n[2] = -gz / L;
                } else if (gk[k] == 2) {
                    n[0] = sn[k][0]; n[1] = sn[k][1]; n[2] = sn[k][2];
                }
                for (int c = 0; c < 3; c++) cr[nc][c] = r[k][c];
                float rn[3], wr[3];
                eb_cross(cr[nc], n, rn);
                ck[nc] = 1.0f + invI * (rn[0] * rn[0] + rn[1] * rn[1] + rn[2] * rn[2]);
                eb_cross(B.w, cr[nc], wr);
                cv0[nc] = (B.v[0] + wr[0]) * n[0] + (B.v[1] + wr[1]) * n[1] + (B.v[2] + wr[2]) * n[2];
                cl[nc] = 0.0f;
                cf[nc][0] = cf[nc][1] = cf[nc][2] = 0.0f;
                nc++;
            }
            /* NORMAL IMPULSES, iterated with the running total held at or above zero, so a
               corner that was pushed too hard can hand some back: that is what lets a flat
               piece resting on several corners settle instead of rocking on them */
            for (int it = 0; it < 8; it++)
                for (int k = 0; k < nc; k++) {
                    float wr[3], rn[3];
                    eb_cross(B.w, cr[k], wr);
                    const float vn = (B.v[0] + wr[0]) * cn[k][0] + (B.v[1] + wr[1]) * cn[k][1]
                                   + (B.v[2] + wr[2]) * cn[k][2];
                    const float e = (-cv0[k] > 0.3f) ? rest : 0.0f;
                    const float target = (cv0[k] < 0.0f) ? -e * cv0[k] : 0.0f;
                    float nl = cl[k] + (target - vn) / ck[k];
                    if (nl < 0.0f) nl = 0.0f;
                    const float d = nl - cl[k];
                    cl[k] = nl;
                    if (d == 0.0f) continue;
                    eb_cross(cr[k], cn[k], rn);
                    for (int c = 0; c < 3; c++) {
                        B.v[c] += d * cn[k][c];
                        B.w[c] += invI * d * rn[c];
                    }
                }
            /* FRICTION, likewise accumulated, the total at each point held inside mu
               times the normal impulse that point took */
            for (int it = 0; it < 4; it++)
                for (int k = 0; k < nc; k++) {
                    if (cl[k] <= 0.0f) continue;
                    float wr[3], vp[3], vt[3];
                    eb_cross(B.w, cr[k], wr);
                    for (int c = 0; c < 3; c++) vp[c] = B.v[c] + wr[c];
                    const float vn = vp[0] * cn[k][0] + vp[1] * cn[k][1] + vp[2] * cn[k][2];
                    for (int c = 0; c < 3; c++) vt[c] = vp[c] - vn * cn[k][c];
                    const float tl = sqrtf(vt[0] * vt[0] + vt[1] * vt[1] + vt[2] * vt[2]);
                    if (tl < 1e-7f) continue;
                    float t[3], rt[3];
                    for (int c = 0; c < 3; c++) t[c] = vt[c] / tl;
                    eb_cross(cr[k], t, rt);
                    const float kt = 1.0f + invI * (rt[0] * rt[0] + rt[1] * rt[1] + rt[2] * rt[2]);
                    float nf[3];
                    for (int c = 0; c < 3; c++) nf[c] = cf[k][c] - t[c] * (tl / kt);
                    const float fl = sqrtf(nf[0] * nf[0] + nf[1] * nf[1] + nf[2] * nf[2]);
                    const float lim = mu * cl[k];
                    if (fl > lim && fl > 0.0f)
                        for (int c = 0; c < 3; c++) nf[c] *= lim / fl;
                    float d[3], rd[3];
                    for (int c = 0; c < 3; c++) { d[c] = nf[c] - cf[k][c]; cf[k][c] = nf[c]; }
                    eb_cross(cr[k], d, rd);
                    for (int c = 0; c < 3; c++) {
                        B.v[c] += d[c];
                        B.w[c] += invI * rd[c];
                    }
                }
            for (int c = 0; c < 3; c++) B.w[c] *= 0.98f;
        }
        for (int c = 0; c < 3; c++) {
            B.v[c] *= (1.0f - 0.05f * h);
            B.w[c] *= ball ? (1.0f - angDamp * h) : (1.0f - 0.3f * h);
        }
        const float sp = sqrtf(B.v[0] * B.v[0] + B.v[1] * B.v[1] + B.v[2] * B.v[2]);
        if (sp > 6.0f)
            for (int c = 0; c < 3; c++) B.v[c] *= 6.0f / sp;
    }
    if (B.ghost > 0) B.ghost--;
    /* a body the arithmetic has lost goes back to where it was and stops */
    bool ok = true;
    for (int c = 0; c < 3; c++)
        if (!ebld_finite(B.p[c]) || !ebld_finite(B.v[c]) || !ebld_finite(B.w[c])) ok = false;
    for (int c = 0; c < 4; c++) if (!ebld_finite(B.q[c])) ok = false;
    if (!ok) {
        for (int c = 0; c < 3; c++) { B.p[c] = B.pp[c]; B.v[c] = B.w[c] = 0.0f; }
        for (int c = 0; c < 4; c++) B.q[c] = B.pq[c];
        B.asleep = true;
        return;
    }
    const float sp = sqrtf(B.v[0] * B.v[0] + B.v[1] * B.v[1] + B.v[2] * B.v[2]);
    const float wl = sqrtf(B.w[0] * B.w[0] + B.w[1] * B.w[1] + B.w[2] * B.w[2]);
    if (sp < 0.02f && wl < 0.05f) {
        if (++B.still >= 10) {
            B.asleep = true;
            for (int c = 0; c < 3; c++) B.v[c] = B.w[c] = 0.0f;
        }
    } else {
        B.still = 0;
    }
}

void ebld_sea_splash(const EbldModel& M, float x, float y, float z, unsigned key)
{
    for (int b = 0; b < 3; b++) {
        const float* f = &M.param[(size_t)EBP_SEA_BURST + (size_t)b * EBP_SEA_BN];
        const int src = (int)f[0], n = (int)(f[1] + 0.5f);
        if (src < 0 || n <= 0) continue;
        unsigned char sheet = 0, sys = 6;
        if (src == 0) {
            /* the steam sheet, as a building's own steam is drawn; without it, the smoke */
            sheet = efx_src_sheet("LandingSmoke");
            sys = sheet ? 1 : 6;
        } else if (src == 5) {
            sys = 0;                                  /* the glow's own sheet */
        }
        for (int i = 0; i < n; i++) {
            const unsigned h = efx_hash(0x5345410Au, key, (unsigned)b, (unsigned)i);
            const float a = 2.0f * EBLD_PI * eb_r(h, 0), d = f[2] * sqrtf(eb_r(h, 1));
            /* thrown up and out: a direction on the upper half, steeper than flat */
            const float az = 2.0f * EBLD_PI * eb_r(h, 2), up = 0.4f + 0.6f * eb_r(h, 3);
            const float out = sqrtf(1.0f - up * up);
            const float v[3] = { f[7] + cosf(az) * out * f[10], f[8] + up * f[10],
                                 f[9] + sinf(az) * out * f[10] };
            const float life = f[3] + eb_r(h, 4) * (f[4] - f[3]);
            int lt = (int)(life * 15.0f + 0.5f);
            if (lt < 1) lt = 1;
            float vm = 1.0f, rise = -f[12];
            const float kL = f[11] * life;
            if (f[11] > 0.0f && kL > 1e-4f) {
                const float ex = expf(-kL);
                vm = (1.0f - ex) / kL;
                rise = 2.0f * (rise / f[11]) * (life - (1.0f - ex) / f[11]) / (life * life);
            }
            EfxPart q;
            memset(&q, 0, sizeof q);
            q.x = x + d * cosf(a); q.y = y; q.z = z + d * sinf(a);
            q.sx = q.x; q.sy = q.y; q.sz = q.z;
            q.vx = v[0] * vm / 15.0f; q.vy = v[1] * vm / 15.0f; q.vz = v[2] * vm / 15.0f;
            q.ay = rise / 225.0f;
            q.hw = 0.5f * f[5];
            q.grow = 0.5f * (f[6] - f[5]) / (float)lt;
            q.life = (short)lt;
            q.sys = sys;
            const float al = f[16] < 0.0f ? 0.0f : (f[16] > 1.0f ? 1.0f : f[16]);
            const unsigned char aa = (unsigned char)(al * 255.0f + 0.5f);
            const float fd = f[17] > 0.01f ? f[17] : 0.2f;
            int ar = (int)((float)aa / (fd * (float)lt) + 0.5f);
            q.arate = (unsigned char)(ar < 1 ? 1 : (ar > 255 ? 255 : ar));
            q.r = (unsigned char)f[13]; q.g = (unsigned char)f[14]; q.b = (unsigned char)f[15];
            q.a = aa;
            q.seed = h;
            q.sheet = sheet;
            efx_push(q);
        }
    }
}

bool g_ebldAwayRun = false;

/* Whether a body has just come down on the water: it goes in. Called after its tick. */
void ebld_body_sea_in(const EbldBld& E, const EbldModel& M, EbldBody& B, const EbldPiece& P,
                             const EbldGround& G, int frame, long long key, int idx)
{
    if (!M.sea || !g_raModule || B.wet || !B.live || B.pinned) return;
    if (!evhc_cell_wet(B.p[0], B.p[2])) return;
    float sz = 0.5f * P.size * MODEL_SCALE;
    if (sz < 0.02f) sz = 0.02f;
    const float sea = efx_ground(B.p[0], B.p[2]);
    if (B.p[1] - sz > sea + 0.02f) return;            /* still in the air */
    float n[3];
    int kind = 0;
    const float g = ebld_ground_at(G, B.p[0], B.p[2], B.p[1] + sz, B.ghost <= 0, n, &kind);
    if (kind != 0 && g > sea + 0.01f) return;          /* on the deck, the slab: it lies there */
    B.wet = frame + 1;
    B.asleep = false;
    /* (no splash for a piece that went in while Enhanced was off: that happened unseen) */
    if (g_efxPoolLive && !g_ebldAwayRun)
        ebld_sea_splash(M, B.p[0], sea, B.p[2], (unsigned)(key * 977 + idx));
    printf("EBLDSEA|in|%s|key=%lld|piece=%d|frame=%d|x=%.3f|z=%.3f|sea=%.3f\n", E.type, key, idx,
           frame, B.p[0], B.p[2], sea);
}

/* One tick of a body in the water. */
void ebld_body_sea_tick(const EbldBld& E, const EbldModel& M, EbldBody& B, const EbldPiece& P,
                               int frame, long long key, int idx)
{
    for (int i = 0; i < 3; i++) B.pp[i] = B.p[i];
    for (int i = 0; i < 4; i++) B.pq[i] = B.q[i];
    if (B.sunk) return;
    const float dt = 1.0f / 15.0f;
    const float kv = expf(-M.param[EBP_SEA_DRAG] * dt), kw = expf(-M.param[EBP_SEA_SPIN] * dt);
    B.v[0] *= kv; B.v[2] *= kv;
    for (int c = 0; c < 3; c++) B.w[c] *= kw;
    /* (down at the sinking speed, eased into it over the first half second) */
    const float t = (float)(frame + 1 - B.wet) * dt;
    const float sink = M.param[EBP_SEA_SINK] * (t < 0.5f ? t / 0.5f : 1.0f);
    B.v[1] = -sink;
    for (int c = 0; c < 3; c++) B.p[c] += B.v[c] * dt;
    eb_qspin(B.q, B.w, dt);
    float sz = 0.5f * P.size * MODEL_SCALE;
    if (sz < 0.02f) sz = 0.02f;
    if (B.p[1] + sz < efx_ground(B.p[0], B.p[2]) - M.param[EBP_SEA_DEPTH]) {
        B.sunk = true;
        B.asleep = true;
        printf("EBLDSEA|gone|%s|key=%lld|piece=%d|frame=%d\n", E.type, key, idx, frame);
    }
}

int ebld_hit_zone(const EbldBld& E, const SimObject& o, int k,
                         const std::vector<EfxBullet>& gone, const char** how)
{
    const float hx = 0.5f * (float)E.fw, hz = 0.5f * (float)E.fh;
    /* a. the bullets that vanished beside it, nearest first, then by id */
    {
        std::vector<EbldVanished> cand;
        for (size_t i = 0; i < gone.size(); i++) {
            const float dx = gone[i].wx - o.ex, dz = gone[i].wz - o.ez;
            if (fabsf(dx) > hx + 1.5f || fabsf(dz) > hz + 1.5f) continue;
            EbldVanished v;
            v.x = dx; v.z = dz; v.d = dx * dx + dz * dz;
            v.face = gone[i].face; v.id = gone[i].id;
            cand.push_back(v);
        }
        if (!cand.empty()) {
            for (size_t i = 1; i < cand.size(); i++)
                for (size_t j = i; j > 0; j--) {
                    const EbldVanished& a = cand[j - 1];
                    const EbldVanished& b = cand[j];
                    if (a.d < b.d || (a.d == b.d && a.id <= b.id)) break;
                    std::swap(cand[j - 1], cand[j]);
                }
            /* several shells landing in one tick each take their own side */
            const EbldVanished& v = cand[(size_t)k % cand.size()];
            *how = "bullet";
            if (fabsf(v.x) <= hx && fabsf(v.z) <= hz) {
                /* inside the footprint: where it came from is behind its heading
                   (face 0 north, clockwise; north is -z) */
                const float a = (float)v.face * (2.0f * EBLD_PI / 256.0f);
                return ebld_zone_of(-sinf(a), cosf(a));
            }
            return ebld_zone_of(v.x, v.z);
        }
    }
    /* b. the things aiming at it */
    {
        const int tcell = o.tcy * g_brainStride + o.tcx;
        int best = -1;
        float bd = 0.0f;
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& a = g_objects[i];
            if (a.tar != tcell || a.tar < 0 || a.limbo) continue;
            if (a.kind == o.kind && a.id == o.id) continue;
            const float dx = a.ex - o.ex, dz = a.ez - o.ez, d = dx * dx + dz * dz;
            if (best >= 0) {
                const SimObject& b = g_objects[best];
                if (d > bd) continue;
                if (d == bd && ((int)a.kind > (int)b.kind
                                || ((int)a.kind == (int)b.kind && a.id > b.id))) continue;
            }
            best = (int)i;
            bd = d;
        }
        if (best >= 0 && bd > 1e-6f) {
            *how = "attacker";
            return ebld_zone_of(g_objects[best].ex - o.ex, g_objects[best].ez - o.ez);
        }
    }
    /* c. a newborn explosion near it, off its centre */
    {
        int best = -1;
        float bd = 0.0f;
        for (size_t i = 0; i < g_efxAnims.size(); i++) {
            const EfxAnim& an = g_efxAnims[i];
            if (efx_classify(an.name) != EFXC_EXPLOSION || an.attref >= 0) continue;
            std::map<std::string, std::set<int> >::const_iterator pv = g_efxLivePrev.find(an.name);
            if (pv != g_efxLivePrev.end() && pv->second.count(an.id)) continue;
            const float dx = an.wx - o.ex, dz = an.wz - o.ez, d = dx * dx + dz * dz;
            if (d <= 0.09f) continue;
            if (fabsf(dx) > hx + 1.5f || fabsf(dz) > hz + 1.5f) continue;
            if (best >= 0 && (d > bd || (d == bd && an.id > g_efxAnims[best].id))) continue;
            best = (int)i;
            bd = d;
        }
        if (best >= 0) {
            *how = "anim";
            return ebld_zone_of(g_efxAnims[best].wx - o.ex, g_efxAnims[best].wz - o.ez);
        }
    }
    if (E.lastZone >= 0) { *how = "last"; return E.lastZone; }
    *how = "default";
    return 6;
}

/* ---- the three launches ------------------------------------------------------------ */
/* ONE CHIP OFF THE STRUCK SIDE, thrown back toward it. The struck zone's own chips go
   first, else the nearest zone that still has one; among equals the lowest piece.
   WITH THE REST FLAG, as the lab throws it now: the throw is blended with the way the
   chip's own outer surface faces, so a neighbouring zone's chip running along its own
   wall does not catch the edge of its hole, it passes through the building for a moment
   (0.15 s) as it leaves, and its spin is the lab's (7 and 4 rad/s either way). A chip
   carved from a turning part leaves from where the part has turned it. */
int ebld_launch_chip(EbldBld& E, const EbldModel& M, int zone, int frame, int k,
                            unsigned key)
{
    const EbldSet& S = M.set[EBS_CUT];
    int best = -1, bd = 9;
    for (size_t i = 0; i < S.piece.size(); i++) {
        const EbldPiece& P = S.piece[i];
        if (!(P.flags & EBF_CHIP) || E.launched[i]) continue;
        const int a = (P.zone - zone + 8) % 8, b = (zone - P.zone + 8) % 8;
        const int d = a < b ? a : b;
        if (d < bd) { bd = d; best = (int)i; }
    }
    if (best < 0) return -1;
    const EbldPiece& P = S.piece[best];
    E.launched[best] = 1;
    E.chips++;
    EbldBody& B = E.cut[best];
    float R[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
    const bool rest = (M.flags & EBX_REST) != 0;
    if (rest) {
        ebld_body_from_stand(E, M, best, (float)frame, B, R);
    } else {
        float p[3];
        const float q[4] = { 1.0f, 0.0f, 0.0f, 0.0f };
        ebld_rest_pos(E, P, p);
        ebld_body_at(B, p, q);
    }
    const unsigned h1 = efx_hash(0x45424843u, key, (unsigned)frame, (unsigned)(best | (k << 16)));
    const unsigned h2 = efx_hash(h1, 0x9E3779B9u, (unsigned)best, key);
    const float a = (float)zone * (EBLD_PI / 4.0f);
    float Dx = cosf(a), Dz = -sinf(a);
    if (rest && (M.px[best].flags & EBQ_FACING)) {
        float o[3];
        eb_mulv(R, P.push, o);
        float bx = Dx + o[0], bz = Dz + o[2];
        float L = sqrtf(bx * bx + bz * bz);
        if (L < 0.3f) {
            bx = o[0]; bz = o[2];
            L = sqrtf(bx * bx + bz * bz);
        }
        if (L > 1e-6f) { Dx = bx / L; Dz = bz / L; }
    }
    const float sp = 1.8f + 1.0f * eb_r(h1, 0);
    B.v[0] = Dx * sp + (eb_r(h1, 2) - 0.5f) * 0.6f;
    B.v[1] = 1.6f + 1.0f * eb_r(h1, 1);
    B.v[2] = Dz * sp + (eb_r(h1, 3) - 0.5f) * 0.6f;
    for (int c = 0; c < 3; c++) B.w[c] = (eb_r(h2, c) - 0.5f) * (rest && c == 1 ? 8.0f : 14.0f);
    if (rest) B.ghost = 2;                    /* 0.15 s */
    return best;
}

/* The level the fill stands at now, pack units y, from the owner's store (or the file's
   rest level when the engine has not said), sunk by its drain once the building has
   broken: from where it stood then, toward the breach's foot, and never rising again.
   -1e30 when the model has no fill. */
float ebld_fill_y(const EbldBld& E, const EbldModel& M, float now, float* frac)
{
    *frac = 0.0f;
    for (size_t i = 0; i < M.liquid.size(); i++) {
        const EbldLiquid& L = M.liquid[i];
        if (L.kind != EBL_FILL) continue;
        const float f = E.fillF < 0.0f ? L.rest : E.fillF;
        *frac = f;
        float h = L.a + (L.b - L.a) * f;
        if (E.stage == EB_DAMAGED) {
            const float T = L.seconds > 0.01f ? L.seconds : 0.01f;
            float k = ((now - (float)E.damagedTick) / 15.0f) / T;
            if (k < 0.0f) k = 0.0f;
            if (k > 1.0f) k = 1.0f;
            const float d = L.c, up = E.fillH0 - d > 0.0f ? E.fillH0 - d : 0.0f;
            const float s = d + up * powf(1.0f - k, 1.6f);
            if (s < h) h = s;
        }
        return h;
    }
    return -1.0e30f;
}

/* THE DAMAGE PULSE: a collapse, not an explosion. Every loose piece gets a short shove
   the way its outer surface faces, stronger near the middle, and a small lift that grows
   with its height, so the pieces topple and fall around the building. A piece with a
   shove of its own in the cut spec (PUSH) takes that instead, each component within 15%
   of it, and passes through the building for its ghost moment; a piece of a turning part
   falls from where the part had turned it, its shove turned with it.
   `mode`: 0 live (the camera jolts at half a death's strength), 1 first seen already below
   half (nothing jolts, the water long gone, the fires already burning, the loops and bends
   long begun), 2 at a death from above half, with no DESTROYED set (the death jolts; the
   pulse is what breaks it). */
int ebld_enter_damaged(EbldBld& E, const EbldModel& M, int frame, long long lkey,
                              int mode)
{
    const unsigned key = (unsigned)lkey;
    const EbldSet& S = M.set[EBS_CUT];
    const bool rest = (M.flags & EBX_REST) != 0;
    int n = 0;
    /* the fill's level as it broke, before the stage changes under it */
    {
        float fr = 0.0f;
        E.fillH0 = ebld_fill_y(E, M, (float)frame, &fr);
    }
    for (size_t i = 0; i < S.piece.size(); i++) {
        const EbldPiece& P = S.piece[i];
        if (P.flags & (EBF_FIXED | EBF_CHIP | EBF_WATER | EBF_WATERFALL)) continue;
        /* a piece that bends stays attached and turns about its hinge instead */
        if (M.px[i].flags & EBQ_BEND) continue;
        EbldBody& B = E.cut[i];
        if (B.live) continue;
        const EbldPX& X = M.px[i];
        float R[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
        if (rest) {
            ebld_body_from_stand(E, M, (int)i, (float)frame, B, R);
        } else {
            float p[3];
            const float q[4] = { 1.0f, 0.0f, 0.0f, 0.0f };
            ebld_rest_pos(E, P, p);
            ebld_body_at(B, p, q);
        }
        const unsigned h1 = efx_hash(0x45424450u, key, (unsigned)frame, (unsigned)i);
        const unsigned h2 = efx_hash(h1, 0x7F4A7C15u, (unsigned)i, key);
        if (X.flags & EBQ_PUSH) {
            const unsigned h3 = efx_hash(h2, 0x50555348u, (unsigned)i, key);
            float v[3], w[3];
            for (int c = 0; c < 3; c++) {
                v[c] = X.v[c] * (0.85f + 0.3f * eb_r(h1, c));
                w[c] = X.w[c] * (0.85f + 0.3f * eb_r(h3, c));
            }
            eb_mulv(R, v, B.v);
            eb_mulv(R, w, B.w);
            B.ghost = (int)(X.ghost * 15.0f + 0.5f);
        } else {
            float push[3] = { P.push[0], P.push[1], P.push[2] };
            if (rest) eb_mulv(R, P.push, push);
            float cx = B.p[0] - E.wx, cz = B.p[2] - E.wz;
            float dist = rest ? sqrtf(cx * cx + cz * cz)
                              : sqrtf(P.c[0] * P.c[0] + P.c[2] * P.c[2]) * MODEL_SCALE;
            if (dist < 0.15f) dist = 0.15f;
            const float kk = 0.45f / (0.5f + dist);
            B.v[0] = push[0] * kk * (0.7f + 0.6f * eb_r(h1, 0));
            B.v[2] = push[2] * kk * (0.7f + 0.6f * eb_r(h1, 1));
            B.v[1] = 0.25f + 0.45f * eb_r(h1, 2) + 0.3f * (P.c[1] * MODEL_SCALE);
            for (int c = 0; c < 3; c++)
                B.w[c] = (eb_r(h2, c) - 0.5f) * (rest && c == 1 ? 2.0f : 4.0f);
        }
        n++;
    }
    /* THE DAMAGED LOOP starts at the tick nearest the intact frame on show (version 6) */
    if (M.clipCut >= 0)
        E.clipI0 = ebld_clip_start(M.clip[M.clipCut], E.animF < 0.0f ? 0.0f : floorf(E.animF));
    E.stage = EB_DAMAGED;
    E.damagedTick = frame;
    E.drainTick = frame;
    for (int z = 0; z < 8; z++) E.want[z] = E.cur[z] = E.curPrev[z] = 1.0f;
    for (size_t e = 0; e < E.acc.size(); e++) E.acc[e] = 0.0f;
    ebld_emit_reset(E, M);
    if (mode == 1) {
        /* first seen already below half: no jolt, the water long gone, and its fires
           already burning at full rate rather than catching again */
        E.drainTick = frame - (int)(M.param[EBP_WATER_SECONDS] * 15.0f * 1.2f) - 1;
        E.damagedTick = frame - EBLD_SETTLE_TICKS;
        for (size_t i = 0; i < M.liquid.size(); i++) {
            const int back = (int)(M.liquid[i].seconds * 15.0f * 1.2f) + 1;
            if (frame - back < E.drainTick) E.drainTick = frame - back;
        }
    } else if (mode == 0) {
        /* HALF THE DEATH JOLT, and through shake_tap so repeats cannot pile up. Enhanced
           only by construction: nothing in this file runs under Classic. */
        shake_tap(0.5f * M.param[EBP_SHAKE_PER_CELL]
                  * (M.boomShake > 0.0f ? M.boomShake : (float)(E.fw > E.fh ? E.fw : E.fh)));
        cinematic_audio_note(CIN_DAMAGE, E.wx, E.wz, (float)(E.fw > E.fh ? E.fw : E.fh));
    }
    printf("EBLD|damaged|key=%lld|frame=%d|pieces=%d\n", lkey, frame, n);
    return n;
}

/* THE WRECK. With a DESTROYED set (the Power Plant): everything still standing becomes
   the destroyed shards. A shard of a piece that had already fallen starts where that
   piece lies, turned with it; every other one starts where it stood. Then a blast throws
   every shard but the slab: outward and high, an explosion this time, strong enough to
   scatter the wreck round its footprint and not across the map. The building's own death
   jolt has already fired where the death was observed, so none is added here. */
bool ebld_in_local_view(const EbldBld& entry,const EbldModel& model,bool wreck) {
    float lo[3]={1e30f,1e30f,1e30f},hi[3]={-1e30f,-1e30f,-1e30f};bool have=false;
    if(wreck) {
        const auto& pieces=model.set[model.nset==2?EBS_CUT:EBS_DESTROYED].piece;
        for(size_t i=0;i<entry.wreck.size() && i<pieces.size();i++)if(entry.wreck[i].live) {
            const auto& body=entry.wreck[i];const float radius=std::max(0.05f,pieces[i].size*MODEL_SCALE);have=true;
            for(int axis=0;axis<3;axis++){lo[axis]=std::min(lo[axis],std::min(body.p[axis],body.pp[axis])-radius);hi[axis]=std::max(hi[axis],std::max(body.p[axis],body.pp[axis])+radius);}
        }
    }
    if(!have) {
        const WorldBox box=mesh_world_box(model.mesh[EBM_INTACT],entry.wx,entry.wz,entry.face);
        if(box.ok){lo[0]=box.x0;lo[1]=box.y0;lo[2]=box.z0;hi[0]=box.x1;hi[1]=box.y1;hi[2]=box.z1;}
        else {lo[0]=entry.wx-entry.fw*0.5f;lo[1]=entry.ground;lo[2]=entry.wz-entry.fh*0.5f;hi[0]=entry.wx+entry.fw*0.5f;hi[1]=entry.ground+1.5f;hi[2]=entry.wz+entry.fh*0.5f;}
    }
    return local_viewport_box(lo,hi);
}

void ebld_view_prune() {
    for(auto& item:g_ebldBld) {
        EbldBld& entry=item.second;
        if(!entry.physicsTicket || entry.model<0 || (size_t)entry.model>=g_ebld.size())continue;
        if(ebld_in_local_view(entry,g_ebld[entry.model],true))continue;
        destruction_budget_end(entry.physicsTicket);entry.physicsTicket=0;
        entry.wreck.clear();for(auto& body:entry.cut)body.live=false;
        entry.effectsOnly=entry.sinking=entry.dropped=true;
        printf("DESTRUCTIONCAP|viewport-retire|owner=ebld|key=%lld\n",item.first);
    }
}

void ebld_enter_wrecked(EbldBld& E, const EbldModel& M, int frame, long long key)
{
    /* AN INTACT-ONLY BUILDING HAS NO WRECK. Its model stays whole for as long as the
       engine keeps the dead object (ebld_draw_object draws it), the engine's own death
       explosions and jolt play over it, and when the object is gone so is the model. What
       outlives it is the scorch, on the same timeline as a full model's: the entry is
       WRECKED with nothing left to sink or drop. The old shatter was already refused for
       it where the death was observed. */
    if (M.nset == 1) {
        E.wreck.clear();
        E.stage = EB_WRECKED;
        E.blastTick = frame;
        E.sinking = E.dropped = true;
        printf("EBLD|wreck|key=%lld|frame=%d|pieces=0\n", key, frame);
        return;
    }
    const size_t bodies=M.set[M.nset==2?EBS_CUT:EBS_DESTROYED].piece.size();
    if(E.kind==K_BUILDING && bodies) {
        destruction_view_refresh();
        if(ebld_in_local_view(E,M,false))E.physicsTicket=destruction_budget_begin(key,"ebld",frame);
        else {E.physicsTicket=0;destruction_budget_effects_only(key,"ebld",frame,"offscreen");}
        if(!E.physicsTicket) {
            E.effectsOnly=true;
            E.wreck.clear();for(auto& body:E.cut)body.live=false;
            E.stage=EB_WRECKED;E.blastTick=frame;E.sinking=E.dropped=true;
            for(auto& acc:E.acc)acc=0.0f;
            ebld_emit_reset(E,M);
            printf("EBLD|wreck|key=%lld|frame=%d|pieces=0|effects_only=1\n",key,frame);
            return;
        }
    }
    ebld_build_cut(g_ebld[E.model]);
    /* NO DESTROYED SET: the building dies as it stands. A building killed from above half
       breaks first (the damage pulse, without its jolt: the death's own jolt fires). Then
       every piece is kept where it is: one still falling goes on falling until the wreck
       starts to sink, one standing is held at the pose it has at that moment (a turning
       part stops turning, a looping one stops trying), the water and the spills go, and
       at sink_after everything sinks as it fades while the slab fades in place, as the
       Power Plant's wreck does, over the scorch. There is no blast: the engine's own death
       explosions play over it. */
    if (M.nset == 2) {
        if (E.stage != EB_DAMAGED) ebld_enter_damaged(E, M, frame, key, 2);
        const EbldSet& S = M.set[EBS_CUT];
        float fr = 0.0f;
        E.fillWreck = ebld_fill_y(E, M, (float)frame, &fr);
        if (fr <= 0.0f) E.fillWreck = -1.0e30f;
        E.wreck.resize(S.piece.size());
        int n = 0;
        for (size_t i = 0; i < S.piece.size(); i++) {
            EbldBody& B = E.wreck[i];
            if (M.liqOf[i] >= 0 && M.liquid[M.liqOf[i]].kind != EBL_FILL) {
                memset(&B, 0, sizeof B);
                B.q[0] = B.pq[0] = 1.0f;
                continue;                     /* the water and the spills go */
            }
            if (E.cut[i].live) {
                B = E.cut[i];
            } else {
                float R[9];
                ebld_body_from_stand(E, M, (int)i, (float)frame, B, R);
                B.pinned = true;
            }
            n++;
        }
        for (size_t i = 0; i < E.cut.size(); i++) E.cut[i].live = false;
        E.stage = EB_WRECKED;
        E.blastTick = frame;
        E.sinking = E.dropped = false;
        if(!n){destruction_budget_end(E.physicsTicket);E.physicsTicket=0;}
        printf("EBLD|wreck|key=%lld|frame=%d|pieces=%d\n", key, frame, n);
        return;
    }
    const EbldSet& S = M.set[EBS_DESTROYED];
    const EbldSet& C = M.set[EBS_CUT];
    const unsigned hk = (unsigned)key;
    E.wreck.resize(S.piece.size());
    for (size_t i = 0; i < S.piece.size(); i++) {
        const EbldPiece& P = S.piece[i];
        EbldBody& B = E.wreck[i];
        float p[3], q[4] = { 1.0f, 0.0f, 0.0f, 0.0f };
        const int par = P.parent;
        if (par >= 0 && par < (int)E.cut.size() && E.cut[par].live) {
            const EbldBody& PB = E.cut[par];
            float R[9], off[3], ro[3];
            eb_qmat(PB.q, R);
            for (int c = 0; c < 3; c++) off[c] = (P.c[c] - C.piece[par].c[c]) * MODEL_SCALE;
            eb_mulv(R, off, ro);
            for (int c = 0; c < 3; c++) p[c] = PB.p[c] + ro[c];
            for (int c = 0; c < 4; c++) q[c] = PB.q[c];
        } else if (par >= 0 && par < (int)M.px.size() && E.stage != EB_INTACT
                   && ebld_stand_moves(E, M, par)) {
            /* a shard of a standing piece that had moved (a turret turned to its target,
               a dish part way round, a door half shut) starts where that piece stood,
               turned with it, as the lab's wreck starts from every piece where it lies */
            float pc[3], R[9], off[3], ro[3];
            ebld_stand_world(E, M, par, (float)frame, pc, R);
            for (int c = 0; c < 3; c++) off[c] = (P.c[c] - C.piece[par].c[c]) * MODEL_SCALE;
            eb_mulv(R, off, ro);
            for (int c = 0; c < 3; c++) p[c] = pc[c] + ro[c];
            eb_matq(R, q);
        } else if (par >= 0 && par < (int)M.clipIPart.size() && E.stage == EB_INTACT
                   && M.clipIPart[par] >= 0 && M.clipIntact >= 0) {
            /* killed whole: a shard of a clip's part starts where the intact model's part
               stood at that frame (version 6: the pump's beam where it had nodded to) */
            const EbldClip& Cl = M.clip[M.clipIntact];
            EbXf X;
            ebld_clip_xf(Cl, ebld_clip_frame(Cl, E.animF, ebld_idle_t((float)frame, E.idlePhase)),
                         M.clipIPart[par], &X);
            float c3[3];
            for (int i = 0; i < 3; i++)
                c3[i] = X.R[i * 3] * P.c[0] + X.R[i * 3 + 1] * P.c[1] + X.R[i * 3 + 2] * P.c[2]
                      + X.t[i];
            p[0] = E.wx + c3[0] * MODEL_SCALE;
            p[1] = E.ground + c3[1] * MODEL_SCALE;
            p[2] = E.wz + c3[2] * MODEL_SCALE;
            eb_matq(X.R, q);
        } else if (par >= 0 && par < (int)M.px.size() && E.stage == EB_INTACT
                   && M.px[par].spin >= 0) {
            /* killed whole: a shard of a turning part starts where the intact model's
               part stood turned (its turret's facing, its fan's angle) */
            const EbldMove& mv = M.move[M.px[par].spin];
            EbXf X;
            ebxf_turn(X, mv.a, mv.a + 3, ebld_move_angle(mv, E.face, (float)frame));
            float c3[3];
            for (int i = 0; i < 3; i++)
                c3[i] = X.R[i * 3] * P.c[0] + X.R[i * 3 + 1] * P.c[1] + X.R[i * 3 + 2] * P.c[2]
                      + X.t[i];
            p[0] = E.wx + c3[0] * MODEL_SCALE;
            p[1] = E.ground + c3[1] * MODEL_SCALE;
            p[2] = E.wz + c3[2] * MODEL_SCALE;
            eb_matq(X.R, q);
        } else {
            ebld_rest_pos(E, P, p);
        }
        ebld_body_at(B, p, q);
        if (P.flags & EBF_SLAB) { B.pinned = true; continue; }
        const unsigned h1 = efx_hash(0x45424258u, hk, (unsigned)frame, (unsigned)i);
        const unsigned h2 = efx_hash(h1, 0x2545F491u, (unsigned)i, hk);
        /* outward from the death's centre: the footprint's, or (version 6) the blocked
           cells' a civilian building stands on */
        float dx = p[0] - (E.wx + M.param[EBP_BLAST_X] * MODEL_SCALE),
              dz = p[2] - (E.wz + M.param[EBP_BLAST_Z] * MODEL_SCALE);
        float dl = sqrtf(dx * dx + dz * dz);
        if (dl < 0.05f) {
            dx = eb_r(h2, 3) - 0.5f;
            dz = eb_r(h1, 3) - 0.5f;
            dl = sqrtf(dx * dx + dz * dz);
            if (dl < 1e-4f) { dx = 1.0f; dz = 0.0f; dl = 1.0f; }
        }
        dx /= dl; dz /= dl;
        const float height = p[1] - E.ground;
        const float out = 0.6f + 0.7f * eb_r(h1, 0);
        const float up = 1.5f + 1.0f * eb_r(h1, 1) + (height < 0.5f ? 0.5f - height : 0.0f);
        B.v[0] = dx * out; B.v[1] = up; B.v[2] = dz * out;
        for (int c = 0; c < 3; c++) B.w[c] = (eb_r(h2, c) - 0.5f) * 9.0f;
    }
    /* the CUT set's bodies are gone: the shards are the building now */
    for (size_t i = 0; i < E.cut.size(); i++) E.cut[i].live = false;
    E.stage = EB_WRECKED;
    E.blastTick = frame;
    E.sinking = E.dropped = false;
    for (size_t e = 0; e < E.acc.size(); e++) E.acc[e] = 0.0f;
    ebld_emit_reset(E, M);
    printf("EBLD|wreck|key=%lld|frame=%d|pieces=%d\n", key, frame, (int)S.piece.size());
    if (M.param[EBP_BLAST_X] != 0.0f || M.param[EBP_BLAST_Z] != 0.0f)
        printf("EBLD|blast|key=%lld|x=%.3f|z=%.3f\n", key,
               E.wx + M.param[EBP_BLAST_X] * MODEL_SCALE, E.wz + M.param[EBP_BLAST_Z] * MODEL_SCALE);
}

/* A FIRST-SEEN BUILDING'S PIECES ARE ALREADY LYING WHERE THEY FELL. Its chips and loose
   pieces are launched exactly as live hits would launch them and then run through the
   same solver, off screen and at once, until every one is asleep, so the first frame
   shows them at rest rather than a second collapse replayed in front of the player. Last
   tick's pose is set to this one, so nothing is lerped in from the building. */
void ebld_settle(EbldBld& E, const EbldModel& M)
{
    EbldGround G;
    ebld_ground_of(E, M, G);
    const EbldSet& S = M.set[EBS_CUT];
    for (int t = 0; t < EBLD_SETTLE_TICKS; t++) {
        bool moving = false;
        for (size_t i = 0; i < E.cut.size() && i < S.piece.size(); i++) {
            EbldBody& B = E.cut[i];
            if (!B.live || B.asleep) continue;
            ebld_body_tick(B, S.piece[i], &M.px[i], G);
            moving = true;
        }
        if (!moving) break;
    }
    for (size_t i = 0; i < E.cut.size(); i++) {
        EbldBody& B = E.cut[i];
        for (int c = 0; c < 3; c++) B.pp[c] = B.p[c];
        for (int c = 0; c < 4; c++) B.pq[c] = B.q[c];
    }
}

/* A building repaired all the way back to full strength is whole again. */
void ebld_reset_intact(EbldBld& E, const EbldModel& M, int frame)
{
    E.stage = EB_INTACT;
    E.applied = 0;
    for (int z = 0; z < 8; z++) E.want[z] = E.cur[z] = E.curPrev[z] = 0.0f;
    E.lastZone = -1;
    E.chips = 0;
    for (size_t i = 0; i < E.launched.size(); i++) E.launched[i] = 0;
    for (size_t i = 0; i < E.cut.size(); i++) E.cut[i].live = false;
    E.stageTick = frame;
    for (size_t e = 0; e < E.acc.size(); e++) E.acc[e] = 0.0f;
    ebld_emit_reset(E, M);
    for (size_t i = 0; i < E.lc.size(); i++) { E.lc[i].k = 0; E.lc[i].t = -1.0; }
}

/* ================================================================================
 * THE EMITTERS, into the existing particle pool. Each is a steady rate of particles at
 * weighted points (on a piece, riding it, or on the building), built the way the
 * cartridge's per-building emitter rows build theirs and borrowing an Enhanced sheet.
 * The pool integrates constant velocity and acceleration only, so the viewer's DRAG
 * is folded in as the constant velocity and acceleration that travel the same distance
 * over the particle's life.
 *
 * VERSION 4 adds the viewer's sparks and gates, stepped on the tick as the viewer steps
 * them per frame, and with its randomness hashed:
 *   burst     `count` particles at once, then a wait of `every` seconds (the first within
 *             the shortest wait of the start); the ramp scales the count, `rate` unused;
 *   gravity   pulling the particles down on top of `rise`; they skip off the ground;
 *   until     the emitter stops that long after its state began, easing out over
 *             until_fade before it;
 *   burst_on  a burst when the named piece's looping motion strains (its shudder weight
 *             above `above`), at most one in each try of each of its motions;
 *   fill      emits only while the building's fill holds some and stands above the
 *             height: the level now while it stands whole or held, the level it stood at
 *             when it broke once damaged;
 *   light     a flickering point light at its first point (Tier 2), flashing with each
 *             burst and gone in about a fifth of a second.
 * An emitter on a piece is born at that piece's pose: falling, turned with its turning
 * part, moved by its loops or bent; one of the intact state riding a turning part turns
 * with the intact model's part.
 * ============================================================================== */
void ebld_emit_reset(EbldBld& E, const EbldModel& M)
{
    E.es.resize(M.emit.size());
    for (size_t e = 0; e < M.emit.size(); e++) {
        EbldEmitState& S = E.es[e];
        S.next = -1.0f;
        S.syncNext = -1.0;
        S.flash = -1;                  /* (what it has given off is kept: the dump's count) */
        const int op = M.emit[e].onPiece;
        const size_t nm = (op >= 0 && op < (int)M.px.size()) ? M.px[op].mo.size() : 0;
        S.tries.assign(nm, -2);
    }
}

/* Where an emitter's points are this tick: the piece's pose (a body's, or a standing
   piece's, which a turn, a loop or a bend may move) or the building's anchor. */
void ebld_emit_frame(const EbldBld& E, const EbldModel& M, const EbldEmit& em,
                            float now, float* R, float* base)
{
    for (int i = 0; i < 9; i++) R[i] = (i % 4 == 0) ? 1.0f : 0.0f;
    if (em.piece >= 0) {
        const EbldBody& B = E.cut[em.piece];
        if (B.live) {
            eb_qmat(B.q, R);
            for (int c = 0; c < 3; c++) base[c] = B.p[c];
        } else {
            ebld_stand_world(E, M, em.piece, now, base, R);
        }
    } else {
        base[0] = E.wx; base[1] = E.ground; base[2] = E.wz;
    }
}

void ebld_emit_one(const EbldBld& E, const EbldModel& M, const EbldEmit& em,
                          int ei, int n, int frame, unsigned key)
{
    unsigned char sheet = 0, sys = 0;
    switch (em.src) {
        case 0:
            sheet = efx_src_sheet("LandingSmoke"); sys = 1;
            /* without its own sheet this would be drawn as fire: no steam instead */
            if (!sheet) return;
            break;
        case 1: sheet = efx_src_sheet("BldgEmber_ENH"); sys = 8; break;
        case 2: sheet = 0; sys = 6; break;
        case 3: sheet = 0; sys = 5; break;
        case 4:
            /* sparks: the Enhanced muzzle flash's sheet, drawn with the fire system; without
               the sheet they would be drawn as flames, so none instead */
            sheet = efx_src_sheet("MuzzleFlash_ENH"); sys = 5;
            if (!sheet) return;
            break;
        case 5: sheet = 0; sys = 0; break;            /* the glow's own sheet */
        default: sheet = 0; sys = 7; break;           /* the ion spark's own sheet */
    }
    const unsigned h0 = efx_hash(0x45424550u, key, (unsigned)frame, (unsigned)((ei << 16) | n));
    const unsigned h1 = efx_hash(h0, 0x9E3779B9u, (unsigned)ei, key);
    const unsigned h2 = efx_hash(h1, 0x7F4A7C15u, (unsigned)n, key);
    int pi = 0;
    if (em.npoint > 1 && em.wsum > 0.0f) {
        float r = (float)(h0 & 0xFFFFu) / 65536.0f * em.wsum;
        while (pi < em.npoint - 1 && (r -= em.pt[(size_t)pi * 4 + 3]) > 0.0f) pi++;
    }
    float lp[3] = { em.pt[(size_t)pi * 4], em.pt[(size_t)pi * 4 + 1], em.pt[(size_t)pi * 4 + 2] };
    if (em.disc > 0.0f) {
        const float a = 2.0f * EBLD_PI * eb_r(h0, 2), d = em.disc * sqrtf(eb_r(h0, 3));
        lp[0] += d * cosf(a) / MODEL_SCALE;
        lp[2] += d * sinf(a) / MODEL_SCALE;
    }
    float R[9], base[3];
    ebld_emit_frame(E, M, em, (float)frame, R, base);
    float off[3], pos[3], dirw[3];
    for (int c = 0; c < 3; c++) lp[c] *= MODEL_SCALE;
    eb_mulv(R, lp, off);
    for (int c = 0; c < 3; c++) pos[c] = base[c] + off[c];
    eb_mulv(R, em.dir, dirw);
    float v[3];
    for (int c = 0; c < 3; c++)
        v[c] = em.vel[c] + dirw[c] * em.speed + (eb_r(h1, c) * 2.0f - 1.0f) * em.jitter;
    const float life = em.life[0] + eb_r(h1, 3) * (em.life[1] - em.life[0]);
    int lt = (int)(life * 15.0f + 0.5f);
    if (lt < 1) lt = 1;
    if (lt > 30000) lt = 30000;
    /* gravity is a downward rise, folded with the drag the same way */
    float vm = 1.0f, rise = em.rise;
    if (em.eflags & EBE_GRAVITY) rise = em.rise - em.gravity;
    const float kL = em.drag * life;
    if (em.drag > 0.0f && kL > 1e-4f) {
        const float ex = expf(-kL);
        const float r0 = rise;
        vm = (1.0f - ex) / kL;
        rise = 2.0f * (r0 / em.drag) * (life - (1.0f - ex) / em.drag) / (life * life);
    }
    EfxPart p;
    memset(&p, 0, sizeof p);
    p.x = pos[0]; p.y = pos[1]; p.z = pos[2];
    p.sx = p.x; p.sy = p.y; p.sz = p.z;
    p.vx = v[0] * vm / 15.0f;
    p.vy = v[1] * vm / 15.0f;
    p.vz = v[2] * vm / 15.0f;
    p.ax = 0.0f;
    p.ay = rise / 225.0f;
    p.az = 0.0f;
    p.hw = 0.5f * em.size[0];
    p.grow = 0.5f * (em.size[1] - em.size[0]) / (float)lt;
    p.life = (short)lt;
    p.age = 0;
    p.sys = sys;
    /* THE POOL'S ALPHA LAW is min(life left * slope, opacity), so fading over the last
       `fade` of the life is a slope of opacity / (fade * life). */
    float fade = em.fade > 0.0f ? em.fade : 0.2f;
    if (fade < 0.01f) fade = 0.01f;
    int ar = (int)((float)em.rgba[3] / (fade * (float)lt) + 0.5f);
    if (ar < 1) ar = 1;
    if (ar > 255) ar = 255;
    p.arate = (unsigned char)ar;
    p.r = em.rgba[0]; p.g = em.rgba[1]; p.b = em.rgba[2]; p.a = em.rgba[3];
    p.seed = h2;
    p.sheet = sheet;
    p.flat = 0;
    /* a spark skips off the ground rather than sinking through it */
    p.bounce = (em.eflags & EBE_GRAVITY) ? 1 : 0;
    efx_push(p);
}

/* How much an emitter is emitting now, 0 to 1, from its gates (1 without them): `until`
   at the emitter's clock t, and the fill. */
float ebld_emit_live(const EbldBld& E, const EbldModel& M, const EbldEmit& em, float t,
                            int frame)
{
    float k = 1.0f;
    if (em.eflags & EBE_UNTIL) {
        if (t >= em.until) k = 0.0f;
        else if (em.untilFade > 0.0f) {
            const float f = (em.until - t) / em.untilFade;
            k = f < 1.0f ? f : 1.0f;
        }
    }
    if (em.eflags & EBE_FILL) {
        float frac = 0.0f;
        const float now = ebld_fill_y(E, M, (float)frame, &frac);
        const float h = (E.stage == EB_DAMAGED) ? E.fillH0 : now;
        if (!(frac > 0.0f) || !(h > em.fill)) k = 0.0f;
    }
    return k;
}

/* One light's power this frame, as the viewer flickers it: two sines on the emitter's
   clock, its ramp, a flash that dies in about a fifth of a second for a bursting emitter,
   and its gates. */
float ebld_light_power(const EbldLight& L, float now)
{
    const float t = (now - (float)L.t0) / 15.0f;
    float f = 0.7f + 0.18f * sinf(t * 13.1f) + 0.12f * sinf(t * 29.7f + 1.3f);
    float rp = (t - L.delay) / (L.ramp > 0.0f ? L.ramp : 0.001f);
    if (rp < 0.0f) rp = 0.0f;
    if (rp > 1.0f) rp = 1.0f;
    f *= L.k * rp;
    if (L.burst) f *= (L.flash < 0) ? 0.0f : expf(-((now - (float)L.flash) / 15.0f) / 0.07f);
    return f * L.live;
}

void ebld_emit(EbldBld& E, const EbldModel& M, int frame, unsigned key)
{
    if (!g_efxPoolLive) return;
    /* an intact-only model never leaves INTACT: its damaged emitters, if it has any,
       follow the cartridge's half-strength rule instead, as the cartridge's own arms do */
    /* a wreck plays the destroyed state's own (a wall's collapse dust), from the blast */
    int state = (E.stage == EB_DAMAGED) ? 1 : (E.stage == EB_WRECKED ? 2 : 0);
    if (M.nset == 1 && state == 0 && E.hurt) state = 1;
    if (state == 2 && !M.emitState[2]) return;
    if (E.es.size() != M.emit.size()) ebld_emit_reset(E, M);
    const int t0 = (state == 2 ? E.blastTick : state == 1 ? E.damagedTick : E.stageTick);
    const float t = (float)(frame - t0) / 15.0f;
    for (size_t e = 0; e < M.emit.size() && e < E.acc.size(); e++) {
        const EbldEmit& em = M.emit[e];
        if (em.state != state || t < em.delay) continue;
        EbldEmitState& ES = E.es[e];
        float ramp = 1.0f;
        if (em.ramp > 0.0f) {
            ramp = (t - em.delay) / em.ramp;
            if (ramp > 1.0f) ramp = 1.0f;
        }
        const float live = (em.eflags & (EBE_UNTIL | EBE_FILL))
                         ? ebld_emit_live(E, M, em, t, frame) : 1.0f;
        int n = 0;
        if (em.eflags & EBE_BURST) {
            if (ES.next < 0.0f) {
                const unsigned hs = efx_hash(0x45424253u, key, (unsigned)e, 0xFFFFu);
                ES.next = em.delay + eb_r(hs, 0) * em.burstEvery[0];
            }
            for (int guard = 0; t >= ES.next && guard < 16; guard++) {
                const unsigned hb = efx_hash(0x45424254u, key, (unsigned)e, (unsigned)ES.nburst);
                const float c = em.burstCount[0] + eb_r(hb, 0) * (em.burstCount[1] - em.burstCount[0]);
                int nn = (int)floorf(c * ramp + 0.5f);
                if (nn < 1) nn = 1;
                if (live < 1.0f) nn = (int)floorf((float)nn * live + 0.5f);
                if (nn > 0) ES.flash = frame;
                for (int i = 0; i < nn && n < 64; i++) ebld_emit_one(E, M, em, (int)e, n++, frame, key);
                float gap = em.burstEvery[0] + eb_r(hb, 1) * (em.burstEvery[1] - em.burstEvery[0]);
                if (gap < 0.02f) gap = 0.02f;
                ES.next += gap;
                ES.nburst++;
            }
        } else if (!(em.eflags & EBE_BURSTON)) {
            E.acc[e] += (em.eflags & (EBE_UNTIL | EBE_FILL)) ? em.rate / 15.0f * ramp * live
                                                             : em.rate / 15.0f * ramp;
            while (E.acc[e] >= 1.0f && n < 64) {
                E.acc[e] -= 1.0f;
                ebld_emit_one(E, M, em, (int)e, n++, frame, key);
            }
        }
        /* a burst each time the piece's looping motion strains, once a try */
        if ((em.eflags & EBE_BURSTON) && em.onPiece >= 0 && !E.cut[em.onPiece].live
            && ebld_loops_now(E, M, em.onPiece)) {
            const EbldPX& X = M.px[em.onPiece];
            const double T = ebld_loop_T(E, M, em.onPiece, (float)frame);
            for (size_t i = 0; i < X.mo.size() && i < ES.tries.size(); i++) {
                float f, w;
                int tk;
                EbldLoopCache* c = &E.lc[(size_t)M.motion0[em.onPiece] + i];
                ebld_loop_value(X.mo[i], T, (double)X.seed + (double)i * 17.0, c, &f, &w, &tk);
                if (!(w > em.onAbove) || ES.tries[i] == tk) continue;
                ES.tries[i] = tk;
                const unsigned hb = efx_hash(0x4542424Fu, key, (unsigned)e, (unsigned)ES.nburst);
                const float cnt = em.onCount[0] + eb_r(hb, 0) * (em.onCount[1] - em.onCount[0]);
                int nn = (int)floorf(cnt * ramp + 0.5f);
                if (nn < 1) nn = 1;
                if (live < 1.0f) nn = (int)floorf((float)nn * live + 0.5f);
                if (nn > 0) ES.flash = frame;
                for (int j = 0; j < nn && n < 64; j++) ebld_emit_one(E, M, em, (int)e, n++, frame, key);
                ES.nburst++;
            }
        }
        /* VERSION 6, SYNC: `count` particles at `at` seconds into every `period` of the
           idle clock (the clock the model's own loop plays on), so a burst lands on the
           same moment of the loop every time (the lab's sync) */
        if (em.eflags & EBE_SYNC) {
            const double T = ebld_idle_t((float)frame, E.idlePhase);
            const double at = em.syncAt, per = em.syncPeriod;
            if (ES.syncNext < 0.0) {
                const double k = ceil((T - at) / per);
                ES.syncNext = at + (k > 0.0 ? k : 0.0) * per;
            }
            for (int guard = 0; T >= ES.syncNext && guard < 4; guard++) {
                const unsigned hb = efx_hash(0x45425359u, key, (unsigned)e, (unsigned)ES.nburst);
                const float c = em.syncCount[0] + eb_r(hb, 0) * (em.syncCount[1] - em.syncCount[0]);
                int nn = (int)floorf(c * ramp + 0.5f);
                if (nn < 1) nn = 1;
                if (live < 1.0f) nn = (int)floorf((float)nn * live + 0.5f);
                if (nn > 0) ES.flash = frame;
                for (int j = 0; j < nn && n < 64; j++) ebld_emit_one(E, M, em, (int)e, n++, frame, key);
                ES.syncNext += per;
                ES.nburst++;
            }
        }
        ES.spawned += n;
        /* its light, at its first point on the piece, a little above it */
        if (em.eflags & EBE_LIGHT) {
            float R[9], base[3], off[3];
            ebld_emit_frame(E, M, em, (float)frame, R, base);
            const float lp[3] = { em.pt[0] * MODEL_SCALE, em.pt[1] * MODEL_SCALE + 0.12f,
                                  em.pt[2] * MODEL_SCALE };
            eb_mulv(R, lp, off);
            EbldLight L;
            L.x = base[0] + off[0]; L.y = base[1] + off[1]; L.z = base[2] + off[2];
            L.r = em.light[0] / 255.0f; L.g = em.light[1] / 255.0f; L.b = em.light[2] / 255.0f;
            L.k = em.light[3]; L.range = em.light[4];
            L.delay = em.delay; L.ramp = em.ramp; L.live = live;
            L.t0 = t0; L.flash = ES.flash;
            L.burst = (em.eflags & (EBE_BURST | EBE_BURSTON | EBE_SYNC)) != 0;
            L.state = state;
            g_ebldLights.push_back(L);
        }
    }
}

/* ================================================================================
 * THE TICK. From the deduplicated tick edge, right after efx_step (so the pool is not
 * cleared under a fresh push) and before the cartridge's building emitters and the old
 * shatter. Never from a draw.
 * ============================================================================== */
/* ================================================================================
 * A REMASTERED TREE BURNS, AND BURNS OUT (Enhanced only). The engine's own story
 * (terrain.cpp): a fire warhead that hurts a flammable tree sets it on fire (Catch_Fire),
 * attaching two fire anims, BURN-L at the tree's centre 80 leptons north and BURN-M 224
 * north; it burns while either lives, about eleven seconds; when the last goes out
 * (Fire_Out) a tree whose strength is gone starts to crumble (its sprite's crumble frames,
 * under a SMOKE_M puff) and is deleted at the last frame. A tree destroyed by anything else
 * crumbles at once. One that still has strength when the fire goes out stands on, drawn
 * whole again, as the 1995 sprite is.
 *
 * THE REMASTER'S STAGES follow it exactly: while the engine's fire is on the tree its
 * burning model is drawn (the lab's: scorched and charred cards, the painted flame
 * flipbook on crossed cards and a glow inside the crown, cut out and self-lit, with its
 * smoke plume, embers and the fire's light), and the engine's two fire anims on that tree
 * stand down, since the burning model is the tree's fire; from the moment it crumbles the
 * charred snag is drawn (no cards, the limbs burnt short, all coal), with its own smoke and
 * embers fading from 18 seconds to nothing at 30. The engine deletes the tree a second or
 * so into that; the snag stays at its place on its own entry until its smoke is out, then
 * settles into the ground over three seconds and is gone. What is left there is what the
 * 1995 game leaves: the scorch mark BURN-L puts down when the fire starts (the engine's
 * smudge, drawn as every smudge is). No stump stays.
 *
 * THE FIRE IS READ FROM THE ANIMS, NOT GUESSED: the dump names the kind an anim rides
 * (attkind 9, RTTI_TERRAIN) but not which terrain object, and Catch_Fire's two offsets from
 * the tree's centre are exact in leptons, so a fire matches one tree only (etree_fire_on).
 * The crumble is the engine's own state too: a tree in the dump with no strength and no
 * fire on it is crumbling. A type with no stage file keeps what it drew before: the intact
 * remaster under the engine's fire, and the cartridge's tree for the crumble.
 * --notreefire is the A/B. Tier 2 only, as everything in this file.
 * ============================================================================== */
/* (ebld_terr.h, after this file: a remastered terrain object off the picture) */
bool eterr_preparation_cull_enabled(void)
{
    /* Light maps keep their established preparation/cull path. Once a mission
       reaches the pose-cache pressure latch, tighter scenery rejection prevents
       offscreen preparation from adding to that working set. Cache only the
       diagnostic override; pressure itself may change during the mission. */
    static const int overrideMode = []() {
        const char* value = getenv("OPENCNC3D_SCENERY_PREP_CULL");
        if (value && !strcmp(value, "0")) return 0;
        if (value && !strcmp(value, "1")) return 1;
        return -1;
    }();
    return overrideMode >= 0 ? overrideMode != 0 : mesh_geometry_policy().pressure;
}

unsigned long long g_eterrPrepTests = 0, g_eterrPrepCulled = 0,
                          g_eterrPrepUnsupported = 0;
bool g_etreeOn = true;
float g_etreeSink = 0.0f;
long g_etreeStood = 0;
long g_etreeOrphanDrawn = 0;

/* Whether anim a is one of the two fires Catch_Fire attaches to terrain object o. */
bool etree_fire_on(const EfxAnim& a, const SimObject& o)
{
    if (a.attkind != etree_rtti_terrain() || o.kind != K_TERRAIN || o.id < 0) return false;
    float dz;
    if (!strcmp(a.name, "BURN-L")) dz = 80.0f / 256.0f;
    else if (!strcmp(a.name, "BURN-M")) dz = 224.0f / 256.0f;
    else return false;
    return fabsf(a.wx - o.ex) < 0.5f / 256.0f && fabsf((o.ez - a.wz) - dz) < 0.5f / 256.0f;
}

/* THE TICK'S DECISION for a remastered tree's entry: its stage from the engine's state, and
   on a change the entry's model and clocks switched, so the new stage's emitters play from
   its first tick. m is the tree's own model. A snag never goes back. */
void etree_step(EbldBld& E, const SimObject& o, int m, int frame)
{
    const bool fire = g_etreeFire.count(o.id) != 0;
    if (fire) E.fireTick = frame;
    /* (a fire that goes out while the tree still stands and is lit again within a second,
       as a flame tank's next burst does, is one fire: the burning model holds through the
       gap rather than flashing the green tree for a few ticks) */
    const bool held = !fire && o.str > 0 && E.treeStage == 1
                   && frame - E.fireTick < ETREE_FIRE_HOLD;
    int want = (E.treeStage == 2 || (o.str <= 0 && !fire)) ? 2 : (fire || held) ? 1 : 0;
    int wm = want ? etree_stage_model(o, want) : m;
    if (wm < 0) { want = 0; wm = m; }
    if (want == E.treeStage && wm == E.model) return;
    printf("ETREE|stage|%s|%d|%d|id=%d|from=%d|to=%d|str=%d|frame=%d\n", o.type, o.cx, o.cy,
           o.id, E.treeStage, want, o.str, frame);
    E.treeStage = want;
    E.treeTick = frame;
    E.model = wm;
    E.stageTick = frame;
    const EbldModel& M = g_ebld[(size_t)wm];
    E.acc.assign(M.emit.size(), 0.0f);
    E.es.clear();
    ebld_emit_reset(E, M);
    EbldLoopCache lc0 = { 0, -1.0 };
    E.lc.assign((size_t)M.nmotion, lc0);
}

/* The model the draw shows for remastered tree o (m its own): its entry's stage, or the snag
   for a crumbling tree no tick has seen yet; -2 when the cartridge draws it (a crumbling
   tree whose type has no snag). */
int etree_draw_model(const SimObject& o, const EbldBld* E, int m)
{
    if (o.kind != K_TERRAIN || m < 0) return m;
    if (E && E->treeStage > 0 && E->model >= 0 && E->model < (int)g_ebld.size()
        && g_ebld[(size_t)E->model].stageOf == m)
        return ebld_meshes_ok(g_ebld[(size_t)E->model]) ? E->model : m;
    if (o.str <= 0) {
        const int s = etree_stage_model(o, 2);
        return s >= 0 ? s : -2;
    }
    return m;
}

/* How far a snag on its own entry has settled into the ground, cells (0 until its smoke is
   out, then eased over ETREE_SINK_SECONDS to its own height). */
float etree_sink(const EbldBld& E, float now)
{
    const float t = (now - (float)E.treeTick) / 15.0f - ETREE_SNAG_SECONDS;
    if (t <= 0.0f) return 0.0f;
    float u = t / ETREE_SINK_SECONDS;
    if (u > 1.0f) u = 1.0f;
    const EbldModel& M = g_ebld[(size_t)E.model];
    float top = 0.0f;
    const EbldSet& S = M.set[EBS_INTACT];
    for (size_t i = 0; i < S.tri.size(); i++)
        for (int k = 0; k < 3; k++) if (S.tri[i].v[k].y > top) top = S.tri[i].v[k].y;
    return u * u * (top / 1024.0f + 0.02f);
}

/* ONE BUILDING'S TICK, for a building the remasters play: its anchor, its strength, its
   clips and door, its hits and its stages. ebld_step calls it for every building on the
   map while Enhanced is on, and ebld_away_note calls it, off screen, for a damaged building
   while another mode is, so the pose Enhanced will show it in is ready before it is shown. */
void ebld_step_entry(const SimObject& o, EbldBld* E, int m, int frame, long long key,
                            const std::vector<EfxBullet>& gone)
{
    /* a remastered tree: standing, burning or burnt out (etree_step) */
    if (o.kind == K_TERRAIN) etree_step(*E, o, m, frame);
    const EbldModel& M = g_ebld[E->model];
    E->seen = true;
    E->wx = o.wx; E->wz = o.wz;
    E->ground = terrain_y(o.wx, o.wz);
    E->fw = o.fw > 0 ? o.fw : 1;
    E->fh = o.fh > 0 ? o.fh : 1;
    E->house = mesh_house(o);
    E->str = o.str; E->maxstr = o.maxstr;
    E->blush = (o.blush != 0);
    E->face = o.face;
    E->serviceDoing=o.doing; E->serviceStage=o.dostage;
    E->servicePowerOff=(o.poweroff!=0);
    E->fillF = ebld_store_level(o.house);
    /* VERSION 6: the frame the cartridge's own model of it shows this tick, for a model
       whose parts follow the cartridge's clip (the Oil Pump), and a terrain object's
       idle loop's head start: a whole number of frames from its cell, so a stand of
       them does not move in step; its sync'd bursts keep to its own loop */
    E->animF = -1.0f;
    if (M.clipIntact >= 0) {
        const EbldClip& C = M.clip[M.clipIntact];
        if (!C.idle && g_raModule) {
            E->animF = ebld_ra_clip_at(M, o);
        } else if (!C.idle) {
            std::map<std::string, PackType>::const_iterator ct = g_pack.type.find(o.type);
            if (ct != g_pack.type.end() && ct->second.mesh >= 0
                && ct->second.mesh < (int)g_pack.mesh.size())
                E->animF = object_anim_t(ct->second.mesh, o);
        } else if (E->fresh && o.kind == K_TERRAIN) {
            const unsigned h = efx_hash(0x4542494Cu, (unsigned)o.cx, (unsigned)o.cy, 0u);
            E->idlePhase = (float)(h % (unsigned)C.frames) / C.fps;
        }
    }
    /* (the Weapons Factory's clips are its door, on the engine's door stage) */
    E->doorF = ebld_door_at(o);
    E->doorStage = E->doorF >= 0.0f ? o.doorstage : -1;
    if (E->doorF >= 0.0f && M.clipIntact >= 0 && !M.clip[M.clipIntact].idle)
        E->animF = E->doorF;
    /* (a Red Alert structure's clip its state drives, RA_DRIVE: the intact clip's frame,
       and the damaged model's clip on the same frame, as the War Factory's door) */
    if (g_raModule && M.raDrive >= 0 && M.clipIntact >= 0) {
        ebld_ra_drive_step(*E, M, o);
        E->animF = E->doorF = ebld_ra_drive_frame(*E, M, 1.0f);
        E->doorStage = o.doorstage;
    }
    /* (a placement still going up part by part past the engine's own construction,
       ebld_place.h, does not hold the idle effects back: they start on the tick the
       engine says the building is up, as they do without the placement, so the
       building a placement leaves is the building the cartridge's reveal leaves. A
       sale played backwards holds everything, and so does a placement still playing
       on a building hit while it went up: the damaged stage would otherwise draw the
       finished building in pieces over the placement from the tick the engine's
       build-up ends. Its damage shows when the placement is done, as the 1995
       build-up's damaged frame shows when the build-up is done) */
    E->standDown = building_constructing(o) || construction_frac(o) < 1.0f
                 || (eplc_holds(o) && (eplc_selling(o) || o.str < o.maxstr));
    /* the cut's meshes are made the first time a building of the type is hurt */
    if (M.nset >= 2 && o.str < o.maxstr) ebld_build_cut(g_ebld[E->model]);
    const float step = M.param[EBP_CHIP_STEP] * (float)(o.maxstr > 0 ? o.maxstr : 1);
    int steps = (int)floorf((float)(o.maxstr - o.str) / step + 1e-4f);
    if (steps < 0) steps = 0;
    E->hurt = cart_is_damaged(o);
    /* (a tree's stages carry their own emitters, as the intact state's: never the
       cartridge's half-strength rule) */
    if (o.kind == K_TERRAIN) E->hurt = false;
    /* GOING UP OR BEING SOLD (the placement draws it, ebld_place.h), and nothing is
       counted as a hit, so a building finished short of full strength does not
       throw its missing chips all at once when it is done. */
    if (E->standDown) {
        E->applied = steps;
        if (E->fresh) E->rose = true;
        /* the idle effects' clock starts when it is up, not pre-warmed */
        E->stageTick = frame;
        return;
    }
    /* INTACT ONLY: no chips, no stages. It stays INTACT and is drawn whole at every
       strength; the cartridge's damage smoke and fire say how hurt it is. */
    if (M.nset == 1) {
        E->fresh = false;
        E->applied = steps;
        return;
    }
    if (E->fresh) {
        /* FIRST SEEN ALREADY HURT -- a mission that starts with a damaged building,
           a saved game loaded, or Enhanced switched on mid-battle: the state it is
           in, as it would look had the hits that put it there been seen, with no
           EBLD|hit line and nothing moving on screen. Its missing chips are off the
           side the fire is coming from now (the last-resort south when nothing is),
           its damage sits in that side already, and below half its loose pieces
           are down too, all lying where they came to rest. Otherwise a reload put
           every chip back on and then played the whole collapse again.
           One that was first seen going up or being sold is the exception the
           stand-down above describes: it finished short of full strength with its
           chips still on, since none was ever knocked off it in view. */
        E->fresh = false;
        E->applied = steps;
        if (o.str < o.maxstr) {
            E->stage = EB_HELD;
            E->heldTick = frame;
            if (!E->rose && steps > 0) {
                const char* how = "default";
                const int zone = ebld_hit_zone(*E, o, 0, gone, &how);
                E->lastZone = zone;
                for (int s = 0; s < steps; s++) {
                    E->want[zone] += M.param[EBP_ZONE_ADD];
                    if (E->want[zone] > 1.0f) E->want[zone] = 1.0f;
                    ebld_launch_chip(*E, M, zone, frame, s, (unsigned)key);
                }
                for (int z = 0; z < 8; z++) E->cur[z] = E->curPrev[z] = E->want[z];
            }
        }
        if (cart_is_damaged(o))
            ebld_enter_damaged(*E, M, frame, key, 1);
        if (E->stage != EB_INTACT) ebld_settle(*E, M);
        return;
    }
    if (o.str >= o.maxstr && E->stage != EB_INTACT) ebld_reset_intact(*E, M, frame);
    if (steps < E->applied) E->applied = steps;       /* repaired: nothing undone */
    int k = 0;
    while (E->applied < steps && o.str > 0) {
        const char* how = "default";
        const int zone = ebld_hit_zone(*E, o, k, gone, &how);
        E->lastZone = zone;
        if (E->stage != EB_DAMAGED) {
            if (E->stage == EB_INTACT) { E->stage = EB_HELD; E->heldTick = frame; }
            E->want[zone] += M.param[EBP_ZONE_ADD];
            if (E->want[zone] > 1.0f) E->want[zone] = 1.0f;
        }
        const int chip = ebld_launch_chip(*E, M, zone, frame, k, (unsigned)key);
        printf("EBLD|hit|key=%lld|zone=%d|how=%s|chip=%s|frame=%d\n", key, zone, how,
               chip >= 0 ? M.set[EBS_CUT].piece[chip].name : "none", frame);
        E->applied++;
        k++;
    }
    if (cart_is_damaged(o) && o.str > 0 && E->stage != EB_DAMAGED)
        ebld_enter_damaged(*E, M, frame, key, 0);
}
