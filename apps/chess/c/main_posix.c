/* The chess clock in C on Linux (the frame: /dev/fb0) or a Mac (the screen a plain file, CHESS_FB: tools/preview, tools/snap). */
#include <signal.h>

int chess_main(void);
void chess_stop(void);

static void on_signal(int sig) { (void)sig; chess_stop(); }

int main(void)
{
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);
    return chess_main();
}
