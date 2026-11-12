/*
 * Host-test stub for <xc.h> — only what nvm_flash.c needs to compile on a
 * PC. The CP0 status builtins become no-ops and interrupt disable/restore
 * are empty (there are no PIC32 interrupts on the host).
 */
#ifndef XC_H
#define XC_H

#include <stdint.h>

#define _CP0_GET_STATUS()  0U
#define _CP0_SET_STATUS(v) ((void)(v))
#define __builtin_disable_interrupts() 0
#define __builtin_enable_interrupts()  0

#endif /* XC_H */
