/**
 * Nixie Tube Clock — App 5 for M5Stack Tab 5 Adventure
 *
 * Displays the current time using artwork-based nixie tubes.
 * Loads a backdrop and digit sprites from the SD card.
 * Features:
 *   - Full-screen steampunk backdrop with 6 tube slots
 *   - Neon-glow digit sprites (0-9) composited at runtime
 *   - Colon separators built into the backdrop
 *   - Smooth digit crossfade transitions
 *   - Diagonal light sweep animation
 */

#include "app.h"
#include <time.h>
#include <math.h>

// ═══════════ Layout — tube centres on the 1280×720 backdrop ═══
// Measured from the backdrop dark regions
static const int kTubeCount = 6;
static const int kTubeCX[6] = { 190, 364, 551, 724, 915, 1094 };
static const int kDigitW    = 74;    // sprite width
static const int kDigitH    = 420;   // sprite height
// Vertical centre of the tube interior (~y 150–570)
static const int kDigitTopY = 150;

// ═══════════ Light sweep constants ═══════════════════════
static const float kSweepSpeed  = 120.f;  // pixels per second
static const int   kSweepWidth  = 180;    // width of the light band
static const float kSweepAlpha  = 0.08f;  // max brightness of sweep

// ═══════════ Asset data in PSRAM ═════════════════════════
static uint8_t* s_backdropBuf  = nullptr;
static size_t   s_backdropSize = 0;

static uint8_t* s_digitBuf[10]  = {};
static size_t   s_digitSize[10] = {};

// ═══════════ Canvas & animation state ════════════════════
static M5Canvas s_canvas(&M5.Display);
static bool     s_canvasReady  = false;
static bool     s_assetsLoaded = false;
static int      SW, SH;

// Per-tube state for crossfade transitions
struct NxTubeState {
  int   curDigit;
  int   prevDigit;
  float transition;  // 0→showing prev, 1→showing cur
};
static NxTubeState s_tubes[kTubeCount];

static unsigned long s_lastFrame = 0;
static float s_time       = 0;
static float s_sweepPos   = 0;   // current sweep position
static bool  s_firstDraw  = true;

// ═══════════ Helpers ═════════════════════════════════════

static void ensureCanvas() {
  if (s_canvasReady) return;
  SW = M5.Display.width();
  SH = M5.Display.height();
  s_canvas.setColorDepth(16);
  s_canvas.setPsram(true);
  if (!s_canvas.createSprite(SW, SH)) {
    s_canvas.setPsram(false);
    s_canvas.createSprite(SW, SH);
  }
  s_canvasReady = true;
}

// Load a file from SD into a PSRAM buffer.  Returns size, 0 on failure.
static size_t loadFileToPS(const char* path, uint8_t*& outBuf) {
  File f = SD_MMC.open(path);
  if (!f) { Serial.printf("NixieClock: cannot open %s\n", path); return 0; }
  size_t sz = f.size();
  outBuf = (uint8_t*)heap_caps_malloc(sz, MALLOC_CAP_SPIRAM);
  if (!outBuf) { f.close(); Serial.printf("NixieClock: PSRAM alloc fail %u\n", (unsigned)sz); return 0; }
  f.read(outBuf, sz);
  f.close();
  return sz;
}

static void loadAssets() {
  if (s_assetsLoaded) return;
  // Backdrop
  s_backdropSize = loadFileToPS("/clock/backdrop.png", s_backdropBuf);
  // Digit sprites 0-9
  int ok = 0;
  for (int d = 0; d < 10; d++) {
    char path[40];
    snprintf(path, sizeof path, "/clock/digit_%d.png", d);
    s_digitSize[d] = loadFileToPS(path, s_digitBuf[d]);
    if (s_digitSize[d]) ok++;
  }
  s_assetsLoaded = true;
  Serial.printf("NixieClock assets: backdrop=%u, digits=%d/10\n",
                (unsigned)s_backdropSize, ok);
}

// ═══════════ Public API ══════════════════════════════════

void initNixieClock() {
  for (int i = 0; i < kTubeCount; i++) {
    s_tubes[i].curDigit   = 0;
    s_tubes[i].prevDigit  = -1;
    s_tubes[i].transition = 1.0f;
  }
  s_firstDraw = true;
  s_lastFrame = millis();
}

void drawNixieClock() {
  ensureCanvas();
  loadAssets();

  unsigned long now = millis();
  float dt = (now - s_lastFrame) / 1000.f;
  if (dt > 0.1f) dt = 0.1f;
  s_lastFrame = now;
  s_time += dt;

  // ── Current time ──
  struct tm ti;
  time_t t = time(nullptr);
  localtime_r(&t, &ti);

  int digits[6] = {
    ti.tm_hour / 10, ti.tm_hour % 10,
    ti.tm_min  / 10, ti.tm_min  % 10,
    ti.tm_sec  / 10, ti.tm_sec  % 10
  };

  // ── Update digit transitions ──
  for (int i = 0; i < kTubeCount; i++) {
    if (digits[i] != s_tubes[i].curDigit) {
      s_tubes[i].prevDigit  = s_tubes[i].curDigit;
      s_tubes[i].curDigit   = digits[i];
      s_tubes[i].transition = 0.0f;
    }
    if (s_tubes[i].transition < 1.0f) {
      s_tubes[i].transition += dt * 3.0f;
      if (s_tubes[i].transition > 1.0f) s_tubes[i].transition = 1.0f;
    }
  }

  // ── Draw backdrop ──
  if (s_backdropBuf) {
    s_canvas.drawPng(s_backdropBuf, s_backdropSize, 0, 0);
  } else {
    s_canvas.fillSprite(TFT_BLACK);
  }

  // ── Draw digits ──
  for (int i = 0; i < kTubeCount; i++) {
    int d = s_tubes[i].curDigit;
    int dx = kTubeCX[i] - kDigitW / 2;
    int dy = kDigitTopY;

    if (d >= 0 && d <= 9 && s_digitBuf[d] && s_digitSize[d]) {
      s_canvas.drawPng(s_digitBuf[d], s_digitSize[d], dx, dy);
    }
  }

  // ── Light sweep effect ──
  // A diagonal band of warm light that slowly glides across the screen
  s_sweepPos += dt * kSweepSpeed;
  float sweepRange = (float)(SW + SH);  // diagonal travel distance
  if (s_sweepPos > sweepRange + 400.f) s_sweepPos = -kSweepWidth - 400.f;

  for (int band = 0; band < kSweepWidth; band++) {
    float bandCenter = s_sweepPos + band;
    // Triangle falloff from centre of sweep band
    float dist = fabsf((float)band - kSweepWidth / 2.f) / (kSweepWidth / 2.f);
    float intensity = (1.f - dist * dist) * kSweepAlpha;
    if (intensity <= 0.002f) continue;

    // Diagonal line: x + y = bandCenter
    // Draw only the visible segment
    int yStart = fmaxf(0, bandCenter - SW);
    int yEnd   = fminf(SH - 1, bandCenter);
    for (int y = yStart; y <= yEnd; y++) {
      int x = (int)(bandCenter - y);
      if (x < 0 || x >= SW) continue;
      // Additive warm-white tint
      uint16_t existing = s_canvas.readPixel(x, y);
      int r5 = (existing >> 11) & 0x1F;
      int g6 = (existing >> 5)  & 0x3F;
      int b5 =  existing        & 0x1F;
      int addR = (int)(31 * intensity);
      int addG = (int)(50 * intensity);  // slightly warm tint
      int addB = (int)(20 * intensity);
      r5 = (r5 + addR > 31) ? 31 : r5 + addR;
      g6 = (g6 + addG > 63) ? 63 : g6 + addG;
      b5 = (b5 + addB > 31) ? 31 : b5 + addB;
      s_canvas.drawPixel(x, y, (r5 << 11) | (g6 << 5) | b5);
    }
  }

  // ── Back button hint (lower-right corner) ──
  {
    int bx = SW - 60;
    int by = SH - 36;
    s_canvas.setFont(&fonts::FreeSans9pt7b);
    s_canvas.setTextDatum(middle_center);
    s_canvas.setTextColor(0x6B4D);  // dim warm gray in RGB565
    s_canvas.drawString("\xe2\x86\x90", bx + 22, by + 14);
  }

  // ── Push to display ──
  s_canvas.pushSprite(0, 0);
}
