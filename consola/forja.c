/* The part of forge.test that goes inside a test program, with the program's own connection: only one socInit per
   program is possible, so the program opens it (nucleo_main.cpp or the loader) and forge.test's part uses it. */
#include <3ds.h>
Result swForjaRed(void);  /* 0: the connection is open */
#define socInit(buffer, size) swForjaRed()
#define socExit() 0
#include "port.c"
const char *swForjaMac(void) { return mac; }
const char *swForjaRun(void) { return run; }
/* ft_finish, but it never leaves the program by itself: the console is still to be given back in order. Without detalle the
   run does not end: the program starts again and goes on. 0: one of its threads has not ended, and the connection is still
   in use. */
int swForjaAcaba(int bien, const char *detalle) {
    int listo = 1; LightEvent_Signal(&ended);
    if (timer) { if (threadJoin(timer, 3000000000LL) == 0) threadFree(timer); else listo = 0; }
    if (pulse) { if (threadJoin(pulse, 4000000000LL) == 0) threadFree(pulse); else listo = 0; }
    timer = pulse = NULL; if (detalle) record(bien, detalle); return listo;
}
