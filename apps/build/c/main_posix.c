/* Construction site in C on Linux (the frame: /dev/fb0) or a Mac (the screen a plain file, BUILD_FB: tools/preview, tools/snap). */
#include <signal.h>

int build_main(void);
void build_stop(void);

static void on_signal(int sig) { (void)sig; build_stop(); }

int main(void)
{
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);
    return build_main();
}
