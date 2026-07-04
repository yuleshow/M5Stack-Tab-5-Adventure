/**
 * Sky Simulator — Sub-app under Toys
 *
 * Realistic 24-hour sky with Milky Way band, real star colors/magnitudes,
 * shooting stars, sun/moon, and proper twilight. Full cycle in ~3 minutes.
 */

#include "app.h"
#include <math.h>

// ═══════════ Constants ═══════════════════════════════════
static const float kTimeScale  = 480.f;  // 24h → 180s
static const int   kHorizonY   = 620;    // low horizon for more sky
static const int   kSunR       = 36;
static const int   kMoonR      = 26;
static constexpr float PI_F    = 3.14159265f;
static constexpr float DEG2RAD = PI_F / 180.f;

// ═══════════ State ═══════════════════════════════════════
static M5Canvas s_canvas(&M5.Display);
static bool     s_canvasReady = false;
static int      SW, SH;

static float    s_simHour = 21.0f;   // start at night to show Milky Way
static unsigned long s_lastMs = 0;

// ── Bright stars (RA hours, Dec degrees, magnitude, color temp K) ──
struct CatStar {
  float ra;      // right ascension 0–24 h
  float dec;     // declination −90 to +90 deg
  float mag;     // apparent magnitude (lower = brighter)
  uint32_t col;  // RGB888 tint
};

// ~70 brightest stars visible from ~30°N latitude
static const CatStar kCatalog[] = {
  // name             RA      Dec    Mag    Color
  /* Sirius      */ {  6.75f, -16.7f, -1.46f, 0xCAD7FF },
  /* Canopus     */ {  6.40f, -52.7f,  -0.7f, 0xFFF4E8 },
  /* Arcturus    */ { 14.26f,  19.2f,  -0.05f,0xFFBB66 },
  /* Vega        */ { 18.62f,  38.8f,   0.03f,0xCAD7FF },
  /* Capella     */ {  5.28f,  46.0f,   0.08f,0xFFE0A0 },
  /* Rigel       */ {  5.24f,  -8.2f,   0.18f,0xB3CDFF },
  /* Procyon     */ {  7.66f,   5.2f,   0.34f,0xFFF4E8 },
  /* Betelgeuse  */ {  5.92f,   7.4f,   0.42f,0xFF7744 },
  /* Altair      */ { 19.85f,   8.9f,   0.76f,0xF8F7FF },
  /* Aldebaran   */ {  4.60f,  16.5f,   0.87f,0xFFAA44 },
  /* Spica       */ { 13.42f, -11.2f,   0.98f,0xAABBFF },
  /* Antares     */ { 16.49f, -26.4f,   1.06f,0xFF6633 },
  /* Pollux      */ {  7.76f,  28.0f,   1.16f,0xFFCC77 },
  /* Fomalhaut   */ { 22.96f, -29.6f,   1.17f,0xF8F7FF },
  /* Deneb       */ { 20.69f,  45.3f,   1.25f,0xF8F7FF },
  /* Regulus     */ { 10.14f,  12.0f,   1.36f,0xBBCCFF },
  /* Castor      */ {  7.58f,  31.9f,   1.58f,0xF8F7FF },
  /* Bellatrix   */ {  5.42f,   6.3f,   1.64f,0xBBCCFF },
  /* Alnilam     */ {  5.60f,  -1.2f,   1.69f,0xBBCCFF },
  /* Alnitak     */ {  5.68f,  -1.9f,   1.74f,0xAABBFF },
  /* Mintaka     */ {  5.53f,  -0.3f,   2.25f,0xBBCCFF },
  /* Saiph       */ {  5.80f,  -9.7f,   2.07f,0xBBCCFF },
  /* Dubhe       */ { 11.06f,  61.8f,   1.81f,0xFFCC77 },
  /* Merak       */ { 11.02f,  56.4f,   2.34f,0xF8F7FF },
  /* Phecda      */ { 11.90f,  53.7f,   2.44f,0xF8F7FF },
  /* Megrez      */ { 12.26f,  57.0f,   3.32f,0xF8F7FF },
  /* Alioth      */ { 12.90f,  55.9f,   1.76f,0xF8F7FF },
  /* Mizar       */ { 13.40f,  54.9f,   2.23f,0xF8F7FF },
  /* Alkaid      */ { 13.79f,  49.3f,   1.85f,0xBBCCFF },
  /* Polaris     */ {  2.53f,  89.3f,   1.97f,0xFFEE88 },
  /* Denebola    */ { 11.82f,  14.6f,   2.14f,0xF8F7FF },
  /* Alpheratz   */ {  0.14f,  29.1f,   2.07f,0xBBCCFF },
  /* Mirach      */ {  1.16f,  35.6f,   2.07f,0xFFAA44 },
  /* Almach      */ {  2.07f,  42.3f,   2.10f,0xFFCC77 },
  /* Hamal       */ {  2.12f,  23.5f,   2.01f,0xFFCC77 },
  /* Mira        */ {  2.32f,  -3.0f,   2.00f,0xFF7744 },
  /* Algol       */ {  3.14f,  40.9f,   2.09f,0xBBCCFF },
  /* Pleiades c  */ {  3.79f,  24.1f,   2.85f,0xBBCCFF },
  /* Elnath      */ {  5.44f,  28.6f,   1.65f,0xBBCCFF },
  /* Alhena      */ {  6.63f,  16.4f,   1.93f,0xF8F7FF },
  /* Adhara      */ {  6.98f, -29.0f,   1.50f,0xBBCCFF },
  /* Wezen       */ {  7.14f, -26.4f,   1.83f,0xFFEE88 },
  /* Aludra      */ {  7.40f, -29.3f,   2.45f,0xBBCCFF },
  /* Alphard     */ {  9.46f,  -8.7f,   1.99f,0xFFAA44 },
  /* Cor Caroli  */ { 12.93f,  38.3f,   2.89f,0xF8F7FF },
  /* Zuben'ubi   */ { 14.85f, -16.0f,   2.75f,0xF8F7FF },
  /* Zuben'sch   */ { 15.28f,  -9.4f,   2.61f,0xBBCCFF },
  /* Kochab      */ { 14.85f,  74.2f,   2.07f,0xFFAA44 },
  /* Unukalhai   */ { 15.74f,   6.4f,   2.63f,0xFFCC77 },
  /* Rasalhague  */ { 17.58f,  12.6f,   2.08f,0xF8F7FF },
  /* Shaula      */ { 17.56f, -37.1f,   1.62f,0xBBCCFF },
  /* Rasalgethi  */ { 17.24f,  14.4f,   2.78f,0xFF7744 },
  /* Eltanin     */ { 17.94f,  51.5f,   2.24f,0xFFAA44 },
  /* Kaus Austr  */ { 18.40f, -34.4f,   1.79f,0xBBCCFF },
  /* Nunki       */ { 18.92f, -26.3f,   2.05f,0xBBCCFF },
  /* Sadr        */ { 20.37f,  40.3f,   2.23f,0xFFEE88 },
  /* Albireo     */ { 19.51f,  27.9f,   3.05f,0xFFAA44 },
  /* Enif        */ { 21.74f,   9.9f,   2.38f,0xFFAA44 },
  /* Markab      */ { 23.08f,  15.2f,   2.49f,0xBBCCFF },
  /* Scheat      */ { 23.06f,  28.1f,   2.44f,0xFF7744 },
  /* Algenib     */ {  0.22f,  15.2f,   2.83f,0xBBCCFF },
  /* Schedar     */ {  0.68f,  56.5f,   2.24f,0xFFAA44 },
  /* Caph        */ {  0.15f,  59.2f,   2.28f,0xF8F7FF },
  /* Diphda      */ {  0.73f, -18.0f,   2.04f,0xFFAA44 },
  /* Achernar    */ {  1.63f, -57.2f,   0.45f,0xBBCCFF },
};
static const int kCatCount = sizeof(kCatalog) / sizeof(kCatalog[0]);

// ── Screen-projected stars (computed once per init) ──
struct ProjStar {
  float angle;     // angle around celestial pole (radians)
  float radius;    // distance from pole in screen pixels
  uint8_t size;    // 1–3 px
  uint16_t color;  // RGB565
};
static ProjStar s_projStars[sizeof(kCatalog) / sizeof(kCatalog[0])];

// ── Milky Way dots ──
static const int kMWDots = 2800;
struct MWDot {
  float angle;
  float radius;
  uint8_t brightness;
};
static MWDot* s_mwDots = nullptr;

// ── Background dim stars ──
static const int kDimStars = 400;
struct DimStar {
  float angle;
  float radius;
  uint8_t brightness;
};
static DimStar s_dimStars[kDimStars];

// ── Shooting stars ──
struct Meteor {
  float x, y;
  float vx, vy;
  float life;      // seconds remaining
  float maxLife;
  bool active;
};
static const int kMaxMeteors = 3;
static Meteor s_meteors[kMaxMeteors];
static float  s_nextMeteor = 0;  // seconds until next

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

static uint32_t lerpColor(uint32_t a, uint32_t b, float t) {
  if (t <= 0) return a;
  if (t >= 1) return b;
  int ra = (a >> 16) & 0xFF, ga = (a >> 8) & 0xFF, ba = a & 0xFF;
  int rb = (b >> 16) & 0xFF, gb = (b >> 8) & 0xFF, bb = b & 0xFF;
  int r = ra + (int)((rb - ra) * t);
  int g = ga + (int)((gb - ga) * t);
  int bl = ba + (int)((bb - ba) * t);
  return ((r & 0xFF) << 16) | ((g & 0xFF) << 8) | (bl & 0xFF);
}

static uint16_t to565(uint32_t c) {
  return (((c >> 19) & 0x1F) << 11) | (((c >> 10) & 0x3F) << 5) | ((c >> 3) & 0x1F);
}

// Dim an RGB565 color by factor 0–1
static uint16_t dimColor565(uint16_t c, float f) {
  if (f <= 0) return 0;
  if (f >= 1) return c;
  int r = ((c >> 11) & 0x1F);
  int g = ((c >> 5) & 0x3F);
  int b = (c & 0x1F);
  r = (int)(r * f);
  g = (int)(g * f);
  b = (int)(b * f);
  return (r << 11) | (g << 5) | b;
}

// Simple hash for procedural noise
static uint32_t hashU(uint32_t x) {
  x = ((x >> 16) ^ x) * 0x45d9f3bU;
  x = ((x >> 16) ^ x) * 0x45d9f3bU;
  x = (x >> 16) ^ x;
  return x;
}

// ── Observing latitude (30°N — good Milky Way visibility) ──
static const float kLat = 30.f * DEG2RAD;

// Convert RA/Dec + hour → screen x,y  (returns false if below horizon)
// Uses simple stereographic projection centered on zenith
static bool projectStar(float ra, float dec, float lst,
                         float& sx, float& sy) {
  // Hour angle
  float ha = (lst - ra) * (PI_F / 12.f);  // hours → radians

  // Equatorial → horizontal
  float sinDec = sinf(dec * DEG2RAD);
  float cosDec = cosf(dec * DEG2RAD);
  float sinLat = sinf(kLat);
  float cosLat = cosf(kLat);

  float alt = asinf(sinDec * sinLat + cosDec * cosLat * cosf(ha));
  if (alt < -0.05f) return false;  // below horizon

  float cosAlt = cosf(alt);
  float sinAz  = -sinf(ha) * cosDec / (cosAlt + 1e-6f);
  float cosAz  = (sinDec - sinf(alt) * sinLat) / (cosAlt * cosLat + 1e-6f);
  float az     = atan2f(sinAz, cosAz);

  // Map alt/az to screen: zenith at center-top, horizon at kHorizonY
  float r = (1.f - alt / (PI_F / 2.f)) * (float)kHorizonY * 0.85f;
  // az: 0 = north (top of screen looking north)
  // We show south-facing, so rotate 180°
  float screenAz = az + PI_F;
  sx = (float)(SW / 2) + r * sinf(screenAz);
  sy = 40.f + r * cosf(screenAz);  // offset from top

  return (sx >= -20 && sx < SW + 20 && sy >= -20 && sy < kHorizonY + 10);
}

// ── Sky color keyframes ──
struct SkyKey { float hour; uint32_t top; uint32_t horizon; };
static const SkyKey kSkyKeys[] = {
  {  0.0f, 0x050510, 0x080818 },
  {  4.5f, 0x050510, 0x080818 },
  {  5.0f, 0x0A0820, 0x1A1028 },
  {  5.5f, 0x101030, 0x401830 },
  {  6.0f, 0x1A1040, 0xDD5520 },
  {  6.3f, 0x2040A0, 0xFFAA40 },
  {  7.0f, 0x3080D0, 0xFFDD90 },
  {  8.5f, 0x4098F0, 0x80C0F0 },
  { 12.0f, 0x2080FF, 0x60B0FF },
  { 15.0f, 0x3080E0, 0x70B8F0 },
  { 17.0f, 0x4070C0, 0xFFCC60 },
  { 17.8f, 0x351060, 0xFF5515 },
  { 18.3f, 0x200840, 0xBB3020 },
  { 19.0f, 0x100820, 0x201028 },
  { 20.0f, 0x080615, 0x0A0818 },
  { 21.0f, 0x050510, 0x080818 },
  { 24.0f, 0x050510, 0x080818 },
};
static const int kSkyKeyCount = sizeof(kSkyKeys) / sizeof(kSkyKeys[0]);

static void getSkyColors(float hour, uint32_t& topOut, uint32_t& horizOut) {
  while (hour >= 24.f) hour -= 24.f;
  while (hour <  0.f)  hour += 24.f;
  for (int i = 0; i < kSkyKeyCount - 1; i++) {
    if (hour >= kSkyKeys[i].hour && hour < kSkyKeys[i + 1].hour) {
      float t = (hour - kSkyKeys[i].hour) / (kSkyKeys[i + 1].hour - kSkyKeys[i].hour);
      topOut   = lerpColor(kSkyKeys[i].top, kSkyKeys[i + 1].top, t);
      horizOut = lerpColor(kSkyKeys[i].horizon, kSkyKeys[i + 1].horizon, t);
      return;
    }
  }
  topOut = kSkyKeys[0].top; horizOut = kSkyKeys[0].horizon;
}

// Night darkness factor: 1.0 = full dark, 0.0 = full day
static float nightFactor(float hour) {
  if (hour < 5.f)   return 1.f;
  if (hour < 6.5f)  return 1.f - (hour - 5.f) / 1.5f;
  if (hour < 18.f)  return 0.f;
  if (hour < 19.5f) return (hour - 18.f) / 1.5f;
  return 1.f;
}

// ═══════════ Drawing ═════════════════════════════════════

static void drawSkyGradient(float hour) {
  uint32_t topC, horizC;
  getSkyColors(hour, topC, horizC);

  for (int y = 0; y < kHorizonY; y++) {
    float t = (float)y / (float)kHorizonY;
    t = t * t;  // curve: more zenith, compressed horizon
    s_canvas.drawFastHLine(0, y, SW, to565(lerpColor(topC, horizC, t)));
  }
  // Ground — very dark
  for (int y = kHorizonY; y < SH; y++) {
    float t = (float)(y - kHorizonY) / (float)(SH - kHorizonY);
    s_canvas.drawFastHLine(0, y, SW, to565(lerpColor(0x0C0C06, 0x060604, t)));
  }
}

static void drawMilkyWay(float lst, float nf) {
  if (nf < 0.05f || !s_mwDots) return;

  for (int i = 0; i < kMWDots; i++) {
    MWDot& d = s_mwDots[i];
    // The MW dots are stored as galactic-like RA/Dec offsets
    // around the MW center line. Rotate with LST.
    float ra  = d.angle;  // stored as RA hours
    float dec = d.radius; // stored as Dec degrees
    float sx, sy;
    if (!projectStar(ra, dec, lst, sx, sy)) continue;

    float twinkle = 0.7f + 0.3f * sinf(lst * 50.f + i * 0.37f);
    uint8_t b = (uint8_t)(d.brightness * nf * twinkle);
    if (b < 6) continue;

    // Milky Way has a warm white / slight blue-white tint
    uint8_t r8 = b;
    uint8_t g8 = (uint8_t)(b * 0.95f);
    uint8_t b8 = (uint8_t)(b * 1.0f);
    uint16_t c = ((r8 >> 3) << 11) | ((g8 >> 2) << 5) | (b8 >> 3);
    s_canvas.drawPixel((int)sx, (int)sy, c);
  }
}

static void drawCatalogStars(float lst, float nf) {
  if (nf < 0.02f) return;

  for (int i = 0; i < kCatCount; i++) {
    const CatStar& cs = kCatalog[i];
    float sx, sy;
    if (!projectStar(cs.ra, cs.dec, lst, sx, sy)) continue;

    // Magnitude → brightness: mag -1.5 → 255, mag 3.5 → 30
    float bright = 255.f - (cs.mag + 1.5f) * 45.f;
    if (bright < 20) bright = 20;
    if (bright > 255) bright = 255;

    // Twinkle
    float twinkle = 0.75f + 0.25f * sinf(lst * 80.f + i * 2.31f);
    bright *= twinkle * nf;
    if (bright < 5) continue;

    float f = bright / 255.f;
    uint16_t c = dimColor565(to565(cs.col), f);

    int ix = (int)sx, iy = (int)sy;
    s_canvas.drawPixel(ix, iy, c);

    // Bright stars: cross pattern
    if (bright > 140) {
      uint16_t dim = dimColor565(c, 0.4f);
      s_canvas.drawPixel(ix - 1, iy, dim);
      s_canvas.drawPixel(ix + 1, iy, dim);
      s_canvas.drawPixel(ix, iy - 1, dim);
      s_canvas.drawPixel(ix, iy + 1, dim);
    }
    // Very bright: larger glow
    if (bright > 200) {
      uint16_t vdim = dimColor565(c, 0.15f);
      s_canvas.drawPixel(ix - 2, iy, vdim);
      s_canvas.drawPixel(ix + 2, iy, vdim);
      s_canvas.drawPixel(ix, iy - 2, vdim);
      s_canvas.drawPixel(ix, iy + 2, vdim);
    }
  }
}

static void drawDimStars(float lst, float nf) {
  if (nf < 0.05f) return;
  for (int i = 0; i < kDimStars; i++) {
    DimStar& d = s_dimStars[i];
    float sx, sy;
    if (!projectStar(d.angle, d.radius, lst, sx, sy)) continue;
    float twinkle = 0.5f + 0.5f * sinf(lst * 120.f + i * 1.13f);
    uint8_t b = (uint8_t)(d.brightness * nf * twinkle);
    if (b < 4) continue;
    uint16_t c = ((b >> 3) << 11) | ((b >> 2) << 5) | (b >> 3);
    s_canvas.drawPixel((int)sx, (int)sy, c);
  }
}

static void drawSun(float hour) {
  if (hour < 5.5f || hour > 18.5f) return;
  float frac = (hour - 5.5f) / 13.f;
  float sx = SW * 0.1f + frac * SW * 0.8f;
  float sy = kHorizonY - sinf(frac * PI_F) * (kHorizonY - 60);
  if (sy > kHorizonY) return;

  // Glow rings
  for (int r = kSunR + 50; r > kSunR; r -= 2) {
    float a = (float)(kSunR + 50 - r) / 50.f;
    uint32_t gc = (hour < 7.f || hour > 17.f)
      ? lerpColor(0x000000, 0xFF6020, a * 0.35f)
      : lerpColor(0x000000, 0xFFFF60, a * 0.25f);
    s_canvas.drawCircle((int)sx, (int)sy, r, to565(gc));
  }
  uint32_t sunCol = (hour < 7.f || hour > 17.f) ? 0xFF8030 : 0xFFEE60;
  s_canvas.fillCircle((int)sx, (int)sy, kSunR, to565(sunCol));
  s_canvas.fillCircle((int)sx, (int)sy, kSunR * 2 / 3, to565(0xFFFFC0));
}

static void drawMoon(float hour) {
  bool vis = (hour >= 19.5f || hour <= 4.5f);
  if (!vis) return;
  float mh = hour >= 19.5f ? hour - 19.5f : hour + 4.5f;
  float frac = mh / 9.f;
  float mx = SW * 0.1f + frac * SW * 0.8f;
  float my = kHorizonY - sinf(frac * PI_F) * (kHorizonY - 100);
  if (my > kHorizonY) return;

  for (int r = kMoonR + 25; r > kMoonR; r -= 2) {
    float a = (float)(kMoonR + 25 - r) / 25.f;
    s_canvas.drawCircle((int)mx, (int)my, r, to565(lerpColor(0x000000, 0x303060, a * 0.25f)));
  }
  s_canvas.fillCircle((int)mx, (int)my, kMoonR, to565(0xDDDDEE));
  s_canvas.fillCircle((int)mx + 8, (int)my - 4, kMoonR - 3, to565(0x0A0A20));
}

static void drawMeteors(float dt, float nf) {
  if (nf < 0.3f) return;

  // Spawn timer
  s_nextMeteor -= dt;
  if (s_nextMeteor <= 0) {
    // Find inactive slot
    for (int i = 0; i < kMaxMeteors; i++) {
      if (!s_meteors[i].active) {
        Meteor& m = s_meteors[i];
        m.x  = random(100, SW - 100);
        m.y  = random(30, kHorizonY / 2);
        float angle = (random(20, 70)) * DEG2RAD;
        float speed = random(600, 1200);
        m.vx = cosf(angle) * speed * (random(0, 2) ? 1.f : -1.f);
        m.vy = sinf(angle) * speed;
        m.maxLife = 0.25f + random(0, 100) / 200.f;
        m.life = m.maxLife;
        m.active = true;
        break;
      }
    }
    s_nextMeteor = 3.f + random(0, 800) / 100.f;  // 3–11 seconds
  }

  // Draw active meteors
  for (int i = 0; i < kMaxMeteors; i++) {
    Meteor& m = s_meteors[i];
    if (!m.active) continue;
    m.life -= dt;
    if (m.life <= 0 || m.x < -10 || m.x > SW + 10 || m.y > kHorizonY) {
      m.active = false;
      continue;
    }
    // Trail: 5 fading dots behind
    float fade = m.life / m.maxLife;
    for (int t = 0; t < 8; t++) {
      float tx = m.x - m.vx * dt * t * 1.5f;
      float ty = m.y - m.vy * dt * t * 1.5f;
      float tf = fade * (1.f - t / 8.f) * nf;
      uint8_t b = (uint8_t)(255 * tf);
      if (b < 4) continue;
      uint16_t c = ((b >> 3) << 11) | ((b >> 2) << 5) | (b >> 3);
      s_canvas.drawPixel((int)tx, (int)ty, c);
      if (t == 0) {
        // Bright head
        s_canvas.drawPixel((int)tx + 1, (int)ty, c);
        s_canvas.drawPixel((int)tx, (int)ty + 1, c);
      }
    }
    m.x += m.vx * dt;
    m.y += m.vy * dt;
  }
}

static void drawHorizonGlow(float hour) {
  // Subtle atmospheric glow near horizon at night
  float nf = nightFactor(hour);
  if (nf < 0.1f) return;

  // Very faint green/brown airglow
  for (int y = kHorizonY - 40; y < kHorizonY; y++) {
    float t = (float)(y - (kHorizonY - 40)) / 40.f;
    uint8_t g = (uint8_t)(8 * t * nf);
    uint8_t r = (uint8_t)(4 * t * nf);
    if (g < 2 && r < 2) continue;
    uint16_t c = ((r >> 3) << 11) | ((g >> 2) << 5) | 0;
    for (int x = 0; x < SW; x += 2) {
      s_canvas.drawPixel(x, y, c);
    }
  }
}

static void drawGroundSilhouette() {
  uint16_t gnd = to565(0x040404);
  // Gentle rolling hills + scattered trees
  for (int x = 0; x < SW; x++) {
    uint32_t h1 = hashU(x * 3 + 7);
    uint32_t h2 = hashU(x / 8 + 100);
    int hill = (int)(sinf(x * 0.005f) * 12 + sinf(x * 0.013f) * 8 +
                     sinf(x * 0.031f) * 4);
    int tree = 0;
    if ((h1 & 0xFF) < 25) tree = 8 + (h2 & 0xF);
    int h = 6 + hill + tree;
    if (h < 2) h = 2;
    s_canvas.drawFastVLine(x, kHorizonY - h, h + (SH - kHorizonY), gnd);
  }
}

static void drawTimeIndicator(float hour) {
  int h = (int)hour % 24;
  int m = (int)((hour - (int)hour) * 60) % 60;
  char buf[16];
  snprintf(buf, sizeof buf, "%02d:%02d", h, m);

  uint16_t tc = (hour > 6.5f && hour < 18.f) ? 0x0000 : 0xC618;
  s_canvas.setFont(&fonts::FreeSansBold12pt7b);
  s_canvas.setTextDatum(top_left);
  s_canvas.setTextColor(tc);
  s_canvas.drawString(buf, 20, 15);

  s_canvas.setFont(&fonts::Font0);
  s_canvas.setTextColor(dimColor565(tc, 0.6f));
  s_canvas.drawString("REAL SKY", 20, 50);
}

// ═══════════ Milky Way generation ════════════════════════
// The Milky Way runs roughly along galactic coords.
// We approximate it as a band of RA/Dec points centered on the
// galactic plane, which passes through Sagittarius, Cygnus, Cassiopeia.

static void generateMilkyWay() {
  if (s_mwDots) return;
  s_mwDots = (MWDot*)heap_caps_malloc(kMWDots * sizeof(MWDot), MALLOC_CAP_SPIRAM);
  if (!s_mwDots) return;

  // Key points along Milky Way center (RA hours, Dec degrees)
  // Sagittarius → Scutum → Aquila → Cygnus → Cassiopeia → Perseus → Auriga → Gemini
  struct MWNode { float ra; float dec; };
  static const MWNode mwPath[] = {
    { 17.8f, -29.f },   // Sagittarius (galactic center)
    { 18.5f, -25.f },   // Scutum
    { 19.0f, -18.f },
    { 19.5f,  -8.f },
    { 19.8f,   0.f },   // Aquila
    { 20.2f,  15.f },
    { 20.5f,  30.f },
    { 20.6f,  40.f },   // Cygnus
    { 21.0f,  50.f },
    { 22.0f,  58.f },
    { 23.0f,  60.f },   // Cassiopeia
    {  0.0f,  62.f },
    {  1.0f,  60.f },
    {  2.0f,  55.f },   // Perseus
    {  3.5f,  48.f },
    {  5.0f,  40.f },   // Auriga
    {  6.0f,  25.f },
    {  6.5f,  15.f },   // Gemini / Monoceros
    {  7.0f,   0.f },
    {  7.5f, -15.f },
    {  8.0f, -30.f },   // Puppis
  };
  static const int nNodes = sizeof(mwPath) / sizeof(mwPath[0]);

  int idx = 0;
  for (int i = 0; i < kMWDots && idx < kMWDots; i++) {
    // Pick a random segment
    int seg = random(0, nNodes - 1);
    float t = random(0, 1000) / 1000.f;

    float ra  = mwPath[seg].ra  + t * (mwPath[seg + 1].ra  - mwPath[seg].ra);
    float dec = mwPath[seg].dec + t * (mwPath[seg + 1].dec - mwPath[seg].dec);

    // RA wrap-around fix (handle crossing 0h)
    if (fabsf(mwPath[seg + 1].ra - mwPath[seg].ra) > 12.f) {
      float ra0 = mwPath[seg].ra;
      float ra1 = mwPath[seg + 1].ra;
      if (ra1 < ra0) ra1 += 24.f;
      ra = ra0 + t * (ra1 - ra0);
      if (ra >= 24.f) ra -= 24.f;
    }

    // Scatter perpendicular to the band with Gaussian-like distribution
    // Use Box-Muller-ish approximation with hash
    uint32_t h = hashU(i * 17 + 31);
    float spread = ((h & 0xFFF) / 2048.f - 1.f) * 12.f;  // ±12° max
    // Weight toward center
    spread *= spread * (spread > 0 ? 1.f : -1.f);
    spread *= 0.08f;  // compress back
    if (fabsf(spread) > 10.f) spread = spread > 0 ? 10.f : -10.f;

    dec += spread;

    // Brightness: brighter near center, dimmer at edges
    float centerDist = fabsf(spread) / 10.f;
    float baseBright = 20.f + (1.f - centerDist) * 50.f;
    // Add noise
    uint32_t h2 = hashU(i * 53 + 97);
    baseBright += (h2 & 0x1F);
    // Brighter near galactic center (Sagittarius)
    float raDist = fabsf(ra - 18.f);
    if (raDist > 12.f) raDist = 24.f - raDist;
    if (raDist < 3.f) baseBright *= 1.f + (3.f - raDist) * 0.2f;

    if (baseBright > 100) baseBright = 100;
    if (baseBright < 10)  baseBright = 10;

    s_mwDots[idx].angle      = ra;
    s_mwDots[idx].radius     = dec;
    s_mwDots[idx].brightness = (uint8_t)baseBright;
    idx++;
  }
}

// ═══════════ Public API ══════════════════════════════════

void initSkySim() {
  s_simHour = 21.0f;  // start at night to see Milky Way
  s_lastMs  = millis();

  // Generate dim background stars (random RA/Dec)
  for (int i = 0; i < kDimStars; i++) {
    s_dimStars[i].angle      = random(0, 2400) / 100.f;   // RA 0–24
    s_dimStars[i].radius     = random(-400, 800) / 10.f;  // Dec -40 to +80
    s_dimStars[i].brightness = random(15, 70);
  }

  // Generate Milky Way
  generateMilkyWay();

  // Clear meteors
  for (int i = 0; i < kMaxMeteors; i++) s_meteors[i].active = false;
  s_nextMeteor = 2.f + random(0, 500) / 100.f;
}

void drawSkySim() {
  ensureCanvas();

  unsigned long now = millis();
  float dt = (now - s_lastMs) / 1000.f;
  if (dt > 0.1f) dt = 0.1f;
  s_lastMs = now;

  // Advance simulated time
  s_simHour += dt * kTimeScale / 3600.f;
  if (s_simHour >= 24.f) s_simHour -= 24.f;

  // Local sidereal time (simplified): advances ~1° per 4 min of real time
  // LST ≈ hour + offset.  We use simHour as a proxy.
  float lst = s_simHour;  // simplified — good enough for visual effect

  float nf = nightFactor(s_simHour);

  // ── Render layers ──
  drawSkyGradient(s_simHour);
  drawHorizonGlow(s_simHour);
  drawMilkyWay(lst, nf);
  drawDimStars(lst, nf);
  drawCatalogStars(lst, nf);
  drawMeteors(dt, nf);
  drawMoon(s_simHour);
  drawSun(s_simHour);
  drawGroundSilhouette();
  drawTimeIndicator(s_simHour);

  // ── Back hint ──
  s_canvas.setFont(&fonts::FreeSans9pt7b);
  s_canvas.setTextDatum(middle_center);
  uint16_t tc = (s_simHour > 6.5f && s_simHour < 18.f) ? 0x4208 : 0x6B4D;
  s_canvas.setTextColor(tc);
  s_canvas.drawString("\xe2\x86\x90", SW - 38, SH - 22);

  s_canvas.pushSprite(0, 0);
}
