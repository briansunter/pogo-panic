#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "game-logic.h"

/* ------------------------------------------------------------------ */
/* Tile behavior table                                                */
/*                                                                    */
/* One row per TileType. All per-tile gameplay rules live here so that */
/* adding a new tile is mostly a matter of adding an enum value and a  */
/* row below. Predicates (tile_has_flag, is_solid_tile, is_danger_tile,*/
/* is_stomp_breakable) and call sites (do_bounce, collect_tiles,       */
/* apply_player_world_forces) read this table instead of switching on  */
/* the tile id.                                                        */
/* ------------------------------------------------------------------ */

#define TF_SOLID_PLATFORM (TILEF_SOLID | TILEF_PLATFORM | TILEF_POCKET_SOLID)
#define TF_SOLID_PLATFORM_MECH (TF_SOLID_PLATFORM | TILEF_MECHANIC)

const TileBehavior tile_table[TILE_COUNT] = {
    /* T_EMPTY        */ { 0,                                                  0,             0,                   0,        0,                0, 0 },
    /* T_SOLID        */ { TF_SOLID_PLATFORM,                                  BOUNCE_NORMAL, BOUNCE_SHORT,        0,        0,                0, 0 },
    /* T_CRACK        */ { TF_SOLID_PLATFORM_MECH,                             BOUNCE_NORMAL, BOUNCE_SHORT,        0,        0,                0, 1 },
    /* T_SPRING       */ { TILEF_SOLID | TILEF_MECHANIC | TILEF_POCKET_SOLID,  BOUNCE_SPRING, BOUNCE_SPRING_SHORT, 0,        0,                0, 0 },
    /* T_SPIKE        */ { TILEF_DANGER,                                       0,             0,                   0,        0,                0, 0 },
    /* T_COIN         */ { 0,                                                  0,             0,                   0,        EVENT_COIN + 1,   1, 0 },
    /* T_KEY          */ { 0,                                                  0,             0,                   0,        EVENT_KEY + 1,   1, 0 },
    /* T_EXIT         */ { 0,                                                  0,             0,                   0,        0,                0, 0 },
    /* T_SWITCH       */ { TILEF_SOLID | TILEF_MECHANIC | TILEF_POCKET_SOLID,  BOUNCE_NORMAL, BOUNCE_SHORT,        0,        0,                0, 0 },
    /* T_TOGGLE       */ { TF_SOLID_PLATFORM_MECH,                             BOUNCE_NORMAL, BOUNCE_SHORT,        0,        0,                0, 0 },
    /* T_FAN_L        */ { TILEF_MECHANIC,                                     0,             0,                   -3,       0,                0, 0 },
    /* T_FAN_R        */ { TILEF_MECHANIC,                                     0,             0,                   3,        0,                0, 0 },
    /* T_CONV_L       */ { TF_SOLID_PLATFORM_MECH,                             BOUNCE_NORMAL, BOUNCE_SHORT,        -FIX(1),  0,                0, 0 },
    /* T_CONV_R       */ { TF_SOLID_PLATFORM_MECH,                             BOUNCE_NORMAL, BOUNCE_SHORT,        FIX(1),   0,                0, 0 },
    /* T_WATER        */ { TILEF_DANGER,                                       0,             0,                   0,        0,                0, 0 },
    /* T_BUBBLE       */ { TILEF_MECHANIC,                                     0,             0,                   0,        EVENT_BUBBLE + 1, 1, 0 },
    /* T_MOVING       */ { TF_SOLID_PLATFORM_MECH,                             BOUNCE_NORMAL, BOUNCE_SHORT,        0,        0,                0, 0 },
    /* T_ROCK         */ { TF_SOLID_PLATFORM_MECH,                             BOUNCE_NORMAL, BOUNCE_SHORT,        0,        0,                0, 1 },
    /* T_TOGGLE_OFF   */ { 0,                                                  0,             0,                   0,        0,                0, 0 },
    /* T_ARROW_D      */ { 0,                                                  0,             0,                   0,        0,                0, 0 },
    /* T_ARROW_R      */ { 0,                                                  0,             0,                   0,        0,                0, 0 },
    /* T_WALL         */ { TILEF_SOLID | TILEF_POCKET_SOLID,                   BOUNCE_NORMAL, BOUNCE_SHORT,        0,        0,                0, 0 },
    /* T_TITLE_SHADOW */ { 0,                                                  0,             0,                   0,        0,                0, 0 },
    /* T_TITLE_FILL   */ { 0,                                                  0,             0,                   0,        0,                0, 0 }
};

/* ------------------------------------------------------------------ */
/* Globals                                                            */
/* ------------------------------------------------------------------ */

uint8_t stage[MAP_H][MAP_W];
Enemy enemies[MAX_ENEMIES];
static SaveData save_data;

uint8_t game_mode = MODE_ADVENTURE;
uint8_t selected_level = 0;
uint8_t current_level = 0;
uint16_t panic_depth = 0;
uint8_t level_world = 0;
uint8_t coins = 0;
uint8_t key = 0;
uint8_t bubble = 0;
uint8_t switch_on = 1;
uint8_t switch_cooldown = 0;
uint16_t level_time = 0;
uint8_t enemy_count = 0;

uint8_t moving_active = 0;
uint8_t moving_x = 0;
uint8_t moving_y = 0;
uint8_t moving_w = 0;
int8_t moving_dir = 1;
uint8_t moving_tick = 0;

int16_t player_x = 0;
int16_t player_y = 0;
int16_t player_vx = 0;
int16_t player_vy = 0;
uint8_t stomping = 0;
uint8_t stomp_ready = 1;
uint8_t stomp_chain = 0;
uint8_t invuln = 0;

static uint8_t feedback_kind = FEEDBACK_NONE;
static uint8_t feedback_timer = 0;
static uint8_t feedback_expired_flag = 0;

/* ------------------------------------------------------------------ */
/* HUD feedback module                                                */
/*                                                                    */
/* Private state above; callers use the accessors below. The module   */
/* maps incoming GameEvents to the on-screen feedback banner          */
/* (SHIELD/STOMP/CRACK), counts down the display timer, and surfaces  */
/* an "expired this tick" flag so the HUD owner can mark itself dirty */
/* on the frame the banner clears.                                    */
/* ------------------------------------------------------------------ */

void hud_feedback_on_event(uint8_t event) {
    /* Only certain events register; STOMP/CRACK only register if no feedback
       is currently active (preserves prior gating). SHIELD always supersedes. */
    if (event == EVENT_SHIELD) {
        feedback_kind = FEEDBACK_SHIELD;
        feedback_timer = FEEDBACK_DURATION_SHIELD;
    } else if (event == EVENT_STOMP) {
        if (feedback_timer == 0) {
            feedback_kind = FEEDBACK_STOMP;
            feedback_timer = FEEDBACK_DURATION_BREAK;
        }
    } else if (event == EVENT_CRACK) {
        if (feedback_timer == 0) {
            feedback_kind = FEEDBACK_CRACK;
            feedback_timer = FEEDBACK_DURATION_BREAK;
        }
    }
    /* All other events: no-op for HUD feedback. */
}

void hud_feedback_tick(void) {
    feedback_expired_flag = 0;
    if (feedback_timer) {
        feedback_timer--;
        if (feedback_timer == 0u) {
            feedback_kind = FEEDBACK_NONE;
            feedback_expired_flag = 1;
        }
    }
}

uint8_t hud_feedback_active(void) { return feedback_timer != 0; }
uint8_t hud_feedback_kind(void)   { return feedback_kind; }
uint8_t hud_feedback_expired_this_tick(void) { return feedback_expired_flag; }

/* ------------------------------------------------------------------ */
/* Save / checksum                                                    */
/* ------------------------------------------------------------------ */

uint8_t checksum_save(const SaveData *data) {
    const uint8_t *raw;
    uint16_t i;
    uint8_t sum;
    raw = (const uint8_t *)data;
    sum = 0x5au;
    for (i = 0; i < (uint16_t)offsetof(SaveData, checksum); i++) {
        sum = (uint8_t)((sum << 1) ^ (sum >> 7) ^ raw[i]);
    }
    return sum;
}

void save_defaults(void) {
    uint8_t i;
    save_data.magic = SAVE_MAGIC;
    save_data.version = SAVE_VERSION;
    save_data.unlocked = 1;
    save_data.panic_best = 0;
    for (i = 0; i < NUM_ADVENTURE_LEVELS; i++) save_data.best_time[i] = 0xffffu;
    save_data.checksum = checksum_save(&save_data);
}

uint8_t save_unlocked_count(void) {
    return save_data.unlocked;
}

uint16_t save_best_time(uint8_t level) {
    if (level >= NUM_ADVENTURE_LEVELS) return 0xffffu;
    return save_data.best_time[level];
}

uint16_t save_panic_best(void) {
    return save_data.panic_best;
}

void save_record_clear(uint8_t level, uint16_t time) {
    if (level >= NUM_ADVENTURE_LEVELS) return;
    if (time < save_data.best_time[level]) {
        save_data.best_time[level] = time;
    }
    save_data.checksum = checksum_save(&save_data);
}

void save_unlock_through(uint8_t level) {
    if ((uint8_t)(level + 1u) >= NUM_ADVENTURE_LEVELS) return;
    if (save_data.unlocked < (uint8_t)(level + 2u)) {
        save_data.unlocked = (uint8_t)(level + 2u);
        save_data.checksum = checksum_save(&save_data);
    }
}

void save_record_panic(uint16_t depth) {
    if (depth > save_data.panic_best) save_data.panic_best = depth;
    save_data.checksum = checksum_save(&save_data);
}

uint8_t save_validate(void) {
    if (save_data.magic != SAVE_MAGIC) return 0;
    if (save_data.version != SAVE_VERSION) return 0;
    if (save_data.checksum != checksum_save(&save_data)) return 0;
    if (save_data.unlocked == 0u || save_data.unlocked > NUM_ADVENTURE_LEVELS) return 0;
    return 1;
}

void save_data_blob(uint8_t **out_ptr, uint16_t *out_len) {
    *out_ptr = (uint8_t *)&save_data;
    *out_len = (uint16_t)sizeof(SaveData);
}

/* ------------------------------------------------------------------ */
/* Tile queries                                                       */
/* ------------------------------------------------------------------ */

uint8_t stage_tile(uint8_t x, uint8_t y) {
    if ((x >= MAP_W) || (y >= MAP_H)) return T_SOLID;
    return stage[y][x];
}

uint8_t bg_for_tile(uint8_t t) {
    if (t == T_TOGGLE) return switch_on ? T_TOGGLE : T_TOGGLE_OFF;
    return t;
}

uint8_t tile_has_flag(uint8_t t, uint8_t flag) {
    if (t >= TILE_COUNT) return 0;
    return (uint8_t)((tile_table[t].flags & flag) != 0u);
}

uint8_t is_solid_tile(uint8_t t) {
    if (t == T_TOGGLE) return switch_on;
    return tile_has_flag(t, TILEF_SOLID);
}

uint8_t is_danger_tile(uint8_t t) {
    return tile_has_flag(t, TILEF_DANGER);
}

uint8_t tile_is_mechanic(uint8_t t) {
    return tile_has_flag(t, TILEF_MECHANIC);
}

uint8_t tile_is_platform(uint8_t t) {
    return tile_has_flag(t, TILEF_PLATFORM);
}

uint8_t tile_is_pocket_solid(uint8_t t) {
    return tile_has_flag(t, TILEF_POCKET_SOLID);
}

uint8_t tile_at_fixed(int16_t fx, int16_t fy) {
    int16_t px;
    int16_t py;
    int8_t tx;
    int8_t ty;
    px = fx >> FP_SHIFT;
    py = fy >> FP_SHIFT;
    tx = (int8_t)(px >> 3);
    ty = (int8_t)(py >> 3);
    if ((tx < 0) || (ty < 0) || (tx >= MAP_W) || (ty >= MAP_H)) return T_SOLID;
    return stage[(uint8_t)ty][(uint8_t)tx];
}

uint8_t is_stomp_breakable(uint8_t tile) {
    if (tile >= TILE_COUNT) return 0;
    return tile_table[tile].breakable_by_stomp;
}

/* ------------------------------------------------------------------ */
/* Player physics primitives                                          */
/*                                                                    */
/* These were inlined statics in main.c. Pulled into game-logic.c so  */
/* host-side tests can drive them. They touch only player_* globals   */
/* and the stage[][], so no hardware adapter is required.             */
/* ------------------------------------------------------------------ */

uint8_t point_tile_x(int16_t fx) {
    int16_t px;
    px = fx >> FP_SHIFT;
    if (px < 0) return 0;
    return (uint8_t)(px >> 3);
}

uint8_t point_tile_y(int16_t fy) {
    int16_t py;
    py = fy >> FP_SHIFT;
    if (py < 0) return 0;
    return (uint8_t)(py >> 3);
}

uint8_t player_center_tile(void) {
    return tile_at_fixed((int16_t)(player_x + FIX(PLAYER_W / 2)),
                         (int16_t)(player_y + FIX(PLAYER_H / 2)));
}

uint8_t player_overlaps_exit(void) {
    return (uint8_t)(player_center_tile() == T_EXIT);
}

void clamp_player_vx(void) {
    if (player_vx > PLAYER_MAX_VX) player_vx = PLAYER_MAX_VX;
    if (player_vx < -PLAYER_MAX_VX) player_vx = -PLAYER_MAX_VX;
}

uint8_t rect_overlap(int16_t ax, int16_t ay, uint8_t aw, uint8_t ah,
                     int16_t bx, int16_t by, uint8_t bw, uint8_t bh) {
    int16_t apx;
    int16_t apy;
    int16_t bpx;
    int16_t bpy;
    apx = ax >> FP_SHIFT;
    apy = ay >> FP_SHIFT;
    bpx = bx >> FP_SHIFT;
    bpy = by >> FP_SHIFT;
    if ((apx + aw) <= bpx) return 0;
    if ((bpx + bw) <= apx) return 0;
    if ((apy + ah) <= bpy) return 0;
    if ((bpy + bh) <= apy) return 0;
    return 1;
}

/* Probe the player body, not a single center point. A tile-sized embed
 * (moving platform, switch gate, corner snap) has to be visible to rescue. */
uint8_t body_in_solid(int16_t x, int16_t y) {
    int16_t l;
    int16_t r;
    int16_t t;
    int16_t b;
    int16_t mx;
    int16_t my;
    l = (int16_t)(x + FIX(1));
    r = (int16_t)(x + FIX(PLAYER_W - 2));
    t = (int16_t)(y + FIX(1));
    b = (int16_t)(y + FIX(PLAYER_H - 2));
    mx = (int16_t)(x + FIX(PLAYER_W / 2));
    my = (int16_t)(y + FIX(PLAYER_H / 2));
    if (is_solid_tile(tile_at_fixed(l, t))) return 1;
    if (is_solid_tile(tile_at_fixed(r, t))) return 1;
    if (is_solid_tile(tile_at_fixed(l, b))) return 1;
    if (is_solid_tile(tile_at_fixed(r, b))) return 1;
    if (is_solid_tile(tile_at_fixed(mx, my))) return 1;
    return 0;
}

/* Both neighboring tiles of the body center are solid. That is the shaft
 * that a bounce cannot steer out of. One open side is not a trap. */
uint8_t player_walled(void) {
    uint8_t tx;
    uint8_t ty;
    tx = point_tile_x((int16_t)(player_x + FIX(PLAYER_W / 2)));
    ty = point_tile_y((int16_t)(player_y + FIX(PLAYER_H / 2)));
    if ((tx == 0u) || (tx >= (uint8_t)(MAP_W - 1u))) return 1;
    if (!is_solid_tile(stage_tile((uint8_t)(tx - 1u), ty))) return 0;
    if (!is_solid_tile(stage_tile((uint8_t)(tx + 1u), ty))) return 0;
    return 1;
}

uint8_t player_touches_tile(uint8_t want) {
    int16_t l;
    int16_t r;
    int16_t t;
    int16_t b;
    l = player_x;
    r = (int16_t)(player_x + FIX(PLAYER_W - 1));
    t = player_y;
    b = (int16_t)(player_y + FIX(PLAYER_H - 1));
    if (tile_at_fixed(l, t) == want) return 1;
    if (tile_at_fixed(r, t) == want) return 1;
    if (tile_at_fixed(l, b) == want) return 1;
    if (tile_at_fixed(r, b) == want) return 1;
    if (player_center_tile() == want) return 1;
    return 0;
}

/* True when this frame's fall started above the enemy, even if a 6px step
 * tunneled past the old 3px stomp window. Side bumps still hurt. */
uint8_t falling_stomp(int16_t py, int16_t vy, int16_t ey) {
    int16_t prev_feet;
    if (vy <= 0) return 0;
    prev_feet = (int16_t)(py - vy + FIX(PLAYER_H));
    if (prev_feet <= (int16_t)(ey + FIX(3))) return 1;
    if ((int16_t)(py + FIX(PLAYER_H - 2)) < (int16_t)(ey + FIX(4))) return 1;
    return 0;
}

static const int8_t eject_ox[14] = { 0, -1, 1, 0, -2, 2, -4, 4, 0, -8, 8, 0, -8, 8 };
static const int8_t eject_oy[14] = { -1, 0, 0, -2, -1, -1, 0, 0, -4, -2, -2, -8, -8, -8 };

/* Push an embedded body to the nearest free spot. Returns 1 if it moved. */
uint8_t eject_player(void) {
    uint8_t i;
    int16_t nx;
    int16_t ny;
    if (!body_in_solid(player_x, player_y)) return 0;
    for (i = 0; i < 14u; i++) {
        nx = (int16_t)(player_x + (int16_t)((int16_t)eject_ox[i] << FP_SHIFT));
        ny = (int16_t)(player_y + (int16_t)((int16_t)eject_oy[i] << FP_SHIFT));
        if (nx < FIX(8)) continue;
        if (ny < FIX(16)) continue;
        if (!body_in_solid(nx, ny)) {
            player_x = nx;
            player_y = ny;
            return 1;
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Stage builders                                                     */
/* ------------------------------------------------------------------ */

void add_platform(uint8_t x, uint8_t y, uint8_t w, uint8_t tile) {
    uint8_t i;
    for (i = 0; i < w; i++) {
        if ((uint8_t)(x + i) < MAP_W) stage[y][x + i] = tile;
    }
}

void add_enemy(uint8_t tx, uint8_t ty, int8_t vx) {
    if (enemy_count >= MAX_ENEMIES) return;
    enemies[enemy_count].x = FIX(tx * TILE_PX);
    enemies[enemy_count].y = FIX(ty * TILE_PX);
    enemies[enemy_count].vx = vx;
    enemies[enemy_count].alive = 1;
    enemy_count++;
}

void set_spawn_px(uint8_t x, uint8_t y) {
    player_x = FIX(x);
    player_y = FIX(y);
    player_vx = 0;
    player_vy = FIX(-5);
    stomping = 0;
    stomp_ready = 1;
    stomp_chain = 0;
}

void add_coin_line(uint8_t x, uint8_t y, uint8_t w) {
    uint8_t i;
    for (i = 0; i < w; i++) {
        if (((uint8_t)(x + i) < MAP_W) && (y < MAP_H) && (stage[y][x + i] == T_EMPTY)) {
            stage[y][x + i] = T_COIN;
        }
    }
}

void add_hazard_line(uint8_t x, uint8_t y, uint8_t w, uint8_t tile) {
    uint8_t i;
    for (i = 0; i < w; i++) {
        if (((uint8_t)(x + i) < MAP_W) && (y < MAP_H) && (stage[y][x + i] == T_EMPTY)) {
            stage[y][x + i] = tile;
        }
    }
}

void add_tile_if_empty(uint8_t x, uint8_t y, uint8_t tile) {
    if ((x < MAP_W) && (y < MAP_H) && (stage[y][x] == T_EMPTY)) stage[y][x] = tile;
}

void add_platform_if_empty(uint8_t x, uint8_t y, uint8_t w, uint8_t tile) {
    uint8_t i;
    for (i = 0; i < w; i++) add_tile_if_empty((uint8_t)(x + i), y, tile);
}

void add_stomp_route(uint8_t x, uint8_t y, uint8_t w) {
    add_platform_if_empty(x, y, w, T_ROCK);
    if (y > 3u) add_coin_line(x, (uint8_t)(y - 1u), w);
}

void add_route_step(uint8_t x, uint8_t y, uint8_t w, uint8_t tile) {
    add_platform_if_empty(x, y, w, tile);
    if (y > 3u) add_coin_line(x, (uint8_t)(y - 1u), w);
}

void place_marker_down(uint8_t x, uint8_t y) {
    uint8_t my;
    if ((x >= MAP_W) || (y <= (uint8_t)(CEILING_Y + 1u))) return;
    my = (uint8_t)(y - 1u);
    if (stage[my][x] == T_EMPTY) stage[my][x] = T_ARROW_D;
}

void place_exit(uint8_t x, uint8_t y) {
    if ((x >= MAP_W) || (y >= MAP_H)) return;
    stage[y][x] = T_EXIT;
    place_marker_down(x, y);
}

void place_key(uint8_t x, uint8_t y) {
    if ((x >= MAP_W) || (y >= MAP_H)) return;
    stage[y][x] = T_KEY;
    place_marker_down(x, y);
}

void clear_if_danger(uint8_t x, uint8_t y) {
    if (is_danger_tile(stage[y][x])) stage[y][x] = T_EMPTY;
}

static void clear_if_platform(uint8_t x, uint8_t y) {
    if (tile_is_platform(stage[y][x])) stage[y][x] = T_EMPTY;
}

void soften_exit(void) {
    clear_if_danger((uint8_t)(EXIT_X - 2u), EXIT_Y);
    clear_if_danger((uint8_t)(EXIT_X - 1u), EXIT_Y);
    clear_if_danger(EXIT_X, (uint8_t)(EXIT_Y - 1u));
    place_marker_down(EXIT_X, EXIT_Y);
}

void unpin_goal_tiles(void) {
    uint8_t x;
    uint8_t y;
    for (y = (uint8_t)(CEILING_Y + 1u); y < (uint8_t)(MAP_H - 1u); y++) {
        for (x = 1; x < (uint8_t)(MAP_W - 1u); x++) {
            if (stage[y][x] == T_KEY) {
                clear_if_platform((uint8_t)(x - 1u), y);
                clear_if_platform((uint8_t)(x + 1u), y);
                clear_if_platform(x, (uint8_t)(y - 1u));
            }
        }
    }
}

void fill_one_tile_pockets(void) {
    uint8_t x;
    uint8_t y;
    uint8_t tile;
    for (y = (uint8_t)(CEILING_Y + 1u); y < (uint8_t)(MAP_H - 1u); y++) {
        for (x = 1; x < (uint8_t)(MAP_W - 1u); x++) {
            tile = stage[y][x];
            if ((tile == T_EMPTY || tile == T_COIN || tile == T_ARROW_D || tile == T_ARROW_R) &&
                tile_is_pocket_solid(stage[(uint8_t)(y + 1u)][x]) &&
                tile_is_pocket_solid(stage[y][(uint8_t)(x - 1u)]) &&
                tile_is_pocket_solid(stage[y][(uint8_t)(x + 1u)])) {
                stage[y][x] = T_SOLID;
            }
        }
    }
}

uint16_t rng_step(uint16_t seed) {
    return (uint16_t)(seed * 1109u + 1987u);
}

void reset_common(void) {
    uint8_t x;
    uint8_t y;
    for (y = 0; y < MAP_H; y++) {
        for (x = 0; x < MAP_W; x++) stage[y][x] = T_EMPTY;
    }
    for (x = 0; x < MAP_W; x++) stage[CEILING_Y][x] = T_WALL;
    for (x = 0; x < MAP_W; x++) stage[FLOOR_Y][x] = T_WALL;
    for (y = CEILING_Y; y < MAP_H; y++) {
        stage[y][0] = T_WALL;
        stage[y][MAP_W - 1u] = T_WALL;
    }
    enemy_count = 0;
    moving_active = 0;
    moving_tick = 0;
    switch_on = 1;
    switch_cooldown = 0;
    coins = 0;
    key = 0;
    bubble = 0;
    invuln = 0;
    stomping = 0;
    stomp_ready = 1;
    stomp_chain = 0;
    feedback_kind = FEEDBACK_NONE;
    feedback_timer = 0;
    level_time = 0;
    set_spawn_px(24, 88);
}

void begin_room(uint8_t world) {
    level_world = world;
    reset_common();
    place_exit(EXIT_X, EXIT_Y);
}

void set_room_switch(uint8_t on) {
    switch_on = on;
}

void add_moving_platform(uint8_t x, uint8_t y, uint8_t w, int8_t dir) {
    moving_active = 1;
    moving_x = x;
    moving_y = y;
    moving_w = w;
    moving_dir = dir;
    add_platform(moving_x, moving_y, moving_w, T_MOVING);
}

void sprinkle_coins(uint8_t seed, uint8_t count) {
    uint8_t i;
    uint8_t x;
    uint8_t y;
    for (i = 0; i < count; i++) {
        x = (uint8_t)(2u + ((uint8_t)(seed + i * 5u) % (uint8_t)(MAP_W - 4u)));
        y = (uint8_t)(3u + ((uint8_t)(seed + i * 3u) % (uint8_t)(FLOOR_Y - 4u)));
        if (stage[y][x] == T_EMPTY) stage[y][x] = T_COIN;
    }
}

static uint8_t course_hazard(uint8_t world, uint8_t local) {
    if (world == 2u || world >= 4u) return (local & 1u) ? T_WATER : T_SPIKE;
    return T_SPIKE;
}

static void course_pad(uint8_t x, uint8_t y, uint8_t w, uint8_t tile) {
    if ((y == 0u) || (y >= FLOOR_Y) || (x >= MAP_W)) return;
    add_platform(x, y, w, tile);
    if (y > 1u) add_coin_line(x, (uint8_t)(y - 1u), (w > 1u) ? (uint8_t)(w - 1u) : 1u);
}

static void course_pit(uint8_t x, uint8_t w, uint8_t tile) {
    uint8_t i;
    for (i = 0; i < w; i++) {
        if ((uint8_t)(x + i) >= (uint8_t)(MAP_W - 2u)) return;
        if (stage[EXIT_Y][x + i] == T_EMPTY) stage[EXIT_Y][x + i] = tile;
    }
}

static void course_finale(void) {
    course_pad(38, 12, 3, T_SOLID);
    place_key(39, 11);
    place_exit(EXIT_X, EXIT_Y);
    soften_exit();
    stage[11][5] = T_ARROW_R;
}

/* Five beats march right. The floor is a safety net; the fun line is the
 * platforms, coin arcs, and short pits you have to bounce across. */
static void place_chunk(uint8_t kind, uint8_t x, uint8_t world, uint8_t local, uint8_t i) {
    uint8_t y;
    uint8_t hazard;
    uint8_t tile;
    y = (uint8_t)(9u + ((uint8_t)(local + i) % 3u));
    hazard = course_hazard(world, local);
    tile = T_SOLID;
    if (world == 1u || world >= 4u) tile = T_TOGGLE;
    else if (world == 3u) tile = (i & 1u) ? T_CONV_R : T_CONV_L;
    else if ((local + i) & 1u) tile = T_CRACK;

    if (kind == 0u) {
        course_pad(x, y, 3, T_SOLID);
        course_pad((uint8_t)(x + 3u), (uint8_t)(y - 2u), 2, T_SOLID);
    } else if (kind == 1u) {
        course_pit(x, (uint8_t)(2u + (local & 1u)), hazard);
        course_pad((uint8_t)(x + 3u), y, 3, T_SOLID);
    } else if (kind == 2u) {
        if (stage[12][x] == T_EMPTY) stage[12][x] = T_SPRING;
        course_pit((uint8_t)(x + 1u), 2, hazard);
        course_pad((uint8_t)(x + 3u), (uint8_t)(y - 1u), 3, T_SOLID);
    } else if (kind == 3u) {
        course_pad(x, y, 3, (local & 1u) ? T_ROCK : T_CRACK);
        if (y > 2u) add_coin_line(x, (uint8_t)(y - 2u), 2);
    } else if (kind == 4u) {
        course_pad(x, 12, 4, T_SOLID);
        add_platform(x, 8, 4, T_SOLID);
        add_coin_line(x, 11, 3);
    } else if (kind == 5u) {
        if (stage[12][x] == T_EMPTY) stage[12][x] = T_SWITCH;
        course_pad((uint8_t)(x + 2u), y, 3, T_TOGGLE);
    } else if (kind == 6u) {
        course_pit(x, 3, T_WATER);
        if (stage[10][x] == T_EMPTY) stage[10][x] = T_BUBBLE;
        course_pad((uint8_t)(x + 3u), y, 3, T_SOLID);
    } else if (kind == 7u) {
        stage[8][x] = (i & 1u) ? T_FAN_R : T_FAN_L;
        course_pit((uint8_t)(x + 1u), 2, hazard);
        course_pad((uint8_t)(x + 3u), y, 3, T_SOLID);
    } else if (kind == 8u) {
        course_pad(x, 12, 4, (i & 1u) ? T_CONV_R : T_CONV_L);
        course_pad((uint8_t)(x + 3u), (uint8_t)(y - 1u), 2, T_SOLID);
    } else {
        if (!moving_active) add_moving_platform(x, 8, 3, 1);
        else course_pad(x, 8, 3, T_SOLID);
        course_pad(x, 12, 3, T_SOLID);
    }
    if ((i & 1u) == 0u) {
        add_platform_if_empty((uint8_t)(x + 1u), (uint8_t)(5u + (local & 1u)), 2, tile);
        add_coin_line((uint8_t)(x + 1u), (uint8_t)(4u + (local & 1u)), 2);
    }
    /* Low stepping stones keep a readable rightward line above the hazard lane. */
    add_platform_if_empty(x, 12, 3, T_SOLID);
}

static uint8_t chunk_kind(uint8_t world, uint8_t local, uint8_t i) {
    uint8_t pick;
    pick = (uint8_t)((local + (uint8_t)(i * 3u) + world) % 10u);
    if ((world == 0u) && (local < 3u)) return (uint8_t)((i + local) % 3u);
    if (world == 1u) return (i & 1u) ? 5u : (pick == 6u ? 1u : pick);
    if (world == 2u) return (i & 1u) ? 6u : (pick == 5u ? 7u : pick);
    if (world == 3u) return (i & 1u) ? 8u : (pick == 5u ? 9u : pick);
    return pick;
}

static void build_course(uint8_t world, uint8_t local, uint8_t spice) {
    uint8_t i;
    uint8_t kind;
    begin_room(world);
    if ((world == 1u) || (world >= 4u)) set_room_switch(0);
    set_spawn_px(24, 88);
    course_pad(2, 12, 4, T_SOLID);
    for (i = 0; i < 5u; i++) {
        kind = chunk_kind(world, local, i);
        if ((spice > 6u) && (i & 1u)) kind = 1u;
        place_chunk(kind, (uint8_t)(8u + (uint8_t)(i * 6u)), world, local, i);
    }
    add_coin_line(14, 4, 3);
    course_pad(16, 7, 3, T_SOLID);
    if (local >= 4u) course_pad((uint8_t)(22u + (local & 3u)), 10, 2, T_ROCK);
    if (local >= 8u) course_pit((uint8_t)(27u + (local & 3u)), 3, course_hazard(world, local));
    if (local >= 12u) add_enemy((uint8_t)(4u + (local & 1u)), 11, (local & 1u) ? -1 : 1);
    if (spice >= 2u) add_enemy(10, 11, -1);
    if ((world == 2u) || (world >= 4u)) {
        if (stage[9][12] == T_EMPTY) stage[9][12] = T_BUBBLE;
    }
    if ((world == 1u) || (world >= 4u)) stage[12][6] = T_SWITCH;
    if (world == 3u) {
        course_pad(30, 12, 4, T_CONV_R);
        course_pad(34, 10, 3, T_CONV_L);
        course_pad(20, 12, 4, T_CONV_R);
    }
    if (world >= 4u) {
        course_pad(32, 12, 3, T_TOGGLE);
        if (stage[8][18] == T_EMPTY) stage[8][18] = T_FAN_R;
    }
    /* Hazard lane: falling off the bounce path hurts. The opening and the
     * door pocket stay clean so spawn and the exit are never cheap deaths. */
    {
        uint8_t hx;
        uint8_t hazard;
        hazard = course_hazard(world, local);
        for (hx = 10; hx < 43u; hx++) {
            if (stage[EXIT_Y][hx] == T_EMPTY) stage[EXIT_Y][hx] = hazard;
        }
    }
    course_finale();
    unpin_goal_tiles();
    fill_one_tile_pockets();
    soften_exit();
}

void generate_adventure(uint8_t level) {
    build_course((uint8_t)(level >> 4), (uint8_t)(level & 15u), 0);
}

void generate_panic(uint16_t depth) {
    uint8_t spice;
    spice = (uint8_t)(depth / 4u);
    if (spice > 12u) spice = 12u;
    build_course(4, (uint8_t)(depth & 15u), spice);
}
