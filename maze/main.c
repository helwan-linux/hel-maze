/*
 * Helwan Linux Maze - 2.0 "Ultimate" Edition
 * Original author: Saeed Badreldin (SMA Coding) - Helwan Linux
 *
 * 50 campaign levels in 10 themed worlds + Endless mode, real-time smooth
 * movement, 4 enemy types, keys & doors, lives, power-ups, bombs, fog of war
 * with map memory, star ratings, particles, auto demo and persistent saves.
 *
 * Build: gcc main.c -o hel-maze `pkg-config --cflags --libs gtk+-3.0` -lm
 */
#include <gtk/gtk.h>
#include <glib/gstdio.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define MAXR 25
#define MAXC 33
#define MAXE 8
#define MAXPART 500
#define NLEV 50
#define HUDH 66

enum { T_FLOOR, T_WALL, T_EXIT, T_COIN, T_TRAP, T_EYE, T_KEY, T_DOOR, T_SHIELD, T_FREEZE, T_HEART };
enum { S_MENU, S_SELECT, S_HELP, S_PLAY, S_PAUSE, S_WIN, S_LOSE, S_END };

typedef struct { int x, y; } P;
typedef struct { int x, y, type, alive; float fx, fy, cd; } Enemy;
typedef struct { float x, y, vx, vy, life, r, g, b; } Part;
typedef struct { const char *name; double wall[3], floor[3], acc[3]; } World;

static const World WD[10] = {
    {"NEON GRID",     {.12,.15,.38}, {.06,.07,.15}, {.25,.80,1.0}},
    {"EMERALD CAVES", {.06,.30,.18}, {.03,.11,.07}, {.30,1.0,.50}},
    {"CRIMSON FORGE", {.40,.10,.08}, {.14,.04,.04}, {1.0,.45,.20}},
    {"FROZEN HALLS",  {.28,.45,.62}, {.09,.15,.23}, {.70,.95,1.0}},
    {"SAND TOMBS",    {.48,.35,.16}, {.19,.14,.07}, {1.0,.80,.30}},
    {"VOID RIFT",     {.28,.12,.45}, {.07,.03,.13}, {.80,.40,1.0}},
    {"TOXIC SWAMP",   {.27,.33,.08}, {.09,.12,.03}, {.70,1.0,.20}},
    {"CYBER CITY",    {.10,.33,.38}, {.03,.09,.11}, {1.0,.20,.70}},
    {"STORM PEAK",    {.32,.32,.42}, {.11,.11,.17}, {1.0,1.0,.50}},
    {"HELWAN CORE",   {.45,.06,.28}, {.13,.03,.08}, {1.0,.85,.20}}
};

static struct {
    int st, endless, demo, lvl, rows, cols, m[MAXR][MAXC];
    int px, py, lives, keys, bombs, score, hi, eb, mute, cstars, pathlen;
    float fx, fy, mcd, time, total, inv, shield, freeze, eye, shake, t, stt, dcd;
    int bx, by, bon; float bt;
    Enemy en[MAXE]; int ne;
    int unlocked, stars[NLEV], menu_sel, sel_lvl, held[4], last;
    GtkWidget *da, *win;
    gint64 last_us;
} GS;

static Part parts[MAXPART];
static int D[MAXR][MAXC], seen[MAXR][MAXC];
static P PA[MAXR][MAXC];
static const int DX[4] = {0, 0, -1, 1}, DY[4] = {-1, 1, 0, 0};

static int rnd(int n) { return rand() % n; }
static float frnd(void) { return rand() / (float)RAND_MAX; }
static int wi(void) { return (GS.lvl / 5) % 10; }

/* ---------------- Sound ---------------- */
static void snd(int n) {
    static const char *f[] = {"", "button-pressed", "dialog-error", "complete", "power-manually-pulled", "bell"};
    if (GS.mute || n < 1 || n > 5) return;
    char cmd[256];
    snprintf(cmd, sizeof cmd, "paplay /usr/share/sounds/freedesktop/stereo/%s.oga", f[n]);
    g_spawn_command_line_async(cmd, NULL);
}

/* ---------------- Save / Load ---------------- */
static char *save_path(void) { return g_build_filename(g_get_user_config_dir(), "helwan-maze", "save.txt", NULL); }

static void load_save(void) {
    GS.unlocked = 1;
    char *p = save_path();
    FILE *f = fopen(p, "r");
    g_free(p);
    if (!f) return;
    int hi = 0, un = 1, eb = 0, st[NLEV] = {0}, ok = fscanf(f, "%d %d %d", &hi, &un, &eb) == 3;
    for (int i = 0; ok && i < NLEV; i++) if (fscanf(f, "%d", &st[i]) != 1) { ok = 0; }
    fclose(f);
    if (!ok) return;                      /* corrupt or truncated file: keep defaults */
    GS.hi = hi < 0 ? 0 : hi > 99999999 ? 99999999 : hi;
    GS.unlocked = un < 1 ? 1 : un > NLEV ? NLEV : un;
    GS.eb = eb < 0 ? 0 : eb > 9999 ? 9999 : eb;
    for (int i = 0; i < NLEV; i++) GS.stars[i] = st[i] < 0 ? 0 : st[i] > 3 ? 3 : st[i];
}

static void save_game(void) {
    char *p = save_path(), *dir = g_path_get_dirname(p);
    g_mkdir_with_parents(dir, 0755);
    FILE *f = fopen(p, "w");
    if (f) {
        fprintf(f, "%d %d %d\n", GS.hi, GS.unlocked, GS.eb);
        for (int i = 0; i < NLEV; i++) fprintf(f, "%d ", GS.stars[i]);
        fclose(f);
    }
    g_free(p); g_free(dir);
}

/* ---------------- Particles ---------------- */
static void burst(float x, float y, int n, float r, float g, float b, float sp) {
    for (int i = 0; i < MAXPART && n > 0; i++) {
        if (parts[i].life > 0) continue;
        float a = frnd() * 6.2832f, s = sp * (0.3f + frnd());
        parts[i] = (Part){x, y, cosf(a) * s, sinf(a) * s, 0.4f + frnd() * 0.6f, r, g, b};
        n--;
    }
}

/* ---------------- Pathfinding (BFS) ---------------- */
static void bfs_from(int sx, int sy, int dp) {
    static P q[MAXR * MAXC];
    int h = 0, t = 0;
    memset(D, -1, sizeof D);
    D[sy][sx] = 0; q[t++] = (P){sx, sy};
    while (h < t) {
        P c = q[h++];
        for (int i = 0; i < 4; i++) {
            int nx = c.x + DX[i], ny = c.y + DY[i];
            if (nx < 0 || ny < 0 || nx >= GS.cols || ny >= GS.rows || D[ny][nx] >= 0) continue;
            int v = GS.m[ny][nx];
            if (v == T_WALL || (v == T_DOOR && !dp)) continue;
            D[ny][nx] = D[c.y][c.x] + 1; PA[ny][nx] = c; q[t++] = (P){nx, ny};
        }
    }
}

/* ---------------- Level generation ---------------- */
static void carve(int r, int c) {
    int d[4][2] = {{0, 2}, {0, -2}, {2, 0}, {-2, 0}};
    for (int i = 0; i < 4; i++) {
        int j = rnd(4), a = d[i][0], b = d[i][1];
        d[i][0] = d[j][0]; d[i][1] = d[j][1]; d[j][0] = a; d[j][1] = b;
    }
    for (int i = 0; i < 4; i++) {
        int nr = r + d[i][0], nc = c + d[i][1];
        if (nr > 0 && nr < GS.rows - 1 && nc > 0 && nc < GS.cols - 1 && GS.m[nr][nc] == T_WALL) {
            GS.m[r + d[i][0] / 2][c + d[i][1] / 2] = T_FLOOR;
            GS.m[nr][nc] = T_FLOOR;
            carve(nr, nc);
        }
    }
}

static void scatter(int tile, int n, int mind) {
    for (int tries = 0; tries < 3000 && n > 0; tries++) {
        int x = 1 + rnd(GS.cols - 2), y = 1 + rnd(GS.rows - 2);
        if (GS.m[y][x] == T_FLOOR && D[y][x] >= mind) { GS.m[y][x] = tile; n--; }
    }
}

static int walkable(int x, int y) {
    return x > 0 && y > 0 && x < GS.cols - 1 && y < GS.rows - 1 && GS.m[y][x] != T_WALL && GS.m[y][x] != T_DOOR;
}

static float eint(int type) {
    float b = 0.34f - GS.lvl * 0.003f;
    if (b < 0.17f) b = 0.17f;
    return type == 3 ? b * 0.7f : type == 2 ? b * 1.7f : type == 1 ? b * 1.15f : b;
}

static void gen_level(void) {
    int L = GS.lvl, w = wi();
    GS.cols = 15 + 2 * (L / 3); if (GS.cols > 31) GS.cols = 31;
    GS.rows = 11 + 2 * (L / 4); if (GS.rows > 23) GS.rows = 23;
    for (int r = 0; r < GS.rows; r++) for (int c = 0; c < GS.cols; c++) GS.m[r][c] = T_WALL;
    GS.m[1][1] = T_FLOOR;
    carve(1, 1);

    /* braid: open loops so higher levels have multiple routes */
    int br = L < 3 ? 0 : (L * 2 > 50 ? 50 : L * 2);
    for (int i = 0; i < 600 && br > 0; i++) {
        int x = 1 + rnd(GS.cols - 2), y = 1 + rnd(GS.rows - 2);
        if (GS.m[y][x] != T_WALL) continue;
        if ((GS.m[y][x - 1] == 0 && GS.m[y][x + 1] == 0 && GS.m[y - 1][x] == 1 && GS.m[y + 1][x] == 1) ||
            (GS.m[y - 1][x] == 0 && GS.m[y + 1][x] == 0 && GS.m[y][x - 1] == 1 && GS.m[y][x + 1] == 1)) {
            GS.m[y][x] = T_FLOOR; br--;
        }
    }
    int ex = GS.cols - 2, ey = GS.rows - 2;
    GS.m[ey][ex] = T_EXIT;

    /* shortest path start -> exit */
    bfs_from(ex, ey, 1);
    GS.pathlen = D[1][1];
    static P path[MAXR * MAXC];
    P cur = {1, 1};
    for (int i = 0; i <= GS.pathlen; i++) {
        path[i] = cur;
        for (int d = 0; d < 4; d++) {
            int nx = cur.x + DX[d], ny = cur.y + DY[d];
            if (nx >= 0 && ny >= 0 && nx < GS.cols && ny < GS.rows && GS.m[ny][nx] != T_WALL && D[ny][nx] == D[cur.y][cur.x] - 1) {
                cur = (P){nx, ny}; break;
            }
        }
    }

    /* each door is a chokepoint of the route and is placed together with its key,
       which always lies in the area reachable from the start without crossing any door */
    int nd = (L >= 8) + (L >= 22) + (L >= 38);
    for (int k = 0; k < nd; k++) {
        int idx = GS.pathlen * (k + 1) / (nd + 1), ok = 0;
        for (int off = 0; off < GS.pathlen && !ok; off++) {
            for (int sgn = -1; sgn <= 1 && !ok; sgn += 2) {
                int i = idx + sgn * off;
                if (i < 2 || i >= GS.pathlen - 1) continue;
                P c = path[i];
                if (GS.m[c.y][c.x] != T_FLOOR) continue;
                GS.m[c.y][c.x] = T_DOOR;
                bfs_from(1, 1, 0);
                int kx = -1, ky = -1;
                if (D[ey][ex] == -1) {
                    for (int tr = 0; tr < 500 && kx < 0; tr++) {
                        int x = 1 + rnd(GS.cols - 2), y = 1 + rnd(GS.rows - 2);
                        if (GS.m[y][x] == T_FLOOR && D[y][x] >= 4) { kx = x; ky = y; }
                    }
                    for (int y = 1; y < GS.rows - 1 && kx < 0; y++)
                        for (int x = 1; x < GS.cols - 1 && kx < 0; x++)
                            if (GS.m[y][x] == T_FLOOR && D[y][x] >= 1) { kx = x; ky = y; }
                }
                if (kx >= 0) { GS.m[ky][kx] = T_KEY; ok = 1; }
                else GS.m[c.y][c.x] = T_FLOOR;   /* no room for a key: drop this door candidate */
            }
        }
    }
    int placed = 0;
    for (int y = 0; y < GS.rows; y++) for (int x = 0; x < GS.cols; x++) if (GS.m[y][x] == T_DOOR) placed++;

    bfs_from(1, 1, 1);
    int trap = L / 3 + 1; if (trap > 14) trap = 14;
    scatter(T_COIN, 6 + GS.rows * GS.cols / 30, 3);
    scatter(T_TRAP, trap, 5);
    scatter(T_EYE, 1, 6);
    scatter(T_SHIELD, 1 + (L >= 20), 6);
    if (L >= 3) scatter(T_FREEZE, 1, 6);
    if (L % 5 == 4) scatter(T_HEART, 1, 8);

    /* enemies */
    int av[4], na = 0;
    av[na++] = 0; if (w >= 1) av[na++] = 1; if (w >= 3 || L >= 15) av[na++] = 2; if (w >= 5 || L >= 25) av[na++] = 3;
    GS.ne = 1 + L / 7; if (GS.ne > 7) GS.ne = 7;
    for (int i = 0; i < GS.ne; i++) {
        static P cand[MAXR * MAXC];
        int n = 0, x = 1, y = 1;
        for (int minD = 10; minD >= 0 && n == 0; minD -= 5)
            for (int yy = 1; yy < GS.rows - 1; yy++)
                for (int xx = 1; xx < GS.cols - 1; xx++)
                    if (GS.m[yy][xx] == T_FLOOR && D[yy][xx] >= minD && !(xx == 1 && yy == 1)) cand[n++] = (P){xx, yy};
        if (n) { P c = cand[rnd(n)]; x = c.x; y = c.y; }
        else { GS.ne = i; break; }
        GS.en[i] = (Enemy){x, y, av[i % na], 1, x, y, 1.5f + frnd()};
    }

    memset(seen, 0, sizeof seen);
    GS.px = GS.py = 1; GS.fx = GS.fy = 1; GS.mcd = 0;
    GS.keys = 0; GS.bon = 0; GS.inv = 1.5f; GS.shield = GS.freeze = GS.eye = GS.shake = 0;
    memset(GS.held, 0, sizeof GS.held); GS.last = -1;
    if (L >= 8 && GS.bombs < 2) GS.bombs = 2;
    GS.total = GS.time = GS.pathlen * 0.33f + 20 + placed * 10;
    GS.st = S_PLAY; GS.stt = 0;
}

static void start_game(int lvl, int endless, int demo) {
    memset(parts, 0, sizeof parts);
    GS.lvl = lvl; GS.endless = endless; GS.demo = demo;
    GS.lives = demo ? 99 : 3; GS.score = 0; GS.bombs = 0;
    gen_level();
}

/* ---------------- Game events ---------------- */
static void lose(void) {
    GS.st = S_LOSE; GS.stt = 0;
    if (GS.score > GS.hi) GS.hi = GS.score;
    if (!GS.demo) save_game();
    snd(2);
}

static void win(void) {
    float r = GS.time / GS.total;
    int s = r > 0.5f ? 3 : r > 0.25f ? 2 : 1;
    GS.cstars = s;
    GS.score += 100 + s * 50 + (int)GS.time * 2;
    if (GS.score > GS.hi) GS.hi = GS.score;
    if (!GS.demo) {
        if (!GS.endless) {
            if (s > GS.stars[GS.lvl]) GS.stars[GS.lvl] = s;
            if (GS.lvl + 2 > GS.unlocked) GS.unlocked = GS.lvl + 2;
            if (GS.unlocked > NLEV) GS.unlocked = NLEV;
        } else if (GS.lvl > GS.eb) GS.eb = GS.lvl;
        save_game();
    }
    burst(GS.px + .5f, GS.py + .5f, 60, .3f, 1, .4f, 6);
    snd(3);
    GS.st = (!GS.endless && GS.lvl >= NLEV - 1) ? S_END : S_WIN; GS.stt = 0;
}

static void hurt(void) {
    if (GS.inv > 0 || GS.shield > 0) return;
    GS.lives--; GS.shake = 0.5f;
    burst(GS.fx + .5f, GS.fy + .5f, 30, 1, .2f, .2f, 5);
    snd(2);
    if (GS.lives <= 0) { lose(); return; }
    GS.inv = 2.5f; GS.px = GS.py = 1; GS.fx = GS.fy = 1;
}

static void enter_tile(int x, int y) {
    int v = GS.m[y][x];
    float cx = x + .5f, cy = y + .5f;
    switch (v) {
    case T_COIN:   GS.score += 10; GS.time += 2; burst(cx, cy, 10, 1, .85f, .1f, 3); snd(1); break;
    case T_TRAP:   GS.time -= 4; GS.shake = .3f; burst(cx, cy, 16, 1, .2f, .2f, 4); snd(2); break;
    case T_EYE:    GS.eye = 8; burst(cx, cy, 20, 0, 1, 1, 4); snd(5); break;
    case T_KEY:    GS.keys++; burst(cx, cy, 20, 1, .85f, .2f, 4); snd(5); break;
    case T_SHIELD: GS.shield = 6; burst(cx, cy, 20, .3f, .6f, 1, 4); snd(5); break;
    case T_FREEZE: GS.freeze = 5; burst(cx, cy, 20, .7f, .95f, 1, 4); snd(5); break;
    case T_HEART:  if (GS.lives < 6) GS.lives++; burst(cx, cy, 20, 1, .3f, .4f, 4); snd(5); break;
    case T_EXIT:   win(); return;
    default: return;
    }
    GS.m[y][x] = T_FLOOR;
}

static void try_move(int d) {
    int nx = GS.px + DX[d], ny = GS.py + DY[d];
    if (nx < 0 || ny < 0 || nx >= GS.cols || ny >= GS.rows) return;
    int v = GS.m[ny][nx];
    if (v == T_WALL) return;
    if (v == T_DOOR) {
        if (GS.keys <= 0) { GS.shake = .15f; return; }
        GS.keys--; GS.m[ny][nx] = T_FLOOR;
        burst(nx + .5f, ny + .5f, 24, .8f, .5f, .2f, 4); snd(1);
    }
    GS.px = nx; GS.py = ny; GS.mcd = 0.12f;
    enter_tile(nx, ny);
}

static void explode(void) {
    for (int r = GS.by - 1; r <= GS.by + 1; r++)
        for (int c = GS.bx - 1; c <= GS.bx + 1; c++)
            if (r > 0 && r < GS.rows - 1 && c > 0 && c < GS.cols - 1 && GS.m[r][c] == T_WALL) GS.m[r][c] = T_FLOOR;
    for (int i = 0; i < GS.ne; i++)
        if (GS.en[i].alive && abs(GS.en[i].x - GS.bx) <= 1 && abs(GS.en[i].y - GS.by) <= 1) {
            GS.en[i].alive = 0; GS.score += 50;
            burst(GS.en[i].x + .5f, GS.en[i].y + .5f, 20, 1, .5f, .1f, 5);
        }
    burst(GS.bx + .5f, GS.by + .5f, 50, 1, .6f, .1f, 7);
    GS.shake = .5f; GS.bon = 0; snd(4);
    if (abs(GS.px - GS.bx) <= 1 && abs(GS.py - GS.by) <= 1) hurt();
}

static void demo_step(void) {
    bfs_from(GS.px, GS.py, GS.keys > 0);
    int tx = GS.cols - 2, ty = GS.rows - 2, hasdoor = 0, best = 1 << 30, kx = -1, ky = -1;
    for (int y = 0; y < GS.rows; y++)
        for (int x = 0; x < GS.cols; x++) {
            if (GS.m[y][x] == T_DOOR) hasdoor = 1;
            if (GS.m[y][x] == T_KEY && D[y][x] >= 0 && D[y][x] < best) { best = D[y][x]; kx = x; ky = y; }
        }
    if (GS.keys == 0 && hasdoor && kx >= 0) { tx = kx; ty = ky; }
    if (D[ty][tx] <= 0) return;
    P c = {tx, ty};
    while (!(PA[c.y][c.x].x == GS.px && PA[c.y][c.x].y == GS.py)) c = PA[c.y][c.x];
    for (int d = 0; d < 4; d++) if (GS.px + DX[d] == c.x && GS.py + DY[d] == c.y) try_move(d);
}

/* ---------------- Update loop ---------------- */
static void update(float dt) {
    GS.t += dt;
    for (int i = 0; i < MAXPART; i++)
        if (parts[i].life > 0) { parts[i].life -= dt; parts[i].x += parts[i].vx * dt; parts[i].y += parts[i].vy * dt; }
    if (GS.shake > 0) GS.shake -= dt;

    if (GS.st == S_WIN || GS.st == S_LOSE || GS.st == S_END) {
        GS.stt += dt;
        if (GS.demo && GS.stt > 1.8f) {
            if (GS.st == S_WIN) { GS.lvl = (GS.lvl + 1) % NLEV; }
            GS.lives = 99; gen_level();
        }
        return;
    }
    if (GS.st != S_PLAY) return;

    GS.time -= dt;
    if (GS.time <= 0) { GS.time = 0; lose(); return; }
    if (GS.inv > 0) GS.inv -= dt;
    if (GS.shield > 0) GS.shield -= dt;
    if (GS.freeze > 0) GS.freeze -= dt;
    if (GS.eye > 0) GS.eye -= dt;
    if (GS.bon && (GS.bt -= dt) <= 0) explode();
    if (GS.st != S_PLAY) return;

    /* player */
    GS.mcd -= dt;
    if (GS.mcd <= 0) {
        if (GS.demo) demo_step();
        else {
            int dir = -1;
            if (GS.last >= 0 && GS.held[GS.last]) dir = GS.last;
            else for (int i = 0; i < 4; i++) if (GS.held[i]) dir = i;
            if (dir >= 0) try_move(dir);
        }
    }
    if (GS.st != S_PLAY) return;
    float k = fminf(1, dt * 18);
    GS.fx += (GS.px - GS.fx) * k; GS.fy += (GS.py - GS.fy) * k;

    /* enemies */
    int chase_ready = 0;
    for (int i = 0; i < GS.ne; i++) {
        Enemy *e = &GS.en[i];
        if (!e->alive) continue;
        e->fx += (e->x - e->fx) * k; e->fy += (e->y - e->fy) * k;
        e->cd -= dt;
        if (GS.freeze > 0 || e->cd > 0) continue;
        e->cd = eint(e->type);
        if (e->type == 2) { /* phantom: drifts through walls */
            int dx = GS.px - e->x, dy = GS.py - e->y;
            int nx = e->x, ny = e->y;
            if (abs(dx) >= abs(dy) && dx) nx += dx > 0 ? 1 : -1; else if (dy) ny += dy > 0 ? 1 : -1;
            if (nx > 0 && ny > 0 && nx < GS.cols - 1 && ny < GS.rows - 1) { e->x = nx; e->y = ny; }
        } else {
            if (e->type == 1 && rnd(100) < 55) { /* wanderer: mostly random */
                int d = rnd(4), nx = e->x + DX[d], ny = e->y + DY[d];
                if (walkable(nx, ny)) { e->x = nx; e->y = ny; }
                continue;
            }
            if (!chase_ready) { bfs_from(GS.px, GS.py, 0); chase_ready = 1; }
            if (e->x < 0 || e->y < 0 || e->x >= GS.cols || e->y >= GS.rows) continue;
            int bd = D[e->y][e->x], bx = e->x, by = e->y;
            if (bd < 0) continue;
            for (int d = 0; d < 4; d++) {
                int nx = e->x + DX[d], ny = e->y + DY[d];
                if (nx >= 0 && ny >= 0 && nx < GS.cols && ny < GS.rows && D[ny][nx] >= 0 && D[ny][nx] < bd) { bd = D[ny][nx]; bx = nx; by = ny; }
            }
            e->x = bx; e->y = by;
        }
    }
    for (int i = 0; i < GS.ne; i++) {
        Enemy *e = &GS.en[i];
        if (!e->alive || fabsf(e->fx - GS.fx) > .55f || fabsf(e->fy - GS.fy) > .55f) continue;
        if (GS.shield > 0) {
            e->alive = 0; GS.score += 50; burst(e->fx + .5f, e->fy + .5f, 25, .4f, .7f, 1, 5); snd(1);
        } else hurt();
        if (GS.st != S_PLAY) return;
    }
}

static gboolean tick(gpointer d) {
    gint64 now = g_get_monotonic_time();
    float dt = GS.last_us ? (now - GS.last_us) / 1e6f : 0.016f;
    GS.last_us = now;
    if (dt > 0.05f) dt = 0.05f;
    update(dt);
    gtk_widget_queue_draw(GS.da);
    return TRUE;
}

/* ---------------- Rendering ---------------- */
static void txt(cairo_t *cr, const char *s, double x, double y, double sz, int al, double r, double g, double b, double a) {
    cairo_text_extents_t e;
    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(cr, sz);
    cairo_text_extents(cr, s, &e);
    double px = al == 1 ? x - e.width / 2 - e.x_bearing : al == 2 ? x - e.width - e.x_bearing : x;
    cairo_set_source_rgba(cr, r, g, b, a);
    cairo_move_to(cr, px, y);
    cairo_show_text(cr, s);
}

static void glow(cairo_t *cr, double x, double y, double rad, double r, double g, double b, double a) {
    cairo_pattern_t *p = cairo_pattern_create_radial(x, y, 0, x, y, rad);
    cairo_pattern_add_color_stop_rgba(p, 0, r, g, b, a);
    cairo_pattern_add_color_stop_rgba(p, 1, r, g, b, 0);
    cairo_set_source(cr, p);
    cairo_arc(cr, x, y, rad, 0, 2 * G_PI);
    cairo_fill(cr);
    cairo_pattern_destroy(p);
}

static void draw_item(cairo_t *cr, int v, double x, double y, double t, const World *wd) {
    double cx = x + t / 2, cy = y + t / 2, pulse = 0.5 + 0.5 * sin(GS.t * 4 + x);
    switch (v) {
    case T_EXIT:
        glow(cr, cx, cy, t * 1.1, wd->acc[0], wd->acc[1], wd->acc[2], 0.6);
        for (int i = 0; i < 3; i++) {
            cairo_set_source_rgba(cr, .3, 1, .5, 0.9 - i * .25);
            cairo_set_line_width(cr, 2);
            cairo_arc(cr, cx, cy, t * (0.18 + 0.12 * i) + pulse * 2, GS.t * (i + 1), GS.t * (i + 1) + 4.2);
            cairo_stroke(cr);
        }
        break;
    case T_COIN:
        glow(cr, cx, cy, t * .6, 1, .8, .1, .5 * pulse + .2);
        cairo_set_source_rgb(cr, 1, .82, .1); cairo_arc(cr, cx, cy, t * .22 * (0.8 + 0.2 * fabs(sin(GS.t * 3 + x))) + 1, 0, 6.3); cairo_fill(cr);
        cairo_set_source_rgb(cr, 1, .95, .6); cairo_arc(cr, cx - t * .05, cy - t * .05, t * .06, 0, 6.3); cairo_fill(cr);
        break;
    case T_TRAP:
        cairo_set_source_rgba(cr, 1, .2, .25, .6 + .4 * pulse);
        for (int i = 0; i < 3; i++) {
            double bx = x + t * (0.2 + 0.3 * i);
            cairo_move_to(cr, bx, y + t * .75); cairo_line_to(cr, bx + t * .1, y + t * .3); cairo_line_to(cr, bx + t * .2, y + t * .75);
            cairo_close_path(cr); cairo_fill(cr);
        }
        break;
    case T_EYE:
        glow(cr, cx, cy, t * .7, 0, 1, 1, .5);
        cairo_set_source_rgb(cr, .2, 1, 1);
        cairo_move_to(cr, cx - t * .3, cy); cairo_curve_to(cr, cx - t * .1, cy - t * .25, cx + t * .1, cy - t * .25, cx + t * .3, cy);
        cairo_curve_to(cr, cx + t * .1, cy + t * .25, cx - t * .1, cy + t * .25, cx - t * .3, cy); cairo_fill(cr);
        cairo_set_source_rgb(cr, 0, .2, .3); cairo_arc(cr, cx, cy, t * .09, 0, 6.3); cairo_fill(cr);
        break;
    case T_KEY:
        glow(cr, cx, cy, t * .7, 1, .85, .2, .5);
        cairo_set_source_rgb(cr, 1, .85, .2); cairo_set_line_width(cr, t * .09);
        cairo_arc(cr, cx - t * .15, cy, t * .13, 0, 6.3); cairo_stroke(cr);
        cairo_move_to(cr, cx - t * .02, cy); cairo_line_to(cr, cx + t * .3, cy);
        cairo_move_to(cr, cx + t * .22, cy); cairo_line_to(cr, cx + t * .22, cy + t * .13); cairo_stroke(cr);
        break;
    case T_DOOR:
        cairo_set_source_rgb(cr, .45, .28, .1); cairo_rectangle(cr, x + 2, y + 2, t - 4, t - 4); cairo_fill(cr);
        cairo_set_source_rgb(cr, 1, .8, .2); cairo_set_line_width(cr, 2); cairo_rectangle(cr, x + 2, y + 2, t - 4, t - 4); cairo_stroke(cr);
        cairo_arc(cr, cx, cy - t * .05, t * .09, 0, 6.3); cairo_fill(cr);
        cairo_rectangle(cr, cx - t * .03, cy, t * .06, t * .2); cairo_fill(cr);
        break;
    case T_SHIELD:
        glow(cr, cx, cy, t * .7, .3, .6, 1, .5);
        cairo_set_source_rgb(cr, .4, .7, 1); cairo_set_line_width(cr, t * .09);
        cairo_arc(cr, cx, cy, t * .24 + pulse * 2, 0, 6.3); cairo_stroke(cr);
        break;
    case T_FREEZE:
        glow(cr, cx, cy, t * .7, .7, .95, 1, .5);
        cairo_set_source_rgb(cr, .85, 1, 1); cairo_set_line_width(cr, 2);
        for (int i = 0; i < 3; i++) {
            double a = i * G_PI / 3 + GS.t;
            cairo_move_to(cr, cx - cos(a) * t * .3, cy - sin(a) * t * .3); cairo_line_to(cr, cx + cos(a) * t * .3, cy + sin(a) * t * .3);
        }
        cairo_stroke(cr);
        break;
    case T_HEART:
        glow(cr, cx, cy, t * .7, 1, .2, .3, .5);
        txt(cr, "\u2665", cx, cy + t * .25, t * .75 * (0.9 + 0.1 * pulse), 1, 1, .25, .35, 1);
        break;
    }
}

static void draw_hud(cairo_t *cr, int W) {
    const World *wd = &WD[wi()];
    char b[160];
    cairo_set_source_rgb(cr, .035, .04, .08); cairo_rectangle(cr, 0, 0, W, HUDH); cairo_fill(cr);
    snprintf(b, sizeof b, "%s  \u2022  LEVEL %d%s", wd->name, GS.lvl + 1, GS.endless ? " (ENDLESS)" : "/50");
    txt(cr, b, 12, 24, 17, 0, wd->acc[0], wd->acc[1], wd->acc[2], 1);
    snprintf(b, sizeof b, "SCORE %d    BEST %d", GS.score, GS.hi);
    txt(cr, b, W - 12, 24, 16, 2, 1, 1, 1, .95);
    if (GS.demo) txt(cr, "AUTO DEMO  -  press ESC to exit", 12, 48, 14, 0, 1, .8, .3, 1);
    else {
        char hearts[64] = "";
        for (int i = 0; i < GS.lives && i < 6; i++) strcat(hearts, "\u2665");
        txt(cr, hearts, 12, 49, 20, 0, 1, .25, .35, 1);
        snprintf(b, sizeof b, "KEY x%d", GS.keys);
        txt(cr, b, 130, 48, 14, 0, 1, .85, .2, GS.keys ? 1 : .4);
        if (GS.lvl >= 8) { snprintf(b, sizeof b, "BOMB x%d [SPACE]", GS.bombs); txt(cr, b, 215, 48, 14, 0, 1, .6, .2, GS.bombs ? 1 : .4); }
    }
    b[0] = 0;
    if (GS.shield > 0) sprintf(b + strlen(b), "SHIELD %.0fs  ", GS.shield + .5f);
    if (GS.freeze > 0) sprintf(b + strlen(b), "FREEZE %.0fs  ", GS.freeze + .5f);
    if (GS.eye > 0) sprintf(b + strlen(b), "VISION %.0fs", GS.eye + .5f);
    txt(cr, b, W - 12, 48, 14, 2, .5, .9, 1, 1);
    double f = GS.time / GS.total; if (f > 1) f = 1; if (f < 0) f = 0;
    cairo_set_source_rgb(cr, .1, .1, .15); cairo_rectangle(cr, 0, HUDH - 7, W, 7); cairo_fill(cr);
    cairo_set_source_rgb(cr, 1 - f, .3 + .6 * f, .3); cairo_rectangle(cr, 0, HUDH - 7, W * f, 7); cairo_fill(cr);
    snprintf(b, sizeof b, "%d s", (int)ceilf(GS.time));
    txt(cr, b, W / 2.0, HUDH - 12, 15, 1, 1, 1, 1, 1);
}

static void overlay(cairo_t *cr, int W, int H, const char *title, double r, double g, double b, const char *l1, const char *l2) {
    cairo_set_source_rgba(cr, 0, 0, 0, .78); cairo_paint(cr);
    txt(cr, title, W / 2.0, H / 2.0 - 50, fmin(48, W / 14.0), 1, r, g, b, 1);
    if (GS.st == S_WIN || GS.st == S_END) {
        char s[8] = ""; for (int i = 0; i < 3; i++) strcat(s, i < GS.cstars ? "\u2605" : "\u2606");
        txt(cr, s, W / 2.0, H / 2.0 + 10, 46, 1, 1, .85, .2, 1);
    }
    txt(cr, l1, W / 2.0, H / 2.0 + 50, 20, 1, 1, 1, 1, .95);
    txt(cr, l2, W / 2.0, H / 2.0 + 82, 16, 1, .7, .8, 1, .9);
}

static void draw_game(cairo_t *cr, int W, int H) {
    const World *wd = &WD[wi()];
    double t = fmin((double)W / GS.cols, (double)(H - HUDH) / GS.rows);
    double ox = (W - GS.cols * t) / 2, oy = HUDH + (H - HUDH - GS.rows * t) / 2;
    int fog = wi() >= 1 && GS.eye <= 0 && !GS.demo;
    double rad = fmax(3.0, 6.4 - GS.lvl * 0.06);

    cairo_set_source_rgb(cr, wd->floor[0] * .6, wd->floor[1] * .6, wd->floor[2] * .6); cairo_paint(cr);
    cairo_save(cr);
    if (GS.shake > 0) cairo_translate(cr, (frnd() - .5) * GS.shake * 14, (frnd() - .5) * GS.shake * 14);
    cairo_translate(cr, ox, oy);

    for (int r = 0; r < GS.rows; r++)
        for (int c = 0; c < GS.cols; c++) {
            double d = hypot(c - GS.fx, r - GS.fy), a = 0, x = c * t, y = r * t;
            if (fog) {
                if (d < rad) seen[r][c] = 1;
                a = d < rad * .7 ? 0 : d < rad ? (d - rad * .7) / (rad * .3) : 1;
                if (seen[r][c] && a > .75) a = .75;
            }
            if (a >= 1) { cairo_set_source_rgb(cr, 0, 0, 0); cairo_rectangle(cr, x, y, t + .5, t + .5); cairo_fill(cr); continue; }
            int v = GS.m[r][c];
            if (v == T_WALL) {
                cairo_set_source_rgb(cr, wd->wall[0], wd->wall[1], wd->wall[2]);
                cairo_rectangle(cr, x, y, t + .5, t + .5); cairo_fill(cr);
                cairo_set_source_rgba(cr, 1, 1, 1, .12); cairo_rectangle(cr, x, y, t + .5, t * .1); cairo_fill(cr);
                if (r + 1 < GS.rows && GS.m[r + 1][c] != T_WALL) {
                    cairo_set_source_rgba(cr, 0, 0, 0, .35); cairo_rectangle(cr, x, y + t * .72, t + .5, t * .28 + .5); cairo_fill(cr);
                }
            } else {
                double k = ((r + c) & 1) ? 1.25 : 1.0;
                cairo_set_source_rgb(cr, wd->floor[0] * k, wd->floor[1] * k, wd->floor[2] * k);
                cairo_rectangle(cr, x, y, t + .5, t + .5); cairo_fill(cr);
                if (v != T_FLOOR) draw_item(cr, v, x, y, t, wd);
            }
            if (a > 0) { cairo_set_source_rgba(cr, 0, 0, 0, a); cairo_rectangle(cr, x, y, t + .5, t + .5); cairo_fill(cr); }
        }

    if (GS.bon) {
        double bx = (GS.bx + .5) * t, by = (GS.by + .5) * t, bl = fmod(GS.t * 6, 2) < 1;
        glow(cr, bx, by, t * .8, 1, .4, .1, bl ? .8 : .3);
        cairo_set_source_rgb(cr, .1, .1, .12); cairo_arc(cr, bx, by, t * .26, 0, 6.3); cairo_fill(cr);
        cairo_set_source_rgb(cr, 1, .5, .1); cairo_arc(cr, bx + t * .15, by - t * .2, t * .06, 0, 6.3); cairo_fill(cr);
    }

    for (int i = 0; i < GS.ne; i++) {
        Enemy *e = &GS.en[i];
        if (!e->alive || (fog && hypot(e->fx - GS.fx, e->fy - GS.fy) > rad * .9)) continue;
        static const double ec[4][3] = {{1, .25, .25}, {1, .6, .1}, {.7, .45, 1}, {1, .2, .75}};
        double ex = (e->fx + .5) * t, ey = (e->fy + .5) * t;
        const double *c = GS.freeze > 0 ? (const double[]){.5, .9, 1} : ec[e->type];
        glow(cr, ex, ey, t * .8, c[0], c[1], c[2], .5);
        cairo_set_source_rgba(cr, c[0], c[1], c[2], e->type == 2 ? .65 : 1);
        cairo_arc(cr, ex, ey - t * .04, t * .3, G_PI, 0);
        cairo_line_to(cr, ex + t * .3, ey + t * .3);
        for (int k = 0; k < 3; k++) cairo_line_to(cr, ex + t * (.2 - .2 * k), ey + t * (k % 2 ? .3 : .2));
        cairo_line_to(cr, ex - t * .3, ey + t * .3);
        cairo_close_path(cr); cairo_fill(cr);
        cairo_set_source_rgb(cr, 1, 1, 1);
        cairo_arc(cr, ex - t * .12, ey - t * .08, t * .09, 0, 6.3); cairo_arc(cr, ex + t * .12, ey - t * .08, t * .09, 0, 6.3); cairo_fill(cr);
        double lx = GS.px > e->x ? 1 : GS.px < e->x ? -1 : 0;
        cairo_set_source_rgb(cr, 0, 0, 0);
        cairo_arc(cr, ex - t * .12 + lx * t * .03, ey - t * .08, t * .045, 0, 6.3); cairo_arc(cr, ex + t * .12 + lx * t * .03, ey - t * .08, t * .045, 0, 6.3); cairo_fill(cr);
    }

    {
        double px = (GS.fx + .5) * t, py = (GS.fy + .5) * t;
        if (GS.inv <= 0 || fmod(GS.t, .2) < .1) {
            glow(cr, px, py, t * 1.0, .2, .6, 1, .55);
            cairo_set_source_rgb(cr, .25, .65, 1); cairo_arc(cr, px, py, t * .3, 0, 6.3); cairo_fill(cr);
            cairo_set_source_rgb(cr, .8, .95, 1); cairo_arc(cr, px - t * .08, py - t * .09, t * .09, 0, 6.3); cairo_fill(cr);
        }
        if (GS.shield > 0) {
            cairo_set_source_rgba(cr, .4, .75, 1, .5 + .4 * sin(GS.t * 10)); cairo_set_line_width(cr, 2.5);
            cairo_arc(cr, px, py, t * .46, 0, 6.3); cairo_stroke(cr);
        }
    }

    for (int i = 0; i < MAXPART; i++)
        if (parts[i].life > 0) {
            cairo_set_source_rgba(cr, parts[i].r, parts[i].g, parts[i].b, fminf(1, parts[i].life * 1.6f));
            cairo_arc(cr, parts[i].x * t, parts[i].y * t, 1.5 + t * .06 * parts[i].life, 0, 6.3); cairo_fill(cr);
        }
    cairo_restore(cr);
    draw_hud(cr, W);

    switch (GS.st) {
    case S_PAUSE: overlay(cr, W, H, "PAUSED", 1, 1, 1, "P / ESC: resume     R: restart level", "Q: back to menu"); break;
    case S_WIN: {
        char b[96]; snprintf(b, sizeof b, "Score %d   |   ENTER: next level", GS.score);
        overlay(cr, W, H, "LEVEL CLEAR!", .3, 1, .5, b, "ESC: menu"); break; }
    case S_LOSE: overlay(cr, W, H, "MISSION FAILED", 1, .3, .3, "ENTER: try again", "ESC: menu"); break;
    case S_END: {
        char b[96]; snprintf(b, sizeof b, "You conquered all 50 levels!  Final score %d", GS.score);
        overlay(cr, W, H, "CAMPAIGN COMPLETE!", 1, .85, .2, b, "ENTER / ESC: menu  -  try ENDLESS mode!"); break; }
    }
}

static void draw_menu(cairo_t *cr, int W, int H) {
    static const char *items[6] = {"CONTINUE CAMPAIGN", "LEVEL SELECT", "ENDLESS MODE", "AUTO DEMO", "HOW TO PLAY", "QUIT"};
    cairo_pattern_t *p = cairo_pattern_create_linear(0, 0, 0, H);
    cairo_pattern_add_color_stop_rgb(p, 0, .03, .04, .12); cairo_pattern_add_color_stop_rgb(p, 1, .12, .03, .18);
    cairo_set_source(cr, p); cairo_paint(cr); cairo_pattern_destroy(p);
    double off = fmod(GS.t * 24, 48);
    cairo_set_source_rgba(cr, .3, .6, 1, .07); cairo_set_line_width(cr, 1);
    for (double x = -48 + off; x < W; x += 48) { cairo_move_to(cr, x, 0); cairo_line_to(cr, x, H); }
    for (double y = -48 + off; y < H; y += 48) { cairo_move_to(cr, 0, y); cairo_line_to(cr, W, y); }
    cairo_stroke(cr);
    for (int i = 0; i < 16; i++) {
        const World *wd = &WD[i % 10];
        glow(cr, fmod(i * 137.0 + GS.t * (12 + i * 3), W), fmod(i * 91.0 + GS.t * (8 + i * 2), H), 50, wd->acc[0], wd->acc[1], wd->acc[2], .25);
    }
    double ts = fmin(80, W / 8.0);

    if (GS.st == S_MENU) {
        txt(cr, "HELWAN", W / 2.0, H * .2, ts, 1, .3, .8, 1, 1);
        txt(cr, "MAZE", W / 2.0, H * .2 + ts, ts, 1, 1, .85, .2, 1);
        txt(cr, "ULTIMATE EDITION 2.0  -  50 levels in 10 worlds", W / 2.0, H * .2 + ts * 1.5, 16, 1, .8, .85, 1, .8);
        for (int i = 0; i < 6; i++) {
            double y = H * .5 + i * 46;
            if (i == GS.menu_sel) {
                cairo_set_source_rgba(cr, .3, .7, 1, .25); cairo_rectangle(cr, W / 2.0 - 190, y - 30, 380, 40); cairo_fill(cr);
                cairo_set_source_rgb(cr, .3, .8, 1); cairo_rectangle(cr, W / 2.0 - 190, y - 30, 5, 40); cairo_fill(cr);
            }
            txt(cr, items[i], W / 2.0, y, 22, 1, 1, 1, 1, i == GS.menu_sel ? 1 : .6);
        }
        char b[128]; snprintf(b, sizeof b, "Best score %d    Unlocked %d/50    Endless best: level %d", GS.hi, GS.unlocked, GS.eb + 1);
        txt(cr, b, W / 2.0, H - 20, 14, 1, .7, .8, 1, .8);
    } else if (GS.st == S_SELECT) {
        txt(cr, "SELECT LEVEL", W / 2.0, 70, 38, 1, 1, 1, 1, 1);
        double cs = fmin(64, (W - 60) / 10.0), gx = (W - cs * 10) / 2, gy = 110;
        for (int i = 0; i < NLEV; i++) {
            double x = gx + (i % 10) * cs, y = gy + (i / 10) * (cs + 8);
            const World *wd = &WD[(i / 5) % 10];
            int un = i < GS.unlocked;
            cairo_set_source_rgba(cr, un ? wd->acc[0] * .6 : .2, un ? wd->acc[1] * .6 : .2, un ? wd->acc[2] * .6 : .22, un ? .9 : .5);
            cairo_rectangle(cr, x + 3, y + 3, cs - 6, cs - 3); cairo_fill(cr);
            if (i == GS.sel_lvl) { cairo_set_source_rgb(cr, 1, 1, 1); cairo_set_line_width(cr, 3); cairo_rectangle(cr, x + 3, y + 3, cs - 6, cs - 3); cairo_stroke(cr); }
            char n[8], s[8] = ""; snprintf(n, sizeof n, "%d", i + 1);
            txt(cr, n, x + cs / 2, y + cs * .45, cs * .32, 1, 1, 1, 1, un ? 1 : .35);
            if (un) { for (int k = 0; k < 3; k++) strcat(s, k < GS.stars[i] ? "\u2605" : "\u2606"); txt(cr, s, x + cs / 2, y + cs * .82, cs * .2, 1, 1, .85, .2, 1); }
        }
        char b[128]; int l = GS.sel_lvl;
        snprintf(b, sizeof b, "World %d: %s    Level %d", l / 5 + 1, WD[(l / 5) % 10].name, l + 1);
        txt(cr, b, W / 2.0, gy + 5 * (cs + 8) + 30, 20, 1, 1, .85, .2, 1);
        txt(cr, "Arrows: move   ENTER: play   ESC: back", W / 2.0, H - 20, 14, 1, .7, .8, 1, .8);
    } else {
        static const char *h[] = {
            "Reach the glowing EXIT portal before time runs out.",
            "Move: Arrow keys / WASD       Pause: P or ESC       Mute: M",
            "COIN  +10 score, +2 sec        TRAP  -4 sec",
            "KEY + DOOR: grab the key, then walk into the door (Lv 9+)",
            "SHIELD: invincible and kills enemies    FREEZE: stops enemies",
            "VISION: reveals the whole maze          HEART: extra life",
            "BOMB (Lv 9+): SPACE plants a bomb, blasts walls & enemies in 3x3",
            "Fog of war from World 2 - explored areas stay on your map.",
            "RED chases you - ORANGE wanders - PURPLE ghost passes walls - PINK is fast",
            "Finish fast for up to 3 stars. 3 lives per run. Progress is saved."};
        txt(cr, "HOW TO PLAY", W / 2.0, 80, 38, 1, 1, 1, 1, 1);
        for (int i = 0; i < 10; i++) txt(cr, h[i], W / 2.0, 140 + i * 36, 16, 1, .85, .92, 1, .95);
        txt(cr, "Press any key", W / 2.0, H - 20, 14, 1, .7, .8, 1, .8);
    }
}

static gboolean on_draw(GtkWidget *w, cairo_t *cr, gpointer d) {
    int W = gtk_widget_get_allocated_width(w), H = gtk_widget_get_allocated_height(w);
    if (GS.st == S_MENU || GS.st == S_SELECT || GS.st == S_HELP) draw_menu(cr, W, H);
    else draw_game(cr, W, H);
    return FALSE;
}

/* ---------------- Input ---------------- */
static int key_dir(guint k) {
    if (k == GDK_KEY_Up || k == GDK_KEY_w || k == GDK_KEY_W) return 0;
    if (k == GDK_KEY_Down || k == GDK_KEY_s || k == GDK_KEY_S) return 1;
    if (k == GDK_KEY_Left || k == GDK_KEY_a || k == GDK_KEY_A) return 2;
    if (k == GDK_KEY_Right || k == GDK_KEY_d || k == GDK_KEY_D) return 3;
    return -1;
}

static void go_menu(void) { GS.st = S_MENU; GS.demo = 0; }

static gboolean on_key(GtkWidget *w, GdkEventKey *e, gpointer d) {
    guint k = e->keyval;
    int dir = key_dir(k), enter = (k == GDK_KEY_Return || k == GDK_KEY_KP_Enter);
    if (k == GDK_KEY_m || k == GDK_KEY_M) GS.mute = !GS.mute;
    switch (GS.st) {
    case S_MENU:
        if (dir == 0) GS.menu_sel = (GS.menu_sel + 5) % 6;
        if (dir == 1) GS.menu_sel = (GS.menu_sel + 1) % 6;
        if (enter) switch (GS.menu_sel) {
            case 0: start_game(GS.unlocked - 1, 0, 0); break;
            case 1: GS.sel_lvl = GS.unlocked - 1; GS.st = S_SELECT; break;
            case 2: start_game(10, 1, 0); break;
            case 3: start_game(0, 0, 1); break;
            case 4: GS.st = S_HELP; break;
            case 5: gtk_main_quit(); break;
        }
        break;
    case S_SELECT: {
        int s = GS.sel_lvl;
        if (dir == 2) s--; if (dir == 3) s++; if (dir == 0) s -= 10; if (dir == 1) s += 10;
        if (s >= 0 && s < GS.unlocked) GS.sel_lvl = s;
        if (enter) start_game(GS.sel_lvl, 0, 0);
        if (k == GDK_KEY_Escape) go_menu();
        break; }
    case S_HELP: go_menu(); break;
    case S_PLAY:
        if (dir >= 0) { GS.held[dir] = 1; GS.last = dir; }
        if (k == GDK_KEY_space && GS.lvl >= 8 && GS.bombs > 0 && !GS.bon && !GS.demo) {
            GS.bx = GS.px; GS.by = GS.py; GS.bon = 1; GS.bt = 2.5f; GS.bombs--; snd(1);
        }
        if (k == GDK_KEY_Escape || k == GDK_KEY_p || k == GDK_KEY_P) { if (GS.demo) go_menu(); else GS.st = S_PAUSE; }
        break;
    case S_PAUSE:
        if (k == GDK_KEY_Escape || k == GDK_KEY_p || k == GDK_KEY_P) { GS.st = S_PLAY; memset(GS.held, 0, sizeof GS.held); }
        if (k == GDK_KEY_q || k == GDK_KEY_Q) go_menu();
        if (k == GDK_KEY_r || k == GDK_KEY_R) { GS.lives = 3; gen_level(); }
        break;
    case S_WIN:
        if (enter && !GS.demo) { GS.lvl++; gen_level(); }
        if (k == GDK_KEY_Escape) go_menu();
        break;
    case S_LOSE:
        if (enter && !GS.demo) start_game(GS.endless ? 10 : GS.lvl, GS.endless, 0);
        if (k == GDK_KEY_Escape) go_menu();
        break;
    case S_END:
        if (enter || k == GDK_KEY_Escape) go_menu();
        break;
    }
    if (GS.demo && GS.st != S_MENU && k == GDK_KEY_Escape) go_menu();
    return TRUE;
}

static gboolean on_key_rel(GtkWidget *w, GdkEventKey *e, gpointer d) {
    int dir = key_dir(e->keyval);
    if (dir >= 0) GS.held[dir] = 0;
    return TRUE;
}

/* ---------------- Dialogs & window ---------------- */
static GdkPixbuf *load_logo(void) {
    GdkPixbuf *p = gdk_pixbuf_new_from_file("helwan-maze.png", NULL);
    if (!p) p = gdk_pixbuf_new_from_file("/usr/share/icons/hicolor/48x48/apps/helwan-maze.png", NULL);
    return p;
}

static void show_help(GtkWidget *w, gpointer data) {
    GtkWidget *dlg = gtk_message_dialog_new(GTK_WINDOW(data), GTK_DIALOG_DESTROY_WITH_PARENT, GTK_MESSAGE_INFO, GTK_BUTTONS_OK,
        "Move: Arrow keys / WASD   |   Pause: P / ESC   |   Mute: M\n\n"
        "Reach the exit before time runs out. Collect coins (+time), keys for doors,\n"
        "shields, freeze, vision and hearts. Avoid traps and enemies.\n"
        "Bombs (Level 9+): SPACE. Fog of war from World 2.\n"
        "Earn up to 3 stars per level. Progress is saved automatically.");
    gtk_window_set_title(GTK_WINDOW(dlg), "Manual");
    gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
}

static void show_about(GtkWidget *w, gpointer data) {
    GtkWidget *dlg = gtk_about_dialog_new();
    GdkPixbuf *logo = load_logo();
    if (logo) gtk_about_dialog_set_logo(GTK_ABOUT_DIALOG(dlg), logo);
    gtk_about_dialog_set_program_name(GTK_ABOUT_DIALOG(dlg), "Helwan Linux Maze");
    gtk_about_dialog_set_version(GTK_ABOUT_DIALOG(dlg), "2.0 Ultimate");
    gtk_about_dialog_set_copyright(GTK_ABOUT_DIALOG(dlg), "\u00a9 2026 Saeed Badreldin");
    gtk_about_dialog_set_comments(GTK_ABOUT_DIALOG(dlg), "Official System Game for Helwan Linux.");
    gtk_about_dialog_set_website(GTK_ABOUT_DIALOG(dlg), "https://helwan-linux.github.io/helwanlinux/");
    gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
}

int main(int argc, char *argv[]) {
    srand(time(NULL));
    gtk_init(&argc, &argv);
    load_save();
    GS.st = S_MENU; GS.lvl = 0; GS.rows = 11; GS.cols = 15; GS.total = GS.time = 1;

    GS.win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    GdkPixbuf *ic = load_logo();
    if (ic) gtk_window_set_icon(GTK_WINDOW(GS.win), ic);
    gtk_window_set_title(GTK_WINDOW(GS.win), "Helwan Linux Maze - Ultimate 2.0");
    gtk_window_set_default_size(GTK_WINDOW(GS.win), 960, 780);
    g_signal_connect(GS.win, "destroy", G_CALLBACK(gtk_main_quit), NULL);

    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(GS.win), vbox);
    GtkWidget *bar = gtk_menu_bar_new(), *mi = gtk_menu_item_new_with_label("Options"), *menu = gtk_menu_new();
    GtkWidget *hi = gtk_menu_item_new_with_label("How to Play"), *ab = gtk_menu_item_new_with_label("About");
    GtkWidget *qi = gtk_menu_item_new_with_label("Quit");
    g_signal_connect(hi, "activate", G_CALLBACK(show_help), GS.win);
    g_signal_connect(ab, "activate", G_CALLBACK(show_about), GS.win);
    g_signal_connect(qi, "activate", G_CALLBACK(gtk_main_quit), NULL);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), hi);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), ab);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), qi);
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(mi), menu);
    gtk_menu_shell_append(GTK_MENU_SHELL(bar), mi);
    gtk_box_pack_start(GTK_BOX(vbox), bar, FALSE, FALSE, 0);

    GS.da = gtk_drawing_area_new();
    gtk_widget_set_size_request(GS.da, 640, 520);
    gtk_box_pack_start(GTK_BOX(vbox), GS.da, TRUE, TRUE, 0);
    g_signal_connect(GS.da, "draw", G_CALLBACK(on_draw), NULL);
    g_signal_connect(GS.win, "key-press-event", G_CALLBACK(on_key), NULL);
    g_signal_connect(GS.win, "key-release-event", G_CALLBACK(on_key_rel), NULL);
    g_timeout_add(16, tick, NULL);

    gtk_widget_show_all(GS.win);
    gtk_main();
    save_game();
    return 0;
}
