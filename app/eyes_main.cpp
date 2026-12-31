/* The start of cnc_eyes, the renderer as a program of its own.
 *
 * The renderer's objects serve both programs. They are compiled with -Dmain=cnc_eyes_main,
 * so that the game (app/opencnc3d.cpp) keeps the only main(), and this file gives cnc_eyes
 * its own. SDL.h is here for Windows, where it renames main() for SDL's own start code. */
#include <SDL.h>

int cnc_eyes_main(int argc, char **argv);

int main(int argc, char **argv)
{
    return cnc_eyes_main(argc, argv);
}
