/* Voxel builds in C on Linux (the frame: /dev/fb0) or a Mac (the screen a plain file, VOXEL_FB: tools/preview, tools/snap). */
#include <signal.h>

int voxel_main(void);
void voxel_stop(void);

static void on_signal(int sig) { (void)sig; voxel_stop(); }

int main(void)
{
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);
    return voxel_main();
}
