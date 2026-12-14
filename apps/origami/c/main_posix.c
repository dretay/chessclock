/* Origami in C on Linux (the frame: /dev/fb0) or a Mac (the screen a plain file, ORIGAMI_FB: tools/preview, tools/snap). */
#include <signal.h>

int origami_main(void);
void origami_stop(void);

static void on_signal(int sig) { (void)sig; origami_stop(); }

int main(void)
{
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);
    return origami_main();
}
