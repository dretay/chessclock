/* Earth from space in C on Linux (the frame: /dev/fb0) or a Mac (the screen a plain file, EARTH_FB: tools/preview, tools/snap). */
#include <signal.h>

int earth_main(void);
void earth_stop(void);

static void on_signal(int sig) { (void)sig; earth_stop(); }

int main(void)
{
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);
    return earth_main();
}
