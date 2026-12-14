/* Pinball Workshop in C on Linux (the frame: /dev/fb0) or a Mac (the screen a plain file, PINBALL_FB: tools/preview, tools/snap). */
#include <signal.h>

int pinball_main(void);
void pinball_stop(void);

static void on_signal(int sig) { (void)sig; pinball_stop(); }

int main(void)
{
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);
    return pinball_main();
}
