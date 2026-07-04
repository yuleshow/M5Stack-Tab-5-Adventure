#include "app.h"

// Language setting
MjLang g_mjLang = MjLang::ZH;

// Mahjong calculator state
int g_mjHand[34] = {};
int g_mjWinTile = -1;
int g_mjPage = 0;
int g_mjSelMode = 0;

MjMeld g_mjMelds[kMjMaxMelds];
int g_mjMeldCount = 0;

int g_mjRoundWind = 27;
int g_mjSeatWind = 27;
int g_mjRiichi = 0;
int g_mjWinMethod = 0;

bool mjIsTsumo() { return g_mjWinMethod == 1 || g_mjWinMethod == 2 || g_mjWinMethod == 3 || g_mjWinMethod == 6 || g_mjWinMethod == 7; }

int g_mjHonba = 0;
int g_mjDora = 0;
int g_mjPlayerCount = 4;
mj::Result g_mjResult;
bool g_mjFirstDraw = true;
bool g_mjPartialRedraw = false;
bool g_mjCondRedraw = false;
char g_mjErrMsg[48] = {};

// Mahjong tile sprites loaded from SD card PNGs into PSRAM
M5Canvas* g_mjSprites[34] = {};
bool g_mjSpritesLoaded = false;

void loadMjSprites() {
  if (g_mjSpritesLoaded || !g_sdMounted) return;
  int loaded = 0;
  File dir = SD_MMC.open("/tiles");
  bool dirOk = dir && dir.isDirectory();
  if (dir) dir.close();

  for (int i = 0; i < 34; i++) {
    char path[64];
    snprintf(path, sizeof(path), "/tiles/%02d.png", i);
    File file = SD_MMC.open(path);
    if (!file) { continue; }
    size_t sz = file.size();
    uint8_t* buf = (uint8_t*)malloc(sz);
    if (!buf) { file.close(); continue; }
    file.read(buf, sz);
    file.close();
    g_mjSprites[i] = new M5Canvas(&M5.Display);
    g_mjSprites[i]->setPsram(true);
    if (!g_mjSprites[i]->createSprite(kMjFaceW, kMjFaceH)) {
      delete g_mjSprites[i];
      g_mjSprites[i] = nullptr;
      free(buf);
      continue;
    }
    g_mjSprites[i]->drawPng(buf, sz, 0, 0);
    free(buf);
    loaded++;
  }
  g_mjSpritesLoaded = true;
  Serial.printf("Mahjong sprites loaded: %d/34 dir=%s\n", loaded, dirOk ? "Y" : "N");
}

// Helper: draw a mahjong tile on screen from cached PNG sprites
static void drawMjTile(int x, int y, int w, int h, int tile, bool highlight, bool dim) {
  if (tile >= 0 && tile < 34 && g_mjSprites[tile]) {
    M5Canvas* sp = g_mjSprites[tile];
    int fw = w, fh = h;
    float ar = (float)kMjFaceW / kMjFaceH;
    if ((float)w / h > ar) { fw = (int)(h * ar); } else { fh = (int)(w / ar); }
    int fx = x + (w - fw) / 2;
    int fy = y + (h - fh) / 2;

    if (fw == kMjFaceW && fh == kMjFaceH && !dim) {
      sp->pushSprite(fx, fy);
    } else {
      float sx = (float)fw / kMjFaceW;
      float sy = (float)fh / kMjFaceH;
      sp->pushRotateZoom(fx + fw / 2, fy + fh / 2, 0, sx, sy);
    }
    if (dim) {
      uint16_t wash = M5.Display.color565(230, 228, 220);
      for (int dy = 0; dy < fh; dy++) {
        for (int dx = (dy & 1); dx < fw; dx += 2) {
          M5.Display.drawPixel(fx + dx, fy + dy, wash);
        }
      }
    }
    if (highlight) {
      M5.Display.drawRect(fx, fy, fw, fh, TFT_YELLOW);
      M5.Display.drawRect(fx+1, fy+1, fw-2, fh-2, TFT_YELLOW);
    }
  } else {
    uint16_t bg = dim ? 0xD69A : 0xFFFF;
    M5.Display.fillRoundRect(x, y, w, h, 5, bg);
    M5.Display.drawRoundRect(x, y, w, h, 5, 0xAD75);
  }
}

// Helper: draw face-down tile (for ankan outer tiles)
static void drawMjTileFaceDown(int x, int y, int w, int h) {
  int fw = w, fh = h;
  float ar = (float)kMjFaceW / kMjFaceH;
  if ((float)w / h > ar) { fw = (int)(h * ar); } else { fh = (int)(w / ar); }
  int fx = x + (w - fw) / 2;
  int fy = y + (h - fh) / 2;

  uint16_t green1 = M5.Display.color565(20, 100, 60);
  uint16_t green2 = M5.Display.color565(30, 140, 80);
  uint16_t gold   = M5.Display.color565(180, 160, 80);

  M5.Display.fillRoundRect(fx, fy, fw, fh, 5, green1);
  M5.Display.drawRoundRect(fx, fy, fw, fh, 5, gold);

  int inset = 4;
  if (fw < 50) inset = 3;
  M5.Display.fillRoundRect(fx + inset, fy + inset, fw - inset * 2, fh - inset * 2, 3, green2);
  M5.Display.drawRoundRect(fx + inset, fy + inset, fw - inset * 2, fh - inset * 2, 3, gold);

  int cx = fx + fw / 2;
  int cy = fy + fh / 2;
  int dw = (fw < 50) ? 6 : 10;
  int dh = (fh < 70) ? 8 : 14;
  for (int dy = -dh; dy <= dh; dy++) {
    int span = dw * (dh - abs(dy)) / dh;
    if (span > 0)
      M5.Display.drawFastHLine(cx - span, cy + dy, span * 2 + 1, gold);
  }
}

// Helper: draw a condition button
static void drawCondBtn(int x, int y, int w, int h, const char* label, const char* value, bool active) {
  uint16_t bg = active ? 0x2C65 : 0x3186;
  M5.Display.fillRoundRect(x, y, w, h, 8, bg);
  M5.Display.drawRoundRect(x, y, w, h, 8, 0x4E8A);
  drawText(label, x + w/2, y + 4, TFT_LIGHTGREY, 19, Align::TopCenter, bg);
  drawText(value, x + w/2, y + h/2 + 3, TFT_YELLOW, 24, Align::TopCenter, bg);
}

int mjHandCount() {
  int c = 0;
  for (int i = 0; i < 34; i++) c += g_mjHand[i];
  return c;
}

int mjMeldTileCount(int tile) {
  int c = 0;
  for (int m = 0; m < g_mjMeldCount; m++) {
    if (g_mjMelds[m].type == 1) {
      int t0 = g_mjMelds[m].tile;
      if (tile >= t0 && tile <= t0 + 2) c++;
    } else if (g_mjMelds[m].type == 2) {
      if (tile == g_mjMelds[m].tile) c += 3;
    } else {
      if (tile == g_mjMelds[m].tile) c += 4;
    }
  }
  return c;
}

int mjTotalUsed(int tile) {
  return g_mjHand[tile] + mjMeldTileCount(tile) + (g_mjWinTile == tile ? 1 : 0);
}

int mjMaxHandTiles() {
  return 13 - 3 * g_mjMeldCount;
}

void mjTryCalculate() {
  int hc = mjHandCount();
  int maxH = mjMaxHandTiles();
  if (hc == maxH && g_mjWinTile >= 0) {
    int fullHand[34];
    memcpy(fullHand, g_mjHand, sizeof(fullHand));
    int kanCount = 0;
    int kanTiles[4] = {-1,-1,-1,-1};
    bool kanOpen[4] = {};
    int openMeldCount = 0;
    int openMeldTiles[4] = {-1,-1,-1,-1};
    int openMeldTileCount = 0;
    for (int mi = 0; mi < g_mjMeldCount; mi++) {
      const MjMeld& md = g_mjMelds[mi];
      if (md.type == 1) {
        fullHand[md.tile]++; fullHand[md.tile+1]++; fullHand[md.tile+2]++;
        openMeldCount++;
      } else if (md.type == 2) {
        fullHand[md.tile] += 3;
        openMeldCount++;
        openMeldTiles[openMeldTileCount++] = md.tile;
      } else {
        fullHand[md.tile] += 3;
        kanTiles[kanCount] = md.tile;
        kanOpen[kanCount] = (md.type == 3);
        if (md.type == 3) {
          openMeldCount++;
          openMeldTiles[openMeldTileCount++] = md.tile;
        }
        kanCount++;
      }
    }
    fullHand[g_mjWinTile]++;
    bool tsumo = mjIsTsumo();
    mj::GameCond gc;
    memset(&gc, 0, sizeof(gc));
    gc.roundWind = g_mjRoundWind;
    gc.seatWind = g_mjSeatWind;
    gc.riichi = (g_mjRiichi >= 1);
    gc.ippatsu = (g_mjRiichi == 2 || g_mjRiichi == 4);
    gc.doubleRiichi = (g_mjRiichi >= 3);
    gc.tsumo = tsumo;
    gc.honba = g_mjHonba;
    gc.dora = g_mjDora;
    gc.rinshan = (g_mjWinMethod == 2);
    gc.haitei  = (g_mjWinMethod == 3);
    gc.houtei  = (g_mjWinMethod == 4);
    gc.chankan = (g_mjWinMethod == 5);
    gc.tenhou  = (g_mjWinMethod == 6);
    gc.chiihou = (g_mjWinMethod == 7);
    gc.renhou  = (g_mjWinMethod == 8);
    gc.kanCount = kanCount;
    memcpy(gc.kanTile, kanTiles, sizeof(kanTiles));
    memcpy(gc.kanOpen, kanOpen, sizeof(kanOpen));
    gc.openMeldCount = openMeldCount;
    gc.openMeldTileCount = openMeldTileCount;
    memcpy(gc.openMeldTile, openMeldTiles, sizeof(openMeldTiles));
    // Called meld info for decomposition validation
    gc.calledN = g_mjMeldCount;
    for (int mi = 0; mi < g_mjMeldCount; mi++) {
      gc.calledMeldType[mi] = (g_mjMelds[mi].type == 1) ? 0 : 1; // chi→SEQ, else→TRI
      gc.calledMeldTile[mi] = g_mjMelds[mi].tile;
    }
    mj::calculate(fullHand, g_mjWinTile, gc, g_mjResult);
    g_mjPage = 1;
    g_mjErrMsg[0] = '\0';
    g_needsRedraw = true;
  } else {
    if (g_mjWinTile < 0) {
      snprintf(g_mjErrMsg, sizeof(g_mjErrMsg), "%s", mjS(MjStr::SelectWinTile));
    } else {
      snprintf(g_mjErrMsg, sizeof(g_mjErrMsg), "%s: %d/%d", mjS(MjStr::HandInsuf), hc, maxH);
    }
    g_mjPartialRedraw = true;
    g_needsRedraw = true;
  }
}

static void drawMahjongPicker() {
  M5.Display.startWrite();
  int w = M5.Display.width();
  int h = M5.Display.height();
  char buf[32];

  bool condOnly = g_mjCondRedraw;
  g_mjCondRedraw = false;
  bool fullDraw = !g_mjPartialRedraw && !condOnly;
  g_mjPartialRedraw = false;

  if (g_mjFirstDraw) {
    M5.Display.fillScreen(TFT_WHITE);
    g_mjFirstDraw = false;
    fullDraw = true;
    condOnly = false;
  }

  // Condition-only: just redraw condition buttons and return
  if (condOnly) {
    int cx = 65;
    drawCondBtn(cx, kMjCondY, kMjCondW, kMjCondH, mjS(MjStr::RoundWind), mjRoundWindName(g_mjRoundWind), false);
    cx += kMjCondW + kMjCondGap;
    drawCondBtn(cx, kMjCondY, kMjCondW, kMjCondH, mjS(MjStr::SeatWind), mjSeatWindName(g_mjSeatWind), false);
    cx += kMjCondW + kMjCondGap;
    drawCondBtn(cx, kMjCondY, kMjCondW, kMjCondH, mjS(MjStr::Riichi), mjRiichiName(g_mjRiichi), g_mjRiichi > 0);
    cx += kMjCondW + kMjCondGap;
    drawCondBtn(cx, kMjCondY, kMjCondW, kMjCondH, mjS(MjStr::WinMethod), mjWinMethodName(g_mjWinMethod), false);
    cx += kMjCondW + kMjCondGap;
    snprintf(buf, sizeof(buf), "%d", g_mjHonba);
    drawCondBtn(cx, kMjCondY, kMjCondW, kMjCondH, mjS(MjStr::Honba), buf, false);
    cx += kMjCondW + kMjCondGap;
    snprintf(buf, sizeof(buf), "%d", g_mjDora);
    drawCondBtn(cx, kMjCondY, kMjCondW, kMjCondH, mjS(MjStr::DoraLabel), buf, false);
    M5.Display.endWrite();
    return;
  }

  if (fullDraw) {
  // Title bar
  M5.Display.fillRect(0, 0, w, 48, 0x18A3);
  drawText(mjS(MjStr::Title), w / 2, 10, TFT_WHITE, 36, Align::TopCenter, 0x18A3);

  // Language switch button (before battery area)
  {
    const char* langNames[] = {"中", "日", "EN"};
    int lbW = 52, lbH = 32;
    int lbX = w - 170, lbY = 8;
    M5.Display.fillRoundRect(lbX, lbY, lbW, lbH, 6, 0x4E8A);
    drawText(langNames[(int)g_mjLang], lbX + lbW / 2, lbY + lbH / 2, TFT_WHITE, 20, Align::MiddleCenter, 0x4E8A);
  }

  // Fill gaps
  M5.Display.fillRect(0, 48, 15, kMjCondH, TFT_WHITE);
  M5.Display.fillRect(0, 48 + kMjCondH, w, kMjGridY - 48 - kMjCondH, TFT_WHITE);
  int gridBottom = kMjGridY + 4 * (kMjTileH + kMjGapY);
  if (gridBottom < h) M5.Display.fillRect(0, gridBottom, w, h - gridBottom, TFT_WHITE);

  // Condition buttons row
  int cx = 65;
  drawCondBtn(cx, kMjCondY, kMjCondW, kMjCondH, mjS(MjStr::RoundWind), mjRoundWindName(g_mjRoundWind), false);
  cx += kMjCondW + kMjCondGap;

  drawCondBtn(cx, kMjCondY, kMjCondW, kMjCondH, mjS(MjStr::SeatWind), mjSeatWindName(g_mjSeatWind), false);
  cx += kMjCondW + kMjCondGap;

  drawCondBtn(cx, kMjCondY, kMjCondW, kMjCondH, mjS(MjStr::Riichi), mjRiichiName(g_mjRiichi), g_mjRiichi > 0);
  cx += kMjCondW + kMjCondGap;

  drawCondBtn(cx, kMjCondY, kMjCondW, kMjCondH, mjS(MjStr::WinMethod), mjWinMethodName(g_mjWinMethod), false);
  cx += kMjCondW + kMjCondGap;

  snprintf(buf, sizeof(buf), "%d", g_mjHonba);
  drawCondBtn(cx, kMjCondY, kMjCondW, kMjCondH, mjS(MjStr::Honba), buf, false);
  cx += kMjCondW + kMjCondGap;

  snprintf(buf, sizeof(buf), "%d", g_mjDora);
  drawCondBtn(cx, kMjCondY, kMjCondW, kMjCondH, mjS(MjStr::DoraLabel), buf, false);
  } // end fullDraw (title + conditions)

  // Hand display area - clear before redrawing
  int handY = 120;
  int miniW = 80, miniH = 95, miniGap = 0;
  M5.Display.fillRect(0, handY, w, miniH, TFT_WHITE);

  int hx = 5;
  auto drawSectionLabel = [&](const char* label, int mode) {
    uint16_t c = g_mjSelMode == mode ? 0x03E0 : TFT_DARKGREY;
    drawText(label, hx, handY, c, 14, Align::TopLeft, TFT_WHITE);
  };

  // 手牌 section
  drawSectionLabel(mjS(MjStr::SecHand), 0);
  hx += 40;
  int drawn = 0;
  int maxH = mjMaxHandTiles();
  {
    char cntBuf[8];
    int hc = mjHandCount();
    snprintf(cntBuf, sizeof(cntBuf), "%d/%d", hc, maxH);
    drawText(cntBuf, hx, handY + miniH - 10, hc >= maxH ? TFT_RED : TFT_DARKGREY, 12, Align::TopLeft, TFT_WHITE);
  }
  for (int t = 0; t < 34 && drawn < maxH; t++) {
    for (int c = 0; c < g_mjHand[t]; c++) {
      drawMjTile(hx, handY, miniW, miniH, t, false, false);
      hx += miniW;
      drawn++;
    }
  }

  // Meld groups
  if (g_mjMeldCount > 0) {
    int meldMiniW = 60;
    int totalMeldW = 0;
    for (int mi = 0; mi < g_mjMeldCount; mi++) {
      int meldSize = (g_mjMelds[mi].type >= 3) ? 4 : 3;
      totalMeldW += meldSize * meldMiniW;
      if (mi > 0) totalMeldW += 6;
    }
    int meldStartX = w - totalMeldW - 5;
    int mx = meldStartX;
    for (int mi = 0; mi < g_mjMeldCount; mi++) {
      if (mi > 0) {
        mx += 6;
        M5.Display.drawFastVLine(mx - 3, handY + 5, miniH - 10, TFT_LIGHTGREY);
      }
      const MjMeld& md = g_mjMelds[mi];
      int meldSize = (md.type >= 3) ? 4 : 3;
      for (int j = 0; j < meldSize; j++) {
        if (md.type == 4 && (j == 0 || j == 3)) {
          drawMjTileFaceDown(mx, handY, meldMiniW, miniH);
        } else {
          int t = (md.type == 1) ? md.tile + j : md.tile;
          drawMjTile(mx, handY, meldMiniW, miniH, t, false, false);
        }
        mx += meldMiniW;
      }
    }
  }

  // 和了牌 section
  hx += 8;
  drawSectionLabel(mjS(MjStr::SecWin), 5);
  hx += 18;
  if (g_mjWinTile >= 0) {
    drawMjTile(hx, handY, miniW, miniH, g_mjWinTile, g_mjSelMode == 5, false);
    hx += miniW;
  }

  // Error message in the white space to the right of hand/win tiles
  if (g_mjErrMsg[0] != '\0') {
    int errX = hx + 20;
    drawText(g_mjErrMsg, errX, handY + miniH / 2, TFT_RED, 20, Align::MiddleLeft, TFT_WHITE);
  }

  // Tile picker grid
  for (int row = 0; row < 4; row++) {
    int cols = (row < 3) ? 9 : 7;
    for (int col = 0; col < cols; col++) {
      int tile = (row < 3) ? row * 9 + col : 27 + col;
      int tx = kMjGridX + col * (kMjTileW + kMjGapX);
      int ty = kMjGridY + row * (kMjTileH + kMjGapY);

      int totalUsed = mjTotalUsed(tile);
      bool dim = false;

      if (g_mjSelMode == 1) {
        if (tile >= 27 || tile % 9 > 6) {
          dim = true;
        } else {
          for (int k = 0; k < 3; k++) {
            if (mjTotalUsed(tile + k) >= 4) { dim = true; break; }
          }
        }
      } else if (g_mjSelMode == 2) {
        dim = (4 - totalUsed) < 3;
      } else if (g_mjSelMode == 3 || g_mjSelMode == 4) {
        dim = (4 - totalUsed) < 4;
      } else {
        dim = (totalUsed >= 4);
      }

      drawMjTile(tx, ty, kMjTileW, kMjTileH, tile, false, dim);
    }
  }

  if (fullDraw) {
  // Big buttons
  int btnX = kMjGridX + 7 * (kMjTileW + kMjGapX) + 10;
  int btnY = kMjGridY + 3 * (kMjTileH + kMjGapY);
  int btnW = (w - btnX - 10) / 2 - 5;
  int btnH = kMjTileH;

  M5.Display.fillRoundRect(btnX, btnY, btnW, btnH, 8, 0xF800);
  drawText(mjS(MjStr::BtnClear), btnX + btnW / 2, btnY + btnH / 2, TFT_WHITE, 24, Align::MiddleCenter, 0xF800);

  int calcBtnX = btnX + btnW + 10;
  M5.Display.fillRoundRect(calcBtnX, btnY, btnW, btnH, 8, 0x03E0);
  drawText(mjS(MjStr::BtnCalc), calcBtnX + btnW / 2, btnY + btnH / 2, TFT_WHITE, 24, Align::MiddleCenter, 0x03E0);

  // Mode tabs (pushed to bottom of screen)
  int tabH = 42, tabGap = 6;
  int tabY = h - tabH - 8;
  int tabX = 5;
  const int kMjTabCount = 6;
  const char* tabLabels[] = {
    mjS(MjStr::TabHand), mjS(MjStr::TabChi), mjS(MjStr::TabPon),
    mjS(MjStr::TabMinkan), mjS(MjStr::TabAnkan), mjS(MjStr::TabWinTile)
  };
  const int tabWidths[] = {120, 80, 80, 110, 110, 130};
  for (int i = 0; i < kMjTabCount; i++) {
    int tw = tabWidths[i];
    uint16_t bg = (g_mjSelMode == i) ? 0x03E0 : TFT_LIGHTGREY;
    M5.Display.fillRoundRect(tabX, tabY, tw, tabH, 8, bg);
    uint16_t tc = g_mjSelMode == i ? TFT_WHITE : TFT_DARKGREY;
    drawText(tabLabels[i], tabX + tw / 2, tabY + tabH / 2, tc, 18, Align::MiddleCenter, bg);
    tabX += tw + tabGap;
  }
  } // end fullDraw (buttons + tabs)

  // Status bar overlay (time + battery on top of title bar)
  if (fullDraw) {
    drawStatusBar(0x18A3);
    drawBackButton(TFT_WHITE);
  }

  M5.Display.endWrite();
}

static void drawMahjongResult() {
  Serial.println("[MJ] drawMahjongResult() enter");
  M5.Display.startWrite();
  M5.Display.fillScreen(TFT_WHITE);
  int w = M5.Display.width();
  int h = M5.Display.height();
  char buf[160];
  const mj::Result& r = g_mjResult;

  // ---- Title bar ----
  M5.Display.fillRect(0, 0, w, 48, 0x18A3);
  drawText(mjS(MjStr::ResultTitle), w / 2, 8, TFT_WHITE, 40, Align::TopCenter, 0x18A3);

  // Language switch button (before battery area)
  {
    const char* langNames[] = {"中", "日", "EN"};
    int lbW = 52, lbH = 32;
    int lbX = w - 170, lbY = 8;
    M5.Display.fillRoundRect(lbX, lbY, lbW, lbH, 6, 0x4E8A);
    drawText(langNames[(int)g_mjLang], lbX + lbW / 2, lbY + lbH / 2, TFT_WHITE, 20, Align::MiddleCenter, 0x4E8A);
  }

  // ---- Hand tiles row (enlarged, with edge) ----
  {
    int tileW = 76, tileH = 96;
    int meldGap = 14, winGap = 22;
    int tilePad = 4;
    int tileY = 55;

    // Count tiles to compute centered layout
    int handN = 0;
    for (int t = 0; t < 34; t++) handN += g_mjHand[t];
    int meldN = 0;
    for (int mi = 0; mi < g_mjMeldCount; mi++)
      meldN += (g_mjMelds[mi].type >= 3) ? 4 : 3;
    int totalTiles = handN + meldN + (g_mjWinTile >= 0 ? 1 : 0);
    int totalGaps = g_mjMeldCount * meldGap + (g_mjWinTile >= 0 ? winGap : 0);
    int totalW = totalTiles * tileW + totalGaps;

    int tx = (w - totalW) / 2;

    // Hand tiles with edge
    for (int t = 0; t < 34; t++) {
      for (int c = 0; c < g_mjHand[t]; c++) {
        M5.Display.fillRoundRect(tx, tileY, tileW, tileH, 6, 0xFFFF);
        M5.Display.drawRoundRect(tx, tileY, tileW, tileH, 6, 0xC618);
        drawMjTile(tx + tilePad, tileY + tilePad, tileW - 2 * tilePad, tileH - 2 * tilePad, t, false, false);
        tx += tileW;
      }
    }

    // Meld tiles with edge (same size as hand tiles)
    for (int mi = 0; mi < g_mjMeldCount; mi++) {
      tx += meldGap;
      M5.Display.drawFastVLine(tx - meldGap / 2, tileY + 8, tileH - 16, 0x4E8A);
      const MjMeld& md = g_mjMelds[mi];
      int meldSize = (md.type >= 3) ? 4 : 3;
      for (int j = 0; j < meldSize; j++) {
        M5.Display.fillRoundRect(tx, tileY, tileW, tileH, 6, 0xFFFF);
        M5.Display.drawRoundRect(tx, tileY, tileW, tileH, 6, 0xC618);
        if (md.type == 4 && (j == 0 || j == 3)) {
          drawMjTileFaceDown(tx + tilePad, tileY + tilePad, tileW - 2 * tilePad, tileH - 2 * tilePad);
        } else {
          int t2 = (md.type == 1) ? md.tile + j : md.tile;
          drawMjTile(tx + tilePad, tileY + tilePad, tileW - 2 * tilePad, tileH - 2 * tilePad, t2, false, false);
        }
        tx += tileW;
      }
    }

    // Win tile with edge
    if (g_mjWinTile >= 0) {
      tx += winGap;
      M5.Display.fillRoundRect(tx, tileY, tileW, tileH, 6, 0xFFFF);
      M5.Display.drawRoundRect(tx, tileY, tileW, tileH, 6, 0xC618);
      drawMjTile(tx + tilePad, tileY + tilePad, tileW - 2 * tilePad, tileH - 2 * tilePad, g_mjWinTile, false, false);
      M5.Display.fillRect(tx, tileY + tileH + 2, tileW, 4, TFT_RED);
      tx += tileW;
    }
  }

  // ---- Central result panel ----
  int panelX = 60, panelY = 160;
  int panelW = w - 120, panelH = h - 180;
  int panelR = 16;
  M5.Display.fillRoundRect(panelX, panelY, panelW, panelH, panelR, 0xF7BE);
  M5.Display.drawRoundRect(panelX, panelY, panelW, panelH, panelR, 0xC618);

  int cx = panelX + 30; // left content margin
  int cw = panelW - 60; // content width

  if (!r.ok) {
    const char* msg = r.canWin ? mjS(MjStr::NoYaku) : mjS(MjStr::CannotWin);
    drawText(msg, w / 2, panelY + panelH / 2 - 50, TFT_RED, 112, Align::MiddleCenter, 0xF7BE);
    drawText(mjS(MjStr::ClickBack), w / 2, panelY + panelH / 2 + 60, TFT_DARKGREY, 56, Align::MiddleCenter, 0xF7BE);
    M5.Display.endWrite();
    return;
  }

  int ry = panelY + 18;

  // ---- Condition info line ----
  {
    bool isTsumo = mjIsTsumo();
    const char* winStr = isTsumo ? mjS(MjStr::WinTsumo) : mjS(MjStr::WinRon);

    snprintf(buf, sizeof(buf), "%s  %s  %s", mjRoundWindName(g_mjRoundWind), mjSeatWindName(g_mjSeatWind), winStr);
    int condFontSz = (g_mjLang == MjLang::EN) ? 40 : 56;
    drawText(buf, cx, ry, 0x7BCF, condFontSz, Align::TopLeft, 0xF7BE);
    ry += condFontSz + 14;
  }

  // ---- Score summary (large) ----
  {
    bool isTsumo = mjIsTsumo();
    bool isDealer = (g_mjSeatWind == 27);

    char scoreLine[160];
    scoreLine[0] = 0;

    if (r.han < 13) {
      if (r.fu > 0) {
        snprintf(scoreLine, sizeof(scoreLine), "%d%s  %d%s  ", r.fu, mjS(MjStr::FuUnit), r.han, mjS(MjStr::HanUnit));
      } else {
        snprintf(scoreLine, sizeof(scoreLine), "%d%s  ", r.han, mjS(MjStr::HanUnit));
      }
    }

    char payBuf[128];
    if (isTsumo) {
      if (isDealer) {
        int payers = g_mjPlayerCount - 1;
        int total = r.dealerTsumoAll * payers;
        snprintf(payBuf, sizeof(payBuf), "%s%d%s x%d (%d%s)",
          mjS(MjStr::DealerPay), r.dealerTsumoAll, mjS(MjStr::PointUnit), payers, total, mjS(MjStr::PointUnit));
      } else {
        if (g_mjPlayerCount == 3) {
          int total = r.ndTsumoS + r.ndTsumoD;
          snprintf(payBuf, sizeof(payBuf), "%s%d%s / %s%d%s (%d%s)",
            mjS(MjStr::NonDealerPay), r.ndTsumoD, mjS(MjStr::PointUnit),
            mjS(MjStr::DealerPay), r.ndTsumoS, mjS(MjStr::PointUnit), total, mjS(MjStr::PointUnit));
        } else {
          int total = r.ndTsumoS * 2 + r.ndTsumoD;
          snprintf(payBuf, sizeof(payBuf), "%s%d%s / %s%d%s (%d%s)",
            mjS(MjStr::NonDealerPay), r.ndTsumoD, mjS(MjStr::PointUnit),
            mjS(MjStr::DealerPay), r.ndTsumoS, mjS(MjStr::PointUnit), total, mjS(MjStr::PointUnit));
        }
      }
    } else {
      int pts = isDealer ? r.dealerRon : r.ndRon;
      snprintf(payBuf, sizeof(payBuf), "%d%s", pts, mjS(MjStr::PointUnit));
    }
    strncat(scoreLine, payBuf, sizeof(scoreLine) - strlen(scoreLine) - 1);

    if (r.limitName) {
      strncat(scoreLine, "  ", sizeof(scoreLine) - strlen(scoreLine) - 1);
      strncat(scoreLine, r.limitName, sizeof(scoreLine) - strlen(scoreLine) - 1);
    }

    int scoreFontSz = (g_mjLang == MjLang::EN) ? 44 : 68;
    // Auto-shrink font so the score line fits within the content width
    if (g_ofrReady) {
      g_ofr.setDrawer(M5.Display);
      for (int tries = 0; tries < 6 && scoreFontSz >= 20; ++tries) {
        g_ofr.setFontSize(scoreFontSz);
        uint32_t tw = g_ofr.getTextWidth("%s", scoreLine);
        if ((int)tw <= cw) break;
        scoreFontSz -= 4;
      }
    }
    Serial.printf("[MJ] scoreLine(%d): \"%s\" @ y=%d sz=%d\n", (int)g_mjLang, scoreLine, ry, scoreFontSz);
    drawText(scoreLine, cx, ry, TFT_BLACK, scoreFontSz, Align::TopLeft, 0xF7BE);
    ry += scoreFontSz + 18;
  }

  // ---- Separator ----
  M5.Display.drawLine(cx, ry, cx + cw, ry, 0xC618);
  ry += 18;

  // ---- Yaku list (two columns / four invisible columns) ----
  // Col1: name left-aligned at yakuX, han right-aligned at hanR1
  // Col2: name left-aligned at yakuX2, han right-aligned at hanR2
  int colGap = 30;
  int colW = (cw - colGap) / 2;
  int yakuX  = cx;                        // col1 name left edge
  int hanR1  = cx + colW;                 // col1 翻 right edge
  int yakuX2 = cx + colW + colGap;        // col2 name left edge
  int hanR2  = cx + cw;                   // col2 翻 right edge
  int col1N  = (r.yakuN + 1) / 2;        // rows in first column
  int maxRowsDrawn = col1N;

  // Auto-size font to fit all rows + total
  int availH = (panelY + panelH - 80) - ry;
  int yakuFontSz = (g_mjLang == MjLang::EN) ? 36 : 56;
  int yakuLineH = yakuFontSz + 16;
  while (maxRowsDrawn * yakuLineH + yakuLineH + 30 > availH && yakuFontSz > 20) {
    yakuFontSz -= 4;
    yakuLineH = yakuFontSz + 12;
  }

  // Draw vertical divider between columns
  if (r.yakuN > col1N) {
    int divX = cx + colW + colGap / 2;
    int divY1 = ry;
    int divY2 = ry + maxRowsDrawn * yakuLineH - 8;
    M5.Display.drawLine(divX, divY1, divX, divY2, 0xC618);
  }

  for (int i = 0; i < r.yakuN; i++) {
    int col = (i < col1N) ? 0 : 1;
    int row = (i < col1N) ? i : i - col1N;
    int nameX = (col == 0) ? yakuX : yakuX2;
    int hanRX = (col == 0) ? hanR1 : hanR2;
    int yy = ry + row * yakuLineH;
    if (yy > panelY + panelH - yakuLineH - 20) break;
    Serial.printf("[MJ] yaku[%d]: name=\"%s\" han=%d col=%d row=%d\n", i, r.yaku[i].name ? r.yaku[i].name : "(null)", r.yaku[i].han, col, row);
    // Yaku name — left-aligned in column
    snprintf(buf, sizeof(buf), "%s", r.yaku[i].name);
    drawText(buf, nameX, yy, 0x0340, yakuFontSz, Align::TopLeft, 0xF7BE);
    // Han count — right-aligned in column
    snprintf(buf, sizeof(buf), "%d%s", r.yaku[i].han, mjS(MjStr::HanUnit));
    drawText(buf, hanRX, yy, 0xC180, yakuFontSz, Align::TopRight, 0xF7BE);
  }

  // ---- Total ----
  int totalY = ry + maxRowsDrawn * yakuLineH + 10;
  if (totalY < panelY + panelH - 80) {
    M5.Display.drawLine(cx, totalY, cx + cw, totalY, 0xC618);
    totalY += 12;
    int totalFontSz = (g_mjLang == MjLang::EN) ? 40 : 60;
    drawText(mjS(MjStr::TotalLabel), yakuX, totalY, TFT_BLACK, totalFontSz, Align::TopLeft, 0xF7BE);
    snprintf(buf, sizeof(buf), "%d%s", r.han, mjS(MjStr::HanUnit));
    drawText(buf, hanR1, totalY, 0xC180, totalFontSz, Align::TopRight, 0xF7BE);
  }

  // ---- Footer ----
  drawText(mjS(MjStr::ClickBack), w / 2, h - 5, TFT_DARKGREY, 44, Align::BottomCenter, TFT_WHITE);

  // Status bar overlay
  drawStatusBar(0x18A3);

  M5.Display.endWrite();
}

void drawMahjongCalculator() {
  if (g_mjPage == 0) {
    drawMahjongPicker();
  } else {
    drawMahjongResult();
  }
}
