/* Aquarium in C on a Mac (or Linux): the screen a plain file (AQUA_FB), as tools/preview and tools/snap use it. */
#include <signal.h>

int aquarium_main(void);
void aquarium_stop(void);

static void on_signal(int sig) { (void)sig; aquarium_stop(); }

int main(void)
{
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);
    return aquarium_main();
}
