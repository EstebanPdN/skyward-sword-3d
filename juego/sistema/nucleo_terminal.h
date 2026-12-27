// The lower screen, the port's own: numbers, places to travel to, tests, the log and the buttons (nucleo_terminal.cpp).
#ifndef SW_NUCLEO_TERMINAL_H
#define SW_NUCLEO_TERMINAL_H
namespace terminal {
void abre();                         // the lower screen shows text
void empieza(), cierra();            // it shows its pages, on a thread of its own
void mensaje(const char *titulo, const char *texto); // the whole screen: before empieza() or after cierra()
void repinta();                      // everything: another program had the screen
bool turno();                        // sixty times a second, after hidScanInput(). True: leave the game
bool tieneMando();                   // the buttons are the terminal's
constexpr int kAltoBarra = 32;       // the rows above that the game's pointer does not get
}
#endif
