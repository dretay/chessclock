/* Butterfly garden in C on Linux (the frame: /dev/fb0) or a Mac (the screen a plain file, BUTTERFLY_FB: tools/preview, tools/snap). */
#include <signal.h>

int butterfly_main(void);
void butterfly_stop(void);

static void on_signal(int sig) { (void)sig; butterfly_stop(); }

int main(void)
{
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);
    return butterfly_main();
}
