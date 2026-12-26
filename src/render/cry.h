/* The Jaguar's CRY colours: one byte of hue, one of intensity. */
#ifndef BREEZE_CRY_H
#define BREEZE_CRY_H

#include "data/data.h"
#include "render/batch.h"

Color cry(uint8_t hue, int intensity); /* 0-255 */
uint8_t cry_cycle(int angle);          /* rainbow hue, 256 steps per cycle */

#endif
