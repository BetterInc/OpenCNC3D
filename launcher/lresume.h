/*
 * lresume.h -- the movies and music go on arriving while the game is played.
 *
 * The launcher is gone once the game runs (launcher.c, l_launch). When the player chose
 * to play before a download was through, it leaves a second copy of itself behind, with
 * no window, that finishes the job and stops when the game does. What it does not get to
 * is carried on the next time the game is started, until it is all in.
 *
 * ONLY A PLAYER WHO ASKED FOR IT GETS IT. "Play now" writes the mark; Cancel, and any new
 * choice of movies and music, takes it away. A download somebody stopped stays stopped.
 */
#ifndef LRESUME_H
#define LRESUME_H

#define LR_MARK "opencnc3d-media-resume.txt"

void lr_mark(const char *dir);
void lr_clear(const char *dir);
int lr_marked(const char *dir);

/* Start the copy that goes on with `dir` for as long as process `pid` lives. Called with
 * no install lock held: the copy takes it. A copy that cannot be started is no reason to
 * keep the game waiting, so nothing is returned. */
void lr_spawn(const char *dir, const char *manifest, long pid);

/* The copy's whole program: --media-resume <dir> <pid> [<manifest>]. */
int lr_main(int argc, char **argv);

#endif
