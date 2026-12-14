/* Marble run in C on Linux (the frame: /dev/fb0) or a Mac (the screen a plain file, MARBLE_FB: tools/preview, tools/snap). */
#include <signal.h>

int marbles_main(void);
void marbles_stop(void);

static void on_signal(int sig) { (void)sig; marbles_stop(); }

int main(void)
{
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);
    return marbles_main();
}
