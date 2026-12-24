/* C header of yasc module stdnoreturn (stdnoreturn.yc), written by tcc -fmodule-header.
   Do not edit: it is written again when the module's interface changes. */
#ifndef YASC_MODULE_STDNORETURN_H
#define YASC_MODULE_STDNORETURN_H

#ifndef __YASC__
#define noreturn _Noreturn
#endif

#ifdef __YASC__
#pragma yasc import stdnoreturn
#else
#endif

#endif
