#include <pebble.h>

// ── Platform-adaptive layout constants ───────────────────────────────────────

#ifdef PBL_ROUND
  #define LAND_W        180
  #define LAND_H        180
  #define P1_AX_DEFAULT  45
  #define P2_AX_DEFAULT 135
  #define JEDI_AY        90
  #define BAR_MAX_W      70
  #define BAR_P2_RIGHT  175
  #define SABER_IDLE     32
  #define SABER_ATK      52
  #define SCREEN_MAX_X  179
#else
  #define LAND_W        168
  #define LAND_H        144
  #define P1_AX_DEFAULT  38
  #define P2_AX_DEFAULT 130
  #define JEDI_AY        90
  #define BAR_MAX_W      60
  #define BAR_P2_RIGHT  164
  #define SABER_IDLE     28
  #define SABER_ATK      45
  #define SCREEN_MAX_X  143
#endif

#define MAX_HEALTH          100
#define DAMAGE_PER_HIT        5
#define ATTACK_ANIM_TICKS     3
#define HIT_FLASH_TICKS       1
#define GAME_TICK_MS         50
#define SETTINGS_PERSIST_KEY  0

// ── Data structures ───────────────────────────────────────────────────────────

typedef enum {
    STATE_MENU,
    STATE_PLAYING,
    STATE_GAME_OVER
} GameState;

typedef struct {
    int  health;
    bool is_attacking;
    int  attack_timer;
    bool is_hit;
    int  hit_timer;
} Player;

typedef struct {
    bool flip_screen;
} Settings;

typedef struct {
    GameState  state;
    Player     p1;
    Player     p2;
    Settings   settings;
    int        winner;
    AppTimer  *game_timer;
    Window    *window;
    Window    *settings_window;
    Layer     *canvas_layer;
} Game;

static Game  s_game;
static Layer *s_settings_canvas;

// ── Forward declarations ──────────────────────────────────────────────────────

static void transition_to_playing(void);
static void transition_to_menu(void);
static void transition_to_game_over(int winner);
static void start_game_timer(void);

// ── Coordinate transform: landscape → portrait screen ────────────────────────

static GPoint land_to_screen(int lx, int ly) {
    return GPoint(SCREEN_MAX_X - ly, lx);
}

// ── Drawing helpers ───────────────────────────────────────────────────────────

static void land_draw_line(GContext *ctx, int lx1, int ly1, int lx2, int ly2) {
    graphics_draw_line(ctx, land_to_screen(lx1, ly1), land_to_screen(lx2, ly2));
}

static void land_fill_rect(GContext *ctx, int lx, int ly, int lw, int lh) {
    GPoint p1 = land_to_screen(lx,      ly);
    GPoint p2 = land_to_screen(lx+lw-1, ly+lh-1);
    int sx = (p1.x < p2.x) ? p1.x : p2.x;
    int sy = (p1.y < p2.y) ? p1.y : p2.y;
    int sw = (p2.x - p1.x);
    int sh = (p2.y - p1.y);
    if (sw < 0) sw = -sw;
    if (sh < 0) sh = -sh;
    graphics_fill_rect(ctx, GRect(sx, sy, sw + 1, sh + 1), 0, GCornerNone);
}

static void land_fill_circle(GContext *ctx, int lx, int ly, uint16_t r) {
    graphics_fill_circle(ctx, land_to_screen(lx, ly), r);
}

static void land_draw_circle(GContext *ctx, int lx, int ly, uint16_t r) {
    graphics_draw_circle(ctx, land_to_screen(lx, ly), r);
}

// Text: landscape box (lx,ly,lw,lh) maps to portrait screen rect.
// In portrait: sx = SCREEN_MAX_X - ly - lh + 1, sy = lx, sw = lh, sh = lw
static void draw_rotated_text(GContext *ctx, const char *text,
                               int lx, int ly, int lw, int lh,
                               GFont font, GTextAlignment align) {
    int sx = SCREEN_MAX_X - ly - lh + 1;
    int sy = lx;
    int sw = lh;
    int sh = lw;
    graphics_draw_text(ctx, text, font,
                       GRect(sx, sy, sw, sh),
                       GTextOverflowModeWordWrap, align, NULL);
}

// ── Jedi figure drawing ───────────────────────────────────────────────────────

// side=0: saber extends rightward (left Jedi)
// side=1: saber extends leftward (right Jedi)
static void draw_jedi(GContext *ctx, int ax, int ay,
                      int side, bool attacking, bool hit_flash) {
    int saber_reach = attacking ? SABER_ATK : SABER_IDLE;

#ifdef PBL_COLOR
    // Saber
    GColor saber_color = (side == 0) ? GColorBlue : GColorRed;
    graphics_context_set_stroke_color(ctx, saber_color);
    graphics_context_set_stroke_width(ctx, 3);
    if (side == 0) {
        land_draw_line(ctx, ax+18, ay-10, ax+18+saber_reach, ay-10);
    } else {
        land_draw_line(ctx, ax-18, ay-10, ax-18-saber_reach, ay-10);
    }
    graphics_context_set_stroke_width(ctx, 1);

    // Body
    GColor body_color = hit_flash ? GColorYellow : GColorLightGray;
    graphics_context_set_fill_color(ctx, body_color);
    land_fill_rect(ctx, ax-6, ay-22, 12, 22);

    // Head
    graphics_context_set_fill_color(ctx, body_color);
    land_fill_circle(ctx, ax, ay-32, 8);
    graphics_context_set_stroke_color(ctx, GColorBlack);
    land_draw_circle(ctx, ax, ay-32, 8);

    // Arms
    graphics_context_set_stroke_color(ctx, GColorDarkGray);
    land_draw_line(ctx, ax-6, ay-16, ax-18, ay-10);
    land_draw_line(ctx, ax+6, ay-16, ax+18, ay-10);

    // Legs
    graphics_context_set_stroke_color(ctx, GColorDarkGray);
    land_draw_line(ctx, ax-4, ay, ax-8, ay+22);
    land_draw_line(ctx, ax+4, ay, ax+8, ay+22);

#else
    // Aplite B&W

    // Saber
    graphics_context_set_stroke_color(ctx, GColorWhite);
    graphics_context_set_stroke_width(ctx, 2);
    if (side == 0) {
        land_draw_line(ctx, ax+18, ay-10, ax+18+saber_reach, ay-10);
    } else {
        land_draw_line(ctx, ax-18, ay-10, ax-18-saber_reach, ay-10);
    }
    graphics_context_set_stroke_width(ctx, 1);

    // Body: hollow on hit flash (strobe effect on black bg)
    graphics_context_set_stroke_color(ctx, GColorWhite);
    if (!hit_flash) {
        graphics_context_set_fill_color(ctx, GColorWhite);
        land_fill_rect(ctx, ax-6, ay-22, 12, 22);
    } else {
        // Just draw outline
        land_draw_line(ctx, ax-6, ay-22, ax+6,  ay-22);
        land_draw_line(ctx, ax+6, ay-22, ax+6,  ay);
        land_draw_line(ctx, ax+6, ay,    ax-6,  ay);
        land_draw_line(ctx, ax-6, ay,    ax-6,  ay-22);
    }

    // Head
    if (!hit_flash) {
        graphics_context_set_fill_color(ctx, GColorWhite);
        land_fill_circle(ctx, ax, ay-32, 8);
    } else {
        land_draw_circle(ctx, ax, ay-32, 8);
    }

    // Arms
    graphics_context_set_stroke_color(ctx, GColorWhite);
    land_draw_line(ctx, ax-6, ay-16, ax-18, ay-10);
    land_draw_line(ctx, ax+6, ay-16, ax+18, ay-10);

    // Legs
    land_draw_line(ctx, ax-4, ay, ax-8, ay+22);
    land_draw_line(ctx, ax+4, ay, ax+8, ay+22);
#endif
}

// ── Health bars ───────────────────────────────────────────────────────────────

static void draw_health_bars(GContext *ctx, int p1_hp, int p2_hp) {
    int bar_y  = 2;
    int bar_h  = 8;
    int bar_x1 = 4;                     // P1 left edge
    int bar_x2 = BAR_P2_RIGHT;          // P2 right edge

    int p1_w = (p1_hp * BAR_MAX_W) / MAX_HEALTH;
    int p2_w = (p2_hp * BAR_MAX_W) / MAX_HEALTH;

    // P1 fill
#ifdef PBL_COLOR
    graphics_context_set_fill_color(ctx, GColorGreen);
#else
    graphics_context_set_fill_color(ctx, GColorWhite);
#endif
    if (p1_w > 0) land_fill_rect(ctx, bar_x1, bar_y, p1_w, bar_h);

    // P1 border
    graphics_context_set_stroke_color(ctx, GColorWhite);
    land_draw_line(ctx, bar_x1,           bar_y,       bar_x1+BAR_MAX_W, bar_y);
    land_draw_line(ctx, bar_x1,           bar_y+bar_h, bar_x1+BAR_MAX_W, bar_y+bar_h);
    land_draw_line(ctx, bar_x1,           bar_y,       bar_x1,           bar_y+bar_h);
    land_draw_line(ctx, bar_x1+BAR_MAX_W, bar_y,       bar_x1+BAR_MAX_W, bar_y+bar_h);

    // P2 fill (right-aligned: bar grows leftward)
#ifdef PBL_COLOR
    graphics_context_set_fill_color(ctx, GColorRed);
#else
    graphics_context_set_fill_color(ctx, GColorWhite);
#endif
    if (p2_w > 0) land_fill_rect(ctx, bar_x2 - p2_w, bar_y, p2_w, bar_h);

    // P2 border
    graphics_context_set_stroke_color(ctx, GColorWhite);
    int p2_left = bar_x2 - BAR_MAX_W;
    land_draw_line(ctx, p2_left, bar_y,       bar_x2, bar_y);
    land_draw_line(ctx, p2_left, bar_y+bar_h, bar_x2, bar_y+bar_h);
    land_draw_line(ctx, p2_left, bar_y,       p2_left, bar_y+bar_h);
    land_draw_line(ctx, bar_x2,  bar_y,       bar_x2,  bar_y+bar_h);
}

// ── Screen draw routines ──────────────────────────────────────────────────────

static void draw_menu(GContext *ctx) {
    GFont big   = fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD);
    GFont small = fonts_get_system_font(FONT_KEY_GOTHIC_14);

    graphics_context_set_text_color(ctx, GColorWhite);
    draw_rotated_text(ctx, "JEDI DUEL",       10, 20, LAND_W-20, 30, big,   GTextAlignmentCenter);
    draw_rotated_text(ctx, "UP / DOWN",       10, 58, LAND_W-20, 20, small, GTextAlignmentCenter);
    draw_rotated_text(ctx, "to start",        10, 76, LAND_W-20, 18, small, GTextAlignmentCenter);
    draw_rotated_text(ctx, "SELECT=Settings", 10,100, LAND_W-20, 16, small, GTextAlignmentCenter);
}

static void draw_game(GContext *ctx) {
    bool flip = s_game.settings.flip_screen;

    int p1_ax = flip ? P2_AX_DEFAULT : P1_AX_DEFAULT;
    int p2_ax = flip ? P1_AX_DEFAULT : P2_AX_DEFAULT;

    // side=0 means saber extends rightward (toward center from left)
    // When flipped, P1 is on the right so its saber goes left (side=1)
    int p1_side = flip ? 1 : 0;
    int p2_side = flip ? 0 : 1;

    draw_health_bars(ctx, s_game.p1.health, s_game.p2.health);
    draw_jedi(ctx, p1_ax, JEDI_AY, p1_side, s_game.p1.is_attacking, s_game.p1.is_hit);
    draw_jedi(ctx, p2_ax, JEDI_AY, p2_side, s_game.p2.is_attacking, s_game.p2.is_hit);

    // Center dividing line
    graphics_context_set_stroke_color(ctx, GColorDarkGray);
    land_draw_line(ctx, LAND_W/2, 15, LAND_W/2, LAND_H-5);
}

static void draw_game_over(GContext *ctx) {
    char msg[24];
    snprintf(msg, sizeof(msg), "PLAYER %d WINS!", s_game.winner);

    GFont big   = fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD);
    GFont small = fonts_get_system_font(FONT_KEY_GOTHIC_14);

    graphics_context_set_text_color(ctx, GColorWhite);
    draw_rotated_text(ctx, msg,               10, 30, LAND_W-20, 30, big,   GTextAlignmentCenter);
    draw_rotated_text(ctx, "UP/DOWN: rematch", 10, 72, LAND_W-20, 18, small, GTextAlignmentCenter);
    draw_rotated_text(ctx, "SELECT: menu",     10, 94, LAND_W-20, 18, small, GTextAlignmentCenter);
}

static void canvas_update_proc(Layer *layer, GContext *ctx) {
    // Black background
    graphics_context_set_fill_color(ctx, GColorBlack);
    graphics_fill_rect(ctx, layer_get_bounds(layer), 0, GCornerNone);

    switch (s_game.state) {
        case STATE_MENU:      draw_menu(ctx);      break;
        case STATE_PLAYING:   draw_game(ctx);      break;
        case STATE_GAME_OVER: draw_game_over(ctx); break;
    }
}

// ── Settings window ───────────────────────────────────────────────────────────

static void settings_canvas_update_proc(Layer *layer, GContext *ctx) {
    graphics_context_set_fill_color(ctx, GColorBlack);
    graphics_fill_rect(ctx, layer_get_bounds(layer), 0, GCornerNone);

    GFont bold  = fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD);
    GFont norm  = fonts_get_system_font(FONT_KEY_GOTHIC_18);
    GFont small = fonts_get_system_font(FONT_KEY_GOTHIC_14);

    graphics_context_set_text_color(ctx, GColorWhite);
    draw_rotated_text(ctx, "SETTINGS",    10, 15, LAND_W-20, 24, bold,  GTextAlignmentCenter);

    char flip_line[28];
    snprintf(flip_line, sizeof(flip_line), "Flip: %s",
             s_game.settings.flip_screen ? "ON (lefty)" : "OFF (righty)");
    draw_rotated_text(ctx, flip_line,     10, 50, LAND_W-20, 22, norm,  GTextAlignmentCenter);

    draw_rotated_text(ctx, "UP=Toggle",   10, 82, LAND_W-20, 18, small, GTextAlignmentCenter);
    draw_rotated_text(ctx, "SELECT=Save", 10,102, LAND_W-20, 18, small, GTextAlignmentCenter);
    draw_rotated_text(ctx, "BACK=Cancel", 10,122, LAND_W-20, 18, small, GTextAlignmentCenter);
}

static void settings_up_handler(ClickRecognizerRef rec, void *ctx) {
    s_game.settings.flip_screen = !s_game.settings.flip_screen;
    layer_mark_dirty(s_settings_canvas);
}

static void settings_select_handler(ClickRecognizerRef rec, void *ctx) {
    persist_write_int(SETTINGS_PERSIST_KEY, s_game.settings.flip_screen ? 1 : 0);
    window_stack_pop(true);
}

static void settings_click_config_provider(void *context) {
    window_single_click_subscribe(BUTTON_ID_UP,     settings_up_handler);
    window_single_click_subscribe(BUTTON_ID_SELECT, settings_select_handler);
}

static void settings_window_load(Window *window) {
    Layer *root = window_get_root_layer(window);
    GRect bounds = layer_get_bounds(root);
    s_settings_canvas = layer_create(bounds);
    layer_set_update_proc(s_settings_canvas, settings_canvas_update_proc);
    layer_add_child(root, s_settings_canvas);
    window_set_click_config_provider(window, settings_click_config_provider);
}

static void settings_window_unload(Window *window) {
    layer_destroy(s_settings_canvas);
    s_settings_canvas = NULL;
    window_destroy(s_game.settings_window);
    s_game.settings_window = NULL;
    // Resume timer if game was paused
    if (s_game.state == STATE_PLAYING) {
        start_game_timer();
    }
    layer_mark_dirty(s_game.canvas_layer);
}

static void open_settings_window(void) {
    if (s_game.game_timer) {
        app_timer_cancel(s_game.game_timer);
        s_game.game_timer = NULL;
    }
    s_game.settings_window = window_create();
    window_set_background_color(s_game.settings_window, GColorBlack);
    window_set_window_handlers(s_game.settings_window, (WindowHandlers){
        .load   = settings_window_load,
        .unload = settings_window_unload,
    });
    window_stack_push(s_game.settings_window, true);
}

// ── Game logic ────────────────────────────────────────────────────────────────

static void load_settings(void) {
    s_game.settings.flip_screen = (persist_read_int(SETTINGS_PERSIST_KEY) == 1);
}

static void do_attack(Player *attacker, Player *defender, int winner_id) {
    attacker->is_attacking = true;
    attacker->attack_timer = ATTACK_ANIM_TICKS;

    defender->health -= DAMAGE_PER_HIT;
    if (defender->health < 0) defender->health = 0;

    defender->is_hit   = true;
    defender->hit_timer = HIT_FLASH_TICKS;

    if (defender->health == 0) {
        transition_to_game_over(winner_id);
    } else {
        layer_mark_dirty(s_game.canvas_layer);
    }
}

static void tick_animation_timers(void) {
    bool dirty = false;

    if (s_game.p1.attack_timer > 0) {
        if (--s_game.p1.attack_timer == 0) s_game.p1.is_attacking = false;
        dirty = true;
    }
    if (s_game.p2.attack_timer > 0) {
        if (--s_game.p2.attack_timer == 0) s_game.p2.is_attacking = false;
        dirty = true;
    }
    if (s_game.p1.hit_timer > 0) {
        if (--s_game.p1.hit_timer == 0) s_game.p1.is_hit = false;
        dirty = true;
    }
    if (s_game.p2.hit_timer > 0) {
        if (--s_game.p2.hit_timer == 0) s_game.p2.is_hit = false;
        dirty = true;
    }

    if (dirty) layer_mark_dirty(s_game.canvas_layer);
}

static void game_tick_handler(void *context) {
    s_game.game_timer = NULL;
    if (s_game.state != STATE_PLAYING) return;

    tick_animation_timers();

    s_game.game_timer = app_timer_register(GAME_TICK_MS, game_tick_handler, NULL);
}

static void start_game_timer(void) {
    if (s_game.game_timer) app_timer_cancel(s_game.game_timer);
    s_game.game_timer = app_timer_register(GAME_TICK_MS, game_tick_handler, NULL);
}

static void transition_to_menu(void) {
    if (s_game.game_timer) {
        app_timer_cancel(s_game.game_timer);
        s_game.game_timer = NULL;
    }
    s_game.state  = STATE_MENU;
    s_game.winner = 0;
    layer_mark_dirty(s_game.canvas_layer);
}

static void transition_to_playing(void) {
    s_game.state = STATE_PLAYING;
    s_game.p1 = (Player){ .health = MAX_HEALTH };
    s_game.p2 = (Player){ .health = MAX_HEALTH };
    s_game.winner = 0;
    start_game_timer();
    layer_mark_dirty(s_game.canvas_layer);
}

static void transition_to_game_over(int winner) {
    s_game.state  = STATE_GAME_OVER;
    s_game.winner = winner;
    if (s_game.game_timer) {
        app_timer_cancel(s_game.game_timer);
        s_game.game_timer = NULL;
    }
    layer_mark_dirty(s_game.canvas_layer);
}

// ── Click handlers ────────────────────────────────────────────────────────────

static void up_click_handler(ClickRecognizerRef rec, void *ctx) {
    switch (s_game.state) {
        case STATE_PLAYING:
            if (!s_game.settings.flip_screen) {
                do_attack(&s_game.p1, &s_game.p2, 1);
            } else {
                do_attack(&s_game.p2, &s_game.p1, 2);
            }
            break;
        case STATE_MENU:
        case STATE_GAME_OVER:
            transition_to_playing();
            break;
    }
}

static void down_click_handler(ClickRecognizerRef rec, void *ctx) {
    switch (s_game.state) {
        case STATE_PLAYING:
            if (!s_game.settings.flip_screen) {
                do_attack(&s_game.p2, &s_game.p1, 2);
            } else {
                do_attack(&s_game.p1, &s_game.p2, 1);
            }
            break;
        case STATE_MENU:
        case STATE_GAME_OVER:
            transition_to_playing();
            break;
    }
}

static void select_click_handler(ClickRecognizerRef rec, void *ctx) {
    switch (s_game.state) {
        case STATE_PLAYING:
        case STATE_MENU:
            open_settings_window();
            break;
        case STATE_GAME_OVER:
            transition_to_menu();
            break;
    }
}

static void click_config_provider(void *context) {
    window_single_click_subscribe(BUTTON_ID_UP,     up_click_handler);
    window_single_click_subscribe(BUTTON_ID_DOWN,   down_click_handler);
    window_single_click_subscribe(BUTTON_ID_SELECT, select_click_handler);
}

// ── Window lifecycle ──────────────────────────────────────────────────────────

static void main_window_load(Window *window) {
    Layer *root = window_get_root_layer(window);
    GRect bounds = layer_get_bounds(root);
    s_game.canvas_layer = layer_create(bounds);
    layer_set_update_proc(s_game.canvas_layer, canvas_update_proc);
    layer_add_child(root, s_game.canvas_layer);
    window_set_click_config_provider(window, click_config_provider);
}

static void main_window_unload(Window *window) {
    layer_destroy(s_game.canvas_layer);
    s_game.canvas_layer = NULL;
}

// ── App lifecycle ─────────────────────────────────────────────────────────────

static void handle_init(void) {
    memset(&s_game, 0, sizeof(s_game));
    load_settings();
    s_game.state = STATE_MENU;

    s_game.window = window_create();
    window_set_background_color(s_game.window, GColorBlack);
    window_set_window_handlers(s_game.window, (WindowHandlers){
        .load   = main_window_load,
        .unload = main_window_unload,
    });
    window_stack_push(s_game.window, true);
}

static void handle_deinit(void) {
    if (s_game.game_timer) app_timer_cancel(s_game.game_timer);
    window_destroy(s_game.window);
}

int main(void) {
    handle_init();
    app_event_loop();
    handle_deinit();
    return 0;
}
