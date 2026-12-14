/* Cube school in C on Linux (the frame: /dev/fb0) or a Mac (the screen a plain file, CUBES_FB: tools/snap.py). */
#include <signal.h>

int cubes_main(void);
void cubes_stop(void);

static void on_signal(int sig) { (void)sig; cubes_stop(); }

int main(void)
{
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);
    return cubes_main();
}
