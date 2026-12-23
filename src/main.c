#include <libdragon.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/*
 * GM64 v0.1.0
 * First-person construction-yard prototype.
 *
 * Rendering is a deliberately small CPU raycaster drawn through RDPQ.
 * This is a real interactive 2.5D world foundation, not the final polygonal
 * 3D renderer planned for later versions.
 */

#define SCREEN_W 320
#define SCREEN_H 240
#define MAP_W 16
#define MAP_H 16
#define RAY_COUNT 160
#define PI_F 3.14159265358979323846f

typedef enum {
    SCREEN_MENU = 0,
    SCREEN_GAME,
    SCREEN_SETTINGS,
    SCREEN_MULTIPLAYER,
    SCREEN_PAUSE
} screen_t;

typedef struct {
    float x, y, angle;
    float move_speed;
    float turn_speed;
    int skin;
} player_t;

static const char world_map[MAP_H][MAP_W + 1] = {
    "1111111111111111",
    "1000000000000001",
    "1022200000333001",
    "1000200000000001",
    "1000200111100001",
    "1000000100100001",
    "1110000100100001",
    "1000000000000001",
    "1000333000000001",
    "1000303000222001",
    "1000303000200001",
    "1000000000200001",
    "1000111000000001",
    "1000000000000001",
    "1000000000000001",
    "1111111111111111"
};

static player_t player = {
    .x = 1.5f, .y = 1.5f, .angle = 0.0f,
    .move_speed = 2.25f, .turn_speed = 1.8f, .skin = 0
};

static screen_t screen = SCREEN_MENU;
static int menu_selection = 0;
static int settings_selection = 0;
static int multiplayer_notice = 0;
static bool paused_from_game = false;
static uint32_t frame_counter = 0;

/* 5x7 bitmap font: digits, A-Z, and a few punctuation marks. */
static const uint8_t font_digit[10][7] = {
    {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14},
    {14,17,1,2,4,8,31}, {30,1,1,14,1,1,30},
    {2,6,10,18,31,2,2}, {31,16,16,30,1,1,30},
    {6,8,16,30,17,17,14}, {31,1,2,4,8,8,8},
    {14,17,17,14,17,17,14}, {14,17,17,15,1,2,12}
};
static const uint8_t font_alpha[26][7] = {
    {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30},
    {14,17,16,16,16,17,14}, {30,17,17,17,17,17,30},
    {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16},
    {14,17,16,23,17,17,15}, {17,17,17,31,17,17,17},
    {14,4,4,4,4,4,14}, {7,2,2,2,18,18,12},
    {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31},
    {17,27,21,21,17,17,17}, {17,25,21,19,17,17,17},
    {14,17,17,17,17,17,14}, {30,17,17,30,16,16,16},
    {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17},
    {15,16,16,14,1,1,30}, {31,4,4,4,4,4,4},
    {17,17,17,17,17,17,14}, {17,17,17,17,17,10,4},
    {17,17,17,21,21,21,10}, {17,17,10,4,10,17,17},
    {17,17,10,4,4,4,4}, {31,1,2,4,8,16,31}
};

static const uint8_t *glyph_for(char c) {
    if (c >= '0' && c <= '9') return font_digit[c - '0'];
    if (c >= 'A' && c <= 'Z') return font_alpha[c - 'A'];
    if (c >= 'a' && c <= 'z') return font_alpha[c - 'a'];
    return NULL;
}

static void rect(int x0, int y0, int x1, int y1, color_t color) {
    if (x1 <= x0 || y1 <= y0) return;
    rdpq_set_mode_fill(color);
    rdpq_fill_rectangle(x0, y0, x1, y1);
}

static void draw_text(int x, int y, const char *text, int scale, color_t color) {
    rdpq_set_mode_fill(color);
    while (*text) {
        char c = *text++;
        const uint8_t *glyph = glyph_for(c);
        if (glyph) {
            for (int row = 0; row < 7; row++) {
                for (int col = 0; col < 5; col++) {
                    if (glyph[row] & (1u << (4 - col))) {
                        rdpq_fill_rectangle(x + col * scale, y + row * scale,
                                            x + (col + 1) * scale,
                                            y + (row + 1) * scale);
                    }
                }
            }
        } else if (c == '-') {
            rdpq_fill_rectangle(x, y + 3 * scale, x + 5 * scale, y + 4 * scale);
        } else if (c == ':') {
            rdpq_fill_rectangle(x + 2 * scale, y + scale, x + 3 * scale, y + 2 * scale);
            rdpq_fill_rectangle(x + 2 * scale, y + 5 * scale, x + 3 * scale, y + 6 * scale);
        } else if (c == '.') {
            rdpq_fill_rectangle(x + 2 * scale, y + 6 * scale, x + 3 * scale, y + 7 * scale);
        }
        x += 6 * scale;
    }
}

static int is_wall(int mx, int my) {
    if (mx < 0 || my < 0 || mx >= MAP_W || my >= MAP_H) return 1;
    return world_map[my][mx] != '0';
}

static bool can_stand(float x, float y) {
    const float r = 0.18f;
    return !is_wall((int)(x-r), (int)(y-r)) &&
           !is_wall((int)(x+r), (int)(y-r)) &&
           !is_wall((int)(x-r), (int)(y+r)) &&
           !is_wall((int)(x+r), (int)(y+r));
}

static color_t wall_color(char material, float distance, int side, int stripe) {
    int shade = 255 - (int)(distance * 24.0f);
    if (shade < 48) shade = 48;
    if (side) shade = shade * 3 / 4;
    if (stripe) shade = shade * 4 / 5;

    int r = 130, g = 132, b = 128;
    if (material == '2') { r = 150; g = 83; b = 57; }      /* brick */
    else if (material == '3') { r = 83; g = 105; b = 119; }/* metal */
    else if (material == '4') { r = 80; g = 133; b = 145; }/* glass */
    return RGBA32(r * shade / 255, g * shade / 255, b * shade / 255, 255);
}

static void draw_world(void) {
    /* Sky and ground establish the horizon before the wall pass. */
    rect(0, 0, SCREEN_W, 112, RGBA32(74, 105, 130, 255));
    rect(0, 112, SCREEN_W, SCREEN_H, RGBA32(76, 75, 67, 255));

    /* Concrete apron / road markings in the near field. */
    rect(0, 205, SCREEN_W, 240, RGBA32(56, 57, 55, 255));
    for (int y = 211; y < 240; y += 14) {
        rect(154, y, 166, y + 5, RGBA32(190, 174, 123, 255));
    }
    rect(0, 112, SCREEN_W, 114, RGBA32(45, 50, 50, 255));

    float dir_x = cosf(player.angle);
    float dir_y = sinf(player.angle);
    float plane_x = -dir_y * 0.66f;
    float plane_y = dir_x * 0.66f;

    for (int col = 0; col < RAY_COUNT; col++) {
        float camera_x = 2.0f * (float)col / (float)RAY_COUNT - 1.0f;
        float ray_x = dir_x + plane_x * camera_x;
        float ray_y = dir_y + plane_y * camera_x;
        int map_x = (int)player.x;
        int map_y = (int)player.y;
        float delta_x = (ray_x == 0.0f) ? 1e30f : fabsf(1.0f / ray_x);
        float delta_y = (ray_y == 0.0f) ? 1e30f : fabsf(1.0f / ray_y);
        float side_x, side_y;
        int step_x, step_y, side = 0;

        if (ray_x < 0) { step_x = -1; side_x = (player.x - map_x) * delta_x; }
        else { step_x = 1; side_x = (map_x + 1.0f - player.x) * delta_x; }
        if (ray_y < 0) { step_y = -1; side_y = (player.y - map_y) * delta_y; }
        else { step_y = 1; side_y = (map_y + 1.0f - player.y) * delta_y; }

        int hit = 0;
        int safety = 0;
        while (!hit && safety++ < 40) {
            if (side_x < side_y) {
                side_x += delta_x; map_x += step_x; side = 0;
            } else {
                side_y += delta_y; map_y += step_y; side = 1;
            }
            if (is_wall(map_x, map_y)) hit = 1;
        }

        float distance = side ? (side_y - delta_y) : (side_x - delta_x);
        if (distance < 0.08f) distance = 0.08f;
        int line_h = (int)(SCREEN_H / distance);
        if (line_h > SCREEN_H) line_h = SCREEN_H;
        int draw_start = (SCREEN_H - line_h) / 2;
        int draw_end = draw_start + line_h;
        if (draw_start < 0) draw_start = 0;
        if (draw_end > SCREEN_H) draw_end = SCREEN_H;

        float wall_x;
        if (side == 0) wall_x = player.y + distance * ray_y;
        else wall_x = player.x + distance * ray_x;
        wall_x -= floorf(wall_x);
        int tex = (int)(wall_x * 8.0f) & 7;
        int stripe = (tex == 0 || tex == 7 || ((tex == 3) && ((int)(distance * 2) & 1)));
        char material = world_map[map_y][map_x];
        color_t c = wall_color(material, distance, side, stripe);
        int x0 = col * (SCREEN_W / RAY_COUNT);
        int x1 = x0 + (SCREEN_W / RAY_COUNT) + 1;
        rect(x0, draw_start, x1, draw_end, c);

        /* Thin upper/lower bands make concrete structures read as modular panels. */
        if (line_h > 30 && material == '1') {
            rect(x0, draw_start + line_h / 3, x1, draw_start + line_h / 3 + 1,
                 RGBA32(95, 98, 96, 255));
        }
    }

    /* Minimal HUD and crosshair. */
    rect(157, 117, 163, 123, RGBA32(235, 235, 220, 255));
    rect(159, 114, 161, 126, RGBA32(235, 235, 220, 255));
    rect(153, 119, 167, 121, RGBA32(235, 235, 220, 255));
    rect(0, 0, SCREEN_W, 16, RGBA32(8, 12, 14, 220));
    draw_text(7, 5, "GM64 CONSTRUCT YARD", 1, RGBA32(235, 235, 220, 255));
    draw_text(236, 5, "V0.1", 1, RGBA32(235, 190, 110, 255));
}

static void draw_menu(void) {
    rect(0, 0, SCREEN_W, SCREEN_H, RGBA32(17, 25, 30, 255));
    rect(0, 0, SCREEN_W, 62, RGBA32(28, 43, 50, 255));
    rect(0, 62, SCREEN_W, 64, RGBA32(199, 133, 67, 255));
    draw_text(22, 18, "GARRYS MOD 64", 3, RGBA32(239, 230, 207, 255));
    draw_text(24, 76, "A SANDBOX FOR THE N64", 1, RGBA32(190, 202, 198, 255));

    const char *items[3] = {"PLAY", "MULTIPLAYER", "SETTINGS"};
    for (int i = 0; i < 3; i++) {
        int y = 112 + i * 31;
        color_t bg = (i == menu_selection) ? RGBA32(105, 75, 48, 255) : RGBA32(36, 48, 52, 255);
        rect(24, y, 296, y + 24, bg);
        if (i == menu_selection) rect(24, y, 28, y + 24, RGBA32(235, 178, 98, 255));
        draw_text(42, y + 8, items[i], 1, RGBA32(245, 239, 221, 255));
    }
    draw_text(24, 218, "A SELECT   START PAUSE", 1, RGBA32(155, 171, 168, 255));
}

static void draw_settings(void) {
    rect(0, 0, SCREEN_W, SCREEN_H, RGBA32(17, 25, 30, 255));
    draw_text(20, 20, "SETTINGS", 3, RGBA32(239, 230, 207, 255));
    draw_text(22, 76, settings_selection == 0 ? "> MOVE SPEED" : "  MOVE SPEED", 1, RGBA32(235, 220, 190, 255));
    draw_text(22, 105, settings_selection == 1 ? "> PLAYER SKIN" : "  PLAYER SKIN", 1, RGBA32(235, 220, 190, 255));
    char value[24];
    snprintf(value, sizeof(value), "SPEED %d", (int)(player.move_speed * 10));
    draw_text(175, 76, value, 1, RGBA32(125, 196, 184, 255));
    snprintf(value, sizeof(value), "SKIN %d", player.skin + 1);
    draw_text(175, 105, value, 1, RGBA32(125, 196, 184, 255));
    draw_text(22, 174, "LEFT RIGHT CHANGE", 1, RGBA32(155, 171, 168, 255));
    draw_text(22, 194, "UP DOWN SELECT", 1, RGBA32(155, 171, 168, 255));
    draw_text(22, 218, "B BACK", 1, RGBA32(235, 178, 98, 255));
}

static void draw_multiplayer(void) {
    rect(0, 0, SCREEN_W, SCREEN_H, RGBA32(17, 25, 30, 255));
    draw_text(20, 20, "MULTIPLAYER", 2, RGBA32(239, 230, 207, 255));
    draw_text(20, 88, "LOCAL SPLIT SCREEN", 1, RGBA32(125, 196, 184, 255));
    draw_text(20, 111, "PLANNED FOR VERSION 0.4", 1, RGBA32(235, 220, 190, 255));
    draw_text(20, 218, "B BACK", 1, RGBA32(235, 178, 98, 255));
}

static void draw_pause(void) {
    draw_world();
    rect(68, 72, 252, 170, RGBA32(12, 18, 21, 235));
    rect(68, 72, 252, 74, RGBA32(199, 133, 67, 255));
    draw_text(92, 91, "PAUSED", 2, RGBA32(245, 239, 221, 255));
    draw_text(83, 124, "START RESUME", 1, RGBA32(125, 196, 184, 255));
    draw_text(83, 143, "B MAIN MENU", 1, RGBA32(235, 220, 190, 255));
}

static void update_player(joypad_inputs_t in, joypad_buttons_t pressed) {
    const float dt = 1.0f / 30.0f;
    float turn = 0.0f;
    if (in.btn.c_left) turn -= 1.0f;
    if (in.btn.c_right) turn += 1.0f;
    if (in.cstick_x < -12) turn -= (float)(-in.cstick_x) / 90.0f;
    if (in.cstick_x > 12) turn += (float)in.cstick_x / 90.0f;
    player.angle += turn * player.turn_speed * dt;

    float forward = (float)in.stick_y / 90.0f;
    float strafe = (float)in.stick_x / 90.0f;
    if (in.btn.d_up) forward += 0.7f;
    if (in.btn.d_down) forward -= 0.7f;
    if (in.btn.d_left) strafe -= 0.7f;
    if (in.btn.d_right) strafe += 0.7f;

    float dx = (cosf(player.angle) * forward - sinf(player.angle) * strafe) * player.move_speed * dt;
    float dy = (sinf(player.angle) * forward + cosf(player.angle) * strafe) * player.move_speed * dt;

    if (can_stand(player.x + dx, player.y)) player.x += dx;
    if (can_stand(player.x, player.y + dy)) player.y += dy;

    (void)pressed;
}

static void render_frame(void) {
    rdpq_attach_clear();
    switch (screen) {
        case SCREEN_MENU: draw_menu(); break;
        case SCREEN_GAME: draw_world(); break;
        case SCREEN_SETTINGS: draw_settings(); break;
        case SCREEN_MULTIPLAYER: draw_multiplayer(); break;
        case SCREEN_PAUSE: draw_pause(); break;
    }
    rdpq_detach_show();
}

int main(void) {
    display_init(RESOLUTION_320x240, DEPTH_16_BPP, 2, GAMMA_NONE, ANTIALIAS_RESAMPLE);
    rdpq_init();
    joypad_init();

    while (true) {
        joypad_poll();
        joypad_inputs_t in = joypad_get_inputs(JOYPAD_PORT_1);
        joypad_buttons_t pressed = joypad_get_buttons_pressed(JOYPAD_PORT_1);
        frame_counter++;

        if (screen == SCREEN_MENU) {
            if (pressed.d_up && menu_selection > 0) menu_selection--;
            if (pressed.d_down && menu_selection < 2) menu_selection++;
            if (pressed.a) {
                if (menu_selection == 0) screen = SCREEN_GAME;
                else if (menu_selection == 1) screen = SCREEN_MULTIPLAYER;
                else screen = SCREEN_SETTINGS;
            }
        } else if (screen == SCREEN_SETTINGS) {
            if (pressed.d_up && settings_selection > 0) settings_selection--;
            if (pressed.d_down && settings_selection < 1) settings_selection++;
            if (pressed.d_left || pressed.d_right) {
                int direction = pressed.d_right ? 1 : -1;
                if (settings_selection == 0) {
                    player.move_speed += direction * 0.15f;
                    if (player.move_speed < 0.75f) player.move_speed = 0.75f;
                    if (player.move_speed > 3.75f) player.move_speed = 3.75f;
                } else {
                    player.skin = (player.skin + direction + 5) % 5;
                }
            }
            if (pressed.b) screen = SCREEN_MENU;
        } else if (screen == SCREEN_MULTIPLAYER) {
            if (pressed.b) screen = SCREEN_MENU;
        } else if (screen == SCREEN_GAME) {
            if (pressed.start) {
                paused_from_game = true;
                screen = SCREEN_PAUSE;
            } else {
                update_player(in, pressed);
            }
        } else if (screen == SCREEN_PAUSE) {
            if (pressed.start) screen = paused_from_game ? SCREEN_GAME : SCREEN_MENU;
            if (pressed.b) { screen = SCREEN_MENU; paused_from_game = false; }
        }

        render_frame();
    }

    return 0;
}
