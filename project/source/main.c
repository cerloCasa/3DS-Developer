// Hello 3DS - esempio minimo con citro2d.
//
// Schermo superiore: titolo e un quadrato da muovere.
// Schermo inferiore: comandi e posizione del quadrato.
//
// Comandi:
//   Circle Pad / D-Pad  muovi il quadrato
//   A                   cambia colore
//   START               esci

#include <3ds.h>
#include <citro2d.h>
#include <stdio.h>

#define TOP_WIDTH    400
#define TOP_HEIGHT   240
#define SQUARE_SIZE  32.0f
#define DPAD_SPEED   3.0f

static float clampf(float v, float min, float max)
{
	if (v < min) return min;
	if (v > max) return max;
	return v;
}

int main(void)
{
	gfxInitDefault();
	C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
	C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
	C2D_Prepare();

	C3D_RenderTarget* top    = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
	C3D_RenderTarget* bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);

	// Testi fissi: preparati una volta sola.
	C2D_TextBuf staticBuf  = C2D_TextBufNew(256);
	C2D_TextBuf dynamicBuf = C2D_TextBufNew(64);
	C2D_Text title, help;
	C2D_TextParse(&title, staticBuf, "Hello 3DS!");
	C2D_TextParse(&help, staticBuf,
		"Circle Pad / D-Pad: muovi\n"
		"A: cambia colore\n"
		"START: esci");
	C2D_TextOptimize(&title);
	C2D_TextOptimize(&help);

	const u32 background = C2D_Color32(0x1E, 0x22, 0x2E, 0xFF);
	const u32 white      = C2D_Color32(0xFF, 0xFF, 0xFF, 0xFF);
	const u32 grey       = C2D_Color32(0x9A, 0xA0, 0xB0, 0xFF);
	const u32 colors[]   = {
		C2D_Color32(0xE5, 0x48, 0x4D, 0xFF), // rosso
		C2D_Color32(0x3E, 0xA6, 0xFF, 0xFF), // blu
		C2D_Color32(0x4C, 0xC3, 0x6A, 0xFF), // verde
		C2D_Color32(0xFF, 0xC1, 0x3B, 0xFF), // giallo
	};
	const int colorCount = sizeof(colors) / sizeof(colors[0]);

	float x = (TOP_WIDTH - SQUARE_SIZE) / 2.0f;
	float y = (TOP_HEIGHT - SQUARE_SIZE) / 2.0f;
	int color = 0;

	while (aptMainLoop())
	{
		hidScanInput();
		u32 down = hidKeysDown();
		u32 held = hidKeysHeld();

		if (down & KEY_START)
			break;
		if (down & KEY_A)
			color = (color + 1) % colorCount;

		// Circle Pad: valori circa da -156 a +156, asse Y verso l'alto.
		circlePosition pad;
		hidCircleRead(&pad);
		float dx = pad.dx / 40.0f;
		float dy = -pad.dy / 40.0f;

		if (held & KEY_DLEFT)  dx -= DPAD_SPEED;
		if (held & KEY_DRIGHT) dx += DPAD_SPEED;
		if (held & KEY_DUP)    dy -= DPAD_SPEED;
		if (held & KEY_DDOWN)  dy += DPAD_SPEED;

		x = clampf(x + dx, 0.0f, TOP_WIDTH - SQUARE_SIZE);
		y = clampf(y + dy, 0.0f, TOP_HEIGHT - SQUARE_SIZE);

		// Testo dinamico: ricreato a ogni frame.
		char line[32];
		snprintf(line, sizeof(line), "X: %3d   Y: %3d", (int)x, (int)y);
		C2D_TextBufClear(dynamicBuf);
		C2D_Text position;
		C2D_TextParse(&position, dynamicBuf, line);
		C2D_TextOptimize(&position);

		C3D_FrameBegin(C3D_FRAME_SYNCDRAW);

		C2D_TargetClear(top, background);
		C2D_SceneBegin(top);
		C2D_DrawText(&title, C2D_WithColor | C2D_AlignCenter, TOP_WIDTH / 2.0f, 12.0f, 0.0f, 1.0f, 1.0f, white);
		C2D_DrawRectSolid(x, y, 0.0f, SQUARE_SIZE, SQUARE_SIZE, colors[color]);

		C2D_TargetClear(bottom, background);
		C2D_SceneBegin(bottom);
		C2D_DrawText(&help, C2D_WithColor, 12.0f, 12.0f, 0.0f, 0.6f, 0.6f, white);
		C2D_DrawText(&position, C2D_WithColor, 12.0f, 208.0f, 0.0f, 0.6f, 0.6f, grey);

		C3D_FrameEnd(0);
	}

	C2D_TextBufDelete(dynamicBuf);
	C2D_TextBufDelete(staticBuf);
	C2D_Fini();
	C3D_Fini();
	gfxExit();
	return 0;
}
