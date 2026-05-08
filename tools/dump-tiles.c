/* Host-side tool: decodes the shared bg_tiles[] (linked from
 * src-rom/tile-art.c) into a JSON manifest of 8x8 GB color-index grids.
 *
 * Emitting the decoded grid means the browser debug viewer can paint
 * tiles without re-implementing the interleaved-plane 2bpp layout. */
#include <stdio.h>
#include <stdint.h>
#include "tile-art.h"

#define TILE_PX 8

static unsigned tile_count(void) {
    return (unsigned)(bg_tiles_byte_count / BG_TILE_BYTES);
}

/* Decode one row of a Game Boy 2bpp tile.
 *
 * Each row is two bytes: lo plane + hi plane. The leftmost pixel is bit
 * 7 of each byte, so column c (0..7) reads bit (7 - c) from each plane
 * and the pair becomes a 0..3 color index (hi << 1 | lo). */
static void decode_row(uint8_t lo, uint8_t hi, uint8_t out[TILE_PX]) {
    int c;
    for (c = 0; c < TILE_PX; c++) {
        int shift = 7 - c;
        uint8_t lo_bit = (uint8_t)((lo >> shift) & 1u);
        uint8_t hi_bit = (uint8_t)((hi >> shift) & 1u);
        out[c] = (uint8_t)((hi_bit << 1) | lo_bit);
    }
}

static void emit_tile(unsigned index, unsigned last) {
    const uint8_t *bytes = &bg_tiles[index * BG_TILE_BYTES];
    int row;

    printf("    {\n");
    printf("      \"index\": %u,\n", index);
    printf("      \"pixels\": [\n");
    for (row = 0; row < TILE_PX; row++) {
        uint8_t pixels[TILE_PX];
        int c;
        decode_row(bytes[row * 2], bytes[row * 2 + 1], pixels);
        printf("        [");
        for (c = 0; c < TILE_PX; c++) {
            printf("%u%s", (unsigned)pixels[c], c + 1 == TILE_PX ? "" : ",");
        }
        printf("]%s\n", row + 1 == TILE_PX ? "" : ",");
    }
    printf("      ]\n");
    printf("    }%s\n", last ? "" : ",");
}

int main(void) {
    unsigned count = tile_count();
    unsigned i;

    printf("{\n");
    printf("  \"tilePx\": %u,\n", (unsigned)TILE_PX);
    printf("  \"count\": %u,\n", count);
    printf("  \"tiles\": [\n");
    for (i = 0; i < count; i++) {
        emit_tile(i, i + 1u == count);
    }
    printf("  ]\n");
    printf("}\n");
    return 0;
}
