/* Night sky in C on Linux (the frame: /dev/fb0) or a Mac (the screen a plain file, SKY_FB: tools/preview, tools/snap). */
#include <signal.h>

int sky_main(void);
void sky_stop(void);

static void on_signal(int sig) { (void)sig; sky_stop(); }

int main(void)
{
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);
    return sky_main();
}
