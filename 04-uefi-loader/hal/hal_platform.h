#ifndef HAL_PLATFORM_H
#define HAL_PLATFORM_H
/* Platform primitives: no firmware or kernel state. */
#if defined(__x86_64__) || defined(_M_X64)
#include "x86_64/platform.h"
#include "x86_64/cpu.h"
#include "x86_64/apic.h"
#else
#error "No HAL backend for this architecture"
#endif
#endif
