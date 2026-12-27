// The player's two hands on a Wii remote with MotionPlus and a nunchuk, moved by the console's buttons and sticks.
#ifndef SW_MANOS_H
#define SW_MANOS_H
#include "rvl/KPAD.h"
#include "nucleo.h"
struct Manos {
    enum { kMuestras = 6 };         // a Wii heard from each remote two hundred times a second, six or seven for each step
    u32 wii;                        // the buttons of both
    Vec x, y, z, gira;              // how the remote is held (x to the left, y up, z ahead) and how fast it turns, in turns a second
    Vec acel[kMuestras], sacude;    // how the remote (the newest first) and the nunchuk are shaken, in g
};
void swManos(const nucleo::Mando &, Manos &); // once for each step of the game
void swManosQuietas();                        // held straight again
#endif
