// El teclado de la Wii no existe aqui: gekko.py pone el de la consola y esta escena nunca se crea.
// El perfil se queda, porque la tabla de perfiles lo nombra.
#include "d/d_base.h"
#include "f/f_profile.h"
#include "f/f_profile_name.h"

class dSKB_c : public dBase_c {};

SPECIAL_BASE_PROFILE(SKB, dSKB_c, fProfile::SKB, 0x2BE, 0);
