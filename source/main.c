#include <3ds.h>
#include <citro2d.h>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

// Dibujo para Nintendo 3DS
// Pantalla inferior: lienzo (o paleta con L).
// Pantalla superior: panel de ajustes dibujado (cruceta, A, B).
// Stick: grosor dinamico.

#define MAX_STAMPS 4000
#define MIN_WIDTH 1
#define MAX_WIDTH 30
#define PAL_MAX 16
#define PAL_NAME 20
#define SWATCHES 6
#define WHEEL_CX 95.0f
#define WHEEL_CY 120.0f
#define WHEEL_R 88.0f
#define STICK_DEAD 40
#define SAVE_DIR "sdmc:/3ds/Dibujo"
#define SAVE_PATH "sdmc:/3ds/Dibujo/paletas.txt"
#define PI_F 3.14159265f

#define RGB8(r, g, b) ((u32)(0xFF000000u | ((b) << 16) | ((g) << 8) | (r)))
#define DISPLAY_TRANSFER_FLAGS (GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) | GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8))

#define C_WHITE RGB8(255, 255, 255)
#define C_GRAY RGB8(150, 156, 170)
#define C_BG RGB8(20, 22, 30)
#define C_PANEL RGB8(38, 41, 54)
#define C_ROW RGB8(50, 54, 68)
#define C_FOCUS RGB8(255, 213, 74)
#define C_ACCENT RGB8(70, 120, 220)
#define C_DARK RGB8(28, 30, 40)

enum Tool { TOOL_LAPIZ, TOOL_CRAYON, TOOL_PINCEL, TOOL_COUNT };
static const char *toolNames[TOOL_COUNT] = {"LAPIZ", "CRAYON", "PINCEL"};

enum Harmony { HM_MONO, HM_COMPL, HM_ANALOG, HM_TRIAD, HM_SPLIT, HM_COUNT };
static const char *modeNames[HM_COUNT] = {"MONOCROMATICO", "COMPLEMENTARIO", "ANALOGO", "TRIADICO", "DIVIDIDO"};
static const float modeOff[HM_COUNT][SWATCHES] = {
    {0, 0, 0, 0, 0, 0},
    {0, 0, 180, 180, 0, 180},
    {-30, -30, 0, 0, 30, 30},
    {0, 120, 240, 0, 120, 240},
    {0, 150, 210, 0, 150, 210},
};
static const float modeVal[HM_COUNT][SWATCHES] = {
    {0.3f, 0.45f, 0.6f, 0.75f, 0.9f, 1.0f},
    {1.0f, 0.6f, 1.0f, 0.6f, 0.35f, 0.35f},
    {1.0f, 0.6f, 1.0f, 0.6f, 1.0f, 0.6f},
    {1.0f, 1.0f, 1.0f, 0.6f, 0.6f, 0.6f},
    {1.0f, 1.0f, 1.0f, 0.6f, 0.6f, 0.6f},
};

enum Row { ROW_TOOL, ROW_PRIMARY, ROW_SECONDARY, ROW_MODE, ROW_PALETTE, ROW_ACTIONS, ROW_COUNT };

// ---------- fuente de mapa de bits 5x7 ----------
static const char FONT_CHARS[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ :.#/+-()!<>%";
static const u8 FONT[][7] = {
    {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},
    {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F}, {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E},
    {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},
    {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, {0x1F,0x01,0x02,0x04,0x08,0x08,0x08},
    {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C},
    {0x0E,0x11,0x11,0x11,0x1F,0x11,0x11}, {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E},
    {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C},
    {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10},
    {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, {0x11,0x11,0x11,0x1F,0x11,0x11,0x11},
    {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, {0x07,0x02,0x02,0x02,0x02,0x12,0x0C},
    {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, {0x10,0x10,0x10,0x10,0x10,0x10,0x1F},
    {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, {0x11,0x11,0x19,0x15,0x13,0x11,0x11},
    {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10},
    {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11},
    {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}, {0x1F,0x04,0x04,0x04,0x04,0x04,0x04},
    {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, {0x11,0x11,0x11,0x11,0x11,0x0A,0x04},
    {0x11,0x11,0x11,0x15,0x15,0x15,0x0A}, {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11},
    {0x11,0x11,0x11,0x0A,0x04,0x04,0x04}, {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F},
    {0,0,0,0,0,0,0}, {0x00,0x04,0x04,0x00,0x04,0x04,0x00}, {0,0,0,0,0,0x0C,0x0C},
    {0x0A,0x1F,0x0A,0x0A,0x1F,0x0A,0x00}, {0x01,0x01,0x02,0x04,0x08,0x10,0x10},
    {0x00,0x04,0x04,0x1F,0x04,0x04,0x00}, {0,0,0,0x1F,0,0,0},
    {0x02,0x04,0x08,0x08,0x08,0x04,0x02}, {0x08,0x04,0x02,0x02,0x02,0x04,0x08},
    {0x04,0x04,0x04,0x04,0x04,0x00,0x04}, {0x02,0x04,0x08,0x10,0x08,0x04,0x02},
    {0x08,0x04,0x02,0x01,0x02,0x04,0x08}, {0x18,0x19,0x02,0x04,0x08,0x13,0x03},
};

typedef struct {
    s16 x, y;
    u8 size;
    u8 tool;
    u32 color;
} Stamp;

typedef struct {
    char name[PAL_NAME];
    u32 colors[SWATCHES];
} Palette;

static Stamp stamps[MAX_STAMPS];
static int stampCount = 0;

static Palette palettes[PAL_MAX];
static int paletteCount = 0;
static int paletteSel = 0;

static u32 swatch[SWATCHES];
static u32 primaryColor, secondaryColor;
static float baseHue = 0.0f, baseSat = 1.0f;
static int harmony = HM_MONO;
static int tool = TOOL_LAPIZ;
static int width = 4;
static int row = ROW_TOOL;
static bool overlay = false;
static int target = 0; // 0 = principal, 1 = secundario

static int stickCooldown = 0;

// ---------- color ----------

static void rgbOf(u32 c, int *r, int *g, int *b) {
    *r = c & 0xFF;
    *g = (c >> 8) & 0xFF;
    *b = (c >> 16) & 0xFF;
}

static u32 hsv(float h, float s, float v) {
    h = fmodf(fmodf(h, 360.0f) + 360.0f, 360.0f);
    float c = v * s;
    float x = c * (1.0f - fabsf(fmodf(h / 60.0f, 2.0f) - 1.0f));
    float m = v - c;
    float r, g, b;
    if (h < 60) { r = c; g = x; b = 0; }
    else if (h < 120) { r = x; g = c; b = 0; }
    else if (h < 180) { r = 0; g = c; b = x; }
    else if (h < 240) { r = 0; g = x; b = c; }
    else if (h < 300) { r = x; g = 0; b = c; }
    else { r = c; g = 0; b = x; }
    int R = (int)((r + m) * 255.0f + 0.5f);
    int G = (int)((g + m) * 255.0f + 0.5f);
    int B = (int)((b + m) * 255.0f + 0.5f);
    return RGB8(R, G, B);
}

static void hexOf(u32 c, char *buf) {
    int r, g, b;
    rgbOf(c, &r, &g, &b);
    snprintf(buf, 8, "#%02X%02X%02X", r, g, b);
}

static void genSwatches(void) {
    for (int i = 0; i < SWATCHES; i++) {
        swatch[i] = hsv(baseHue + modeOff[harmony][i], baseSat, modeVal[harmony][i]);
    }
}

// ---------- trazo ----------

static void addStamp(int x, int y, int size, int t, u32 color) {
    if (stampCount >= MAX_STAMPS) return;
    if (t == TOOL_CRAYON && (rand() % 3) == 0) return; // textura de crayon
    stamps[stampCount].x = (s16)x;
    stamps[stampCount].y = (s16)y;
    stamps[stampCount].size = (u8)size;
    stamps[stampCount].tool = (u8)t;
    stamps[stampCount].color = color;
    stampCount++;
}

static void strokeTo(int fx, int fy, int tx, int ty, int size, int t, u32 color) {
    float dx = (float)(tx - fx), dy = (float)(ty - fy);
    float dist = sqrtf(dx * dx + dy * dy);
    int spacing = size / 2;
    if (spacing < 1) spacing = 1;
    int steps = (int)(dist / spacing);
    if (steps < 1) {
        addStamp(tx, ty, size, t, color);
        return;
    }
    for (int i = 1; i <= steps; i++) {
        float f = (float)i / (float)steps;
        addStamp((int)(fx + dx * f + 0.5f), (int)(fy + dy * f + 0.5f), size, t, color);
    }
}

// ---------- paletas guardadas ----------

static void savePalettes(void) {
    mkdir("sdmc:/3ds", 0777);
    mkdir(SAVE_DIR, 0777);
    FILE *f = fopen(SAVE_PATH, "w");
    if (!f) return;
    for (int i = 0; i < paletteCount; i++) {
        fprintf(f, "%s|", palettes[i].name);
        for (int j = 0; j < SWATCHES; j++) {
            int r, g, b;
            rgbOf(palettes[i].colors[j], &r, &g, &b);
            fprintf(f, "%02X%02X%02X%s", r, g, b, j < SWATCHES - 1 ? "," : "\n");
        }
    }
    fclose(f);
}

static void loadPalettes(void) {
    paletteCount = 0;
    FILE *f = fopen(SAVE_PATH, "r");
    if (!f) return;
    char line[256];
    while (paletteCount < PAL_MAX && fgets(line, sizeof line, f)) {
        char *bar = strchr(line, '|');
        if (!bar) continue;
        *bar = 0;
        Palette *p = &palettes[paletteCount];
        strncpy(p->name, line, PAL_NAME - 1);
        p->name[PAL_NAME - 1] = 0;
        char *c = bar + 1;
        for (int j = 0; j < SWATCHES; j++) {
            unsigned int v = 0;
            if (sscanf(c, "%6x", &v) != 1) break;
            p->colors[j] = RGB8((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF);
            c = strchr(c, ',');
            if (!c) break;
            c++;
        }
        paletteCount++;
    }
    fclose(f);
    if (paletteSel >= paletteCount) paletteSel = 0;
}

static void deletePalette(int i) {
    if (i < 0 || i >= paletteCount) return;
    for (int k = i; k < paletteCount - 1; k++) palettes[k] = palettes[k + 1];
    paletteCount--;
    if (paletteSel >= paletteCount) paletteSel = paletteCount > 0 ? paletteCount - 1 : 0;
    savePalettes();
}

static bool askName(char *out, size_t n) {
    SwkbdState st;
    swkbdInit(&st, SWKBD_TYPE_NORMAL, 2, PAL_NAME - 1);
    swkbdSetHintText(&st, "Nombre de la paleta");
    SwkbdButton b = swkbdInputText(&st, out, n);
    return b == SWKBD_BUTTON_RIGHT && out[0] != 0;
}

static void saveCurrent(void) {
    if (paletteCount >= PAL_MAX) return;
    char name[PAL_NAME] = {0};
    if (!askName(name, sizeof name)) return;
    for (char *p = name; *p; p++) if (*p == '|' || *p == '\n') *p = '_';
    Palette *p = &palettes[paletteCount];
    strncpy(p->name, name, PAL_NAME - 1);
    p->name[PAL_NAME - 1] = 0;
    memcpy(p->colors, swatch, sizeof swatch);
    paletteSel = paletteCount;
    paletteCount++;
    savePalettes();
}

// ---------- dibujo de texto y paneles ----------

static void txt(float x, float y, int sc, u32 col, const char *s) {
    for (; *s; s++) {
        char ch = (char)toupper((unsigned char)*s);
        const char *p = strchr(FONT_CHARS, ch);
        if (!p || ch == 0) p = strchr(FONT_CHARS, ' ');
        const u8 *g = FONT[p - FONT_CHARS];
        for (int r = 0; r < 7; r++) {
            int c = 0;
            while (c < 5) {
                if (g[r] & (0x10 >> c)) {
                    int start = c;
                    while (c < 5 && (g[r] & (0x10 >> c))) c++;
                    C2D_DrawRectSolid(x + start * sc, y + r * sc, 0, (c - start) * sc, sc, col);
                } else {
                    c++;
                }
            }
        }
        x += 6 * sc;
    }
}

static void outline(float x, float y, float w, float h, u32 c) {
    C2D_DrawRectSolid(x, y, 0, w, 2, c);
    C2D_DrawRectSolid(x, y + h - 2, 0, w, 2, c);
    C2D_DrawRectSolid(x, y, 0, 2, h, c);
    C2D_DrawRectSolid(x + w - 2, y, 0, 2, h, c);
}

static void truncName(char *dst, const char *src, int max) {
    strncpy(dst, src, max);
    dst[max] = 0;
}

static void drawTopUI(void) {
    // encabezado
    C2D_DrawRectSolid(0, 0, 0, 400, 26, RGB8(35, 38, 50));
    txt(10, 6, 2, C_WHITE, "DIBUJO");
    txt(150, 9, 1, C_GRAY, "STICK: GROSOR   L: PALETA   B: VOLVER");

    // columna izquierda: grosor y herramienta
    C2D_DrawRectSolid(8, 34, 0, 190, 196, C_PANEL);
    txt(16, 40, 1, C_GRAY, "GROSOR");
    char nb[8];
    snprintf(nb, sizeof nb, "%d", width);
    txt(16, 52, 4, C_WHITE, nb);
    txt(16 + 6 * 4 * (int)strlen(nb) + 8, 66, 2, C_GRAY, "PX");
    C2D_DrawRectSolid(16, 100, 0, 174, 8, C_DARK);
    C2D_DrawRectSolid(16, 100, 0, 174.0f * width / MAX_WIDTH, 8, C_ACCENT);

    txt(16, 116, 1, C_GRAY, "HERRAMIENTA");
    for (int i = 0; i < TOOL_COUNT; i++) {
        float y = 128 + i * 20;
        C2D_DrawRectSolid(16, y, 0, 174, 16, i == tool ? C_ACCENT : C_ROW);
        txt(24, y + 4, 1, C_WHITE, toolNames[i]);
    }
    if (row == ROW_TOOL) outline(12, 124, 182, 68, C_FOCUS);

    txt(16, 198, 1, C_GRAY, "ACTUAL");
    for (int i = 0; i < SWATCHES; i++) {
        C2D_DrawRectSolid(16 + i * 30, 208, 0, 26, 16, swatch[i]);
    }

    // columna derecha: filas enfocables
    const int rowY[ROW_COUNT] = {0, 34, 74, 114, 154, 194};
    const float rx = 206, rw = 186, rh = 36;

    // principal
    C2D_DrawRectSolid(rx, rowY[ROW_PRIMARY], 0, rw, rh, C_ROW);
    txt(rx + 8, rowY[ROW_PRIMARY] + 4, 1, C_GRAY, "PRINCIPAL");
    char hx[8];
    hexOf(primaryColor, hx);
    txt(rx + 8, rowY[ROW_PRIMARY] + 16, 2, C_WHITE, hx);
    C2D_DrawRectSolid(rx + 120, rowY[ROW_PRIMARY] + 5, 0, 56, 26, primaryColor);

    // secundario
    C2D_DrawRectSolid(rx, rowY[ROW_SECONDARY], 0, rw, rh, C_ROW);
    txt(rx + 8, rowY[ROW_SECONDARY] + 4, 1, C_GRAY, "SECUNDARIO");
    hexOf(secondaryColor, hx);
    txt(rx + 8, rowY[ROW_SECONDARY] + 16, 2, C_WHITE, hx);
    C2D_DrawRectSolid(rx + 120, rowY[ROW_SECONDARY] + 5, 0, 56, 26, secondaryColor);

    // armonia
    C2D_DrawRectSolid(rx, rowY[ROW_MODE], 0, rw, rh, C_ROW);
    txt(rx + 8, rowY[ROW_MODE] + 4, 1, C_GRAY, "ARMONIA (<>)");
    char mn[20];
    truncName(mn, modeNames[harmony], 13);
    txt(rx + 8, rowY[ROW_MODE] + 16, 2, C_WHITE, mn);

    // paleta guardada
    C2D_DrawRectSolid(rx, rowY[ROW_PALETTE], 0, rw, rh, C_ROW);
    txt(rx + 8, rowY[ROW_PALETTE] + 4, 1, C_GRAY, "PALETA GUARDADA (<>)");
    char pn[PAL_NAME];
    if (paletteCount > 0) truncName(pn, palettes[paletteSel].name, 13);
    else truncName(pn, "NINGUNA", 13);
    txt(rx + 8, rowY[ROW_PALETTE] + 16, 2, C_WHITE, pn);

    // acciones
    C2D_DrawRectSolid(rx, rowY[ROW_ACTIONS], 0, rw, rh, C_ROW);
    txt(rx + 8, rowY[ROW_ACTIONS] + 4, 1, C_GRAY, "ACCIONES");
    txt(rx + 8, rowY[ROW_ACTIONS] + 18, 1, C_WHITE, "A: GUARDAR   Y: BORRAR");

    // enfoque
    if (row != ROW_TOOL) outline(rx - 2, rowY[row] - 2, rw + 4, rh + 4, C_FOCUS);
}

static void setTargetColor(u32 c) {
    if (target == 0) primaryColor = c;
    else secondaryColor = c;
}

static bool inRect(float x, float y, float rx, float ry, float rw, float rh) {
    return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

static void drawWheel(void) {
    const int SEG = 48, RINGS = 6;
    for (int i = 0; i < SEG; i++) {
        float a0 = (float)i / SEG * 2 * PI_F, a1 = (float)(i + 1) / SEG * 2 * PI_F;
        float h0 = (float)i / SEG * 360.0f, h1 = (float)(i + 1) / SEG * 360.0f;
        for (int k = 0; k < RINGS; k++) {
            float r0 = WHEEL_R * (float)k / RINGS, r1 = WHEEL_R * (float)(k + 1) / RINGS;
            float s0 = (float)k / RINGS, s1 = (float)(k + 1) / RINGS;
            u32 c00 = hsv(h0, s0, 1.0f), c01 = hsv(h1, s0, 1.0f);
            u32 c10 = hsv(h0, s1, 1.0f), c11 = hsv(h1, s1, 1.0f);
            float x00 = WHEEL_CX + r0 * cosf(a0), y00 = WHEEL_CY + r0 * sinf(a0);
            float x01 = WHEEL_CX + r0 * cosf(a1), y01 = WHEEL_CY + r0 * sinf(a1);
            float x10 = WHEEL_CX + r1 * cosf(a0), y10 = WHEEL_CY + r1 * sinf(a0);
            float x11 = WHEEL_CX + r1 * cosf(a1), y11 = WHEEL_CY + r1 * sinf(a1);
            C2D_DrawTriangle(x00, y00, c00, x01, y01, c01, x11, y11, c11, 0);
            C2D_DrawTriangle(x00, y00, c00, x11, y11, c11, x10, y10, c10, 0);
        }
    }
    float mx = WHEEL_CX + baseSat * WHEEL_R * cosf(baseHue * PI_F / 180.0f);
    float my = WHEEL_CY + baseSat * WHEEL_R * sinf(baseHue * PI_F / 180.0f);
    C2D_DrawCircleSolid(mx, my, 0, 6, C_WHITE);
    C2D_DrawCircleSolid(mx, my, 0, 3, RGB8(0, 0, 0));
}

static void drawOverlay(void) {
    C2D_DrawRectSolid(0, 0, 0, 320, 240, RGB8(30, 32, 40));
    drawWheel();
    for (int i = 0; i < SWATCHES; i++) {
        int col = i % 2, rw = i / 2;
        C2D_DrawRectSolid(200 + col * 52, 10 + rw * 52, 0, 46, 46, swatch[i]);
    }
    if (target == 0) C2D_DrawRectSolid(198, 178, 0, 50, 30, C_WHITE);
    else C2D_DrawRectSolid(250, 178, 0, 50, 30, C_WHITE);
    C2D_DrawRectSolid(200, 180, 0, 46, 26, primaryColor);
    C2D_DrawRectSolid(252, 180, 0, 46, 26, secondaryColor);
    C2D_DrawRectSolid(200, 212, 0, 98, 22, RGB8(60, 160, 80));
}

static void drawStamps(void) {
    for (int i = 0; i < stampCount; i++) {
        Stamp s = stamps[i];
        float half = s.size / 2.0f;
        if (s.tool == TOOL_PINCEL) C2D_DrawCircleSolid(s.x, s.y, 0, half, s.color);
        else C2D_DrawRectSolid(s.x - half, s.y - half, 0, s.size, s.size, s.color);
    }
}

// ---------- main ----------

int main(int argc, char *argv[]) {
    gfxInitDefault();
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE * 2);
    C2D_Init(16384);
    C2D_Prepare();
    C3D_RenderTarget *top = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
    C3D_RenderTargetSetOutput(top, GFX_TOP, GFX_LEFT, DISPLAY_TRANSFER_FLAGS);
    C3D_RenderTarget *bot = C3D_RenderTargetCreate(240, 320, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
    C3D_RenderTargetSetOutput(bot, GFX_BOTTOM, GFX_LEFT, DISPLAY_TRANSFER_FLAGS);

    primaryColor = RGB8(0, 0, 0);
    secondaryColor = RGB8(255, 255, 255);
    loadPalettes();
    genSwatches();

    bool wasTouching = false;
    int lastX = 0, lastY = 0;

    while (aptMainLoop()) {
        hidScanInput();
        u32 down = hidKeysDown();
        u32 held = hidKeysHeld();
        bool touching = (held & KEY_TOUCH) != 0;
        bool tapped = (down & KEY_TOUCH) != 0;
        touchPosition t = {0, 0};
        if (touching) hidTouchRead(&t);

        if (down & KEY_START) break;
        if (down & KEY_L) overlay = !overlay;
        if (down & KEY_B) {
            if (overlay) overlay = false;
            else row = ROW_TOOL;
        }

        // stick: grosor dinamico
        circlePosition cp;
        hidCircleRead(&cp);
        if (stickCooldown > 0) stickCooldown--;
        if (abs(cp.dy) > STICK_DEAD) {
            if (stickCooldown == 0) {
                if (cp.dy > 0 && width < MAX_WIDTH) width++;
                else if (cp.dy < 0 && width > MIN_WIDTH) width--;
                stickCooldown = 5;
            }
        } else {
            stickCooldown = 0;
        }

        if (!overlay) {
            if (down & KEY_DOWN) row = (row + 1) % ROW_COUNT;
            if (down & KEY_UP) row = (row + ROW_COUNT - 1) % ROW_COUNT;
            if (down & (KEY_LEFT | KEY_RIGHT)) {
                int dir = (down & KEY_RIGHT) ? 1 : -1;
                if (row == ROW_TOOL) tool = (tool + dir + TOOL_COUNT) % TOOL_COUNT;
                else if (row == ROW_MODE) {
                    harmony = (harmony + dir + HM_COUNT) % HM_COUNT;
                    genSwatches();
                } else if (row == ROW_PALETTE && paletteCount > 0) {
                    paletteSel = (paletteSel + dir + paletteCount) % paletteCount;
                }
            }
            if (down & KEY_A) {
                if (row == ROW_PALETTE && paletteCount > 0) {
                    memcpy(swatch, palettes[paletteSel].colors, sizeof swatch);
                } else if (row == ROW_ACTIONS) {
                    saveCurrent();
                } else if (row == ROW_PRIMARY || row == ROW_SECONDARY) {
                    target = (row == ROW_PRIMARY) ? 0 : 1;
                    overlay = true;
                }
            }
            if ((down & KEY_Y) && row == ROW_ACTIONS) deletePalette(paletteSel);
            if (down & KEY_X) {
                u32 tmp = primaryColor;
                primaryColor = secondaryColor;
                secondaryColor = tmp;
            }
            if (down & KEY_SELECT) stampCount = 0;
        }

        if (overlay) {
            wasTouching = false;
            if (touching) {
                float tx = (float)t.px, ty = (float)t.py;
                float dx = tx - WHEEL_CX, dy = ty - WHEEL_CY;
                float dist = sqrtf(dx * dx + dy * dy);
                if (dist <= WHEEL_R) {
                    baseHue = atan2f(dy, dx) * 180.0f / PI_F;
                    if (baseHue < 0) baseHue += 360.0f;
                    baseSat = dist / WHEEL_R;
                    genSwatches();
                    setTargetColor(hsv(baseHue, baseSat, 1.0f));
                }
            }
            if (tapped) {
                float tx = (float)t.px, ty = (float)t.py;
                for (int i = 0; i < SWATCHES; i++) {
                    int col = i % 2, rw = i / 2;
                    if (inRect(tx, ty, 200 + col * 52, 10 + rw * 52, 46, 46)) setTargetColor(swatch[i]);
                }
                if (inRect(tx, ty, 200, 180, 46, 26)) target = 0;
                if (inRect(tx, ty, 252, 180, 46, 26)) target = 1;
                if (inRect(tx, ty, 200, 212, 98, 22)) saveCurrent();
            }
        } else {
            if (touching) {
                int x = t.px, y = t.py;
                if (!wasTouching) addStamp(x, y, width, tool, primaryColor);
                else strokeTo(lastX, lastY, x, y, width, tool, primaryColor);
                lastX = x;
                lastY = y;
            }
            wasTouching = touching;
        }

        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);

        C2D_TargetClear(top, C_BG);
        C2D_SceneBegin(top);
        drawTopUI();

        C2D_TargetClear(bot, RGB8(245, 245, 245));
        C2D_SceneBegin(bot);
        if (overlay) drawOverlay();
        else drawStamps();

        C3D_FrameEnd(0);
    }

    C2D_Fini();
    C3D_Fini();
    gfxExit();
    return 0;
}
