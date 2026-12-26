/* Files from assets/, compiled into the program by cmake/embed.cmake. */
#ifndef BREEZE_ASSETS_H
#define BREEZE_ASSETS_H

#include <stdint.h>

typedef struct {
    const uint8_t *data;
    uint32_t size;
} Asset;

/* Artwork, 320 pixels wide in big-endian CRY. */
extern const Asset ASSET_beasty3, ASSET_beasty4, ASSET_beasty6, ASSET_beasty7, ASSET_beasty8;
/* Per effect: pitch, length, loop start, loop length (little-endian 32 bit),
 * then signed 8-bit samples padded to 4 bytes. */
extern const Asset ASSET_effects;
/* ProTracker modules. */
extern const Asset ASSET_rave4, ASSET_tune1, ASSET_tune3, ASSET_tune5, ASSET_tune7, ASSET_tune12,
    ASSET_tune13;

#endif
