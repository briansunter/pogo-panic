#ifndef POGO_TILE_ART_H
#define POGO_TILE_ART_H

#include <stdint.h>

/* Each background tile is 8x8 pixels stored in Game Boy 2bpp format,
 * which is two interleaved planes per row -> 16 bytes per tile. */
#define BG_TILE_BYTES 16u

/* Author tile rows in the source by giving the two plane bytes as a
 * pair (TILE2) or by giving an 8-pixel monochrome row that copies into
 * both planes (TILE8). Both compilers (GBDK lcc and the host cc) see
 * the same expansion this way. */
#define TILE2(a,b,c,d,e,f,g,h,i,j,k,l,m,n,o,p) a,b,c,d,e,f,g,h,i,j,k,l,m,n,o,p
#define TILE8(a,b,c,d,e,f,g,h) a,a,b,b,c,c,d,d,e,e,f,f,g,g,h,h

/* Decoded background tile bytes shared between the ROM (which uploads
 * them with set_bkg_data) and host tooling (which decodes them into a
 * JSON manifest for the browser debug viewer). */
extern const uint8_t bg_tiles[];

/* Total byte count of bg_tiles, exported so callers don't need a
 * complete-type sizeof. Divide by BG_TILE_BYTES to get the tile count. */
extern const uint16_t bg_tiles_byte_count;

#endif
