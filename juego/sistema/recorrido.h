// What the game tells the terminal, the tests and the dumps, in plain types: the console's side of the program is built
// without the game's headers.
#ifndef SW_RECORRIDO_H
#define SW_RECORRIDO_H
typedef struct { char escenario[12]; short sala, capa, entrada, noche; int paso, actores; bool hayLink; float link[3]; int giro; } SwLugar; // paso: of the scene; -1: not there yet
typedef struct { const char *nombre; unsigned total, libre; } SwMonton;
typedef struct { unsigned pasos; float fps, logica, logicaPeor, montaje, montajePeor, gpu, gpuPeor, sonido, sonidoPeor; } SwMedida; // ms
typedef struct { int cual, cuantas, fallos; const char *id; int paso; } SwRecorrido; // cuantas 0: there is no list; cual -1: not begun; paso: of the scene
enum { kMontones = 13 };
extern "C" {
extern SwLugar swLugar; extern SwMonton swMontones[kMontones]; extern volatile bool swMiraTodo; // renewed four times a second while swMiraTodo
bool swVe(const char *linea);                // to another place, a line of the common list, at the next step; false: not now
bool swRecorre(const char *ruta);            // a tour of the places of that list, from the next step on; null: no more of it
void swQuiereFoto(void);                     // of the next picture, to fotos/
SwRecorrido swRecorrido(void);
void swRecorridoAcaba(bool bien, const char *porque); // the program ends: the scene it was in stays noted
bool swArranquePrueba(void);               // explicit test build or Forge run only
bool swHayPrueba(void);                      // nobody holds the console
extern volatile bool swRapido, swSinDibujo;  // a tour with rapido.txt: no waiting for the screen, and only what goes into the pictures is drawn
extern volatile unsigned swPasos;            // steps handed over to the renderer
extern unsigned swFaltas; const char *swFalta(unsigned i); // functions called that nobody has decompiled yet
// The console's side
unsigned swMide(SwMedida *, unsigned n);     // the last n steps (at most 512); gives how many there have been since the start
typedef struct { float p95, intervalo95; unsigned fuera; } SwMargen;
SwMargen swMargen(unsigned n); // The same window as swMide. Only called at the end of a scene.
void swAparte(bool empieza);                 // what is done until swAparte(false) is not the game's: it is not measured
const char *swSalida(bool fotos);            // where results go, with its last bar
bool swGuardaFoto(const char *ruta, const unsigned char *p); // PNG of 400 x 240, from blue green red with the lowest row first
void swAcaba(bool bien, const char *porque); // ends the program where it had to end, whether what it did went well or not
unsigned swLinealLibre(void);
void swSonidoPaso(void);                     // with swRapido the sound goes by the steps: another thirtieth of a second of it
}
#endif
