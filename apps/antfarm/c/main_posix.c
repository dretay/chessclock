/* Ant farm in C on a Mac (or Linux): the screen a plain file (ANT_FB), as tools/preview and tools/snap use it. */
#include <signal.h>

int antfarm_main(void);
void antfarm_stop(void);

static void on_signal(int sig) { (void)sig; antfarm_stop(); }

int main(void)
{
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);
    return antfarm_main();
}
