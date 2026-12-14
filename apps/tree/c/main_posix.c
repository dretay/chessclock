/* Seed to tree in C on Linux (the frame: /dev/fb0) or a Mac (the screen a plain file, TREE_FB: tools/preview, tools/snap). */
#include <signal.h>

int tree_main(void);
void tree_stop(void);

static void on_signal(int sig) { (void)sig; tree_stop(); }

int main(void)
{
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);
    return tree_main();
}
