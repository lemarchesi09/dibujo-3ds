#include <3ds.h>
#include <citro2d.h>
#include <math.h>

// Dibujo para Nintendo 3DS.
// Controles:
//   Stylus en la pantalla inferior: dibujar.
//   L / R (mientras el stylus esta apoyado): bajar / subir el grosor del trazo.
//   X / Y: siguiente / anterior color.
//   SELECT: borrar todo.
//   START: salir.

#define MAX_STAMPS 20000
#define RGB8(r, g, b) ((u32)(0xFF000000u | ((b) << 16) | ((g) << 8) | (r)))
#define DISPLAY_TRANSFER_FLAGS (GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) | GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) | GX_TRANSFER_NO_DPI(0))
#define MIN_WIDTH 1
#define MAX_WIDTH 24

typedef struct {
	s16 x, y;
	u8 size;
	u32 color;
} Stamp;

static Stamp stamps[MAX_STAMPS];
static int stampCount = 0;

static const u32 palette[] = {
	RGB8(0, 0, 0),
	RGB8(255, 255, 255),
	RGB8(230, 30, 30),
	RGB8(30, 160, 60),
	RGB8(30, 90, 230),
	RGB8(250, 200, 0),
	RGB8(150, 70, 200),
	RGB8(255, 130, 0),
};
#define PALETTE_N (sizeof(palette) / sizeof(palette[0]))

static void addStamp(int x, int y, int size, u32 color) {
	if (stampCount < MAX_STAMPS) {
		stamps[stampCount].x = (s16)x;
		stamps[stampCount].y = (s16)y;
		stamps[stampCount].size = (u8)size;
		stamps[stampCount].color = color;
		stampCount++;
	}
}

// Llena el espacio entre el punto anterior y el actual con sellos.
// El tamano usado es el vigente en este momento, asi que si cambias el
// grosor con el stylus apoyado, el trazo cambia desde ese punto en adelante.
static void strokeTo(int fromX, int fromY, int toX, int toY, int size, u32 color) {
	float dx = (float)(toX - fromX);
	float dy = (float)(toY - fromY);
	float dist = sqrtf(dx * dx + dy * dy);
	int spacing = size / 2;
	if (spacing < 1) spacing = 1;
	int steps = (int)(dist / spacing);
	if (steps < 1) {
		addStamp(toX, toY, size, color);
		return;
	}
	for (int i = 1; i <= steps; i++) {
		float t = (float)i / (float)steps;
		addStamp((int)(fromX + dx * t + 0.5f), (int)(fromY + dy * t + 0.5f), size, color);
	}
}

int main(int argc, char *argv[]) {
	gfxInitDefault();
	C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
	C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
	C2D_Prepare();

	C3D_RenderTarget *top = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
	C3D_RenderTargetSetOutput(top, GFX_TOP, GFX_LEFT, DISPLAY_TRANSFER_FLAGS);
	C3D_RenderTarget *bot = C3D_RenderTargetCreate(240, 320, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
	C3D_RenderTargetSetOutput(bot, GFX_BOTTOM, GFX_LEFT, DISPLAY_TRANSFER_FLAGS);

	int width = 4;
	int colorIdx = 0;
	bool wasTouching = false;
	int lastX = 0, lastY = 0;

	while (aptMainLoop()) {
		hidScanInput();
		u32 down = hidKeysDown();
		u32 held = hidKeysHeld();

		if (down & KEY_START) break;
		if (down & KEY_SELECT) stampCount = 0;
		if (down & KEY_R && width < MAX_WIDTH) width++;
		if (down & KEY_L && width > MIN_WIDTH) width--;
		if (down & KEY_X) colorIdx = (colorIdx + 1) % PALETTE_N;
		if (down & KEY_Y) colorIdx = (colorIdx + PALETTE_N - 1) % PALETTE_N;

		bool touching = (held & KEY_TOUCH) != 0;
		if (touching) {
			touchPosition t;
			hidTouchRead(&t);
			int x = t.px, y = t.py;
			if (!wasTouching) {
				addStamp(x, y, width, palette[colorIdx]);
			} else {
				strokeTo(lastX, lastY, x, y, width, palette[colorIdx]);
			}
			lastX = x;
			lastY = y;
		}
		wasTouching = touching;

		C3D_FrameBegin(C3D_FRAME_SYNCDRAW);

		C2D_TargetClear(bot, RGB8(245, 245, 245));
		C2D_SceneBegin(bot);
		for (int i = 0; i < stampCount; i++) {
			Stamp s = stamps[i];
			float half = s.size / 2.0f;
			C2D_DrawRectSolid(s.x - half, s.y - half, 0, s.size, s.size, s.color);
		}

		// Pantalla superior: indicadores de grosor y color actual.
		C2D_TargetClear(top, RGB8(20, 20, 30));
		C2D_SceneBegin(top);
		C2D_DrawRectSolid(20, 100, 0, width * 12, 20, RGB8(255, 255, 255));
		C2D_DrawRectSolid(20, 140, 0, 60, 60, palette[colorIdx]);

		C3D_FrameEnd(0);
	}

	C2D_Fini();
	C3D_Fini();
	gfxExit();
	return 0;
}
