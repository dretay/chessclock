/* Wacky machine in C on Linux (the frame: /dev/fb0) or a Mac (the screen a plain file, WACKY_FB: tools/preview, tools/snap). */
#include <signal.h>

int wacky_main(void);
void wacky_stop(void);

static void on_signal(int sig) { (void)sig; wacky_stop(); }

int main(void)
{
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);
    return wacky_main();
}
