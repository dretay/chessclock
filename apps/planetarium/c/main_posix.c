/* Planetarium in C on Linux (the frame: /dev/fb0) or a Mac (the screen a plain file, PLANET_FB: tools/preview, tools/snap). */
#include <signal.h>

int planetarium_main(void);
void planetarium_stop(void);

static void on_signal(int sig) { (void)sig; planetarium_stop(); }

int main(void)
{
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);
    return planetarium_main();
}
