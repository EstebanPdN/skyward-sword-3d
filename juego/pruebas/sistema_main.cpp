#include <3ds.h>
#include <stdio.h>
extern "C" void prueba(void);
static int bien, mal;
extern "C" void anota(const char *que, int ok, int valor) { printf("%s\x1b[0m %s (%d)\n", ok ? "\x1b[32mbien" : "\x1b[31mMAL ", que, valor); ok ? ++bien : ++mal; gfxFlushBuffers(); gfxSwapBuffers(); }
int main() {
    gfxInitDefault(); romfsInit(); irrstInit(); consoleInit(GFX_TOP, 0); osSetSpeedupEnable(true);
    prueba();
    printf("\n%d bien, %d mal\n", bien, mal);
    while (aptMainLoop()) { hidScanInput(); if (hidKeysDown() & KEY_START) break; gfxFlushBuffers(); gfxSwapBuffers(); gspWaitForVBlank(); }
    gfxExit(); return 0;
}
