/*  METAL WARRIORS 3D - prototipo (fan project)
 *  Raylib 5.x | Web / Android / Windows / Linux
 *
 *  Controles
 *    Teclado : WASD mover | Setas ou botao direito do mouse = camera
 *              ESPACO pular / jetpack | J ou clique esquerdo atirar | ESC menu
 *    Gamepad : analogico esq. mover | analogico dir. camera | A pular | X / RT atirar
 *    Toque   : joystick esquerdo, arrastar a direita = camera, botoes FIRE / JUMP
 */
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#if defined(PLATFORM_WEB)
    #include <emscripten/emscripten.h>
#endif

#define NUM_MECHS    6
#define MAX_BULLETS  160
#define MAX_ENEMIES  6
#define MAX_PARTS    256
#define ARENA_HALF   36.0f
#define GRAVITY      32.0f

typedef enum { ST_TITLE, ST_MENU, ST_SELECT, ST_GAME, ST_OPTIONS, ST_OVER } State;

/* ------------------------------------------------------------------ dados */
typedef struct {
    const char *name, *role;
    Color body, accent;
    float hp, speed, jump, rate, damage, scale;
    bool jet;
    int kind;
} MechDef;

/* Mechas do jogo original (stats e modelos sao placeholders do prototipo) */
static const MechDef MECHS[NUM_MECHS] = {
    { "NITRO",      "Leve / jetpack",        {60,120,230,255},  {200,210,235,255},  80, 11.0f, 13, 0.22f,  7, 0.90f, true,  0 },
    { "HAVOC",      "Pesado / tanque",       {200,50,50,255},   {95,30,30,255},    170,  6.5f, 11, 0.45f, 16, 1.25f, false, 1 },
    { "PROMETHEUS", "Equilibrado / jetpack", {60,180,90,255},   {30,90,50,255},    120,  8.5f, 12, 0.30f, 10, 1.05f, true,  2 },
    { "BALLISTIC",  "Artilharia pesada",     {230,140,40,255},  {110,70,20,255},   130,  7.0f, 11, 0.75f, 28, 1.15f, false, 3 },
    { "DRACHE",     "Agil / salto alto",     {150,70,200,255},  {70,30,100,255},   100, 10.0f, 18, 0.28f,  9, 1.00f, false, 4 },
    { "BLAZE",      "Rajadas rapidas",       {235,210,50,255},  {120,100,20,255},   90,  9.5f, 12, 0.12f,  5, 0.95f, true,  5 },
};

typedef struct {
    Vector3 pos, vel;
    float yaw, hp, maxHp, cd, flash, fuel, aiT, strafe;
    bool alive, grounded, moving, thrust;
    int def;
} Mech;

typedef struct { Vector3 pos, vel; float life, dmg; bool active, friendly; } Bullet;
typedef struct { Vector3 p, v; float life; Color c; } Part;
typedef struct { float x, z, w, d, top; } Platform;

static const Platform PLATS[] = {
    {-14,-10,10, 8,1.8f}, {14,-10,10, 8,1.8f}, {0,14,12, 6,3.5f},
    {-24, 12, 8, 8,1.8f}, {24, 12, 8, 8,1.8f}, {0,-24,14, 6,3.5f},
};
#define NUM_PLATS ((int)(sizeof(PLATS)/sizeof(PLATS[0])))

typedef struct { Vector2 move, look; bool fire, jump, jumpPressed; } Input;

/* ---------------------------------------------------------------- globais */
static State state = ST_TITLE;
static int menuSel = 0, mechSel = 0, mode = 0;          /* mode 0 = historia, 1 = versus */
static Mech player, enemies[MAX_ENEMIES];
static Bullet bullets[MAX_BULLETS];
static Part parts[MAX_PARTS];
static float camYaw = PI, camPitch = 0.35f, tm = 0, shake = 0, overTimer = 0, waveTimer = 0, msgT = 0;
static int score = 0, wave = 0, optSel = 0;
static bool showFps = false, touchMode = false, quitGame = false, won = false;
static float sens = 1.0f, ui = 1.0f;
static char msg[64] = "";
static Camera3D cam;

#define S(x) ((int)((x) * ui))

/* -------------------------------------------------------------- utilidades */
static float Rand01(void) { return GetRandomValue(0, 10000) / 10000.0f; }

static float LerpAngle(float a, float b, float t)
{
    float d = fmodf(b - a + PI, 2 * PI);
    if (d < 0) d += 2 * PI;
    d -= PI;
    return a + d * t;
}

static Vector3 Chest(const Mech *m) { return (Vector3){ m->pos.x, m->pos.y + 2.0f * MECHS[m->def].scale, m->pos.z }; }

static void Burst(Vector3 p, int n, Color c, float spd)
{
    for (int k = 0; k < n; k++)
        for (int i = 0; i < MAX_PARTS; i++)
            if (parts[i].life <= 0) {
                parts[i].p = p;
                parts[i].v = (Vector3){ (Rand01() - 0.5f) * spd, Rand01() * spd, (Rand01() - 0.5f) * spd };
                parts[i].life = 0.4f + Rand01() * 0.5f;
                parts[i].c = c;
                break;
            }
}

static void SetMsg(const char *t) { snprintf(msg, sizeof msg, "%s", t); msgT = 2.0f; }

/* --------------------------------------------------------------- desenho 3D */
static void DrawMech(Vector3 p, float yaw, int def, float flash, bool moving, bool thrust)
{
    const MechDef *d = &MECHS[def];
    Color c = flash > 0 ? WHITE : d->body;
    Color a = flash > 0 ? WHITE : d->accent;
    Color wire = { 0, 0, 0, 150 };
    float swing = moving ? sinf(tm * 11) * 28 : 0;

    rlPushMatrix();
    rlTranslatef(p.x, p.y, p.z);
    rlRotatef(yaw * RAD2DEG, 0, 1, 0);
    rlScalef(d->scale, d->scale, d->scale);

    for (int i = -1; i <= 1; i += 2) {               /* pernas */
        rlPushMatrix();
        rlTranslatef(0.45f * i, 1.25f, 0);
        rlRotatef(swing * i, 1, 0, 0);
        DrawCube((Vector3){ 0, -0.6f, 0 }, 0.5f, 1.2f, 0.6f, a);
        DrawCube((Vector3){ 0, -1.1f, 0.15f }, 0.65f, 0.3f, 0.95f, c);
        rlPopMatrix();
    }
    DrawCube((Vector3){ 0, 1.4f, 0 }, 1.3f, 0.4f, 0.9f, a);              /* quadril */
    DrawCube((Vector3){ 0, 2.3f, 0 }, 1.8f, 1.4f, 1.1f, c);               /* torso */
    DrawCubeWires((Vector3){ 0, 2.3f, 0 }, 1.8f, 1.4f, 1.1f, wire);
    DrawCube((Vector3){ 0, 3.2f, 0.1f }, 0.8f, 0.55f, 0.7f, a);           /* cabine */
    DrawCube((Vector3){ 0, 3.2f, 0.46f }, 0.6f, 0.25f, 0.05f, (Color){ 120, 230, 255, 255 });
    DrawCube((Vector3){ -1.2f, 2.3f, 0.2f }, 0.5f, 1.1f, 0.6f, a);        /* bracos */
    DrawCube((Vector3){  1.2f, 2.3f, 0.2f }, 0.5f, 1.1f, 0.6f, a);
    DrawCube((Vector3){  1.2f, 2.2f, 1.0f }, 0.3f, 0.3f, 1.5f, DARKGRAY); /* arma */

    switch (d->kind) {
        case 0:  /* Nitro: jetpack duplo */
            DrawCube((Vector3){ -0.4f, 2.4f, -0.85f }, 0.4f, 1.0f, 0.4f, a);
            DrawCube((Vector3){  0.4f, 2.4f, -0.85f }, 0.4f, 1.0f, 0.4f, a);
            break;
        case 1:  /* Havoc: ombros largos */
            DrawCube((Vector3){ -1.35f, 3.0f, 0 }, 0.9f, 0.7f, 1.1f, a);
            DrawCube((Vector3){  1.35f, 3.0f, 0 }, 0.9f, 0.7f, 1.1f, a);
            break;
        case 2:  /* Prometheus: pods + antena */
            DrawCube((Vector3){ -1.2f, 3.0f, -0.2f }, 0.6f, 0.5f, 0.6f, a);
            DrawCube((Vector3){  1.2f, 3.0f, -0.2f }, 0.6f, 0.5f, 0.6f, a);
            DrawCube((Vector3){ 0.3f, 3.8f, 0 }, 0.08f, 0.8f, 0.08f, a);
            DrawCube((Vector3){ -0.4f, 2.4f, -0.85f }, 0.5f, 0.9f, 0.4f, a);
            DrawCube((Vector3){  0.4f, 2.4f, -0.85f }, 0.5f, 0.9f, 0.4f, a);
            break;
        case 3:  /* Ballistic: canhao no ombro */
            DrawCube((Vector3){ 1.3f, 3.2f, 0.6f }, 0.55f, 0.55f, 2.4f, a);
            break;
        case 4:  /* Drache: crista + cauda */
            DrawCube((Vector3){ 0, 3.8f, -0.2f }, 0.15f, 0.7f, 0.9f, a);
            DrawCube((Vector3){ 0, 1.9f, -1.3f }, 0.3f, 0.3f, 1.7f, c);
            break;
        case 5:  /* Blaze: arma dupla + aletas */
            DrawCube((Vector3){ -1.2f, 2.2f, 1.0f }, 0.3f, 0.3f, 1.5f, DARKGRAY);
            DrawCube((Vector3){ -0.5f, 2.9f, -0.8f }, 0.15f, 0.9f, 0.5f, a);
            DrawCube((Vector3){  0.5f, 2.9f, -0.8f }, 0.15f, 0.9f, 0.5f, a);
            break;
    }
    if (thrust && d->jet) {
        float f = 0.5f + Rand01() * 0.6f;
        DrawCube((Vector3){ -0.4f, 1.6f - f * 0.5f, -0.85f }, 0.3f, f, 0.3f, ORANGE);
        DrawCube((Vector3){  0.4f, 1.6f - f * 0.5f, -0.85f }, 0.3f, f, 0.3f, ORANGE);
    }
    rlPopMatrix();
    DrawCircle3D((Vector3){ p.x, 0.03f, p.z }, 1.3f * d->scale, (Vector3){ 1, 0, 0 }, 90, (Color){ 0, 0, 0, 110 });
}

static void DrawArena(void)
{
    DrawPlane((Vector3){ 0, -0.02f, 0 }, (Vector2){ ARENA_HALF * 2, ARENA_HALF * 2 }, (Color){ 38, 42, 62, 255 });
    DrawGrid((int)ARENA_HALF, 2.0f);
    Color wall = { 60, 64, 96, 255 };
    float e = ARENA_HALF + 0.5f, L = ARENA_HALF * 2 + 2;
    DrawCube((Vector3){ 0, 2, -e }, L, 4, 1, wall);
    DrawCube((Vector3){ 0, 2,  e }, L, 4, 1, wall);
    DrawCube((Vector3){ -e, 2, 0 }, 1, 4, L, wall);
    DrawCube((Vector3){  e, 2, 0 }, 1, 4, L, wall);
    for (int i = 0; i < NUM_PLATS; i++) {
        const Platform *q = &PLATS[i];
        Vector3 c = { q->x, q->top - 0.4f, q->z };
        DrawCube(c, q->w, 0.8f, q->d, (Color){ 80, 90, 125, 255 });
        DrawCubeWires(c, q->w, 0.8f, q->d, (Color){ 20, 20, 40, 255 });
    }
}

/* ------------------------------------------------------------------ logica */
static void SpawnMech(Mech *m, int def, Vector3 pos)
{
    memset(m, 0, sizeof *m);
    m->def = def; m->pos = pos; m->alive = true;
    m->maxHp = m->hp = MECHS[def].hp;
    m->fuel = 100; m->strafe = 1; m->cd = 1.0f;
}

static void NextWave(void)
{
    wave++;
    int n = (mode == 1) ? 1 : (wave + 1 > MAX_ENEMIES ? MAX_ENEMIES : wave + 1);
    for (int i = 0; i < MAX_ENEMIES; i++) enemies[i].alive = false;
    for (int i = 0; i < n; i++) {
        int def = GetRandomValue(0, NUM_MECHS - 1);
        SpawnMech(&enemies[i], def, (Vector3){ (Rand01() - 0.5f) * 50, 0, -12 - Rand01() * 18 });
        if (mode == 0) { enemies[i].maxHp *= 0.6f + 0.1f * wave; enemies[i].hp = enemies[i].maxHp; }
        enemies[i].yaw = 0;
    }
    char b[32];
    if (mode == 0) snprintf(b, sizeof b, "ONDA %d", wave); else snprintf(b, sizeof b, "VERSUS!");
    SetMsg(b);
}

static void StartGame(void)
{
    memset(bullets, 0, sizeof bullets);
    memset(parts, 0, sizeof parts);
    memset(enemies, 0, sizeof enemies);
    score = 0; wave = 0; overTimer = 0; waveTimer = 0; won = false;
    SpawnMech(&player, mechSel, (Vector3){ 0, 0, 22 });
    player.yaw = PI; camYaw = PI; camPitch = 0.35f;
    NextWave();
    state = ST_GAME;
}

static void Fire(Mech *m, bool friendly, Vector3 target, bool hasTarget)
{
    const MechDef *d = &MECHS[m->def];
    float s = d->scale;
    Vector3 f = { sinf(m->yaw), 0, cosf(m->yaw) };
    Vector3 muz = { m->pos.x + f.x * 1.4f * s, m->pos.y + 2.2f * s, m->pos.z + f.z * 1.4f * s };
    Vector3 dir = f;
    if (hasTarget) dir = Vector3Normalize(Vector3Subtract(target, muz));
    if (!friendly) {
        dir.x += (Rand01() - 0.5f) * 0.14f; dir.y += (Rand01() - 0.5f) * 0.08f; dir.z += (Rand01() - 0.5f) * 0.14f;
        dir = Vector3Normalize(dir);
    }
    for (int i = 0; i < MAX_BULLETS; i++)
        if (!bullets[i].active) {
            bullets[i].active = true; bullets[i].friendly = friendly;
            bullets[i].pos = muz;
            bullets[i].vel = Vector3Scale(dir, friendly ? 55.0f : 34.0f);
            bullets[i].life = 1.8f;
            bullets[i].dmg = friendly ? d->damage : d->damage * 0.55f;
            break;
        }
}

static void Damage(Mech *m, float dmg, bool isPlayer)
{
    m->hp -= dmg; m->flash = 0.1f;
    Burst(Chest(m), 6, ORANGE, 8);
    if (isPlayer) shake = 0.35f;
    if (m->hp <= 0 && m->alive) {
        m->alive = false;
        Burst(Chest(m), 50, (Color){ 255, 180, 60, 255 }, 16);
        if (!isPlayer) score += 100;
    }
}

static void Physics(Mech *m, float dt)
{
    float prevY = m->pos.y;
    m->vel.y -= GRAVITY * dt;
    m->pos = Vector3Add(m->pos, Vector3Scale(m->vel, dt));
    float ground = 0;
    for (int i = 0; i < NUM_PLATS; i++) {
        const Platform *q = &PLATS[i];
        if (fabsf(m->pos.x - q->x) < q->w / 2 + 0.4f && fabsf(m->pos.z - q->z) < q->d / 2 + 0.4f &&
            prevY >= q->top - 0.1f && q->top > ground) ground = q->top;
    }
    m->grounded = false;
    if (m->pos.y <= ground && m->vel.y <= 0) { m->pos.y = ground; m->vel.y = 0; m->grounded = true; }
    float lim = ARENA_HALF - 1.0f;
    m->pos.x = Clamp(m->pos.x, -lim, lim);
    m->pos.z = Clamp(m->pos.z, -lim, lim);
    if (m->flash > 0) m->flash -= dt;
}

static void Separate(Mech *a, Mech *b)
{
    float dx = b->pos.x - a->pos.x, dz = b->pos.z - a->pos.z;
    float d = sqrtf(dx * dx + dz * dz), min = 2.4f;
    if (d < min && d > 0.001f && fabsf(a->pos.y - b->pos.y) < 3) {
        float push = (min - d) * 0.5f;
        a->pos.x -= dx / d * push; a->pos.z -= dz / d * push;
        b->pos.x += dx / d * push; b->pos.z += dz / d * push;
    }
}

static int NearestEnemy(void)
{
    int best = -1; float bd = 45;
    for (int i = 0; i < MAX_ENEMIES; i++)
        if (enemies[i].alive) {
            float d = Vector3Distance(player.pos, enemies[i].pos);
            if (d < bd) { bd = d; best = i; }
        }
    return best;
}

/* ------------------------------------------------------------------ entrada */
static Input ReadInput(float dt)
{
    Input in = { 0 };
    static bool prevJump = false, lookActive = false;
    static Vector2 prevLook;
    int W = GetScreenWidth(), H = GetScreenHeight();

    if (IsKeyDown(KEY_W)) in.move.y += 1;
    if (IsKeyDown(KEY_S)) in.move.y -= 1;
    if (IsKeyDown(KEY_D)) in.move.x += 1;
    if (IsKeyDown(KEY_A)) in.move.x -= 1;
    if (IsKeyDown(KEY_LEFT))  in.look.x -= 2.2f * dt;
    if (IsKeyDown(KEY_RIGHT)) in.look.x += 2.2f * dt;
    if (IsKeyDown(KEY_UP))    in.look.y -= 1.5f * dt;
    if (IsKeyDown(KEY_DOWN))  in.look.y += 1.5f * dt;
    if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) {
        Vector2 md = GetMouseDelta();
        in.look.x += md.x * 0.004f * sens; in.look.y += md.y * 0.004f * sens;
    }
    in.fire = IsKeyDown(KEY_J) || IsKeyDown(KEY_LEFT_CONTROL) || (!touchMode && IsMouseButtonDown(MOUSE_BUTTON_LEFT));
    in.jump = IsKeyDown(KEY_SPACE);

    if (IsGamepadAvailable(0)) {
        float lx = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X), ly = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_Y);
        float rx = GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_X), ry = GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_Y);
        if (fabsf(lx) > 0.2f) in.move.x += lx;
        if (fabsf(ly) > 0.2f) in.move.y -= ly;
        if (fabsf(rx) > 0.2f) in.look.x += rx * 2.5f * dt * sens;
        if (fabsf(ry) > 0.2f) in.look.y += ry * 1.6f * dt * sens;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_LEFT) || GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_TRIGGER) > 0.3f) in.fire = true;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN)) in.jump = true;
    }

    int tc = GetTouchPointCount();
    if (tc > 0) touchMode = true;
    bool lookNow = false;
    Vector2 fb = { W - 150.0f * ui, H - 150.0f * ui }, jb = { W - 320.0f * ui, H - 110.0f * ui }, jc = { 170.0f * ui, H - 170.0f * ui };
    for (int i = 0; i < tc; i++) {
        Vector2 p = GetTouchPosition(i);
        if (Vector2Distance(p, fb) < 90 * ui) in.fire = true;
        else if (Vector2Distance(p, jb) < 70 * ui) in.jump = true;
        else if (p.x < W * 0.45f) {
            Vector2 d = Vector2Subtract(p, jc); float l = Vector2Length(d), R = 90 * ui;
            if (l > 10) { if (l > R) d = Vector2Scale(d, R / l); in.move.x = d.x / R; in.move.y = -d.y / R; }
        } else {
            lookNow = true;
            if (lookActive) { in.look.x += (p.x - prevLook.x) * 0.006f * sens; in.look.y += (p.y - prevLook.y) * 0.004f * sens; }
            prevLook = p;
        }
    }
    lookActive = lookNow;
    in.jumpPressed = in.jump && !prevJump;
    prevJump = in.jump;
    return in;
}

/* -------------------------------------------------------------- update jogo */
static void UpdateGame(float dt)
{
    Input in = ReadInput(dt);
    if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_P)) { state = ST_MENU; return; }

    camYaw -= in.look.x;
    camPitch = Clamp(camPitch + in.look.y, 0.1f, 1.2f);
    Mech *p = &player;
    const MechDef *d = &MECHS[p->def];

    if (p->alive) {
        Vector3 f = { sinf(camYaw), 0, cosf(camYaw) }, r = { -cosf(camYaw), 0, sinf(camYaw) };
        Vector3 md = { f.x * in.move.y + r.x * in.move.x, 0, f.z * in.move.y + r.z * in.move.x };
        float ml = Vector3Length(md);
        if (ml > 1) md = Vector3Scale(md, 1 / ml);
        p->moving = ml > 0.1f;
        p->vel.x = md.x * d->speed; p->vel.z = md.z * d->speed;

        int lk = NearestEnemy();
        float want = p->yaw;
        if (lk >= 0) { Vector3 t = Vector3Subtract(enemies[lk].pos, p->pos); want = atan2f(t.x, t.z); }
        else if (p->moving) want = atan2f(md.x, md.z);
        p->yaw = LerpAngle(p->yaw, want, 12 * dt);

        p->cd -= dt;
        if (in.fire && p->cd <= 0) {
            if (lk < 0) p->yaw = camYaw;
            Fire(p, true, lk >= 0 ? Chest(&enemies[lk]) : (Vector3){ 0 }, lk >= 0);
            p->cd = d->rate;
        }

        p->thrust = false;
        if (in.jumpPressed && p->grounded) { p->vel.y = d->jump; p->grounded = false; }
        else if (d->jet && in.jump && !p->grounded && p->fuel > 0) {
            p->vel.y = fminf(p->vel.y + 55 * dt, 9.0f); p->fuel -= 45 * dt; p->thrust = true;
        }
        if (p->grounded) p->fuel = fminf(100, p->fuel + 45 * dt);
        Physics(p, dt);
    } else {
        overTimer += dt;
        if (overTimer > 1.8f) { state = ST_OVER; won = false; }
    }

    int alive = 0;
    for (int i = 0; i < MAX_ENEMIES; i++) {
        Mech *e = &enemies[i];
        if (!e->alive) continue;
        alive++;
        const MechDef *ed = &MECHS[e->def];
        Vector3 to = Vector3Subtract(player.pos, e->pos); to.y = 0;
        float dist = Vector3Length(to);
        Vector3 dir = dist > 0.01f ? Vector3Scale(to, 1 / dist) : (Vector3){ 0 };
        e->yaw = LerpAngle(e->yaw, atan2f(to.x, to.z), 6 * dt);
        e->aiT -= dt;
        if (e->aiT <= 0) { e->strafe = Rand01() > 0.5f ? 1.0f : -1.0f; e->aiT = 1 + Rand01() * 2; }
        float fw = dist > 16 ? 1.0f : (dist < 8 ? -1.0f : 0.0f);
        e->vel.x = (dir.x * fw + -dir.z * e->strafe * 0.6f) * ed->speed * 0.7f;
        e->vel.z = (dir.z * fw +  dir.x * e->strafe * 0.6f) * ed->speed * 0.7f;
        e->moving = true;
        if (e->grounded && Rand01() < 0.3f * dt) e->vel.y = ed->jump * 0.9f;
        e->cd -= dt;
        if (e->cd <= 0 && dist < 35 && player.alive) { Fire(e, false, Chest(&player), true); e->cd = ed->rate * 2.2f + 0.5f + Rand01() * 0.6f; }
        Physics(e, dt);
        Separate(e, &player);
        for (int j = i + 1; j < MAX_ENEMIES; j++) if (enemies[j].alive) Separate(e, &enemies[j]);
    }

    for (int i = 0; i < MAX_BULLETS; i++) {
        Bullet *b = &bullets[i];
        if (!b->active) continue;
        b->pos = Vector3Add(b->pos, Vector3Scale(b->vel, dt));
        b->life -= dt;
        if (b->life <= 0 || b->pos.y < 0 || fabsf(b->pos.x) > ARENA_HALF || fabsf(b->pos.z) > ARENA_HALF) { b->active = false; continue; }
        if (b->friendly) {
            for (int j = 0; j < MAX_ENEMIES; j++) {
                Mech *e = &enemies[j];
                if (e->alive && Vector3Distance(b->pos, Chest(e)) < 1.5f * MECHS[e->def].scale + 0.3f) { Damage(e, b->dmg, false); b->active = false; break; }
            }
        } else if (player.alive && Vector3Distance(b->pos, Chest(&player)) < 1.5f * d->scale + 0.3f) {
            Damage(&player, b->dmg, true); b->active = false;
        }
    }
    for (int i = 0; i < MAX_PARTS; i++)
        if (parts[i].life > 0) {
            parts[i].life -= dt; parts[i].v.y -= 20 * dt;
            parts[i].p = Vector3Add(parts[i].p, Vector3Scale(parts[i].v, dt));
        }

    if (alive == 0 && player.alive) {
        waveTimer += dt;
        if (mode == 1) { if (waveTimer > 1.5f) { won = true; state = ST_OVER; } }
        else if (waveTimer > 2.0f) { waveTimer = 0; NextWave(); player.hp = fminf(player.maxHp, player.hp + player.maxHp * 0.25f); }
    }
    if (msgT > 0) msgT -= dt;
    if (shake > 0) shake -= dt;

    /* camera terceira pessoa */
    Vector3 tgt = { player.pos.x, player.pos.y + 2.4f * d->scale, player.pos.z };
    Vector3 f = { sinf(camYaw) * cosf(camPitch), -sinf(camPitch), cosf(camYaw) * cosf(camPitch) };
    float dist = 11.0f * d->scale;
    cam.position = Vector3Subtract(tgt, Vector3Scale(f, dist));
    if (cam.position.y < 0.6f) cam.position.y = 0.6f;
    cam.target = tgt; cam.up = (Vector3){ 0, 1, 0 }; cam.fovy = 60; cam.projection = CAMERA_PERSPECTIVE;
    if (shake > 0) { cam.position.x += (Rand01() - 0.5f) * shake; cam.position.y += (Rand01() - 0.5f) * shake; }
}

/* --------------------------------------------------------------- UI helpers */
static void TextC(const char *t, int cx, int y, int fs, Color c)
{
    int w = MeasureText(t, fs);
    DrawText(t, cx - w / 2 + S(3), y + S(3), fs, (Color){ 0, 0, 0, 180 });
    DrawText(t, cx - w / 2, y, fs, c);
}

static void Bar(float x, float y, float w, float h, float f, Color c)
{
    DrawRectangle((int)x - 2, (int)y - 2, (int)w + 4, (int)h + 4, BLACK);
    DrawRectangle((int)x, (int)y, (int)w, (int)h, (Color){ 40, 40, 50, 255 });
    DrawRectangle((int)x, (int)y, (int)(w * Clamp(f, 0, 1)), (int)h, c);
}

static bool Button(Rectangle r, const char *txt, int fs, bool sel)
{
    bool hover = CheckCollisionPointRec(GetMousePosition(), r);
    bool on = sel || hover;
    DrawRectangleRec(r, on ? (Color){ 230, 170, 30, 255 } : (Color){ 25, 30, 70, 230 });
    DrawRectangleLinesEx(r, 3, on ? WHITE : (Color){ 110, 130, 220, 255 });
    int w = MeasureText(txt, fs);
    DrawText(txt, (int)(r.x + r.width / 2 - w / 2), (int)(r.y + r.height / 2 - fs / 2), fs, on ? BLACK : WHITE);
    return hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}

static void DrawShowcase(int def, float x, float scaleUp)
{
    Camera3D sc = { { 0, 3.5f, 12 }, { 0, 2.0f, 0 }, { 0, 1, 0 }, 45, CAMERA_PERSPECTIVE };
    BeginMode3D(sc);
    DrawCylinder((Vector3){ x, -0.5f, 0 }, 2.4f * scaleUp, 2.6f * scaleUp, 0.5f, 24, (Color){ 50, 55, 90, 255 });
    DrawCylinderWires((Vector3){ x, -0.5f, 0 }, 2.4f * scaleUp, 2.6f * scaleUp, 0.5f, 24, (Color){ 140, 160, 255, 255 });
    DrawMech((Vector3){ x, 0, 0 }, tm * 0.8f, def, 0, false, false);
    EndMode3D();
}

/* -------------------------------------------------------------------- telas */
static void ScreenTitle(int W, int H)
{
    DrawShowcase((int)(tm / 3) % NUM_MECHS, 0, 1.0f);
    TextC("METAL WARRIORS", W / 2, S(70), S(96), (Color){ 255, 200, 40, 255 });
    TextC("3D", W / 2, S(165), S(70), (Color){ 120, 200, 255, 255 });
    if (((int)(tm * 2)) % 2 == 0) TextC(touchMode ? "TOQUE PARA INICIAR" : "PRESSIONE ENTER / CLIQUE", W / 2, H - S(120), S(36), WHITE);
    TextC("PROTOTIPO FAN-MADE - RAYLIB", W / 2, H - S(50), S(20), LIGHTGRAY);
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE) || IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || GetTouchPointCount() > 0) { state = ST_MENU; }
}

static void ScreenMenu(int W, int H)
{
    DrawShowcase(((int)(tm / 3) + 2) % NUM_MECHS, 3.6f, 1.0f);
    TextC("METAL WARRIORS 3D", S(330), S(50), S(48), (Color){ 255, 200, 40, 255 });
#if defined(PLATFORM_WEB)
    const char *items[] = { "UM JOGADOR", "VERSUS (VS CPU)", "OPCOES" };
    int n = 3;
#else
    const char *items[] = { "UM JOGADOR", "VERSUS (VS CPU)", "OPCOES", "SAIR" };
    int n = 4;
#endif
    if (IsKeyPressed(KEY_DOWN)) menuSel = (menuSel + 1) % n;
    if (IsKeyPressed(KEY_UP)) menuSel = (menuSel + n - 1) % n;
    bool go = IsKeyPressed(KEY_ENTER);
    for (int i = 0; i < n; i++) {
        Rectangle r = { W * 0.06f, H * 0.32f + i * S(80), W * 0.36f, (float)S(62) };
        if (CheckCollisionPointRec(GetMousePosition(), r)) menuSel = i;
        if (Button(r, items[i], S(30), i == menuSel)) { menuSel = i; go = true; }
    }
    if (go) {
        if (menuSel == 0 || menuSel == 1) { mode = menuSel; state = ST_SELECT; }
        else if (menuSel == 2) { optSel = 0; state = ST_OPTIONS; }
        else quitGame = true;
    }
    if (IsKeyPressed(KEY_ESCAPE)) state = ST_TITLE;
}

static void ScreenSelect(int W, int H)
{
    const MechDef *d = &MECHS[mechSel];
    DrawShowcase(mechSel, 0, 1.3f);
    TextC("ESCOLHA SEU MECHA", W / 2, S(30), S(44), (Color){ 255, 200, 40, 255 });
    TextC(d->name, W / 2, S(95), S(56), WHITE);
    TextC(d->role, W / 2, S(155), S(26), (Color){ 160, 220, 255, 255 });

    if (IsKeyPressed(KEY_LEFT))  mechSel = (mechSel + NUM_MECHS - 1) % NUM_MECHS;
    if (IsKeyPressed(KEY_RIGHT)) mechSel = (mechSel + 1) % NUM_MECHS;
    if (Button((Rectangle){ W * 0.05f, H * 0.45f, (float)S(90), (float)S(90) }, "<", S(50), false)) mechSel = (mechSel + NUM_MECHS - 1) % NUM_MECHS;
    if (Button((Rectangle){ W * 0.95f - S(90), H * 0.45f, (float)S(90), (float)S(90) }, ">", S(50), false)) mechSel = (mechSel + 1) % NUM_MECHS;

    float bx = W * 0.70f, by = H * 0.30f, bw = W * 0.24f;
    const char *lbl[] = { "ARMADURA", "VELOCIDADE", "DANO", "CADENCIA" };
    float val[] = { d->hp / 170.0f, d->speed / 11.0f, d->damage / 28.0f, (1.0f / d->rate) / 8.4f };
    for (int i = 0; i < 4; i++) {
        DrawText(lbl[i], (int)bx, (int)(by + i * S(60)), S(20), WHITE);
        Bar(bx, by + i * S(60) + S(24), bw, (float)S(16), val[i], d->body);
    }
    DrawText(d->jet ? "JETPACK: SIM" : "JETPACK: NAO (salto alto)", (int)bx, (int)(by + 4 * S(60)), S(20), YELLOW);

    if (Button((Rectangle){ W / 2.0f - S(140), (float)(H - S(100)), (float)S(280), (float)S(64) }, "LUTAR!", S(34), false) || IsKeyPressed(KEY_ENTER)) StartGame();
    if (IsKeyPressed(KEY_ESCAPE)) state = ST_MENU;
    if (Button((Rectangle){ (float)S(20), (float)(H - S(80)), (float)S(140), (float)S(56) }, "VOLTAR", S(24), false)) state = ST_MENU;
}

static void ScreenOptions(int W, int H)
{
    TextC("OPCOES", W / 2, S(60), S(56), (Color){ 255, 200, 40, 255 });
    char b0[48], b1[48];
    snprintf(b0, sizeof b0, "MOSTRAR FPS: %s", showFps ? "SIM" : "NAO");
    snprintf(b1, sizeof b1, "SENSIBILIDADE: %.1f", sens);
    if (IsKeyPressed(KEY_DOWN)) optSel = (optSel + 1) % 3;
    if (IsKeyPressed(KEY_UP)) optSel = (optSel + 2) % 3;
    bool act = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_RIGHT);
    if (IsKeyPressed(KEY_LEFT) && optSel == 1) { sens -= 0.25f; if (sens < 0.5f) sens = 2.0f; }
    const char *t[] = { b0, b1, "VOLTAR" };
    for (int i = 0; i < 3; i++) {
        Rectangle r = { W / 2.0f - S(260), H * 0.32f + i * S(90), (float)S(520), (float)S(66) };
        if (CheckCollisionPointRec(GetMousePosition(), r)) optSel = i;
        if (Button(r, t[i], S(30), i == optSel)) { optSel = i; act = true; }
    }
    if (act) {
        if (optSel == 0) showFps = !showFps;
        else if (optSel == 1) { sens += 0.25f; if (sens > 2.01f) sens = 0.5f; }
        else state = ST_MENU;
    }
    if (IsKeyPressed(KEY_ESCAPE)) state = ST_MENU;
}

static void ScreenOver(int W, int H)
{
    DrawRectangle(0, 0, W, H, (Color){ 0, 0, 0, 150 });
    if (mode == 1) TextC(won ? "VITORIA!" : "DERROTA", W / 2, H / 3, S(90), won ? GREEN : RED);
    else TextC("FIM DE JOGO", W / 2, H / 3, S(90), RED);
    char b[64]; snprintf(b, sizeof b, "PONTOS: %d", score);
    TextC(b, W / 2, H / 3 + S(110), S(40), WHITE);
    if (Button((Rectangle){ W / 2.0f - S(180), H * 0.62f, (float)S(360), (float)S(64) }, "MENU PRINCIPAL", S(30), true) || IsKeyPressed(KEY_ENTER)) state = ST_MENU;
}

static void DrawHud(int W, int H)
{
    const MechDef *d = &MECHS[player.def];
    DrawRectangle(S(16), S(14), S(380), S(110), (Color){ 0, 0, 20, 160 });
    DrawText(d->name, S(28), S(20), S(26), WHITE);
    Bar((float)S(28), (float)S(54), (float)S(340), (float)S(20), player.hp / player.maxHp, (player.hp / player.maxHp > 0.3f) ? GREEN : RED);
    if (d->jet) Bar((float)S(28), (float)S(88), (float)S(340), (float)S(12), player.fuel / 100.0f, SKYBLUE);
    char b[64];
    if (mode == 0) snprintf(b, sizeof b, "ONDA %d   PONTOS %d", wave, score); else snprintf(b, sizeof b, "VERSUS");
    TextC(b, W / 2, S(16), S(28), WHITE);
    int lk = NearestEnemy();
    if (lk >= 0) {
        Vector2 sp = GetWorldToScreen(Chest(&enemies[lk]), cam);
        DrawRectangleLinesEx((Rectangle){ sp.x - S(30), sp.y - S(30), (float)S(60), (float)S(60) }, 2, RED);
        Mech *e = &enemies[lk];
        Bar(sp.x - S(30), sp.y - S(46), (float)S(60), (float)S(7), e->hp / e->maxHp, RED);
        TextC(MECHS[e->def].name, (int)sp.x, (int)sp.y + S(34), S(16), WHITE);
    }
    if (msgT > 0) TextC(msg, W / 2, H / 3, S(80), (Color){ 255, 220, 60, (unsigned char)(Clamp(msgT, 0, 1) * 255) });
    if (showFps) DrawFPS(W - S(100), S(10));
    if (touchMode) {
        DrawCircle(S(170), H - S(170), (float)S(90), (Color){ 255, 255, 255, 40 });
        DrawCircleLines(S(170), H - S(170), (float)S(90), (Color){ 255, 255, 255, 120 });
        DrawCircle(W - S(150), H - S(150), (float)S(80), (Color){ 255, 60, 60, 110 });
        TextC("FIRE", W - S(150), H - S(165), S(30), WHITE);
        DrawCircle(W - S(320), H - S(110), (float)S(62), (Color){ 60, 160, 255, 110 });
        TextC("JUMP", W - S(320), H - S(125), S(26), WHITE);
    } else {
        DrawText("WASD mover | Setas/BotaoDir camera | ESPACO pular/jet | J atirar | ESC menu", S(16), H - S(30), S(18), (Color){ 255, 255, 255, 170 });
    }
}

/* -------------------------------------------------------------- loop principal */
static void Frame(void)
{
    float dt = GetFrameTime();
    if (dt > 0.05f) dt = 0.05f;
    tm += dt;
    int W = GetScreenWidth(), H = GetScreenHeight();
    ui = H / 720.0f;
    if (state == ST_GAME) UpdateGame(dt);

    BeginDrawing();
    DrawRectangleGradientV(0, 0, W, H, (Color){ 14, 14, 44, 255 }, (Color){ 110, 70, 130, 255 });
    switch (state) {
        case ST_TITLE:   ScreenTitle(W, H);   break;
        case ST_MENU:    ScreenMenu(W, H);    break;
        case ST_SELECT:  ScreenSelect(W, H);  break;
        case ST_OPTIONS: ScreenOptions(W, H); break;
        case ST_GAME:
        case ST_OVER:
            BeginMode3D(cam);
            DrawArena();
            if (player.alive) DrawMech(player.pos, player.yaw, player.def, player.flash, player.moving, player.thrust);
            for (int i = 0; i < MAX_ENEMIES; i++)
                if (enemies[i].alive) DrawMech(enemies[i].pos, enemies[i].yaw, enemies[i].def, enemies[i].flash, true, !enemies[i].grounded);
            for (int i = 0; i < MAX_BULLETS; i++)
                if (bullets[i].active) DrawSphere(bullets[i].pos, 0.25f, bullets[i].friendly ? (Color){ 120, 255, 255, 255 } : (Color){ 255, 90, 60, 255 });
            for (int i = 0; i < MAX_PARTS; i++)
                if (parts[i].life > 0) DrawCube(parts[i].p, 0.25f, 0.25f, 0.25f, parts[i].c);
            EndMode3D();
            DrawHud(W, H);
            if (state == ST_OVER) ScreenOver(W, H);
            break;
    }
    EndDrawing();
}

int main(void)
{
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow(1280, 720, "Metal Warriors 3D");
    SetExitKey(KEY_NULL);
    cam = (Camera3D){ { 0, 8, 30 }, { 0, 2, 0 }, { 0, 1, 0 }, 60, CAMERA_PERSPECTIVE };
#if defined(PLATFORM_WEB)
    emscripten_set_main_loop(Frame, 0, 1);
#else
    SetTargetFPS(60);
    while (!WindowShouldClose() && !quitGame) Frame();
#endif
    CloseWindow();
    return 0;
}
