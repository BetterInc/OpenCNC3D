/* The launcher's own update, against a pretend GitHub: tests/self/run.sh */
#include "lself.h"
#include <SDL.h>
#include <stdio.h>
#include <string.h>

static int fails;
static void ok(const char *what, int good)
{
    printf("%s  %s\n", good ? "ok    " : "FAILED", what);
    fails += !good;
}

static int no(void *u, long long d, long long t) { (void)u; (void)d; (void)t; return 0; }

int main(int argc, char **argv)
{
    LSELF_Place p;
    LSELF_Release r;
    char err[512] = "";
    (void)no;
    if (argc == 4) { /* KIND TARGET CURRENT: one check, and the install */
        memset(&p, 0, sizeof p);
        p.kind = (LSELF_Kind)atoi(argv[1]);
        snprintf(p.target, sizeof p.target, "%s", argv[2]);
        if (lself_check(argv[3], p.kind, &r, err, sizeof err) != 1) { printf("nothing newer %s\n", err); return 3; }
        if (!lself_install(&p, &r, NULL, NULL, err, sizeof err)) { printf("%s\n", err); return 2; }
        printf("installed %s\n", r.version);
        return 0;
    }
    ok("10 is newer than 9", lself_newer("0.9.12+betterinc.10", "0.9.12+betterinc.9"));
    ok("9 is not newer than 10", !lself_newer("0.9.12+betterinc.9", "0.9.12+betterinc.10"));
    ok("the same is not newer", !lself_newer("0.9.12+betterinc.3", "0.9.12+betterinc.3"));
    ok("ours is newer than the plain one", lself_newer("0.9.12+betterinc.1", "0.9.12"));
    ok("plain is not newer than ours", !lself_newer("0.9.12", "0.9.12+betterinc.1"));
    ok("0.9.13 is newer", lself_newer("0.9.13+betterinc.1", "0.9.12+betterinc.7"));
    ok("0.10 is newer than 0.9.12", lself_newer("0.10.0", "0.9.12"));
    ok("0.10 is newer than our builds of 0.9.12", lself_newer("0.10.0", "0.9.12+betterinc.3"));
    ok("garbage is refused", !lself_read("{}", LSELF_WINDOWS, &r, err, sizeof err)
       && !lself_read("<html>", LSELF_WINDOWS, &r, err, sizeof err));
#define A(u, d) "{\"tag_name\":\"v1.0\",\"html_url\":\"https://evil.example/\",\"assets\":[{\"name\":\"a-x86_64.AppImage\",\"size\":5,\"browser_download_url\":\"" u "\",\"digest\":" d "}]}"
#define G "https://github.com/BetterInc/OpenCNC3D/releases/download/v1.0/a-x86_64.AppImage"
#define H "\"sha256:0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\""
    ok("a file with a hash is taken", lself_read(A(G, H), LSELF_APPIMAGE, &r, err, sizeof err) && r.name[0]);
    ok("a strange page is not opened", !strstr(r.page, "evil"));
    ok("a file without a hash is not", lself_read(A(G, "null"), LSELF_APPIMAGE, &r, err, sizeof err) && !r.name[0]);
    ok("a file from elsewhere is not", lself_read(A("https://evil.example/a", H), LSELF_APPIMAGE, &r, err, sizeof err) && !r.name[0]);
    ok("another system's file is not", lself_read(A(G, H), LSELF_WINDOWS, &r, err, sizeof err) && !r.name[0]);
    return fails != 0;
}
