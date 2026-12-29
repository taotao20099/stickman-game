#include <gba_base.h>
#include <gba_input.h>
#include <gba_interrupt.h>
#include <gba_systemcalls.h>
#include <gba_video.h>
#include <stdio.h>

#define SCREEN_W 240
#define SCREEN_H 160
#define VRAM ((u16*)0x06000000)

static inline u16 rgb15(u8 r, u8 g, u8 b) {
    return (r & 31) | ((g & 31) << 5) | ((b & 31) << 10);
}

static void plot_pixel(int x, int y, u16 color) {
    if (x >= 0 && x < SCREEN_W && y >= 0 && y < SCREEN_H) {
        VRAM[y * SCREEN_W + x] = color;
    }
}

static void fill_rect(int x, int y, int w, int h, u16 color) {
    for (int j = 0; j < h; j++) {
        for (int i = 0; i < w; i++) {
            plot_pixel(x + i, y + j, color);
        }
    }
}

static void draw_line(int x0, int y0, int x1, int y1, u16 color) {
    int dx = x1 - x0; if (dx < 0) dx = -dx;
    int dy = y1 - y0; if (dy < 0) dy = -dy;
    int sx = (x0 < x1) ? 1 : -1;
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx - dy;

    while (1) {
        plot_pixel(x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx)  { err += dx; y0 += sy; }
    }
}

static void draw_circle_outline(int cx, int cy, int r, u16 color) {
    for (int y = -r; y <= r; y++) {
        for (int x = -r; x <= r; x++) {
            int d2 = x * x + y * y;
            if (d2 <= r * r && d2 >= (r - 2) * (r - 2)) {
                plot_pixel(cx + x, cy + y, color);
            }
        }
    }
}

static void draw_stickman(int x, int y, int facing, int atk_timer, u16 color) {
    // Đầu
    draw_circle_outline(x, y - 18, 5, color);
    // Thân
    draw_line(x, y - 13, x, y + 2, color);
    // Chân
    draw_line(x, y + 2, x - 6, y + 14, color);
    draw_line(x, y + 2, x + 6, y + 14, color);

    // Tay & kiếm (khi đang tấn công)
    int dir = facing ? 1 : -1;
    if (atk_timer > 0) {
        draw_line(x, y - 8, x + dir * 12, y - 10, color);
        draw_line(x + dir * 12, y - 10, x + dir * 24, y - 16, rgb15(31, 28, 5));
    } else {
        draw_line(x, y - 8, x - 6, y - 2, color);
        draw_line(x, y - 8, x + 6, y - 2, color);
    }
}

static void draw_bar(int x, int y, int w, int h, int cur, int max, u16 fill_col) {
    fill_rect(x, y, w, h, rgb15(6, 6, 8));
    if (max <= 0) return;
    int fw = (cur * w) / max;
    if (fw < 0) fw = 0;
    if (fw > w) fw = w;
    fill_rect(x, y, fw, h, fill_col);
}

typedef struct {
    int x, y;
    int hp, max_hp;
    int atk, def;
    int exp, lv;
    int facing;
    int atk_timer;
    int hit_cooldown;
} StickRPG;

int main(void) {
    irqInit();
    irqEnable(IRQ_VBLANK);
    SetMode(MODE_3 | BG2_ON);

    StickRPG player = { 50, 96, 100, 100, 18, 4, 0, 1, 1, 0, 0 };
    StickRPG enemy  = { 175, 96, 60, 60, 10, 2, 35, 1, 0, 0, 0 };

    u16 bg_col     = rgb15(24, 25, 28);
    u16 ground_col = rgb15(10, 18, 12);
    u16 p_col      = rgb15(2, 2, 2);
    u16 e_col      = rgb15(28, 6, 6);

    while (1) {
        VBlankIntrWait();
        scanKeys();
        u16 keys = keysDown();
        u16 held = keysHeld();

        if (player.atk_timer > 0) player.atk_timer--;
        if (player.hit_cooldown > 0) player.hit_cooldown--;

        // Di chuyển
        if (held & KEY_LEFT)  { player.x -= 2; player.facing = 0; }
        if (held & KEY_RIGHT) { player.x += 2; player.facing = 1; }
        if (held & KEY_UP)    { player.y -= 1; }
        if (held & KEY_DOWN)  { player.y += 1; }

        if (player.x < 16) player.x = 16;
        if (player.x > SCREEN_W - 16) player.x = SCREEN_W - 16;
        if (player.y < 60) player.y = 60;
        if (player.y > 128) player.y = 128;

        // Nút A: Chém
        if ((keys & KEY_A) && player.atk_timer == 0) {
            player.atk_timer = 10;
            int dx = enemy.x - player.x;
            int dy = enemy.y - player.y;
            if (dx < 0) dx = -dx;
            if (dy < 0) dy = -dy;
            if (dx < 36 && dy < 20 && enemy.hp > 0) {
                int dmg = player.atk - enemy.def;
                if (dmg < 1) dmg = 1;
                enemy.hp -= dmg;
                if (enemy.hp <= 0) {
                    enemy.hp = 0;
                    player.exp += enemy.lv * 25;
                    if (player.exp >= player.lv * 50) {
                        player.exp -= player.lv * 50;
                        player.lv++;
                        player.max_hp += 20;
                        player.hp = player.max_hp;
                        player.atk += 5;
                        player.def += 2;
                    }
                    // Hồi sinh quái mạnh hơn
                    enemy.lv++;
                    enemy.max_hp = 60 + (enemy.lv - 1) * 25;
                    enemy.hp = enemy.max_hp;
                    enemy.atk = 10 + (enemy.lv - 1) * 4;
                }
            }
        }

        // Quái đuổi & đánh nhẹ
        if (enemy.hp > 0) {
            if (enemy.x > player.x + 24) enemy.x -= 1;
            else if (enemy.x < player.x - 24) enemy.x += 1;

            if (enemy.y > player.y + 4) enemy.y -= 1;
            else if (enemy.y < player.y - 4) enemy.y += 1;

            int dx = enemy.x - player.x; if (dx < 0) dx = -dx;
            int dy = enemy.y - player.y; if (dy < 0) dy = -dy;
            if (dx < 26 && dy < 12 && player.hit_cooldown == 0) {
                int dmg = enemy.atk - player.def;
                if (dmg < 1) dmg = 1;
                player.hp -= dmg;
                player.hit_cooldown = 45;
                if (player.hp <= 0) {
                    // Respawn về đầu màn
                    player.hp = player.max_hp;
                    player.x = 40;
                    player.y = 96;
                }
            }
        }

        // Vẽ nền
        fill_rect(0, 0, SCREEN_W, 134, bg_col);
        fill_rect(0, 134, SCREEN_W, 26, ground_col);

        // HUD máu
        draw_bar(10, 10, 80, 8, player.hp, player.max_hp, rgb15(5, 28, 8));
        draw_bar(150, 10, 80, 8, enemy.hp, enemy.max_hp, rgb15(28, 6, 6));

        // Thực thể
        draw_stickman(player.x, player.y, player.facing, player.atk_timer, p_col);
        draw_stickman(enemy.x, enemy.y, enemy.facing, 0, e_col);
    }
}
