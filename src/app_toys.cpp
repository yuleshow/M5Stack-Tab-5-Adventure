/**
 * Toys — App 5 for M5Stack Tab 5 Adventure
 *
 * A sub-menu that lists toy/demo apps:
 *   1. Clock  (Nixie tube clock)
 *   2. Sky    (24-hour sky simulator)
 *
 * Each item launches the corresponding sub-app.
 * Back button from a sub-app returns to this menu.
 */

#include "app.h"

// ═══════════ Sub-app state ═══════════════════════════════
enum class ToyScreen { Menu, Clock, Sky, Terminal, PwCrack };
static ToyScreen s_toySub = ToyScreen::Menu;

// Menu item layout
static const int kMenuItemCount = 4;
struct MenuItem {
  const char* label;
  const char* desc;
  int x, y, w, h;
};
static MenuItem s_menuItems[kMenuItemCount] = {
  { "Clock",    "Nixie Tube Clock",        0, 0, 0, 0 },
  { "Sky",      "Real Sky Simulator",       0, 0, 0, 0 },
  { "Terminal", "Hacker Terminal Scroll",   0, 0, 0, 0 },
  { "PwCrack",  "Password Cracker",         0, 0, 0, 0 },
};

// ═══════════ Menu drawing ════════════════════════════════

static void drawToysMenu() {
  int sw = M5.Display.width();
  int sh = M5.Display.height();

  M5.Display.fillScreen(TFT_BLACK);

  // Title
  drawText("Toys", sw / 2, 40, 0xFD20, 32, Align::MiddleCenter);

  // Menu items — large rounded-rect buttons
  int itemW = 500;
  int itemH = 100;
  int gap   = 30;
  int startY = (sh - (kMenuItemCount * itemH + (kMenuItemCount - 1) * gap)) / 2;
  int startX = (sw - itemW) / 2;

  for (int i = 0; i < kMenuItemCount; i++) {
    int y = startY + i * (itemH + gap);
    s_menuItems[i].x = startX;
    s_menuItems[i].y = y;
    s_menuItems[i].w = itemW;
    s_menuItems[i].h = itemH;

    // Button background
    M5.Display.fillRoundRect(startX, y, itemW, itemH, 16, 0x1082);
    M5.Display.drawRoundRect(startX, y, itemW, itemH, 16, 0x4A49);

    // Number badge
    char num[4];
    snprintf(num, sizeof num, "%d", i + 1);
    M5.Display.fillCircle(startX + 50, y + itemH / 2, 24, 0xFD20);
    drawText(num, startX + 50, y + itemH / 2, TFT_BLACK, 24, Align::MiddleCenter);

    // Label
    drawText(s_menuItems[i].label, startX + 100, y + itemH / 2 - 14, TFT_WHITE, 28, Align::MiddleLeft);

    // Description
    drawText(s_menuItems[i].desc, startX + 100, y + itemH / 2 + 18, 0x7BEF, 16, Align::MiddleLeft);
  }

  // Back button
  drawBackButton();
}

// ═══════════ Public API ══════════════════════════════════

void initToys() {
  s_toySub = ToyScreen::Menu;
}

ToySubApp getToySubApp() {
  switch (s_toySub) {
    case ToyScreen::Clock:    return ToySubApp::Clock;
    case ToyScreen::Sky:      return ToySubApp::Sky;
    case ToyScreen::Terminal: return ToySubApp::Terminal;
    case ToyScreen::PwCrack:  return ToySubApp::PwCrack;
    default:                  return ToySubApp::Menu;
  }
}

void drawToys() {
  switch (s_toySub) {
    case ToyScreen::Menu:
      drawToysMenu();
      break;
    case ToyScreen::Clock:
      drawNixieClock();
      break;
    case ToyScreen::Sky:
      drawSkySim();
      break;
    case ToyScreen::Terminal:
      drawTermScroll();
      break;
    case ToyScreen::PwCrack:
      drawPwCrack();
      break;
  }
}

bool handleToyBackButton() {
  // If in a sub-app, go back to menu instead of dashboard
  if (s_toySub != ToyScreen::Menu) {
    s_toySub = ToyScreen::Menu;
    g_needsRedraw = true;
    return true;  // handled — don't go to dashboard
  }
  return false;  // not handled — let main.cpp go to dashboard
}

bool handleToysTouch(int tx, int ty) {
  if (s_toySub != ToyScreen::Menu) return false;

  for (int i = 0; i < kMenuItemCount; i++) {
    MenuItem& m = s_menuItems[i];
    if (tx >= m.x && tx <= m.x + m.w && ty >= m.y && ty <= m.y + m.h) {
      if (i == 0) {
        s_toySub = ToyScreen::Clock;
        initNixieClock();
      } else if (i == 1) {
        s_toySub = ToyScreen::Sky;
        initSkySim();
      } else if (i == 2) {
        s_toySub = ToyScreen::Terminal;
        initTermScroll();
      } else if (i == 3) {
        s_toySub = ToyScreen::PwCrack;
        initPwCrack();
      }
      g_needsRedraw = true;
      return true;
    }
  }
  return false;
}
