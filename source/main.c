#include <3ds.h>
#include <citro2d.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

// Dibujo para Nintendo 3DS
// Pantalla inferior: lienzo (o paleta con L).
// Pantalla superior: ajustes y paletas (cruceta, A, B).
// Stick: grosor, dinamico.

#define MAX_STAMPS 5000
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

enum Tool { TOOL_LAPIZ, TOOL_CRAYON, TOOL_PINCEL, TOOL_COUNT };
static const char *toolNames[TOOL_COUNT] = {"Lapiz", "Crayon", "Pincel"};

enum Harmony { HM_MONO, HM_COMPL, HM_ANALOG, HM_TRIAD, HM_SPLIT, HM_COUNT };
static const char *modeNames[HM_COUNT] = {"Monocromatico", "Complementario", "Analogo", "Triadico", "Dividido"};
// Desplazamiento de tono y brillo de cada swatch segun la armonia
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

// ---------- pantallas ----------

static void rowLine(int r, const char *label, const char *value) {
    printf("%s%c %-17s %s\x1b[0m\n", row == r ? "\x1b[33m" : "", row == r ? '>' : ' ', label, value);
}

static void drawTop(void) {
    consoleClear();
    char h1[8], h2[8], hs[8];
    hexOf(primaryColor, h1);
    hexOf(secondaryColor, h2);
    printf("DIBUJO   Stick: grosor   L: paleta\n");
    printf("Cruceta: mover/cambiar  A: elegir  B: volver\n\n");
    printf("  Grosor: %2d px\n\n", width);
    rowLine(ROW_TOOL, "Herramienta", toolNames[tool]);
    rowLine(ROW_PRIMARY, "Color principal", h1);
    rowLine(ROW_SECONDARY, "Color secundario", h2);
    rowLine(ROW_MODE, "Armonia", modeNames[harmony]);
    rowLine(ROW_PALETTE, "Paleta guardada",
            paletteCount > 0 ? palettes[paletteSel].name : "(ninguna)");
    rowLine(ROW_ACTIONS, "Guardar actual", "A: guardar  Y: borrar paleta");
    printf("\nActual: ");
    for (int i = 0; i < SWATCHES; i++) {
        hexOf(swatch[i], hs);
        printf("%s ", hs);
    }
    printf("\n\n%s", overlay ? "Paleta abierta: toca el circulo y los colores." : "Lienzo: dibuja con el stylus.");
}

static bool inRect(float x, float y, float rx, float ry, float rw, float rh) {
    return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

static void setTargetColor(u32 c) {
    if (target == 0) primaryColor = c;
    else secondaryColor = c;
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
    // marcador del tono/saturacion actual
    float mx = WHEEL_CX + baseSat * WHEEL_R * cosf(baseHue * PI_F / 180.0f);
    float my = WHEEL_CY + baseSat * WHEEL_R * sinf(baseHue * PI_F / 180.0f);
    C2D_DrawCircleSolid(mx, my, 0, 6, RGB8(255, 255, 255));
    C2D_DrawCircleSolid(mx, my, 0, 3, RGB8(0, 0, 0));
}

static void drawOverlay(void) {
    C2D_DrawRectSolid(0, 0, 0, 320, 240, RGB8(30, 32, 40));
    drawWheel();
    // seis swatches: 2 columnas x 3 filas
    for (int i = 0; i < SWATCHES; i++) {
        int col = i % 2, rw = i / 2;
        C2D_DrawRectSolid(200 + col * 52, 10 + rw * 52, 0, 46, 46, swatch[i]);
    }
    // botones principal / secundario (marcado el activo)
    if (target == 0) C2D_DrawRectSolid(198, 178, 0, 50, 30, RGB8(255, 255, 255));
    else C2D_DrawRectSolid(250, 178, 0, 50, 30, RGB8(255, 255, 255));
    C2D_DrawRectSolid(200, 180, 0, 46, 26, primaryColor);
    C2D_DrawRectSolid(252, 180, 0, 46, 26, secondaryColor);
    // guardar paleta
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
    C2D_Init(8192);
    C2D_Prepare();
    C3D_RenderTarget *bot = C3D_RenderTargetCreate(240, 320, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
    C3D_RenderTargetSetOutput(bot, GFX_BOTTOM, GFX_LEFT, DISPLAY_TRANSFER_FLAGS);
    consoleInit(GFX_TOP, NULL);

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
            // navegacion del panel superior
            if (down & KEY_DOWN) row = (row + 1) % ROW_COUNT;
            if (down & KEY_UP) row = (row + ROW_COUNT - 1) % ROW_COUNT;
            if (down & (KEY_LEFT | KEY_RIGHT)) {
                int dir = (down & KEY_RIGHT) ? 1 : -1;
                if (row == ROW_TOOL) tool = (tool + dir + TOOL_COUNT) % TOOL_COUNT;
                else if (row == ROW_MODE) {
                    harmony = (harmony + dir + HM_COUNT) % HM_COUNT;
                    genSwatches();
                } else if (row == ROW_PALETTE && paletteCount > 0)
                    paletteSel = (paletteSel + dir + paletteCount) % paletteCount;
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
            if ((down & KEY_Y) && row == ROW_PALETTE) deletePalette(paletteSel);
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

        drawTop();

        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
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
