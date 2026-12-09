/*  METAL WARRIORS 3D - demo (fan project, arte e modelos originais)
 *  Raylib 5.x | Web / Android / Windows / Linux
 *
 *  Layout de controle estilo SNES (D-pad + Y B X A + L R + Start Select)
 *    Teclado : WASD/setas=D-pad  J=Y(tiro)  K/Espaco=B(pulo/jet)  U=X(tiro 2)  I/E=A(sair/entrar do mecha)
 *              Q/Shift=L(Z-target, segurar)  R/Tab=R(trocar alvo)  Enter=Start  Backspace/Esc=Select
 *              Mouse: botao esquerdo=Y, botao direito=L
 *    Gamepad : D-pad/analogico, face buttons na mesma posicao dos do SNES, LB/LT=L, RB/RT=R
 *    Toque   : controles na tela (D-pad, Y B X A, L R, Start Select)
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
#define MAX_BULLETS  96
#define MAX_PARTS    192
#define MAX_DUMMIES  5
#define FLOOR_HALF   98.0f
#define GRAVITY      32.0f

typedef enum { ST_TITLE, ST_MENU, ST_SELECT, ST_GAME, ST_OPTIONS, ST_CONTROLS } State;
enum { B_Y, B_B, B_X, B_A, B_L, B_R, B_START, B_SELECT, B_COUNT };

/* ------------------------------------------------------------------ dados */
typedef struct {
    const char *name, *role;
    Color body, accent;
    float hp, speed, jump, rate, damage, scale;
    bool jet;
    int kind;
} MechDef;

static const MechDef MECHS[NUM_MECHS] = {
    { "NITRO",      "LIGHT / JETPACK",    {60,120,230,255},  {200,210,235,255},  80, 11.0f, 13, 0.22f,  7, 0.90f, true,  0 },
    { "HAVOC",      "HEAVY / TANK",       {200,50,50,255},   {95,30,30,255},    170,  6.5f, 11, 0.45f, 16, 1.25f, false, 1 },
    { "PROMETHEUS", "BALANCED / JETPACK", {60,180,90,255},   {30,90,50,255},    120,  8.5f, 12, 0.30f, 10, 1.05f, true,  2 },
    { "BALLISTIC",  "HEAVY ARTILLERY",    {230,140,40,255},  {110,70,20,255},   130,  7.0f, 11, 0.75f, 28, 1.15f, false, 3 },
    { "DRACHE",     "AGILE / HIGH JUMP",  {150,70,200,255},  {70,30,100,255},   100, 10.0f, 18, 0.28f,  9, 1.00f, false, 4 },
    { "BLAZE",      "RAPID FIRE",         {235,210,50,255},  {120,100,20,255},   90,  9.5f, 12, 0.12f,  5, 0.95f, true,  5 },
};

typedef struct { Vector3 pos, vel; float yaw; bool grounded, moving; } Body;
typedef struct { Vector3 pos; float hp, respawn, flash; bool alive; } Dummy;
typedef struct { Vector3 pos, vel; float life, dmg, size; bool active; } Bullet;
typedef struct { Vector3 p, v; float life; Color c; } Part;

typedef struct { Vector2 move; bool down[B_COUNT], pressed[B_COUNT]; int navX, navY; bool anyPress; } Pad;
typedef struct { Vector2 dpad, btn[4]; float dpadR, btnR; Rectangle l, r, start, select; } TouchLayout;

/* ---------------------------------------------------------------- globais */
static State state = ST_TITLE;
static int menuSel = 0, optSel = 0, mechSel = 0, gameMode = 0;
static Pad pad;
static Body mech, pilot;
static bool inMech = true;
static int mechDef = 0;
static float fuel = 100, cdMain = 0, cdSec = 0, thrustT = 0;
static Dummy dummies[MAX_DUMMIES];
static Bullet bullets[MAX_BULLETS];
static Part parts[MAX_PARTS];
static bool zOn = false;
static int lockT = -1;
static float camYaw = PI, camPitch = 0.36f, camGoal = PI, lockAnim = 0;
static Vector3 camTgt;
static Camera3D cam;
static float tm = 0, ui = 1.0f;
static bool showFps = false, touchMode = false, quitGame = false;
static const char *shotName = NULL;

#define S(x) ((int)((x) * ui))

/* -------------------------------------------------------------- utilidades */
static float Rand01(void) { return GetRandomValue(0, 10000) / 10000.0f; }

static float LerpAngle(float a, float b, float t)
{
    float d = fmodf(b - a + PI, 2 * PI);
    if (d < 0) d += 2 * PI;
    d -= PI;
    return a + d * Clamp(t, 0, 1) ;
}
static float AngleDiff(float a, float b)
{
    float d = fmodf(b - a + PI, 2 * PI);
    if (d < 0) d += 2 * PI;
    return d - PI;
}

static Color Dim(Color c) { return (Color){ (unsigned char)(c.r * 0.45f), (unsigned char)(c.g * 0.45f), (unsigned char)(c.b * 0.5f), 255 }; }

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

/* ------------------------------------------------------------------ entrada */
static TouchLayout Layout(int W, int H)
{
    TouchLayout t;
    float m = 26 * ui;
    t.dpadR = 115 * ui;
    t.dpad = (Vector2){ m + t.dpadR * 1.15f, H - m - t.dpadR * 1.15f };
    t.btnR = 50 * ui;
    Vector2 c = { W - m - t.btnR * 3.2f, H - m - t.btnR * 3.2f };
    float o = t.btnR * 1.9f;
    t.btn[B_Y] = (Vector2){ c.x - o, c.y };
    t.btn[B_A] = (Vector2){ c.x + o, c.y };
    t.btn[B_X] = (Vector2){ c.x, c.y - o };
    t.btn[B_B] = (Vector2){ c.x, c.y + o };
    t.l = (Rectangle){ m, m, 170 * ui, 70 * ui };
    t.r = (Rectangle){ W - m - 170 * ui, m, 170 * ui, 70 * ui };
    t.start = (Rectangle){ W / 2.0f + 12 * ui, H - m - 48 * ui, 130 * ui, 48 * ui };
    t.select = (Rectangle){ W / 2.0f - 142 * ui, H - m - 48 * ui, 130 * ui, 48 * ui };
    return t;
}

static void ReadPad(float dt, int W, int H)
{
    (void)dt;
    static bool prev[B_COUNT];
    static int pqx = 0, pqy = 0;
    bool k[B_COUNT] = { 0 };
    Vector2 mv = { 0, 0 };

    if (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP))    mv.y += 1;
    if (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN))  mv.y -= 1;
    if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) mv.x += 1;
    if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT))  mv.x -= 1;
    k[B_Y] = IsKeyDown(KEY_J) || IsKeyDown(KEY_LEFT_CONTROL);
    k[B_B] = IsKeyDown(KEY_K) || IsKeyDown(KEY_SPACE);
    k[B_X] = IsKeyDown(KEY_U);
    k[B_A] = IsKeyDown(KEY_I) || IsKeyDown(KEY_E);
    k[B_L] = IsKeyDown(KEY_Q) || IsKeyDown(KEY_LEFT_SHIFT);
    k[B_R] = IsKeyDown(KEY_R) || IsKeyDown(KEY_TAB);
    k[B_START] = IsKeyDown(KEY_ENTER);
    k[B_SELECT] = IsKeyDown(KEY_BACKSPACE) || IsKeyDown(KEY_ESCAPE);

    int tc = GetTouchPointCount();
    if (tc > 0) touchMode = true;
    if (!touchMode) {
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT))  k[B_Y] = true;
        if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) k[B_L] = true;
    }

    if (IsGamepadAvailable(0)) {
        float lx = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X), ly = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_Y);
        if (fabsf(lx) > 0.2f) mv.x += lx;
        if (fabsf(ly) > 0.2f) mv.y -= ly;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_UP))    mv.y += 1;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_DOWN))  mv.y -= 1;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_LEFT))  mv.x -= 1;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_RIGHT)) mv.x += 1;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_LEFT))  k[B_Y] = true;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN))  k[B_B] = true;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_UP))    k[B_X] = true;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT)) k[B_A] = true;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_TRIGGER_1) || IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_TRIGGER_2))   k[B_L] = true;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_TRIGGER_1) || IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_TRIGGER_2)) k[B_R] = true;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_MIDDLE_RIGHT)) k[B_START] = true;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_MIDDLE_LEFT))  k[B_SELECT] = true;
    }

    if (tc > 0) {
        TouchLayout t = Layout(W, H);
        for (int i = 0; i < tc; i++) {
            Vector2 p = GetTouchPosition(i);
            if (CheckCollisionPointRec(p, t.l)) k[B_L] = true;
            else if (CheckCollisionPointRec(p, t.r)) k[B_R] = true;
            else if (CheckCollisionPointRec(p, t.start)) k[B_START] = true;
            else if (CheckCollisionPointRec(p, t.select)) k[B_SELECT] = true;
            else {
                bool hit = false;
                for (int b = 0; b < 4; b++)
                    if (Vector2Distance(p, t.btn[b]) < t.btnR * 1.3f) { k[b] = true; hit = true; }
                if (!hit && p.x < W * 0.5f) {
                    Vector2 d = Vector2Subtract(p, t.dpad);
                    float l = Vector2Length(d);
                    if (l < t.dpadR * 2.0f && l > 8 * ui) {
                        if (l > t.dpadR) d = Vector2Scale(d, t.dpadR / l);
                        mv.x += d.x / t.dpadR; mv.y -= d.y / t.dpadR;
                    }
                }
            }
        }
    }

    float ml = Vector2Length(mv);
    if (ml > 1) mv = Vector2Scale(mv, 1 / ml);
    pad.move = mv;
    pad.anyPress = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    for (int i = 0; i < B_COUNT; i++) {
        pad.down[i] = k[i];
        pad.pressed[i] = k[i] && !prev[i];
        if (pad.pressed[i]) pad.anyPress = true;
        prev[i] = k[i];
    }
    int qx = mv.x > 0.5f ? 1 : (mv.x < -0.5f ? -1 : 0), qy = mv.y > 0.5f ? 1 : (mv.y < -0.5f ? -1 : 0);
    pad.navX = qx != pqx ? qx : 0;
    pad.navY = qy != pqy ? -qy : 0;
    pqx = qx; pqy = qy;
}

/* --------------------------------------------------------------- desenho 3D */
static void Box(Vector3 c, float w, float h, float l, Color col)
{
    DrawCube(c, w, h, l, col);
    DrawCubeWires(c, w, h, l, (Color){ 0, 0, 0, 120 });
}

static void DrawMech(Vector3 p, float yaw, int def, float flash, bool moving, bool thrust, bool empty)
{
    const MechDef *d = &MECHS[def];
    Color c = flash > 0 ? WHITE : (empty ? Dim(d->body) : d->body);
    Color a = flash > 0 ? WHITE : (empty ? Dim(d->accent) : d->accent);
    float swing = moving ? sinf(tm * 11) * 28 : 0;

    rlPushMatrix();
    rlTranslatef(p.x, p.y, p.z);
    rlRotatef(yaw * RAD2DEG, 0, 1, 0);
    rlScalef(d->scale, d->scale, d->scale);
    for (int i = -1; i <= 1; i += 2) {
        rlPushMatrix();
        rlTranslatef(0.45f * i, 1.25f, 0);
        rlRotatef(swing * i, 1, 0, 0);
        Box((Vector3){ 0, -0.6f, 0 }, 0.5f, 1.2f, 0.6f, a);
        Box((Vector3){ 0, -1.1f, 0.15f }, 0.65f, 0.3f, 0.95f, c);
        rlPopMatrix();
    }
    Box((Vector3){ 0, 1.4f, 0 }, 1.3f, 0.4f, 0.9f, a);
    Box((Vector3){ 0, 2.3f, 0 }, 1.8f, 1.4f, 1.1f, c);
        Box((Vector3){ 0, 3.2f, 0.1f }, 0.8f, 0.55f, 0.7f, a);
    Box((Vector3){ 0, 3.2f, 0.46f }, 0.6f, 0.25f, 0.05f, empty ? (Color){ 60, 70, 80, 255 } : (Color){ 120, 230, 255, 255 });
    Box((Vector3){ -1.2f, 2.3f, 0.2f }, 0.5f, 1.1f, 0.6f, a);
    Box((Vector3){  1.2f, 2.3f, 0.2f }, 0.5f, 1.1f, 0.6f, a);
    Box((Vector3){  1.2f, 2.2f, 1.0f }, 0.3f, 0.3f, 1.5f, DARKGRAY);
    switch (d->kind) {
        case 0:
            Box((Vector3){ -0.4f, 2.4f, -0.85f }, 0.4f, 1.0f, 0.4f, a);
            Box((Vector3){  0.4f, 2.4f, -0.85f }, 0.4f, 1.0f, 0.4f, a);
            break;
        case 1:
            Box((Vector3){ -1.35f, 3.0f, 0 }, 0.9f, 0.7f, 1.1f, a);
            Box((Vector3){  1.35f, 3.0f, 0 }, 0.9f, 0.7f, 1.1f, a);
            break;
        case 2:
            Box((Vector3){ -1.2f, 3.0f, -0.2f }, 0.6f, 0.5f, 0.6f, a);
            Box((Vector3){  1.2f, 3.0f, -0.2f }, 0.6f, 0.5f, 0.6f, a);
            Box((Vector3){ 0.3f, 3.8f, 0 }, 0.08f, 0.8f, 0.08f, a);
            Box((Vector3){ -0.4f, 2.4f, -0.85f }, 0.5f, 0.9f, 0.4f, a);
            Box((Vector3){  0.4f, 2.4f, -0.85f }, 0.5f, 0.9f, 0.4f, a);
            break;
        case 3:
            Box((Vector3){ 1.3f, 3.2f, 0.6f }, 0.55f, 0.55f, 2.4f, a);
            break;
        case 4:
            Box((Vector3){ 0, 3.8f, -0.2f }, 0.15f, 0.7f, 0.9f, a);
            Box((Vector3){ 0, 1.9f, -1.3f }, 0.3f, 0.3f, 1.7f, c);
            break;
        case 5:
            Box((Vector3){ -1.2f, 2.2f, 1.0f }, 0.3f, 0.3f, 1.5f, DARKGRAY);
            Box((Vector3){ -0.5f, 2.9f, -0.8f }, 0.15f, 0.9f, 0.5f, a);
            Box((Vector3){  0.5f, 2.9f, -0.8f }, 0.15f, 0.9f, 0.5f, a);
            break;
    }
    if (thrust && d->jet) {
        float f = 0.5f + Rand01() * 0.6f;
        Box((Vector3){ -0.4f, 1.6f - f * 0.5f, -0.85f }, 0.3f, f, 0.3f, ORANGE);
        Box((Vector3){  0.4f, 1.6f - f * 0.5f, -0.85f }, 0.3f, f, 0.3f, ORANGE);
    }
    rlPopMatrix();
    DrawCircle3D((Vector3){ p.x, 0.03f, p.z }, 1.3f * d->scale, (Vector3){ 1, 0, 0 }, 90, (Color){ 0, 0, 0, 70 });
}

static void DrawPilot(Vector3 p, float yaw, bool moving)
{
    float sw = moving ? sinf(tm * 12) * 30 : 0;
    Color suit = { 235, 235, 245, 255 }, trim = { 50, 90, 200, 255 };
    rlPushMatrix();
    rlTranslatef(p.x, p.y, p.z);
    rlRotatef(yaw * RAD2DEG, 0, 1, 0);
    for (int i = -1; i <= 1; i += 2) {
        rlPushMatrix();
        rlTranslatef(0.15f * i, 0.8f, 0);
        rlRotatef(sw * i, 1, 0, 0);
        Box((Vector3){ 0, -0.4f, 0 }, 0.24f, 0.8f, 0.26f, trim);
        rlPopMatrix();
    }
    Box((Vector3){ 0, 1.2f, 0 }, 0.62f, 0.7f, 0.36f, suit);
        Box((Vector3){ -0.42f, 1.2f, 0 }, 0.2f, 0.6f, 0.22f, trim);
    Box((Vector3){  0.42f, 1.2f, 0.1f }, 0.2f, 0.5f, 0.22f, trim);
    Box((Vector3){ 0.42f, 1.15f, 0.42f }, 0.1f, 0.12f, 0.5f, DARKGRAY);
    DrawSphere((Vector3){ 0, 1.78f, 0 }, 0.24f, (Color){ 240, 205, 165, 255 });
    Box((Vector3){ 0, 1.92f, 0 }, 0.5f, 0.16f, 0.5f, (Color){ 220, 60, 60, 255 });
    rlPopMatrix();
    DrawCircle3D((Vector3){ p.x, 0.03f, p.z }, 0.55f, (Vector3){ 1, 0, 0 }, 90, (Color){ 0, 0, 0, 70 });
}

static void DrawDummy(const Dummy *d)
{
    if (!d->alive) return;
    Color body = d->flash > 0 ? WHITE : (Color){ 120, 125, 140, 255 };
    DrawCylinder(d->pos, 0.9f, 1.0f, 1.2f, 12, body);
    DrawCylinderWires(d->pos, 0.9f, 1.0f, 1.2f, 12, (Color){ 0, 0, 0, 120 });
    DrawSphere((Vector3){ d->pos.x, d->pos.y + 1.9f, d->pos.z }, 0.75f, d->flash > 0 ? WHITE : (Color){ 220, 70, 70, 255 });
    DrawCylinder((Vector3){ d->pos.x, d->pos.y + 1.2f, d->pos.z }, 0.35f, 0.35f, 0.3f, 8, DARKGRAY);
    DrawCircle3D((Vector3){ d->pos.x, 0.03f, d->pos.z }, 1.4f, (Vector3){ 1, 0, 0 }, 90, (Color){ 0, 0, 0, 60 });
}

static void DrawFloor(void)
{
    DrawPlane((Vector3){ 0, -0.02f, 0 }, (Vector2){ 1000, 1000 }, (Color){ 214, 218, 226, 255 });
    rlPushMatrix();
    DrawGrid(100, 2.0f);
    rlPopMatrix();
}

/* ------------------------------------------------------------------ logica */
static void Physics(Body *b, float dt)
{
    b->vel.y -= GRAVITY * dt;
    b->pos = Vector3Add(b->pos, Vector3Scale(b->vel, dt));
    b->grounded = false;
    if (b->pos.y <= 0 && b->vel.y <= 0) { b->pos.y = 0; b->vel.y = 0; b->grounded = true; }
    b->pos.x = Clamp(b->pos.x, -FLOOR_HALF, FLOOR_HALF);
    b->pos.z = Clamp(b->pos.z, -FLOOR_HALF, FLOOR_HALF);
}

static Vector3 DummyCenter(int i) { return (Vector3){ dummies[i].pos.x, dummies[i].pos.y + 1.5f, dummies[i].pos.z }; }

static int AcquireTarget(const Body *e)
{
    Vector3 f = { sinf(camYaw), 0, cosf(camYaw) };
    int best = -1; float bestA = 99;
    for (int i = 0; i < MAX_DUMMIES; i++) {
        if (!dummies[i].alive) continue;
        Vector3 t = Vector3Subtract(dummies[i].pos, e->pos); t.y = 0;
        float dist = Vector3Length(t);
        if (dist > 80 || dist < 0.1f) continue;
        float a = acosf(Clamp(Vector3DotProduct(f, Vector3Scale(t, 1 / dist)), -1, 1));
        if (a < bestA && a < 1.9f) { bestA = a; best = i; }
    }
    return best;
}

static int CycleTarget(const Body *e)
{
    for (int k = 1; k <= MAX_DUMMIES; k++) {
        int i = (lockT + k + MAX_DUMMIES) % MAX_DUMMIES;
        if (dummies[i].alive && Vector3Distance(dummies[i].pos, e->pos) < 80) return i;
    }
    return lockT;
}

static void Shoot(Vector3 from, Vector3 dir, float speed, float dmg, float size)
{
    for (int i = 0; i < MAX_BULLETS; i++)
        if (!bullets[i].active) {
            bullets[i] = (Bullet){ from, Vector3Scale(Vector3Normalize(dir), speed), 1.6f, dmg, size, true };
            break;
        }
}

static void StartGame(void)
{
    mechDef = mechSel;
    memset(bullets, 0, sizeof bullets);
    memset(parts, 0, sizeof parts);
    memset(&mech, 0, sizeof mech);
    memset(&pilot, 0, sizeof pilot);
    mech.pos = (Vector3){ 0, 0, 12 }; mech.yaw = PI;
    pilot.yaw = PI;
    inMech = true; zOn = false; lockT = -1; fuel = 100; cdMain = cdSec = 0;
    camYaw = camGoal = PI; camPitch = 0.36f; lockAnim = 0;
    camTgt = (Vector3){ 0, 2.4f, 12 };
    const Vector2 pos[MAX_DUMMIES] = { { 0, -16 }, { -16, -28 }, { 16, -28 }, { -30, -8 }, { 30, -8 } };
    for (int i = 0; i < MAX_DUMMIES; i++) dummies[i] = (Dummy){ { pos[i].x, 0, pos[i].y }, 40, 0, 0, true };
    state = ST_GAME;
}

static void HitDummy(int i, float dmg)
{
    Dummy *d = &dummies[i];
    d->hp -= dmg; d->flash = 0.1f;
    Burst(DummyCenter(i), 5, ORANGE, 8);
    if (d->hp <= 0) { d->alive = false; d->respawn = 3.0f; Burst(DummyCenter(i), 40, (Color){ 255, 170, 50, 255 }, 14); }
}

static void UpdateGame(float dt)
{
    if (pad.pressed[B_START] || pad.pressed[B_SELECT]) { state = ST_MENU; return; }
    Body *e = inMech ? &mech : &pilot;
    const MechDef *d = &MECHS[mechDef];
    float s = d->scale;
    float spd = inMech ? d->speed : 5.0f, jmp = inMech ? d->jump : 9.0f;

    /* Z-target (estilo Ocarina of Time): segurar L; no toque, L alterna */
    if (pad.pressed[B_L]) {
        zOn = touchMode ? !zOn : true;
        if (zOn) { lockT = AcquireTarget(e); camGoal = e->yaw; } else lockT = -1;
    }
    if (!touchMode && !pad.down[B_L] && zOn) { zOn = false; lockT = -1; }
    if (zOn && pad.pressed[B_R]) lockT = CycleTarget(e);
    if (zOn && lockT >= 0 && !dummies[lockT].alive) lockT = AcquireTarget(e);

    /* movimento relativo a camera */
    Vector3 cf = { sinf(camYaw), 0, cosf(camYaw) }, cr = { -cosf(camYaw), 0, sinf(camYaw) };
    Vector3 md = { cf.x * pad.move.y + cr.x * pad.move.x, 0, cf.z * pad.move.y + cr.z * pad.move.x };
    float ml = Vector3Length(md);
    e->moving = ml > 0.1f;
    e->vel.x = md.x * spd; e->vel.z = md.z * spd;

    if (zOn) {
        if (lockT >= 0) {
            Vector3 t = Vector3Subtract(dummies[lockT].pos, e->pos);
            float want = atan2f(t.x, t.z);
            camYaw = LerpAngle(camYaw, want, 7 * dt);
            e->yaw = LerpAngle(e->yaw, want, 15 * dt);
        } else {
            camYaw = LerpAngle(camYaw, camGoal, 10 * dt);
            e->yaw = LerpAngle(e->yaw, camYaw, 15 * dt);
        }
    } else if (e->moving) {
        e->yaw = LerpAngle(e->yaw, atan2f(md.x, md.z), 12 * dt);
        if (pad.move.y > -0.4f) camYaw = LerpAngle(camYaw, e->yaw, 1.3f * dt);
    }

    /* pulo / jetpack (B) */
    thrustT = 0;
    if (pad.pressed[B_B] && e->grounded) { e->vel.y = jmp; e->grounded = false; }
    else if (inMech && d->jet && pad.down[B_B] && !e->grounded && fuel > 0) {
        e->vel.y = fminf(e->vel.y + 55 * dt, 9.0f); fuel -= 45 * dt; thrustT = 1;
    }
    if (inMech && e->grounded) fuel = fminf(100, fuel + 45 * dt);

    /* tiro: Y principal, X secundario (so no mecha) */
    cdMain -= dt; cdSec -= dt;
    float f = e->yaw;
    Vector3 fw = { sinf(f), 0, cosf(f) };
    float mh = inMech ? 2.2f * s : 1.15f, mf = inMech ? 1.4f * s : 0.6f;
    Vector3 muz = { e->pos.x + fw.x * mf, e->pos.y + mh, e->pos.z + fw.z * mf };
    Vector3 dir = fw;
    if (zOn && lockT >= 0) dir = Vector3Subtract(DummyCenter(lockT), muz);
    if (pad.down[B_Y] && cdMain <= 0) {
        if (inMech) Shoot(muz, dir, 55, d->damage, 0.25f); else Shoot(muz, dir, 50, 3, 0.12f);
        cdMain = inMech ? d->rate : 0.3f;
    }
    if (inMech && pad.down[B_X] && cdSec <= 0) { Shoot(muz, dir, 38, d->damage * 3, 0.5f); cdSec = 1.1f; }

    /* A: sair do mecha / entrar no mecha */
    if (pad.pressed[B_A]) {
        if (inMech) {
            inMech = false;
            pilot.pos = (Vector3){ mech.pos.x, mech.pos.y + 2.6f * s, mech.pos.z };
            pilot.vel = (Vector3){ sinf(mech.yaw) * 3, 12, cosf(mech.yaw) * 3 };
            pilot.yaw = mech.yaw;
            mech.vel = (Vector3){ 0, mech.vel.y, 0 }; mech.moving = false;
            zOn = false; lockT = -1;
            Burst(Vector3Add(mech.pos, (Vector3){ 0, 3 * s, 0 }), 14, (Color){ 255, 240, 180, 255 }, 8);
        } else {
            float dx = pilot.pos.x - mech.pos.x, dz = pilot.pos.z - mech.pos.z;
            if (sqrtf(dx * dx + dz * dz) < 3.5f * s && fabsf(pilot.pos.y - mech.pos.y) < 4.5f) {
                inMech = true; zOn = false; lockT = -1; camGoal = mech.yaw;
            }
        }
    }

    Physics(&mech, dt);
    if (!inMech) { Physics(&pilot, dt); }
    if (!inMech) { mech.vel.x = mech.vel.z = 0; }

    for (int i = 0; i < MAX_DUMMIES; i++) {
        Dummy *dm = &dummies[i];
        if (dm->flash > 0) dm->flash -= dt;
        if (!dm->alive && (dm->respawn -= dt) <= 0) { dm->alive = true; dm->hp = 40; }
    }
    for (int i = 0; i < MAX_BULLETS; i++) {
        Bullet *b = &bullets[i];
        if (!b->active) continue;
        b->pos = Vector3Add(b->pos, Vector3Scale(b->vel, dt));
        if ((b->life -= dt) <= 0 || b->pos.y < 0 || fabsf(b->pos.x) > FLOOR_HALF + 20 || fabsf(b->pos.z) > FLOOR_HALF + 20) { b->active = false; continue; }
        for (int j = 0; j < MAX_DUMMIES; j++)
            if (dummies[j].alive && Vector3Distance(b->pos, DummyCenter(j)) < 1.3f + b->size) { HitDummy(j, b->dmg); b->active = false; break; }
    }
    for (int i = 0; i < MAX_PARTS; i++)
        if (parts[i].life > 0) {
            parts[i].life -= dt; parts[i].v.y -= 20 * dt;
            parts[i].p = Vector3Add(parts[i].p, Vector3Scale(parts[i].v, dt));
        }

    /* camera */
    lockAnim = Lerp(lockAnim, zOn ? 1.0f : 0.0f, Clamp(8 * dt, 0, 1));
    e = inMech ? &mech : &pilot;
    Vector3 want = { e->pos.x, e->pos.y + (inMech ? 2.6f * s : 1.4f), e->pos.z };
    camTgt = Vector3Lerp(camTgt, want, Clamp(12 * dt, 0, 1));
    camPitch = Lerp(camPitch, zOn ? 0.28f : 0.36f, Clamp(6 * dt, 0, 1));
    float dist = inMech ? 12.5f * s : 6.5f;
    Vector3 cfw = { sinf(camYaw) * cosf(camPitch), -sinf(camPitch), cosf(camYaw) * cosf(camPitch) };
    cam.position = Vector3Subtract(camTgt, Vector3Scale(cfw, dist));
    if (cam.position.y < 0.5f) cam.position.y = 0.5f;
    cam.target = camTgt; cam.up = (Vector3){ 0, 1, 0 }; cam.fovy = 60; cam.projection = CAMERA_PERSPECTIVE;
}

/* --------------------------------------------------------------- UI helpers */
static void TextC(const char *t, int cx, int y, int fs, Color c)
{
    int w = MeasureText(t, fs);
    DrawText(t, cx - w / 2 + S(3), y + S(3), fs, (Color){ 0, 0, 0, 170 });
    DrawText(t, cx - w / 2, y, fs, c);
}

static void Bar(float x, float y, float w, float h, float f, Color c)
{
    DrawRectangle((int)x - 2, (int)y - 2, (int)w + 4, (int)h + 4, BLACK);
    DrawRectangle((int)x, (int)y, (int)w, (int)h, (Color){ 40, 40, 50, 255 });
    DrawRectangle((int)x, (int)y, (int)(w * Clamp(f, 0, 1)), (int)h, c);
}

static bool MenuItem(Rectangle r, const char *t, int fs, bool sel)
{
    bool hover = CheckCollisionPointRec(GetMousePosition(), r);
    Color c = sel ? (Color){ 255, 220, 60, 255 } : (Color){ 205, 212, 235, 255 };
    int cx = (int)(r.x + r.width / 2), ty = (int)(r.y + r.height / 2 - fs / 2);
    TextC(t, cx, ty, fs, c);
    if (sel) {
        int w = MeasureText(t, fs), h = fs, off = (int)(sinf(tm * 8) * S(4));
        float xl = cx - w / 2.0f - h - S(14) + off, xr = cx + w / 2.0f + h + S(14) - off;
        DrawTriangle((Vector2){ xl, (float)ty }, (Vector2){ xl, (float)(ty + h) }, (Vector2){ xl + h * 0.8f, ty + h / 2.0f }, c);
        DrawTriangle((Vector2){ xr, (float)ty }, (Vector2){ xr - h * 0.8f, ty + h / 2.0f }, (Vector2){ xr, (float)(ty + h) }, c);
    }
    return hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}

static bool SmallButton(Rectangle r, const char *t, int fs)
{
    bool hover = CheckCollisionPointRec(GetMousePosition(), r);
    DrawRectangleRec(r, hover ? (Color){ 230, 170, 30, 255 } : (Color){ 25, 30, 70, 230 });
    DrawRectangleLinesEx(r, 3, hover ? WHITE : (Color){ 110, 130, 220, 255 });
    int w = MeasureText(t, fs);
    DrawText(t, (int)(r.x + r.width / 2 - w / 2), (int)(r.y + r.height / 2 - fs / 2), fs, hover ? BLACK : WHITE);
    return hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}

static void DrawLogo(const char *t, int cx, int y, int fs)
{
    int w = MeasureText(t, fs), x = cx - w / 2, o = S(4);
    DrawText(t, x + S(9), y + S(9), fs, (Color){ 150, 20, 30, 255 });
    for (int dx = -o; dx <= o; dx += o) for (int dy = -o; dy <= o; dy += o) DrawText(t, x + dx, y + dy, fs, BLACK);
    DrawText(t, x, y, fs, (Color){ 105, 120, 160, 255 });
    BeginScissorMode(0, y, GetScreenWidth(), (int)(fs * 0.46f));
    DrawText(t, x, y, fs, (Color){ 235, 242, 255, 255 });
    EndScissorMode();
}

static void DrawShowcase(int def, float yawSpeed)
{
    Camera3D sc = { { 0, 3.6f, 12.5f }, { 0, 2.1f, 0 }, { 0, 1, 0 }, 45, CAMERA_PERSPECTIVE };
    BeginMode3D(sc);
    DrawCylinder((Vector3){ 0, -0.5f, 0 }, 2.4f, 2.6f, 0.5f, 28, (Color){ 50, 55, 90, 255 });
    DrawCylinderWires((Vector3){ 0, -0.5f, 0 }, 2.4f, 2.6f, 0.5f, 28, (Color){ 140, 160, 255, 255 });
    DrawMech((Vector3){ 0, 0, 0 }, tm * yawSpeed, def, 0, false, false, false);
    EndMode3D();
}

static void DrawStars(int W, int H)
{
    for (int i = 0; i < 130; i++) {
        float fx = fmodf(i * 0.6180339f, 1.0f), fy = fmodf(i * 0.7548776f, 1.0f);
        float sp = 6 + (i % 5) * 9;
        float y = fmodf(fy * H + tm * sp * ui, (float)H);
        int a = 90 + (i % 4) * 40;
        DrawRectangle((int)(fx * W), (int)y, 1 + i % 3, 1 + i % 3, (Color){ 255, 255, 255, (unsigned char)a });
    }
}

/* -------------------------------------------------------------------- telas */
static void ScreenTitle(int W, int H)
{
    DrawStars(W, H);
    DrawLogo("METAL", W / 2, (int)(H * 0.12f), S(150));
    DrawLogo("WARRIORS", W / 2, (int)(H * 0.12f) + S(150), S(150));
    TextC("3D  DEMO", W / 2, (int)(H * 0.12f) + S(310), S(34), (Color){ 130, 200, 255, 255 });
    if (((int)(tm * 2)) % 2 == 0) TextC(touchMode ? "TAP TO START" : "PUSH START", W / 2, (int)(H * 0.80f), S(46), WHITE);
    if (pad.pressed[B_START] || pad.pressed[B_A] || pad.anyPress) state = ST_MENU;
#if !defined(PLATFORM_WEB) && !defined(PLATFORM_ANDROID)
    if (pad.pressed[B_SELECT]) quitGame = true;
#endif
}

static void ScreenMenu(int W, int H)
{
    DrawStars(W, H);
    DrawLogo("METAL WARRIORS", W / 2, (int)(H * 0.07f), S(74));
#if defined(PLATFORM_WEB)
    const char *items[] = { "ONE PLAYER", "TWO PLAYERS", "VERSUS", "OPTIONS" };
#else
    const char *items[] = { "ONE PLAYER", "TWO PLAYERS", "VERSUS", "OPTIONS" };
#endif
    int n = 4;
    menuSel = (menuSel + pad.navY + n) % n;
    bool go = pad.pressed[B_A] || pad.pressed[B_START];
    for (int i = 0; i < n; i++) {
        Rectangle r = { W * 0.25f, H * 0.34f + i * S(84), W * 0.5f, (float)S(70) };
        if (CheckCollisionPointRec(GetMousePosition(), r) && !touchMode) menuSel = i;
        if (MenuItem(r, items[i], S(46), i == menuSel)) { menuSel = i; go = true; }
    }
    if (go) {
        if (menuSel < 3) { gameMode = menuSel; state = ST_SELECT; }
        else { optSel = 0; state = ST_OPTIONS; }
    }
    if (pad.pressed[B_B] || pad.pressed[B_SELECT]) state = ST_TITLE;
}

static void ScreenSelect(int W, int H)
{
    const MechDef *d = &MECHS[mechSel];
    static const char *modes[] = { "ONE PLAYER", "TWO PLAYERS", "VERSUS" };
    DrawShowcase(mechSel, 0.8f);
    TextC(modes[gameMode], W / 2, S(18), S(28), (Color){ 130, 200, 255, 255 });
    TextC("SELECT YOUR MECH", W / 2, S(52), S(44), (Color){ 255, 200, 40, 255 });
    TextC(d->name, W / 2, S(110), S(54), WHITE);
    TextC(d->role, W / 2, S(170), S(24), (Color){ 160, 220, 255, 255 });

    mechSel = (mechSel + pad.navX + NUM_MECHS) % NUM_MECHS;
    float bs = (float)S(90);
    if (SmallButton((Rectangle){ W * 0.04f, H * 0.5f - bs / 2, bs, bs }, "<", S(54))) mechSel = (mechSel + NUM_MECHS - 1) % NUM_MECHS;
    if (SmallButton((Rectangle){ W * 0.96f - bs, H * 0.5f - bs / 2, bs, bs }, ">", S(54))) mechSel = (mechSel + 1) % NUM_MECHS;

    bool wide = W >= H * 1.5f;
    float bw = (float)S(260), bx = wide ? W * 0.68f : W / 2.0f - bw / 2, by = wide ? H * 0.34f : H * 0.62f, gap = (float)S(wide ? 58 : 40);
    const char *lbl[] = { "ARMOR", "SPEED", "POWER", "FIRE RATE" };
    float val[] = { d->hp / 170.0f, d->speed / 11.0f, d->damage / 28.0f, (1.0f / d->rate) / 8.4f };
    for (int i = 0; i < 4; i++) {
        DrawText(lbl[i], (int)bx, (int)(by + i * gap), S(18), WHITE);
        Bar(bx, by + i * gap + S(20), bw, (float)S(12), val[i], d->body);
    }
    DrawText(d->jet ? "JETPACK: YES" : "JETPACK: NO", (int)bx, (int)(by + 4 * gap), S(18), YELLOW);

    bool ok = pad.pressed[B_A] || pad.pressed[B_START];
    if (SmallButton((Rectangle){ W / 2.0f - S(130), (float)(H - S(84)), (float)S(260), (float)S(60) }, "START", S(32))) ok = true;
    if (ok) StartGame();
    if (pad.pressed[B_B] || pad.pressed[B_SELECT]) state = ST_MENU;
    if (SmallButton((Rectangle){ (float)S(16), (float)(H - S(76)), (float)S(120), (float)S(52) }, "BACK", S(22))) state = ST_MENU;
}

static void ScreenOptions(int W, int H)
{
    DrawStars(W, H);
    TextC("OPTIONS", W / 2, (int)(H * 0.08f), S(64), (Color){ 255, 200, 40, 255 });
    char b0[40]; snprintf(b0, sizeof b0, "SHOW FPS: %s", showFps ? "ON" : "OFF");
#if defined(PLATFORM_WEB) || defined(PLATFORM_ANDROID)
    const char *items[] = { b0, "CONTROLS", "BACK" }; int n = 3;
#else
    const char *items[] = { b0, "CONTROLS", "EXIT GAME", "BACK" }; int n = 4;
#endif
    optSel = (optSel + pad.navY + n) % n;
    bool go = pad.pressed[B_A] || pad.pressed[B_START];
    for (int i = 0; i < n; i++) {
        Rectangle r = { W * 0.25f, H * 0.30f + i * S(84), W * 0.5f, (float)S(70) };
        if (CheckCollisionPointRec(GetMousePosition(), r) && !touchMode) optSel = i;
        if (MenuItem(r, items[i], S(42), i == optSel)) { optSel = i; go = true; }
    }
    if (go) {
        if (optSel == 0) showFps = !showFps;
        else if (optSel == 1) state = ST_CONTROLS;
        else if (optSel == n - 1) state = ST_MENU;
        else quitGame = true;
    }
    if (pad.pressed[B_B] || pad.pressed[B_SELECT]) state = ST_MENU;
}

static void ScreenControls(int W, int H)
{
    DrawStars(W, H);
    TextC("CONTROLS", W / 2, (int)(H * 0.05f), S(56), (Color){ 255, 200, 40, 255 });
    const char *rows[][3] = {
        { "BUTTON",          "KEYBOARD / MOUSE", "GAMEPAD" },
        { "D-PAD",           "WASD / ARROWS",    "D-PAD / STICK" },
        { "Y  FIRE",         "J / LEFT CLICK",   "X (LEFT FACE)" },
        { "B  JUMP / JET",   "K / SPACE",        "A (BOTTOM FACE)" },
        { "X  SECONDARY",    "U",                "Y (TOP FACE)" },
        { "A  EJECT / ENTER","I / E",            "B (RIGHT FACE)" },
        { "L  Z-TARGET",     "Q / SHIFT / R-CLICK", "LB / LT (HOLD)" },
        { "R  NEXT TARGET",  "R / TAB",          "RB / RT" },
        { "START / SELECT",  "ENTER / ESC",      "START / BACK" },
    };
    float cx[3] = { W * 0.07f, W * 0.37f, W * 0.72f };
    for (int i = 0; i < 9; i++)
        for (int j = 0; j < 3; j++)
            DrawText(rows[i][j], (int)cx[j], (int)(H * 0.20f + i * S(52)), S(i == 0 ? 22 : 24), i == 0 ? (Color){ 255, 220, 60, 255 } : WHITE);
    if (SmallButton((Rectangle){ W / 2.0f - S(100), (float)(H - S(80)), (float)S(200), (float)S(56) }, "BACK", S(28)) || pad.pressed[B_B] || pad.pressed[B_A] || pad.pressed[B_START] || pad.pressed[B_SELECT]) state = ST_OPTIONS;
}

static void DrawTouchUI(int W, int H)
{
    TouchLayout t = Layout(W, H);
    Color fill = { 255, 255, 255, 38 }, line = { 255, 255, 255, 140 }, txt = { 255, 255, 255, 210 };
    DrawCircleV(t.dpad, t.dpadR, fill);
    DrawCircleLinesV(t.dpad, t.dpadR, line);
    DrawRectangle((int)(t.dpad.x - t.dpadR * 0.3f), (int)(t.dpad.y - t.dpadR * 0.9f), (int)(t.dpadR * 0.6f), (int)(t.dpadR * 1.8f), (Color){ 255, 255, 255, 30 });
    DrawRectangle((int)(t.dpad.x - t.dpadR * 0.9f), (int)(t.dpad.y - t.dpadR * 0.3f), (int)(t.dpadR * 1.8f), (int)(t.dpadR * 0.6f), (Color){ 255, 255, 255, 30 });
    DrawCircleV((Vector2){ t.dpad.x + pad.move.x * t.dpadR * 0.6f, t.dpad.y - pad.move.y * t.dpadR * 0.6f }, t.dpadR * 0.3f, (Color){ 255, 255, 255, 110 });
    const char *nm[4] = { "Y", "B", "X", "A" };
    Color bc[4] = { { 80, 200, 90, 120 }, { 255, 210, 60, 120 }, { 70, 130, 255, 120 }, { 255, 80, 80, 120 } };
    for (int b = 0; b < 4; b++) {
        DrawCircleV(t.btn[b], t.btnR, pad.down[b] ? (Color){ 255, 255, 255, 140 } : bc[b]);
        DrawCircleLinesV(t.btn[b], t.btnR, line);
        int w = MeasureText(nm[b], S(40));
        DrawText(nm[b], (int)(t.btn[b].x - w / 2), (int)(t.btn[b].y - S(20)), S(40), txt);
    }
    Rectangle rs[4] = { t.l, t.r, t.start, t.select };
    const char *rn[4] = { zOn ? "L  LOCK" : "L  Z", "R", "START", "SELECT" };
    for (int i = 0; i < 4; i++) {
        DrawRectangleRounded(rs[i], 0.4f, 8, (i == 0 && zOn) ? (Color){ 255, 220, 60, 120 } : fill);
        DrawRectangleRoundedLinesEx(rs[i], 0.4f, 8, 2, line);
        int fs = S(i < 2 ? 30 : 20), w = MeasureText(rn[i], fs);
        DrawText(rn[i], (int)(rs[i].x + rs[i].width / 2 - w / 2), (int)(rs[i].y + rs[i].height / 2 - fs / 2), fs, txt);
    }
}

static void DrawHud(int W, int H)
{
    const MechDef *d = &MECHS[mechDef];
    int bh = (int)(H * 0.09f * lockAnim);
    if (bh > 0) { DrawRectangle(0, 0, W, bh, BLACK); DrawRectangle(0, H - bh, W, bh, BLACK); }

    DrawRectangle(S(14), S(14) + bh, S(300), S(inMech && d->jet ? 84 : 58), (Color){ 0, 0, 20, 150 });
    DrawText(inMech ? d->name : "PILOT", S(26), S(20) + bh, S(26), WHITE);
    if (inMech && d->jet) Bar((float)S(26), (float)(S(60) + bh), (float)S(270), (float)S(12), fuel / 100.0f, SKYBLUE);
    if (!inMech) {
        float dx = pilot.pos.x - mech.pos.x, dz = pilot.pos.z - mech.pos.z;
        if (sqrtf(dx * dx + dz * dz) < 3.5f * MECHS[mechDef].scale)
            TextC(touchMode ? "TAP A: ENTER MECH" : "A: ENTER MECH", W / 2, (int)(H * 0.68f), S(34), (Color){ 255, 220, 60, 255 });
    }
    if (showFps) DrawFPS(W - S(100), S(10) + bh);
    if (touchMode) DrawTouchUI(W, H);
    else DrawText("WASD move | K jump/jet | J fire | U 2nd | I eject/enter | Q z-target | R next | Enter menu", S(14), H - S(26) - bh, S(16), (Color){ 40, 50, 80, 200 });
}

/* -------------------------------------------------------------- loop principal */
#ifdef MW_SELFTEST
static void SelfTest(int fr)
{
    if (fr == 4) state = ST_MENU;
    if (fr == 9) { state = ST_SELECT; mechSel = 2; gameMode = 0; }
    if (fr == 15) StartGame();
    if (fr == 3) shotName = "shot_title.png";
    if (fr == 8) shotName = "shot_menu.png";
    if (fr == 14) shotName = "shot_select.png";
    if (fr > 16 && fr < 60) pad.move = (Vector2){ 0, 1 };
    if (fr > 30 && fr < 50) pad.down[B_Y] = true;
    if (fr >= 70 && fr < 140) { pad.down[B_L] = true; if (fr == 70) pad.pressed[B_L] = true; }
    if (fr > 90 && fr < 130) pad.move = (Vector2){ 1, 0 };
    if (fr == 120) shotName = "shot_ztarget.png";
    if (fr == 150) pad.pressed[B_A] = true;
    if (fr == 190) shotName = "shot_pilot.png";
    if (fr == 210) quitGame = true;
}
#endif

static void Frame(void)
{
    float dt = GetFrameTime();
    if (dt > 0.05f) dt = 0.05f;
    tm += dt;
    int W = GetScreenWidth(), H = GetScreenHeight();
    ui = fminf(W / 1280.0f, H / 720.0f);
    if (ui < 0.4f) ui = 0.4f;
    ReadPad(dt, W, H);
#ifdef MW_SELFTEST
    { static int fr = 0; fr++; SelfTest(fr); }
#endif

    /* sempre em tela cheia */
    static float fsT = 0;
    fsT += dt;
#if defined(PLATFORM_WEB)
    if (!IsWindowFullscreen() && pad.anyPress && fsT > 0.8f) { ToggleFullscreen(); fsT = 0; }
#elif !defined(PLATFORM_ANDROID) && !defined(MW_SELFTEST)
    if (!IsWindowFullscreen() && fsT > 1.0f) { ToggleFullscreen(); fsT = 0; }
#endif

    static bool curHidden = false;
    bool wantHide = (state == ST_GAME) && !touchMode;
    if (wantHide && !curHidden) { HideCursor(); curHidden = true; }
    if (!wantHide && curHidden) { ShowCursor(); curHidden = false; }

    if (state == ST_GAME) UpdateGame(dt);

    BeginDrawing();
    ClearBackground(BLACK);   /* limpa cor e profundidade */
    if (state == ST_GAME) DrawRectangleGradientV(0, 0, W, H, (Color){ 176, 198, 232, 255 }, (Color){ 228, 232, 242, 255 });
    else DrawRectangleGradientV(0, 0, W, H, (Color){ 6, 6, 24, 255 }, (Color){ 40, 24, 70, 255 });
    switch (state) {
        case ST_TITLE:    ScreenTitle(W, H);    break;
        case ST_MENU:     ScreenMenu(W, H);     break;
        case ST_SELECT:   ScreenSelect(W, H);   break;
        case ST_OPTIONS:  ScreenOptions(W, H);  break;
        case ST_CONTROLS: ScreenControls(W, H); break;
        case ST_GAME: {
            BeginMode3D(cam);
            DrawFloor();
            for (int i = 0; i < MAX_DUMMIES; i++) DrawDummy(&dummies[i]);
            DrawMech(mech.pos, mech.yaw, mechDef, 0, mech.moving && inMech, thrustT > 0 && inMech, !inMech);
            if (!inMech) DrawPilot(pilot.pos, pilot.yaw, pilot.moving && pilot.grounded);
            for (int i = 0; i < MAX_BULLETS; i++)
                if (bullets[i].active) DrawSphere(bullets[i].pos, bullets[i].size, (Color){ 255, 120, 30, 255 });
            for (int i = 0; i < MAX_PARTS; i++)
                if (parts[i].life > 0) DrawCube(parts[i].p, 0.25f, 0.25f, 0.25f, parts[i].c);
            if (zOn && lockT >= 0 && dummies[lockT].alive) {
                Vector3 p = { dummies[lockT].pos.x, dummies[lockT].pos.y + 3.4f + sinf(tm * 6) * 0.15f, dummies[lockT].pos.z };
                DrawCylinder(p, 0.5f, 0.0f, 0.9f, 4, (Color){ 255, 210, 40, 255 });
                DrawCylinderWires(p, 0.5f, 0.0f, 0.9f, 4, BLACK);
            }
            EndMode3D();
            DrawHud(W, H);
        } break;
    }
    EndDrawing();
    if (shotName) { TakeScreenshot(shotName); shotName = NULL; }
}

int main(void)
{
#if defined(PLATFORM_WEB) || defined(PLATFORM_ANDROID)
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT);
    InitWindow(1280, 720, "Metal Warriors 3D");
    #if defined(PLATFORM_ANDROID)
    touchMode = true;
    #endif
#elif defined(MW_SELFTEST)
    SetConfigFlags(FLAG_VSYNC_HINT);
    InitWindow(1280, 720, "Metal Warriors 3D");
#else
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT | FLAG_FULLSCREEN_MODE);
    InitWindow(0, 0, "Metal Warriors 3D");
#endif
    SetExitKey(KEY_NULL);
    rlSetClipPlanes(0.3, 900.0);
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
