/**
 * Password Cracker — Sub-app under Toys
 *
 * Simulates a movie-style password cracking GUI.
 * Characters crack from left to right: cracked chars are revealed,
 * the active position cycles rapidly through random glyphs,
 * and remaining positions show '*'.
 * After cracking one password, generates a new one and starts over.
 *
 * Draws directly to M5.Display to avoid sprite-push artifacts.
 */

#include "app.h"
#include <math.h>

// ═══════════ Layout ══════════════════════════════════════
static const int kPassLen     = 24;     // password length
static const int kCharSize    = 36;     // font size for each character
static const int kCharW       = 28;     // character cell width
static const int kCharGap     = 4;      // gap between chars
static const int kCellW       = kCharW + kCharGap;

// ═══════════ State ═══════════════════════════════════════
static int      SW, SH;
static bool     s_inited = false;

// The password being cracked
static char     s_password[kPassLen + 1];
// Current display state of each character
static char     s_display[kPassLen + 1];
// How many characters have been cracked
static int      s_crackedCount = 0;
// The active position being cracked
static int      s_activePos = 0;
// Cycle count at active position before it "cracks"
static int      s_cycleCount = 0;
static int      s_cyclesToCrack = 0;  // how many cycles before this char resolves

// Timing
static unsigned long s_lastMs = 0;
static float    s_accumMs = 0;
static float    s_cycleDelay = 35.f;   // ms between character cycles at active pos
static float    s_crackPause = 400.f;  // pause after cracking a char

static bool     s_pausing = false;     // brief pause after each crack
static float    s_pauseAccum = 0;

// Password counter
static int      s_passCount = 0;

// Colors
static const uint16_t kGreen    = 0x07E0;
static const uint16_t kDimGreen = 0x0400;
static const uint16_t kBright   = 0x07FF;
static const uint16_t kYellow   = 0xFFE0;
static const uint16_t kRed      = 0xF800;
static const uint16_t kDimRed   = 0x6000;
static const uint16_t kWhite    = 0xFFFF;

// Charset for cycling
static const char kCharset[] =
  "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"
  "0123456789!@#$%^&*()-_=+[]{}|;:',.<>?/~`";
static const int kCharsetLen = sizeof(kCharset) - 1;

// ═══════════ Helpers ═════════════════════════════════════

static void generatePassword() {
  for (int i = 0; i < kPassLen; i++) {
    s_password[i] = kCharset[random(0, kCharsetLen)];
  }
  s_password[kPassLen] = '\0';
}

static char randomChar() {
  return kCharset[random(0, kCharsetLen)];
}

// ═══════════ Drawing ═════════════════════════════════════

static void drawHeader() {
  auto& d = M5.Display;

  // Title bar
  d.fillRect(0, 0, SW, 50, 0x0000);
  d.drawRect(0, 0, SW, 50, kDimGreen);
  d.setFont(&fonts::FreeSansBold12pt7b);
  d.setTextDatum(middle_left);
  d.setTextColor(kRed);
  d.drawString("PASSWORD CRACKER v2.1", 20, 25);

  // Status on right
  char buf[40];
  snprintf(buf, sizeof buf, "CRACKED: %d", s_passCount);
  d.setTextDatum(middle_right);
  d.setTextColor(kGreen);
  d.drawString(buf, SW - 20, 25);
}

static void drawProgressBar() {
  auto& d = M5.Display;
  int barY = 60;
  int barH = 20;
  int barX = 40;
  int barW = SW - 80;

  // Background
  d.fillRect(barX, barY, barW, barH, 0x1082);
  d.drawRect(barX, barY, barW, barH, kDimGreen);

  // Fill
  float pct = (float)s_crackedCount / (float)kPassLen;
  int fillW = (int)(barW * pct);
  if (fillW > 0) {
    uint16_t col = (pct < 0.5f) ? kRed : (pct < 0.85f) ? kYellow : kGreen;
    d.fillRect(barX + 1, barY + 1, fillW - 2, barH - 2, col);
  }

  // Percentage text
  char buf[16];
  snprintf(buf, sizeof buf, "%d%%", (int)(pct * 100));
  d.setFont(&fonts::Font2);
  d.setTextDatum(middle_center);
  d.setTextColor(kWhite);
  d.drawString(buf, barX + barW / 2, barY + barH / 2);
}

static void drawPasswordField() {
  auto& d = M5.Display;

  int totalW = kPassLen * kCellW - kCharGap;
  int startX = (SW - totalW) / 2;
  int startY = SH / 2 - 30;
  int cellH  = 52;

  // Background panel
  d.fillRect(startX - 16, startY - 16, totalW + 32, cellH + 32, 0x0841);
  d.drawRect(startX - 16, startY - 16, totalW + 32, cellH + 32, kDimGreen);

  d.setFont(&fonts::FreeMono18pt7b);
  d.setTextDatum(middle_center);

  for (int i = 0; i < kPassLen; i++) {
    int cx = startX + i * kCellW + kCharW / 2;
    int cy = startY + cellH / 2;

    // Cell background
    uint16_t bgCol = 0x0000;
    uint16_t fgCol = kDimGreen;
    char ch = '*';

    if (i < s_crackedCount) {
      // Already cracked — show revealed character
      bgCol = 0x0280;  // dark green bg
      fgCol = kBright;
      ch = s_password[i];
    } else if (i == s_activePos) {
      // Currently being cracked — cycling character
      bgCol = 0x4000;  // dark red bg — active
      fgCol = kRed;
      ch = s_display[i];
    } else {
      // Not yet reached
      bgCol = 0x0841;
      fgCol = 0x3186;  // dim grey
      ch = '*';
    }

    d.fillRect(startX + i * kCellW, startY, kCharW, cellH, bgCol);
    d.drawRect(startX + i * kCellW, startY, kCharW, cellH, kDimGreen);

    char str[2] = { ch, '\0' };
    d.setTextColor(fgCol);
    d.drawString(str, cx, cy);
  }
}

static void drawInfoPanel() {
  auto& d = M5.Display;

  int panelY = SH / 2 + 60;

  // Clear info area
  d.fillRect(40, panelY, SW - 80, 200, 0x0000);

  d.setFont(&fonts::Font2);
  d.setTextDatum(top_left);
  int x = 60;
  int y = panelY;
  int lineH = 24;

  // Target info
  char buf[80];
  d.setTextColor(kDimGreen);
  d.drawString("TARGET:", x, y);
  d.setTextColor(kGreen);
  const char* targets[] = {
    "admin@192.168.1.1", "root@10.0.0.1", "sa@db-prod:1433",
    "admin@firewall.corp", "root@vpn-gateway", "backup@nas.local",
    "admin@router.lan", "postgres@db-slave",
  };
  d.drawString(targets[s_passCount % 8], x + 120, y);
  y += lineH;

  d.setTextColor(kDimGreen);
  d.drawString("METHOD:", x, y);
  d.setTextColor(kYellow);
  const char* methods[] = {
    "Dictionary + Rainbow Tables", "Brute Force (GPU x4)",
    "Hashcat PMKID Attack", "John the Ripper (rules)",
    "Hybrid Mask Attack", "CUDA Parallel Crack",
  };
  d.drawString(methods[s_passCount % 6], x + 120, y);
  y += lineH;

  d.setTextColor(kDimGreen);
  d.drawString("HASH:", x, y);
  d.setTextColor(kDimGreen);
  char hash[33];
  for (int i = 0; i < 32; i++) {
    int r = random(0, 16);
    hash[i] = (r < 10) ? ('0' + r) : ('a' + r - 10);
  }
  hash[32] = '\0';
  d.drawString(hash, x + 120, y);
  y += lineH;

  d.setTextColor(kDimGreen);
  d.drawString("SPEED:", x, y);
  d.setTextColor(kBright);
  snprintf(buf, sizeof buf, "%d,%03d,%03d H/s",
           random(1, 9), random(100, 999), random(100, 999));
  d.drawString(buf, x + 120, y);
  y += lineH;

  d.setTextColor(kDimGreen);
  d.drawString("CHARSET:", x, y);
  d.setTextColor(kGreen);
  snprintf(buf, sizeof buf, "a-z A-Z 0-9 !@#$%%^&* (%d chars)", kCharsetLen);
  d.drawString(buf, x + 120, y);
  y += lineH;

  d.setTextColor(kDimGreen);
  d.drawString("POSITION:", x, y);
  d.setTextColor(kYellow);
  snprintf(buf, sizeof buf, "%d / %d  [%d attempts]",
           s_activePos + 1, kPassLen, s_cycleCount);
  d.drawString(buf, x + 120, y);

  // Back hint bottom-right
  d.setFont(&fonts::FreeSans9pt7b);
  d.setTextDatum(middle_center);
  d.setTextColor(0x0380);
  d.drawString("\xe2\x86\x90", SW - 38, SH - 22);
}

// ═══════════ Public API ══════════════════════════════════

void initPwCrack() {
  s_inited = false;
  s_crackedCount = 0;
  s_activePos = 0;
  s_cycleCount = 0;
  s_cyclesToCrack = random(20, 50);
  s_accumMs = 0;
  s_pauseAccum = 0;
  s_pausing = false;
  s_lastMs = millis();
  s_passCount = 0;

  generatePassword();
  // Init display: all '*'
  for (int i = 0; i < kPassLen; i++) s_display[i] = '*';
  s_display[kPassLen] = '\0';
}

void drawPwCrack() {
  if (!s_inited) {
    SW = M5.Display.width();
    SH = M5.Display.height();
    M5.Display.fillScreen(0x0000);
    drawHeader();
    drawInfoPanel();
    s_inited = true;
  }

  unsigned long now = millis();
  float dt = (float)(now - s_lastMs);
  s_lastMs = now;

  if (s_pausing) {
    // Brief pause after cracking a character
    s_pauseAccum += dt;
    if (s_pauseAccum >= s_crackPause) {
      s_pausing = false;
      s_pauseAccum = 0;

      if (s_crackedCount >= kPassLen) {
        // All cracked — generate new password after longer pause
        s_passCount++;
        generatePassword();
        s_crackedCount = 0;
        s_activePos = 0;
        s_cycleCount = 0;
        s_cyclesToCrack = random(20, 50);
        for (int i = 0; i < kPassLen; i++) s_display[i] = '*';
        s_display[kPassLen] = '\0';
        s_inited = false;  // force full redraw
        return;
      }
    }
    // During pause, still draw to show the cracked state
    drawProgressBar();
    drawPasswordField();
    return;
  }

  s_accumMs += dt;

  bool changed = false;
  while (s_accumMs >= s_cycleDelay) {
    s_accumMs -= s_cycleDelay;
    changed = true;

    s_cycleCount++;

    if (s_cycleCount >= s_cyclesToCrack) {
      // Crack this character!
      s_display[s_activePos] = s_password[s_activePos];
      s_crackedCount++;
      s_activePos++;
      s_cycleCount = 0;
      s_cyclesToCrack = random(15, 60);  // vary difficulty per char

      // Speed up slightly as more are cracked
      s_cycleDelay = 35.f - (s_crackedCount * 0.5f);
      if (s_cycleDelay < 20.f) s_cycleDelay = 20.f;

      // Pause to show the crack
      s_pausing = true;
      s_pauseAccum = 0;
      s_crackPause = (s_crackedCount >= kPassLen) ? 1500.f : 250.f;
      break;
    } else {
      // Cycle to a random character at the active position
      s_display[s_activePos] = randomChar();
    }
  }

  if (changed) {
    drawProgressBar();
    drawPasswordField();
    // Update position counter
    drawInfoPanel();
  }
}
