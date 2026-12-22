/* Headless platform for testing: fake clock, and a hash of every frame, so the
 * ARM build can be compared with a PC build. */
#include <stdio.h>
#include <stdlib.h>
#include "doomgeneric.h"
#include "doomtype.h"
#include "i_system.h"
#include "i_video.h"
static uint32_t now;
static int frame;
static void finish(void) { printf("frames %d\n", frame); fflush(stdout); exit(0); }
void DG_Init(void) { I_AtExit(finish, true); }
void DG_SleepMs(uint32_t ms) { now += ms; }
uint32_t DG_GetTicksMs(void) { return now += 1; }
int DG_GetKey(int *p, unsigned char *k) { (void)p; (void)k; return 0; }
void DG_SetWindowTitle(const char *t) { (void)t; }
void DG_DrawFrame(void)
{
    uint32_t h = 2166136261u; int i;
    for (i = 0; i < 64000; i++) h = (h ^ DG_ScreenBuffer[i]) * 16777619u;
    if (getenv("DUMP") && atoi(getenv("DUMP")) == frame) {
        FILE *f = fopen("dump.raw", "wb");
        fwrite(DG_ScreenBuffer, 1, 64000, f);
        fclose(f);
    }
    printf("H %d %08x\n", frame++, h);
}
int main(int argc, char **argv)
{
    doomgeneric_Create(argc, argv);
    for (;;) doomgeneric_Tick();
}
