/* BloodNet Enhanced - BIOS, DOS, mouse driver and MSCDEX on the host.
 * GPL-3.0-or-later. */
#ifndef BNE_HLE_H
#define BNE_HLE_H
#include "machine.h"

void hle_init(Machine *m);
/* load and start the first program (e.g. "BLOODNET.COM") */
int hle_start(Machine *m, const char *program, const char *args);

#define ROM_SEG 0xF000
#define EMS_SEG 0xF100   /* "device driver" segment of the EMS manager */

#endif
