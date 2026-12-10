/*  METAL WARRIORS 3D - demo (fan project, arte e modelos originais)
 *  Raylib 5.x | Web / Android / Windows / Linux
 *
 *  Layout de controle estilo SNES
 *    D-pad: cima/baixo = mirar a arma, esquerda/direita = trocar municao secundaria
 *    Y=tiro  B=pulo (segurar = jetpack)  X=tiro secundario  A=sair/entrar no mecha  L/R=girar camera
 *    Movimento (3D): WASD / analogico esquerdo / joystick virtual
 *    Teclado: setas=D-pad  J=Y  K/Espaco=B  U=X  I/E=A  Q=L  R=R  Enter=Start  Backspace/Esc=Select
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
    float hp, speed, jump, rate, damage, height;   /* height em metros */
    bool jet;
    int kind;
} MechDef;

static const MechDef MECHS[NUM_MECHS] = {
    { "NITRO",      "LIGHT / JETPACK",    {60,120,230,255},  {200,210,235,255},  80, 11.0f, 13, 0.22f,  7, 5.0f, true,  0 },
    { "HAVOC",      "HEAVY / TANK",       {200,50,50,255},   {95,30,30,255},    170,  6.5f, 11, 0.45f, 16, 4.7f, false, 1 },
    { "PROMETHEUS", "BALANCED / JETPACK", {60,180,90,255},   {30,90,50,255},    120,  8.5f, 12, 0.30f, 10, 5.8f, true,  2 },
    { "BALLISTIC",  "HEAVY ARTILLERY",    {230,140,40,255},  {110,70,20,255},   130,  7.0f, 11, 0.75f, 28, 3.5f, false, 3 },
    { "DRACHE",     "AGILE / HIGH JUMP",  {150,70,200,255},  {70,30,100,255},   100, 10.0f, 18, 0.28f,  9, 3.5f, false, 4 },
    { "BLAZE",      "RAPID FIRE",         {235,210,50,255},  {120,100,20,255},   90,  9.5f, 12, 0.12f,  5, 3.5f, true,  5 },
};

#define MECH_BASE_H 3.5f   /* altura do modelo atual de bloco (m); escala = height / base */
#define MSC(d) ((d)->height / MECH_BASE_H)

typedef struct { Vector3 pos, vel; float yaw, aim; bool grounded, moving; } Body;
typedef struct { Vector3 pos; float hp, respawn, flash; bool alive; } Dummy;
typedef struct { Vector3 pos, vel; float life, dmg, size, grav, blast; bool active; } Bullet;
typedef struct { Vector3 pos; int type; float cool; } Station;
typedef struct { Vector3 p, v; float life; Color c; } Part;

typedef struct { Vector2 move; bool down[B_COUNT], pressed[B_COUNT]; bool dUp, dDown, dLeft, dRight, pLeft, pRight; float look; int navX, navY; bool anyPress; } Pad;
typedef struct { Vector2 stick, dp[4], btn[4]; float stickR, dr, btnR; Rectangle l, r, start, select; } TouchLayout;

/* ---------------------------------------------------------------- globais */
static State state = ST_TITLE;
static int menuSel = 0, optSel = 0, mechSel = 0, gameMode = 0;
static Pad pad;
static Body mech, pilot;
static bool inMech = true;
static int mechDef = 0;
static float fuel = 100, pilotFuel = 100, cdMain = 0, cdSec = 0, thrustT = 0, msgT = 0;
static char msg[48] = "";
static int ammo[4], ammoSel = 0;
static Station stations[4];
static Vector3 aimFrom, aimTo;
static Dummy dummies[MAX_DUMMIES];
static Bullet bullets[MAX_BULLETS];
static Part parts[MAX_PARTS];
static float camYaw = PI, camPitch = 0.36f, dbgDist = 0;
static Vector3 camTgt;
static Camera3D cam;
static float tm = 0, ui = 1.0f;
static bool showFps = false, touchMode = false, quitGame = false;
static const char *shotName = NULL;

#define S(x) ((int)((x) * ui))
#define PILOT_SCALE 0.96f   /* so o piloto "de bloco" reserva (altura ~2.0 -> 1.92 m) */
#define NUM_AMMO 4
static const char *AMMO_NAME[NUM_AMMO] = { "MISSILE", "GRENADE", "SPREAD", "LASER" };
static const int AMMO_MAX[NUM_AMMO] = { 20, 10, 15, 8 };
static const Color AMMO_COL[NUM_AMMO] = { {220,70,70,255}, {240,160,40,255}, {70,200,90,255}, {80,160,255,255} };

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
    t.stickR = 100 * ui;
    t.stick = (Vector2){ m + t.stickR * 1.25f, H - m - t.stickR * 1.25f };
    t.dr = 40 * ui;
    float arm = 64 * ui;
    Vector2 dc = { t.stick.x, t.stick.y - t.stickR * 1.25f - arm - t.dr - 14 * ui };
    t.dp[0] = (Vector2){ dc.x, dc.y - arm };
    t.dp[1] = (Vector2){ dc.x, dc.y + arm };
    t.dp[2] = (Vector2){ dc.x - arm, dc.y };
    t.dp[3] = (Vector2){ dc.x + arm, dc.y };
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
    static bool prev[B_COUNT], pL = false, pR = false;
    static int pqx = 0, pqy = 0;
    bool k[B_COUNT] = { 0 };
    bool du = false, dd = false, dl = false, dr = false;
    Vector2 mv = { 0, 0 };
    float look = 0;

    /* movimento (3D): WASD | D-pad: setas */
    if (IsKeyDown(KEY_W)) mv.y += 1;
    if (IsKeyDown(KEY_S)) mv.y -= 1;
    if (IsKeyDown(KEY_D)) mv.x += 1;
    if (IsKeyDown(KEY_A)) mv.x -= 1;
    du = IsKeyDown(KEY_UP); dd = IsKeyDown(KEY_DOWN); dl = IsKeyDown(KEY_LEFT); dr = IsKeyDown(KEY_RIGHT);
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
        if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) k[B_X] = true;
    }

    if (IsGamepadAvailable(0)) {
        float lx = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X), ly = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_Y);
        float rx = GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_X);
        if (fabsf(lx) > 0.2f) mv.x += lx;
        if (fabsf(ly) > 0.2f) mv.y -= ly;
        if (fabsf(rx) > 0.2f) look = rx;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_UP))    du = true;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_DOWN))  dd = true;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_LEFT))  dl = true;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_RIGHT)) dr = true;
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
                for (int q = 0; q < 4; q++)
                    if (Vector2Distance(p, t.dp[q]) < t.dr * 1.35f) {
                        if (q == 0) du = true; else if (q == 1) dd = true; else if (q == 2) dl = true; else dr = true;
                        hit = true;
                    }
                if (!hit && p.x < W * 0.45f) {
                    Vector2 d = Vector2Subtract(p, t.stick);
                    float l = Vector2Length(d);
                    if (l < t.stickR * 2.0f && l > 8 * ui) {
                        if (l > t.stickR) d = Vector2Scale(d, t.stickR / l);
                        mv.x += d.x / t.stickR; mv.y -= d.y / t.stickR;
                    }
                }
            }
        }
    }

    float ml = Vector2Length(mv);
    if (ml > 1) mv = Vector2Scale(mv, 1 / ml);
    pad.move = mv; pad.look = look;
    pad.dUp = du; pad.dDown = dd; pad.dLeft = dl; pad.dRight = dr;
    pad.pLeft = dl && !pL; pad.pRight = dr && !pR;
    pL = dl; pR = dr;
    pad.anyPress = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    for (int i = 0; i < B_COUNT; i++) {
        pad.down[i] = k[i];
        pad.pressed[i] = k[i] && !prev[i];
        if (pad.pressed[i]) pad.anyPress = true;
        prev[i] = k[i];
    }
    /* navegacao de menu: D-pad ou movimento */
    int qx = dr ? 1 : (dl ? -1 : (mv.x > 0.5f ? 1 : (mv.x < -0.5f ? -1 : 0)));
    int qy = du ? 1 : (dd ? -1 : (mv.y > 0.5f ? 1 : (mv.y < -0.5f ? -1 : 0)));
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

static void DrawMech(Vector3 p, float yaw, int def, float flash, bool moving, bool thrust, bool empty, float aim)
{
    const MechDef *d = &MECHS[def];
    Color c = flash > 0 ? WHITE : (empty ? Dim(d->body) : d->body);
    Color a = flash > 0 ? WHITE : (empty ? Dim(d->accent) : d->accent);
    float swing = moving ? sinf(tm * 11) * 28 : 0;

    rlPushMatrix();
    rlTranslatef(p.x, p.y, p.z);
    rlRotatef(yaw * RAD2DEG, 0, 1, 0);
    float ms = MSC(d);
    rlScalef(ms, ms, ms);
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
    rlPushMatrix();                                   /* braco da arma: sobe/desce com o D-pad */
    rlTranslatef(1.2f, 2.8f, 0.2f);
    rlRotatef(-aim * RAD2DEG, 1, 0, 0);
    Box((Vector3){ 0, -0.5f, 0 }, 0.5f, 1.1f, 0.6f, a);
    Box((Vector3){ 0, -0.6f, 0.8f }, 0.3f, 0.3f, 1.5f, DARKGRAY);
    rlPopMatrix();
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
    DrawCircle3D((Vector3){ p.x, 0.03f, p.z }, 1.3f * MSC(d), (Vector3){ 1, 0, 0 }, 90, (Color){ 0, 0, 0, 70 });
}

static void DrawPilot(Vector3 p, float yaw, bool moving, float aim, bool thrust)
{
    float sw = moving ? sinf(tm * 12) * 30 : 0;
    Color suit = { 235, 235, 245, 255 }, trim = { 50, 90, 200, 255 };
    rlPushMatrix();
    rlTranslatef(p.x, p.y, p.z);
    rlRotatef(yaw * RAD2DEG, 0, 1, 0);
    rlScalef(PILOT_SCALE, PILOT_SCALE, PILOT_SCALE);
    for (int i = -1; i <= 1; i += 2) {
        rlPushMatrix();
        rlTranslatef(0.15f * i, 0.8f, 0);
        rlRotatef(sw * i, 1, 0, 0);
        Box((Vector3){ 0, -0.4f, 0 }, 0.24f, 0.8f, 0.26f, trim);
        rlPopMatrix();
    }
    Box((Vector3){ 0, 1.2f, 0 }, 0.62f, 0.7f, 0.36f, suit);
    Box((Vector3){ -0.42f, 1.2f, 0 }, 0.2f, 0.6f, 0.22f, trim);
    rlPushMatrix();
    rlTranslatef(0.42f, 1.45f, 0.1f);
    rlRotatef(-aim * RAD2DEG, 1, 0, 0);
    Box((Vector3){ 0, -0.25f, 0 }, 0.2f, 0.5f, 0.22f, trim);
    Box((Vector3){ 0, -0.3f, 0.35f }, 0.1f, 0.12f, 0.5f, DARKGRAY);
    rlPopMatrix();
    /* jetpack */
    Box((Vector3){ 0, 1.25f, -0.32f }, 0.5f, 0.7f, 0.24f, (Color){ 90, 95, 110, 255 });
    Box((Vector3){ -0.15f, 0.82f, -0.32f }, 0.14f, 0.14f, 0.14f, DARKGRAY);
    Box((Vector3){  0.15f, 0.82f, -0.32f }, 0.14f, 0.14f, 0.14f, DARKGRAY);
    if (thrust) {
        float f = 0.5f + Rand01() * 0.6f;
        Box((Vector3){ -0.15f, 0.75f - f * 0.5f, -0.32f }, 0.12f, f, 0.12f, ORANGE);
        Box((Vector3){  0.15f, 0.75f - f * 0.5f, -0.32f }, 0.12f, f, 0.12f, ORANGE);
    }
    DrawSphere((Vector3){ 0, 1.78f, 0 }, 0.24f, (Color){ 240, 205, 165, 255 });
    Box((Vector3){ 0, 1.92f, 0 }, 0.5f, 0.16f, 0.5f, (Color){ 220, 60, 60, 255 });
    rlPopMatrix();
    DrawCircle3D((Vector3){ p.x, 0.03f, p.z }, 0.5f * PILOT_SCALE * 2, (Vector3){ 1, 0, 0 }, 90, (Color){ 0, 0, 0, 70 });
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

/* ------------------------------------------------------------------ piloto (modelo) */
#define PILOT_HEIGHT  1.92f
#define PILOT_MODEL_H 1.9985f
#define PILOT_MS      (PILOT_HEIGHT / PILOT_MODEL_H)
enum { J_HL, J_HR, J_KL, J_KR, J_SL, J_SR, J_EL, J_ER, J_COUNT };
typedef struct { float j[J_COUNT], ph, spdN, aimBlend, air, lean, bob, head; } PilotAnim;
static PilotAnim pa;
static Mesh pilotMesh[4];
static int pilotMeshCount = 0;
static Material pilotMat;
static Shader pilotShader;
static Texture2D pilotTex;
static int locLegs = -1, locArms = -1, locHead = -1;
static bool pilotLoaded = false;

#if defined(PLATFORM_WEB) || defined(PLATFORM_ANDROID) || defined(PLATFORM_DRM)
  #define GLSL_V "#version 100\nprecision mediump float;\nattribute vec3 vertexPosition;\nattribute vec2 vertexTexCoord;\nattribute vec3 vertexNormal;\nattribute vec4 vertexColor;\nvarying vec2 fragTexCoord;\nvarying vec3 fragNormal;\n"
  #define GLSL_F "#version 100\nprecision mediump float;\nvarying vec2 fragTexCoord;\nvarying vec3 fragNormal;\n#define TEX2D texture2D\n#define FRAG_OUT gl_FragColor\n"
#else
  #define GLSL_V "#version 330\nin vec3 vertexPosition;\nin vec2 vertexTexCoord;\nin vec3 vertexNormal;\nin vec4 vertexColor;\nout vec2 fragTexCoord;\nout vec3 fragNormal;\n"
  #define GLSL_F "#version 330\nin vec2 fragTexCoord;\nin vec3 fragNormal;\nout vec4 finalColor;\n#define TEX2D texture\n#define FRAG_OUT finalColor\n"
#endif

/* Skinning procedural na GPU: os pesos (pernas/bracos) vem em vertexColor; os angulos chegam por uniform. */
static const char *PILOT_VS = GLSL_V
    "uniform mat4 mvp;\n"
    "uniform mat4 matNormal;\n"
    "uniform vec4 uLegs;\n"   /* quadril L, quadril R, joelho L, joelho R (rad; quadril positivo = para frente) */
    "uniform vec4 uArms;\n"   /* ombro L, ombro R, cotovelo L, cotovelo R */
    "uniform vec2 uHead;\n"   /* giro da cabeca */
    "vec3 rotX(vec3 p, vec3 c, float a){ vec3 d=p-c; float cs=cos(a), sn=sin(a); return c+vec3(d.x, d.y*cs-d.z*sn, d.y*sn+d.z*cs); }\n"
    "vec3 rotY(vec3 p, vec3 c, float a){ vec3 d=p-c; float cs=cos(a), sn=sin(a); return c+vec3(d.x*cs+d.z*sn, d.y, -d.x*sn+d.z*cs); }\n"
    "vec3 leg(vec3 p, vec3 hip, vec3 knee, float h, float k){ float kw=1.0-smoothstep(0.58,0.66,p.y); return rotX(rotX(p,knee,k*kw),hip,-h); }\n"
    "vec3 arm(vec3 p, vec3 sh, vec3 el, float s, float e){ float ew=1.0-smoothstep(1.20,1.34,p.y); return rotX(rotX(p,el,-e*ew),sh,-s); }\n"
    "void main(){\n"
    "  vec3 p=vertexPosition; vec3 d=vec3(0.0);\n"
    "  d += vertexColor.r*(leg(p,vec3( 0.12,0.95,0.0),vec3( 0.13,0.62,0.04),uLegs.x,uLegs.z)-p);\n"
    "  d += vertexColor.g*(leg(p,vec3(-0.12,0.95,0.0),vec3(-0.13,0.62,0.04),uLegs.y,uLegs.w)-p);\n"
    "  d += vertexColor.b*(arm(p,vec3( 0.30,1.55,0.0),vec3( 0.34,1.27,0.0),uArms.x,uArms.z)-p);\n"
    "  d += vertexColor.a*(arm(p,vec3(-0.30,1.55,0.0),vec3(-0.34,1.27,0.0),uArms.y,uArms.w)-p);\n"
    "  p += d;\n"
    "  float hw=smoothstep(1.70,1.76,vertexPosition.y);\n"
    "  p = mix(p, rotY(p,vec3(0.0,1.72,0.0),uHead.x), hw);\n"
    "  fragTexCoord=vertexTexCoord;\n"
    "  fragNormal=normalize(vec3(matNormal*vec4(vertexNormal,1.0)));\n"
    "  gl_Position=mvp*vec4(p,1.0);\n"
    "}\n";
static const char *PILOT_FS = GLSL_F
    "uniform sampler2D texture0;\n"
    "uniform vec4 colDiffuse;\n"
    "void main(){\n"
    "  vec3 n=normalize(fragNormal);\n"
    "  float l=max(dot(n,normalize(vec3(0.4,0.8,0.5))),0.0);\n"
    "  vec4 t=TEX2D(texture0,fragTexCoord)*colDiffuse;\n"
    "  FRAG_OUT=vec4(t.rgb*(0.6+0.7*l)*1.35,1.0);\n"
    "}\n";

static const char *AssetPath(const char *n)
{
#if defined(PLATFORM_ANDROID)
    return n;                                   /* assets do APK */
#elif defined(PLATFORM_WEB)
    return TextFormat("assets/%s", n);          /* --preload-file */
#else
    return TextFormat("%sassets/%s", GetApplicationDirectory(), n);
#endif
}

static bool LoadPilotAssets(void)
{
    int sz = 0;
    unsigned char *d = LoadFileData(AssetPath("pilot.mwm"), &sz);
    if (!d) return false;
    bool ok = sz > 8 && memcmp(d, "MWM2", 4) == 0;
    unsigned int nch = 0; size_t off = 8;
    if (ok) { memcpy(&nch, d + 4, 4); if (nch < 1 || nch > 4) ok = false; }
    for (unsigned int c = 0; ok && c < nch; c++) {
        unsigned int vc, ic;
        if (off + 8 > (size_t)sz) { ok = false; break; }
        memcpy(&vc, d + off, 4); memcpy(&ic, d + off + 4, 4); off += 8;
        size_t need = (size_t)vc * 36 + (size_t)ic * 2;
        if (vc == 0 || vc > 65535 || off + need > (size_t)sz) { ok = false; break; }
        Mesh m = { 0 };
        m.vertexCount = (int)vc; m.triangleCount = (int)(ic / 3);
        m.vertices = MemAlloc(vc * 12); m.normals = MemAlloc(vc * 12); m.texcoords = MemAlloc(vc * 8);
        m.colors = MemAlloc(vc * 4); m.indices = MemAlloc(ic * 2);
        memcpy(m.vertices, d + off, vc * 12); off += vc * 12;
        memcpy(m.normals, d + off, vc * 12); off += vc * 12;
        memcpy(m.texcoords, d + off, vc * 8); off += vc * 8;
        memcpy(m.colors, d + off, vc * 4); off += vc * 4;
        memcpy(m.indices, d + off, ic * 2); off += ic * 2;
        UploadMesh(&m, false);
        pilotMesh[pilotMeshCount++] = m;
    }
    UnloadFileData(d);
    if (!ok) return false;
    pilotShader = LoadShaderFromMemory(PILOT_VS, PILOT_FS);
    if (pilotShader.id == rlGetShaderIdDefault()) return false;
    locLegs = GetShaderLocation(pilotShader, "uLegs");
    locArms = GetShaderLocation(pilotShader, "uArms");
    locHead = GetShaderLocation(pilotShader, "uHead");
    pilotTex = LoadTexture(AssetPath("pilot_albedo.jpg"));
    if (pilotTex.id == 0) return false;
    GenTextureMipmaps(&pilotTex);
    SetTextureFilter(pilotTex, TEXTURE_FILTER_TRILINEAR);
    pilotMat = LoadMaterialDefault();
    pilotMat.shader = pilotShader;
    SetMaterialTexture(&pilotMat, MATERIAL_MAP_DIFFUSE, pilotTex);
    return true;
}

/* animacao procedural: ciclo de corrida, ar/jetpack, mira, respiracao */
static void UpdatePilotAnim(float dt, const Body *b, bool thrust, bool aiming)
{
    float hs = sqrtf(b->vel.x * b->vel.x + b->vel.z * b->vel.z);
    float k = Clamp(10 * dt, 0, 1);
    pa.spdN = Lerp(pa.spdN, Clamp(hs / 4.5f, 0, 1), k);
    pa.air = Lerp(pa.air, b->grounded ? 0.0f : 1.0f, k);
    pa.aimBlend = Lerp(pa.aimBlend, aiming ? 1.0f : 0.0f, k);
    pa.ph += dt * 11.0f * pa.spdN;
    float A = 0.85f * pa.spdN, sn = sinf(pa.ph), cs = cosf(pa.ph), br = 0.04f * sinf(tm * 1.8f);
    float g[J_COUNT], a[J_COUNT];
    g[J_HL] = A * sn;  g[J_HR] = -A * sn;
    g[J_KL] = pa.spdN * (0.2f + fmaxf(0, cs));  g[J_KR] = pa.spdN * (0.2f + fmaxf(0, -cs));
    g[J_SL] = -0.8f * A * sn + br;  g[J_SR] = 0.8f * A * sn - br;
    g[J_EL] = g[J_ER] = 0.25f + 0.8f * pa.spdN;
    if (thrust) { a[J_HL] = a[J_HR] = -0.1f; a[J_KL] = a[J_KR] = 0.4f; }
    else { a[J_HL] = 0.55f; a[J_HR] = -0.25f; a[J_KL] = 0.9f; a[J_KR] = 0.5f; }
    a[J_SL] = a[J_SR] = 0.35f; a[J_EL] = a[J_ER] = 0.5f;
    for (int i = 0; i < J_COUNT; i++) g[i] = Lerp(g[i], a[i], pa.air);
    g[J_SR] = Lerp(g[J_SR], 1.45f + b->aim, pa.aimBlend);        /* braco da arma */
    g[J_ER] = Lerp(g[J_ER], 0.12f, pa.aimBlend);
    g[J_SL] = Lerp(g[J_SL], 1.30f + b->aim * 0.8f, pa.aimBlend); /* mao de apoio */
    g[J_EL] = Lerp(g[J_EL], 0.6f, pa.aimBlend);
    float kk = Clamp(16 * dt, 0, 1);
    for (int i = 0; i < J_COUNT; i++) pa.j[i] = Lerp(pa.j[i], g[i], kk);
    pa.lean = Lerp(pa.lean, 0.16f * pa.spdN + (thrust ? 0.18f : 0.0f), Clamp(8 * dt, 0, 1));
    pa.bob = 0.035f * pa.spdN * fabsf(sn) * (1 - pa.air);
    pa.head = 0.25f * sinf(tm * 0.7f) * (1 - pa.spdN);
}

static Vector3 RotXc(Vector3 p, Vector3 c, float a)
{
    float cs = cosf(a), sn = sinf(a), dy = p.y - c.y, dz = p.z - c.z;
    return (Vector3){ p.x, c.y + dy * cs - dz * sn, c.z + dy * sn + dz * cs };
}

static Vector3 PilotToWorld(Vector3 q, Vector3 pos, float yaw)
{
    q = (Vector3){ q.x, q.y * cosf(pa.lean) - q.z * sinf(pa.lean), q.y * sinf(pa.lean) + q.z * cosf(pa.lean) };
    q = Vector3Scale(q, PILOT_MS);
    float c = cosf(yaw), s = sinf(yaw);
    return (Vector3){ pos.x + q.x * c + q.z * s, pos.y + pa.bob + q.y, pos.z - q.x * s + q.z * c };
}

static Vector3 PilotHand(Vector3 pos, float yaw)   /* mao da arma (lado direito do piloto) */
{
    Vector3 h = { -0.36f, 0.93f, 0.10f };
    h = RotXc(h, (Vector3){ -0.34f, 1.27f, 0 }, -pa.j[J_ER]);
    h = RotXc(h, (Vector3){ -0.30f, 1.55f, 0 }, -pa.j[J_SR]);
    return PilotToWorld(h, pos, yaw);
}

static void DrawPilotModel(Vector3 p, float yaw, bool thrust, float aim)
{
    Matrix m = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(PILOT_MS, PILOT_MS, PILOT_MS), MatrixRotateX(pa.lean)), MatrixRotateY(yaw)),
                              MatrixTranslate(p.x, p.y + pa.bob, p.z));
    float legs[4] = { pa.j[J_HL], pa.j[J_HR], pa.j[J_KL], pa.j[J_KR] };
    float arms[4] = { pa.j[J_SL], pa.j[J_SR], pa.j[J_EL], pa.j[J_ER] };
    float head[2] = { pa.head, 0 };
    SetShaderValue(pilotShader, locLegs, legs, SHADER_UNIFORM_VEC4);
    SetShaderValue(pilotShader, locArms, arms, SHADER_UNIFORM_VEC4);
    SetShaderValue(pilotShader, locHead, head, SHADER_UNIFORM_VEC2);
    for (int i = 0; i < pilotMeshCount; i++) DrawMesh(pilotMesh[i], pilotMat, m);
    if (thrust) {                                   /* chama do jetpack */
        float16 mf = MatrixToFloatV(m);
        rlPushMatrix();
        rlMultMatrixf(mf.v);
        float f = 0.35f + Rand01() * 0.3f;
        for (int sd = -1; sd <= 1; sd += 2) {
            DrawCylinder((Vector3){ 0.11f * sd, 1.38f - f, -0.24f }, 0.06f, 0.0f, f, 6, ORANGE);
            DrawCylinder((Vector3){ 0.11f * sd, 1.38f - f * 0.6f, -0.24f }, 0.035f, 0.0f, f * 0.6f, 6, YELLOW);
        }
        rlPopMatrix();
    }
    Vector3 h = PilotHand(p, yaw);                  /* pistola na mao, acompanha a mira */
    rlPushMatrix();
    rlTranslatef(h.x, h.y, h.z);
    rlRotatef(yaw * RAD2DEG, 0, 1, 0);
    rlRotatef(-Lerp(-1.2f, aim, pa.aimBlend) * RAD2DEG, 1, 0, 0);
    Box((Vector3){ 0, 0, 0.18f }, 0.07f, 0.11f, 0.42f, (Color){ 40, 40, 46, 255 });
    Box((Vector3){ 0, -0.1f, 0.02f }, 0.06f, 0.12f, 0.08f, (Color){ 30, 30, 34, 255 });
    rlPopMatrix();
    DrawCircle3D((Vector3){ p.x, 0.03f, p.z }, 0.55f, (Vector3){ 1, 0, 0 }, 90, (Color){ 0, 0, 0, 70 });
}

static void DrawStation(const Station *st)
{
    Color c = AMMO_COL[st->type];
    float pulse = 0.5f + 0.5f * sinf(tm * 4 + st->type);
    DrawCylinder(st->pos, 1.6f, 1.8f, 0.5f, 16, (Color){ 90, 95, 110, 255 });
    DrawCylinderWires(st->pos, 1.6f, 1.8f, 0.5f, 16, (Color){ 0, 0, 0, 120 });
    DrawCircle3D((Vector3){ st->pos.x, 0.06f, st->pos.z }, 2.6f + pulse * 0.4f, (Vector3){ 1, 0, 0 }, 90, c);
    rlPushMatrix();
    rlTranslatef(st->pos.x, 1.6f + sinf(tm * 2) * 0.2f, st->pos.z);
    rlRotatef(tm * 60, 0, 1, 0);
    Box((Vector3){ 0, 0, 0 }, 0.9f, 0.9f, 0.9f, st->cool > 0 ? Dim(c) : c);
    rlPopMatrix();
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



static void Shoot(Vector3 from, Vector3 dir, float speed, float dmg, float size, float grav, float blast)
{
    for (int i = 0; i < MAX_BULLETS; i++)
        if (!bullets[i].active) {
            bullets[i] = (Bullet){ from, Vector3Scale(Vector3Normalize(dir), speed), 2.2f, dmg, size, grav, blast, true };
            break;
        }
}

static Vector3 RotY(Vector3 v, float a)
{
    float c = cosf(a), sn = sinf(a);
    return (Vector3){ v.x * c + v.z * sn, v.y, -v.x * sn + v.z * c };
}

static void FireSecondary(int type, Vector3 muz, Vector3 dir, float dmg)
{
    switch (type) {
        case 0: Shoot(muz, dir, 42, dmg * 3, 0.4f, 0, 2.5f); break;                      /* missil */
        case 1: { Vector3 d2 = dir; d2.y += 0.35f; Shoot(muz, d2, 24, dmg * 4, 0.35f, 22, 5.0f); } break; /* granada em arco */
        case 2: for (int k = -2; k <= 2; k++) Shoot(muz, RotY(dir, k * 0.12f), 45, dmg * 0.9f, 0.2f, 0, 0); break; /* leque */
        case 3: Shoot(muz, dir, 95, dmg * 5, 0.3f, 0, 0); break;                          /* laser */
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
    inMech = true; fuel = pilotFuel = 100; cdMain = cdSec = 0; msgT = 0;
    camYaw = PI; camPitch = 0.36f;
    camTgt = (Vector3){ 0, 2.4f, 12 };
    ammoSel = 0;
    for (int i = 0; i < NUM_AMMO; i++) ammo[i] = 0;
    ammo[0] = 12;                                   /* o resto vem dos postos de abastecimento */
    const Vector2 sp[4] = { { -14, 8 }, { 14, 8 }, { -26, -4 }, { 26, -4 } };
    for (int i = 0; i < 4; i++) stations[i] = (Station){ { sp[i].x, 0, sp[i].y }, i, 0 };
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

static void EndBullet(Bullet *b)
{
    if (b->blast > 0) {
        Burst(b->pos, 36, (Color){ 255, 190, 60, 255 }, 14);
        for (int i = 0; i < MAX_DUMMIES; i++)
            if (dummies[i].alive && Vector3Distance(b->pos, DummyCenter(i)) < b->blast + 1.0f) HitDummy(i, b->dmg);
    }
    b->active = false;
}

static void Toast(const char *t) { snprintf(msg, sizeof msg, "%s", t); msgT = 1.6f; }

static void UpdateGame(float dt)
{
    if (pad.pressed[B_START] || pad.pressed[B_SELECT]) { state = ST_MENU; return; }
    Body *e = inMech ? &mech : &pilot;
    const MechDef *d = &MECHS[mechDef];
    float s = MSC(d);
    float spd = inMech ? d->speed : 4.5f, jmp = inMech ? d->jump : 6.5f;

    /* L / R giram a camera (stick direito tambem) */
    camYaw += ((pad.down[B_L] ? 1 : 0) - (pad.down[B_R] ? 1 : 0)) * 2.4f * dt - pad.look * 2.4f * dt;

    /* D-pad esquerda/direita (e roda do mouse): troca de municao secundaria */
    float wh = touchMode ? 0 : GetMouseWheelMove();
    if (inMech) {
        if (pad.pLeft || wh < 0) ammoSel = (ammoSel + NUM_AMMO - 1) % NUM_AMMO;
        if (pad.pRight || wh > 0) ammoSel = (ammoSel + 1) % NUM_AMMO;
    }
    /* D-pad cima/baixo: arma sobe / desce */
    float want = pad.dUp ? 0.85f : (pad.dDown ? -0.55f : 0.0f);
    e->aim = Lerp(e->aim, want, Clamp(8 * dt, 0, 1));

    /* movimento relativo a camera */
    Vector3 cf = { sinf(camYaw), 0, cosf(camYaw) }, cr = { -cosf(camYaw), 0, sinf(camYaw) };
    Vector3 md = { cf.x * pad.move.y + cr.x * pad.move.x, 0, cf.z * pad.move.y + cr.z * pad.move.x };
    float ml = Vector3Length(md);
    e->moving = ml > 0.1f;
    e->vel.x = md.x * spd; e->vel.z = md.z * spd;

    bool firing = pad.down[B_Y] || (inMech && pad.down[B_X]);
    if (firing) e->yaw = LerpAngle(e->yaw, camYaw, 14 * dt);
    else if (e->moving) {
        e->yaw = LerpAngle(e->yaw, atan2f(md.x, md.z), 12 * dt);
        if (pad.move.y > -0.4f) camYaw = LerpAngle(camYaw, e->yaw, 1.3f * dt);
    }

    /* B: pulo; segurando no ar = jetpack (mecha com jet e o piloto) */
    thrustT = 0;
    if (pad.pressed[B_B] && e->grounded) { e->vel.y = jmp; e->grounded = false; }
    else if (pad.down[B_B] && !e->grounded) {
        if (inMech && d->jet && fuel > 0) { e->vel.y = fminf(e->vel.y + 55 * dt, 9.0f); fuel -= 45 * dt; thrustT = 1; }
        else if (!inMech && pilotFuel > 0) { e->vel.y = fminf(e->vel.y + 48 * dt, 6.5f); pilotFuel -= 35 * dt; thrustT = 1; }
    }
    if (e->grounded) { if (inMech) fuel = fminf(100, fuel + 45 * dt); else pilotFuel = fminf(100, pilotFuel + 40 * dt); }

    if (!inMech) UpdatePilotAnim(dt, &pilot, thrustT > 0, pad.down[B_Y] || pad.dUp || pad.dDown);

    /* tiro: ponto de saida e direcao seguem a inclinacao da arma */
    cdMain -= dt; cdSec -= dt;
    float cp = cosf(e->aim), sp = sinf(e->aim);
    Vector3 fw = { sinf(e->yaw), 0, cosf(e->yaw) }, rt = { cosf(e->yaw), 0, -sinf(e->yaw) };
    Vector3 dir = { fw.x * cp, sp, fw.z * cp };
    float sx = inMech ? 1.2f * s : 0.42f * PILOT_SCALE, sy = inMech ? 2.2f * s : 1.2f * PILOT_SCALE, len = inMech ? 1.8f * s : 0.8f * PILOT_SCALE;
    Vector3 muz = { e->pos.x + rt.x * sx + fw.x * 0.2f + dir.x * len, e->pos.y + sy + dir.y * len, e->pos.z + rt.z * sx + fw.z * 0.2f + dir.z * len };
    if (!inMech && pilotLoaded) muz = Vector3Add(PilotHand(pilot.pos, pilot.yaw), Vector3Scale(dir, 0.45f));
    aimFrom = muz; aimTo = Vector3Add(muz, Vector3Scale(dir, 22));
    if (pad.down[B_Y] && cdMain <= 0) {
        if (inMech) Shoot(muz, dir, 55, d->damage, 0.25f, 0, 0); else Shoot(muz, dir, 50, 3, 0.08f, 0, 0);
        cdMain = inMech ? d->rate : 0.3f;
    }
    if (inMech && pad.down[B_X] && cdSec <= 0) {
        if (ammo[ammoSel] > 0) { FireSecondary(ammoSel, muz, dir, d->damage); ammo[ammoSel]--; cdSec = 0.7f; }
        else if (pad.pressed[B_X]) Toast("NO AMMO - FIND A SUPPLY POST");
    }

    /* A: sair do mecha / entrar no mecha */
    if (pad.pressed[B_A]) {
        if (inMech) {
            inMech = false;
            pilot.pos = (Vector3){ mech.pos.x, mech.pos.y + 3.2f * s, mech.pos.z };
            pilot.vel = (Vector3){ sinf(mech.yaw) * 3, 11, cosf(mech.yaw) * 3 };
            pilot.yaw = mech.yaw; pilot.aim = 0; pilotFuel = 100;
            mech.vel = (Vector3){ 0, mech.vel.y, 0 }; mech.moving = false; mech.aim = 0;
            Burst(Vector3Add(mech.pos, (Vector3){ 0, 3 * s, 0 }), 14, (Color){ 255, 240, 180, 255 }, 8);
        } else {
            float dx = pilot.pos.x - mech.pos.x, dz = pilot.pos.z - mech.pos.z;
            if (sqrtf(dx * dx + dz * dz) < 3.5f * s && fabsf(pilot.pos.y - mech.pos.y) < 5.5f) inMech = true;
        }
    }

    Physics(&mech, dt);
    if (!inMech) { Physics(&pilot, dt); mech.vel.x = mech.vel.z = 0; }

    /* postos de abastecimento: o mecha reabastece a municao do posto */
    for (int i = 0; i < 4; i++) {
        Station *st = &stations[i];
        if (st->cool > 0) st->cool -= dt;
        float dx = mech.pos.x - st->pos.x, dz = mech.pos.z - st->pos.z;
        if (inMech && st->cool <= 0 && sqrtf(dx * dx + dz * dz) < 2.8f && ammo[st->type] < AMMO_MAX[st->type]) {
            ammo[st->type] = AMMO_MAX[st->type]; st->cool = 4.0f; ammoSel = st->type;
            char b[48]; snprintf(b, sizeof b, "%s AMMO FULL", AMMO_NAME[st->type]); Toast(b);
            Burst((Vector3){ st->pos.x, 1.5f, st->pos.z }, 12, AMMO_COL[st->type], 8);
        }
    }

    for (int i = 0; i < MAX_DUMMIES; i++) {
        Dummy *dm = &dummies[i];
        if (dm->flash > 0) dm->flash -= dt;
        if (!dm->alive && (dm->respawn -= dt) <= 0) { dm->alive = true; dm->hp = 40; }
    }
    for (int i = 0; i < MAX_BULLETS; i++) {
        Bullet *b = &bullets[i];
        if (!b->active) continue;
        b->vel.y -= b->grav * dt;
        b->pos = Vector3Add(b->pos, Vector3Scale(b->vel, dt));
        if (fabsf(b->pos.x) > FLOOR_HALF + 20 || fabsf(b->pos.z) > FLOOR_HALF + 20) { b->active = false; continue; }
        if ((b->life -= dt) <= 0 || b->pos.y < 0) { EndBullet(b); continue; }
        for (int j = 0; j < MAX_DUMMIES; j++)
            if (dummies[j].alive && Vector3Distance(b->pos, DummyCenter(j)) < 1.3f + b->size) {
                if (b->blast <= 0) HitDummy(j, b->dmg);
                EndBullet(b); break;
            }
    }
    for (int i = 0; i < MAX_PARTS; i++)
        if (parts[i].life > 0) {
            parts[i].life -= dt; parts[i].v.y -= 20 * dt;
            parts[i].p = Vector3Add(parts[i].p, Vector3Scale(parts[i].v, dt));
        }
    if (msgT > 0) msgT -= dt;

    /* camera */
    e = inMech ? &mech : &pilot;
    Vector3 wt = { e->pos.x, e->pos.y + (inMech ? 2.6f * s : 1.25f), e->pos.z };
    camTgt = Vector3Lerp(camTgt, wt, Clamp(12 * dt, 0, 1));
    float dist = inMech ? 12.5f * s : 5.2f;
    if (dbgDist > 0 && !inMech) dist = dbgDist;
    Vector3 cfw = { sinf(camYaw) * cosf(camPitch), -sinf(camPitch), cosf(camYaw) * cosf(camPitch) };
    cam.position = Vector3Subtract(camTgt, Vector3Scale(cfw, dist));
    /* camera nao fica atras do mecha vazio: se ele estiver entre a camera e o piloto, ela sobe suavemente */
    {
        static float camLift = 0;
        float need = 0;
        if (!inMech) {
            float abx = camTgt.x - cam.position.x, abz = camTgt.z - cam.position.z, l2 = abx * abx + abz * abz;
            float t = l2 > 1e-4f ? Clamp(((mech.pos.x - cam.position.x) * abx + (mech.pos.z - cam.position.z) * abz) / l2, 0, 1) : 0;
            float cx = cam.position.x + abx * t - mech.pos.x, cz = cam.position.z + abz * t - mech.pos.z;
            if (sqrtf(cx * cx + cz * cz) < 1.9f * s) need = fmaxf(0, mech.pos.y + 6.5f * s - cam.position.y);
        }
        camLift = Lerp(camLift, need, Clamp(6 * dt, 0, 1));
        cam.position.y += camLift;
    }
    if (cam.position.y < 0.4f) cam.position.y = 0.4f;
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
    float pr = 2.4f * fmaxf(1.0f, MSC(&MECHS[def]));
    DrawCylinder((Vector3){ 0, -0.5f, 0 }, pr, pr + 0.2f, 0.5f, 28, (Color){ 50, 55, 90, 255 });
    DrawCylinderWires((Vector3){ 0, -0.5f, 0 }, pr, pr + 0.2f, 0.5f, 28, (Color){ 140, 160, 255, 255 });
    DrawMech((Vector3){ 0, 0, 0 }, tm * yawSpeed, def, 0, false, false, false, 0);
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
    { char hb[40]; snprintf(hb, sizeof hb, "HEIGHT %.2f M", d->height); TextC(hb, W / 2, S(202), S(22), (Color){ 200, 205, 225, 255 }); }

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
    TextC("CONTROLS", W / 2, (int)(H * 0.04f), S(52), (Color){ 255, 200, 40, 255 });
    const char *rows[][3] = {
        { "BUTTON",            "KEYBOARD / MOUSE",   "GAMEPAD" },
        { "MOVE (3D)",         "WASD",               "LEFT STICK" },
        { "D-PAD UP / DOWN",   "ARROWS UP / DOWN",   "D-PAD: AIM GUN" },
        { "D-PAD LEFT / RIGHT","ARROWS L / R, WHEEL","D-PAD: AMMO" },
        { "Y  FIRE",           "J / LEFT CLICK",     "X (LEFT FACE)" },
        { "B  JUMP / JETPACK", "K / SPACE",          "A (BOTTOM FACE)" },
        { "X  SECONDARY",      "U / RIGHT CLICK",    "Y (TOP FACE)" },
        { "A  EJECT / ENTER",  "I / E",              "B (RIGHT FACE)" },
        { "L / R  CAMERA",     "Q / R",              "LB,LT / RB,RT" },
        { "START / SELECT",    "ENTER / ESC",        "START / BACK" },
    };
    float cx[3] = { W * 0.06f, W * 0.38f, W * 0.72f };
    for (int i = 0; i < 10; i++)
        for (int j = 0; j < 3; j++)
            DrawText(rows[i][j], (int)cx[j], (int)(H * 0.16f + i * S(46)), S(i == 0 ? 22 : 22), i == 0 ? (Color){ 255, 220, 60, 255 } : WHITE);
    if (SmallButton((Rectangle){ W / 2.0f - S(100), (float)(H - S(78)), (float)S(200), (float)S(54) }, "BACK", S(28)) || pad.pressed[B_B] || pad.pressed[B_A] || pad.pressed[B_START] || pad.pressed[B_SELECT]) state = ST_OPTIONS;
}

static void DrawTouchUI(int W, int H)
{
    TouchLayout t = Layout(W, H);
    Color fill = { 255, 255, 255, 38 }, line = { 255, 255, 255, 140 }, txt = { 255, 255, 255, 210 };
    DrawCircleV(t.stick, t.stickR, fill);
    DrawCircleLinesV(t.stick, t.stickR, line);
    DrawCircleV((Vector2){ t.stick.x + pad.move.x * t.stickR * 0.6f, t.stick.y - pad.move.y * t.stickR * 0.6f }, t.stickR * 0.32f, (Color){ 255, 255, 255, 110 });
    const char *dn[4] = { "^", "v", "<", ">" };
    bool dd[4] = { pad.dUp, pad.dDown, pad.dLeft, pad.dRight };
    for (int q = 0; q < 4; q++) {
        DrawCircleV(t.dp[q], t.dr, dd[q] ? (Color){ 255, 255, 255, 140 } : fill);
        DrawCircleLinesV(t.dp[q], t.dr, line);
        int w = MeasureText(dn[q], S(34));
        DrawText(dn[q], (int)(t.dp[q].x - w / 2), (int)(t.dp[q].y - S(17)), S(34), txt);
    }
    const char *nm[4] = { "Y", "B", "X", "A" };
    Color bc[4] = { { 80, 200, 90, 120 }, { 255, 210, 60, 120 }, { 70, 130, 255, 120 }, { 255, 80, 80, 120 } };
    for (int b = 0; b < 4; b++) {
        DrawCircleV(t.btn[b], t.btnR, pad.down[b] ? (Color){ 255, 255, 255, 140 } : bc[b]);
        DrawCircleLinesV(t.btn[b], t.btnR, line);
        int w = MeasureText(nm[b], S(40));
        DrawText(nm[b], (int)(t.btn[b].x - w / 2), (int)(t.btn[b].y - S(20)), S(40), txt);
    }
    Rectangle rs[4] = { t.l, t.r, t.start, t.select };
    const char *rn[4] = { "L", "R", "START", "SELECT" };
    for (int i = 0; i < 4; i++) {
        DrawRectangleRounded(rs[i], 0.4f, 8, fill);
        DrawRectangleRoundedLinesEx(rs[i], 0.4f, 8, 2, line);
        int fs = S(i < 2 ? 30 : 20), w = MeasureText(rn[i], fs);
        DrawText(rn[i], (int)(rs[i].x + rs[i].width / 2 - w / 2), (int)(rs[i].y + rs[i].height / 2 - fs / 2), fs, txt);
    }
}

static void DrawHud(int W, int H)
{
    const MechDef *d = &MECHS[mechDef];
    int oy = touchMode ? S(100) : 0;
    bool showFuel = !inMech || d->jet;
    float f = inMech ? fuel : pilotFuel;
    DrawRectangle(S(14), S(14) + oy, S(300), S(showFuel ? 84 : 58), (Color){ 0, 0, 20, 150 });
    DrawText(inMech ? d->name : "PILOT", S(26), S(20) + oy, S(26), WHITE);
    if (showFuel) Bar((float)S(26), (float)(S(60) + oy), (float)S(270), (float)S(12), f / 100.0f, SKYBLUE);

    /* municao secundaria (D-pad esquerda/direita) */
    if (inMech) {
        float pw = (float)S(300), px = W - pw - S(14);
        DrawRectangle((int)px, S(14) + oy, (int)pw, S(84), (Color){ 0, 0, 20, 150 });
        char b[48]; snprintf(b, sizeof b, "< %s >", AMMO_NAME[ammoSel]);
        DrawText(b, (int)px + S(12), S(20) + oy, S(26), AMMO_COL[ammoSel]);
        snprintf(b, sizeof b, "%02d / %02d", ammo[ammoSel], AMMO_MAX[ammoSel]);
        DrawText(b, (int)px + S(12), S(52) + oy, S(22), WHITE);
        Bar(px + S(12), (float)(S(80) + oy), pw - S(24), (float)S(8), (float)ammo[ammoSel] / AMMO_MAX[ammoSel], AMMO_COL[ammoSel]);
    } else {
        float dx = pilot.pos.x - mech.pos.x, dz = pilot.pos.z - mech.pos.z;
        if (sqrtf(dx * dx + dz * dz) < 3.5f * MSC(&MECHS[mechDef]))
            TextC(touchMode ? "TAP A: ENTER MECH" : "A: ENTER MECH", W / 2, (int)(H * 0.68f), S(34), (Color){ 255, 220, 60, 255 });
    }
    if (msgT > 0) TextC(msg, W / 2, (int)(H * 0.22f), S(32), (Color){ 255, 230, 90, (unsigned char)(Clamp(msgT, 0, 1) * 255) });
    if (showFps) DrawFPS(W - S(100), S(110) + oy);
    if (touchMode) DrawTouchUI(W, H);
    else DrawText("WASD move | Arrows: up/down aim, left/right ammo | J fire | U 2nd | K jump/jet | I eject/enter | Q/R camera | Enter menu", S(14), H - S(26), S(16), (Color){ 40, 50, 80, 200 });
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
    if (fr == 20) { ammo[1] = 10; ammo[2] = 15; }
    if (fr > 16 && fr < 50) pad.move = (Vector2){ 0, 1 };
    if (fr == 60) shotName = "shot_mech.png";
    if (fr == 70) pad.pressed[B_A] = true;                       /* ejetar */
    if (fr > 100 && fr < 135) pad.down[B_B] = true;              /* jetpack do piloto */
    if (fr == 125) shotName = "shot_pilot_jet.png";
    if (fr > 140 && fr < 290) pad.move = (Vector2){ 0, 1 };      /* correr */
    if (fr == 230) shotName = "shot_pilot_run.png";
    if (fr == 290) dbgDist = 3.4f;
    if (fr == 310) shotName = "shot_pilot_idle.png";
    if (fr > 315 && fr < 350) { pad.dUp = true; pad.down[B_Y] = true; }
    if (fr == 345) shotName = "shot_pilot_aim.png";
    if (fr == 355) camYaw += 2.4f;
    if (fr == 375) shotName = "shot_pilot_front.png";
    if (fr == 380) { touchMode = true; dbgDist = 0; }
    if (fr == 385) shotName = "shot_touch.png";
    if (fr == 390) quitGame = true;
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
            for (int i = 0; i < 4; i++) DrawStation(&stations[i]);
            for (int i = 0; i < MAX_DUMMIES; i++) DrawDummy(&dummies[i]);
            DrawMech(mech.pos, mech.yaw, mechDef, 0, mech.moving && inMech, thrustT > 0 && inMech, !inMech, mech.aim);
            if (!inMech) {
                if (pilotLoaded) DrawPilotModel(pilot.pos, pilot.yaw, thrustT > 0, pilot.aim);
                else DrawPilot(pilot.pos, pilot.yaw, pilot.moving && pilot.grounded, pilot.aim, thrustT > 0);
            }
            for (int i = 0; i < MAX_BULLETS; i++)
                if (bullets[i].active) DrawSphere(bullets[i].pos, bullets[i].size, bullets[i].blast > 0 ? (Color){ 255, 90, 50, 255 } : (Color){ 255, 160, 30, 255 });
            for (int i = 0; i < MAX_PARTS; i++)
                if (parts[i].life > 0) DrawCube(parts[i].p, 0.25f, 0.25f, 0.25f, parts[i].c);
            DrawLine3D(aimFrom, aimTo, (Color){ 255, 60, 60, 140 });
            DrawSphere(aimTo, 0.15f, (Color){ 255, 60, 60, 200 });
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
    #ifndef MW_W
    #define MW_W 1280
    #define MW_H 720
    #endif
    InitWindow(MW_W, MW_H, "Metal Warriors 3D");
#else
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT | FLAG_FULLSCREEN_MODE);
    InitWindow(0, 0, "Metal Warriors 3D");
#endif
    SetExitKey(KEY_NULL);
    rlSetClipPlanes(0.3, 900.0);
    pilotLoaded = LoadPilotAssets();
    TraceLog(LOG_INFO, "PILOT: model %s", pilotLoaded ? "loaded" : "NOT loaded (using block fallback)");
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
