#include "app.h"
#include <qrcode.h>
#include <list>
#include "logo.h"

// --- OpenFontRender filesystem support (PSRAM memory-backed) ---
// FreeType's cache manager may call fopen/fread/fseek/ftell internally
// even when the font was loaded from a memory buffer.  We redirect all
// file I/O to the PSRAM font buffer so the SD card is never touched
// during font rendering.

struct OfrMemFile {
  const uint8_t* data;
  size_t         size;
  size_t         pos;
};
static OfrMemFile s_ofrMemFile = {nullptr, 0, 0};

FT_FILE *OFR_fopen(const char *filename, const char *mode) {
  // Serve any font file request from the PSRAM buffer
  extern uint8_t* g_fontBuf;
  extern size_t   g_fontBufSize;
  if (!g_fontBuf || g_fontBufSize == 0) return nullptr;
  s_ofrMemFile = {g_fontBuf, g_fontBufSize, 0};
  return (FT_FILE*)&s_ofrMemFile;
}

void OFR_fclose(FT_FILE *stream) {
  // Nothing to close — memory buffer is persistent
}

size_t OFR_fread(void *ptr, size_t size, size_t nmemb, FT_FILE *stream) {
  OfrMemFile* mf = (OfrMemFile*)stream;
  size_t total = size * nmemb;
  size_t avail = (mf->pos < mf->size) ? (mf->size - mf->pos) : 0;
  if (total > avail) total = avail;
  if (total > 0) {
    memcpy(ptr, mf->data + mf->pos, total);
    mf->pos += total;
  }
  return total;
}

int OFR_fseek(FT_FILE *stream, long int offset, int whence) {
  OfrMemFile* mf = (OfrMemFile*)stream;
  long newPos;
  switch (whence) {
    case SEEK_SET: newPos = offset; break;
    case SEEK_CUR: newPos = (long)mf->pos + offset; break;
    case SEEK_END: newPos = (long)mf->size + offset; break;
    default: return -1;
  }
  if (newPos < 0 || (size_t)newPos > mf->size) return -1;
  mf->pos = (size_t)newPos;
  return 0;
}

long int OFR_ftell(FT_FILE *stream) {
  return (long int)((OfrMemFile*)stream)->pos;
}

// ========================
// Core global definitions
// ========================
const char* kAppName = "M5Stack Tab 5 Adventure";
const char* kAppVersion = "0.1.0";
const char* kAuthor = "Yule Show";
const char* kGithubUrl = "https://github.com/yuleshow";

Screen g_screen = Screen::Welcome;
bool g_needsRedraw = true;
bool g_sdMounted = false;
Icon g_icons[8];

const char* kIconLabels[kIconCount] = {
  "Calendar", "To-Do", "Photo Frame", "Mahjong",
  "Toys", "Mac Stats", "Setup", "About"
};

// OpenFontRender global
OpenFontRender g_ofr;
bool g_ofrReady = false;
uint8_t* g_fontBuf = nullptr;  // Font data in PSRAM (persistent)
size_t   g_fontBufSize = 0;

// Dashboard icon sprites cached in PSRAM (loaded once at boot)
static M5Canvas* s_iconSprites[kIconCount] = {};
static bool s_iconsLoaded = false;

static void loadIconSprites() {
  if (s_iconsLoaded || !g_sdMounted) return;
  int loaded = 0;
  for (int i = 0; i < kIconCount; i++) {
    char path[64];
    snprintf(path, sizeof(path), "/icons/icon-%d.png", i + 1);
    File file = SD_MMC.open(path);
    if (!file) { continue; }
    size_t sz = file.size();
    uint8_t* buf = (uint8_t*)heap_caps_malloc(sz, MALLOC_CAP_SPIRAM);
    if (!buf) { file.close(); continue; }
    file.read(buf, sz);
    file.close();
    s_iconSprites[i] = new M5Canvas(&M5.Display);
    s_iconSprites[i]->setPsram(true);
    if (!s_iconSprites[i]->createSprite(256, 256)) {
      delete s_iconSprites[i];
      s_iconSprites[i] = nullptr;
      heap_caps_free(buf);
      continue;
    }
    s_iconSprites[i]->drawPng(buf, sz, 0, 0);
    heap_caps_free(buf);
    loaded++;
  }
  s_iconsLoaded = true;
  Serial.printf("Dashboard icons loaded to PSRAM: %d/%d\n", loaded, kIconCount);
}

// ========================
// Core utility functions
// ========================

void loadTTFFont() {
  if (!g_sdMounted) {
    Serial.println("TTF load skipped: SD not mounted");
    return;
  }
  // Verify font file exists before attempting to load
  bool exists = SD_MMC.exists("/fonts/GenYoMinTW-Regular.ttf");
  Serial.printf("TTF file exists: %s\n", exists ? "YES" : "NO");
  if (!exists) return;

  // Read the entire font file into PSRAM so FreeType never needs the SD card again
  if (!g_fontBuf) {
    File f = SD_MMC.open("/fonts/GenYoMinTW-Regular.ttf", "r");
    if (!f) { Serial.println("TTF open failed"); return; }
    g_fontBufSize = f.size();
    g_fontBuf = (uint8_t*)heap_caps_malloc(g_fontBufSize, MALLOC_CAP_SPIRAM);
    if (!g_fontBuf) {
      Serial.printf("TTF PSRAM alloc failed (%u bytes)\n", g_fontBufSize);
      f.close();
      return;
    }
    size_t r = f.read(g_fontBuf, g_fontBufSize);
    f.close();
    Serial.printf("TTF loaded to PSRAM: %u / %u bytes\n", r, g_fontBufSize);
    if (r != g_fontBufSize) {
      heap_caps_free(g_fontBuf);
      g_fontBuf = nullptr;
      return;
    }
  }

  g_ofr.setDrawer(M5.Display);
  g_ofr.setSerial(Serial);
  // Increase FreeType glyph cache (default is 1 byte = no caching!)
  // 1 face, 32 sizes, 4MB bitmap cache in PSRAM
  g_ofr.setCacheSize(1, 32, 1 * 1024 * 1024);
  FT_Error err = g_ofr.loadFont(g_fontBuf, g_fontBufSize);
  if (err == 0) {
    g_ofrReady = true;
    g_ofr.setBackgroundFillMethod(BgFillMethod::None);
    Serial.printf("TTF font loaded from PSRAM OK (%u bytes)\n", g_fontBufSize);
  } else {
    Serial.printf("TTF font load FAILED: %d\n", err);
  }
}



// Draw text using TTF font (fallback to basic built-in font if not loaded)
void drawText(const char* str, int x, int y, uint16_t color, int size,
              Align align, uint16_t bg) {
  if (!str || !str[0]) return;
  if (g_ofrReady) {
    // Re-bind drawer every call — sprite operations (pushSprite /
    // pushRotateZoom) can silently redirect OFR's render target,
    // causing drawString to return 0.  This is a cheap pointer
    // assignment that guarantees the drawer is always valid.
    g_ofr.setDrawer(M5.Display);
    g_ofr.setFontSize(size);
    g_ofr.setFontColor(color, bg);
    g_ofr.setAlignment(align);
    uint16_t n = g_ofr.drawString(str, x, y);
    if (n == 0) {
      Serial.printf("[OFR WARN] drawString returned 0: str=\"%s\" @(%d,%d) sz=%d\n",
        str, x, y, size);
    }
  } else {
    M5.Display.setTextColor(color);
    M5.Display.drawString(str, x, y);
  }
}

// Recursively delete macOS-generated dot files (.DS_Store, ._, .Spotlight, .Trashes, etc.)
void cleanMacDotFiles(const char* dirPath) {
  File dir = SD_MMC.open(dirPath);
  if (!dir || !dir.isDirectory()) return;

  std::list<String> filesToDelete;
  std::list<String> dirsToDelete;
  std::list<String> subDirs;

  File entry = dir.openNextFile();
  while (entry) {
    String name = entry.name();  // full path
    // Get just the filename part
    int lastSlash = name.lastIndexOf('/');
    String fname = (lastSlash >= 0) ? name.substring(lastSlash + 1) : name;

    if (fname.startsWith(".")) {
      if (entry.isDirectory()) {
        // Delete contents first, then the directory
        cleanMacDotFiles(name.c_str());
        dirsToDelete.push_back(name);
      } else {
        filesToDelete.push_back(name);
      }
    } else if (entry.isDirectory()) {
      subDirs.push_back(name);
    }
    entry = dir.openNextFile();
  }
  dir.close();

  // Delete dot files, then dot directories
  for (auto& path : filesToDelete) {
    SD_MMC.remove(path.c_str());
    Serial.printf("Deleted file: %s\n", path.c_str());
  }
  for (auto& path : dirsToDelete) {
    SD_MMC.rmdir(path.c_str());
    Serial.printf("Deleted dir: %s\n", path.c_str());
  }

  // Recurse into non-dot subdirectories
  for (auto& sub : subDirs) {
    cleanMacDotFiles(sub.c_str());
  }
}

// ========================
// Universal status bar (time top-left, battery top-right)
// ========================
static constexpr int kStatusBarH = 28;

void drawStatusBar(uint16_t bgColor) {
  int w = M5.Display.width();

  // --- Time (top-left) ---
  {
    struct tm timeinfo;
    char timeBuf[16] = "--:--";
    if (getLocalTime(&timeinfo, 0)) {
      strftime(timeBuf, sizeof(timeBuf), "%H:%M", &timeinfo);
    }
    drawText(timeBuf, 8, 4, TFT_WHITE, 20, Align::TopLeft, bgColor);
  }

  // --- Battery (top-right) ---
  {
    int level = M5.Power.getBatteryLevel();  // 0-100 or -1
    bool charging = (M5.Power.isCharging() == m5::Power_Class::is_charging_t::is_charging);

    // Battery icon (26x14)
    int bx = w - 44, by = 6;
    int bw = 26, bh = 14;
    uint16_t borderCol = TFT_WHITE;
    M5.Display.drawRect(bx, by, bw, bh, borderCol);
    M5.Display.fillRect(bx + bw, by + 3, 3, 8, borderCol); // nub

    // Fill based on level
    uint16_t fillCol = TFT_GREEN;
    if (level >= 0) {
      if (level <= 15) fillCol = TFT_RED;
      else if (level <= 40) fillCol = TFT_YELLOW;
      int fillW = (bw - 4) * level / 100;
      if (fillW > 0) M5.Display.fillRect(bx + 2, by + 2, fillW, bh - 4, fillCol);
      // Clear unfilled part
      int clearW = (bw - 4) - fillW;
      if (clearW > 0) M5.Display.fillRect(bx + 2 + fillW, by + 2, clearW, bh - 4, bgColor);
    }

    // Percentage text
    char batBuf[8];
    if (level >= 0) snprintf(batBuf, sizeof(batBuf), "%d%%", level);
    else snprintf(batBuf, sizeof(batBuf), "?%%");
    drawText(batBuf, bx - 4, 4, TFT_WHITE, 16, Align::TopRight, bgColor);

    // Charging indicator — draw a small lightning bolt with primitives
    if (charging) {
      int lx = bx - 18, ly = by;
      M5.Display.fillTriangle(lx+4, ly, lx, ly+6, lx+6, ly+6, TFT_YELLOW);
      M5.Display.fillTriangle(lx+2, ly+5, lx+6, ly+5, lx+4, ly+12, TFT_YELLOW);
    }
  }
}

// ========================
// Universal back button (lower-right corner)
// ========================
static constexpr int kBackBtnW = 80;
static constexpr int kBackBtnH = 44;
static constexpr int kBackBtnMargin = 12;

void drawBackButton(uint16_t bgColor) {
  int w = M5.Display.width();
  int h = M5.Display.height();
  int bx = w - kBackBtnW - kBackBtnMargin;
  int by = h - kBackBtnH - kBackBtnMargin;
  M5.Display.fillRoundRect(bx, by, kBackBtnW, kBackBtnH, 10, 0x3186);
  M5.Display.drawRoundRect(bx, by, kBackBtnW, kBackBtnH, 10, TFT_WHITE);
  drawText("\xe2\x86\x90", bx + kBackBtnW / 2, by + kBackBtnH / 2, TFT_WHITE, 24, Align::MiddleCenter, 0x3186); // ←
}

bool hitBackButton(int tx, int ty) {
  int w = M5.Display.width();
  int h = M5.Display.height();
  int bx = w - kBackBtnW - kBackBtnMargin;
  int by = h - kBackBtnH - kBackBtnMargin;
  return (tx >= bx && tx <= bx + kBackBtnW && ty >= by && ty <= by + kBackBtnH);
}


static char g_iconPath[64];
const char* getIconPath(int index) {
  snprintf(g_iconPath, sizeof(g_iconPath), "/icons/icon-%d.png", index + 1);
  return g_iconPath;
}

void layoutIcons() {
  int w = M5.Display.width();
  int h = M5.Display.height();
  int margin = 20;
  int gap = 12;
  int rows = 2;
  int cols = 4;

  int iconW = (w - margin * 2 - gap * (cols - 1)) / cols;
  int iconH = (h - margin * 2 - gap * (rows - 1)) / rows;

  for (int i = 0; i < kIconCount; ++i) {
    int row = i / cols;
    int col = i % cols;
    int x = margin + col * (iconW + gap);
    int y = margin + row * (iconH + gap);
    g_icons[i] = {kIconLabels[i], x, y, iconW, iconH};
  }
}

void drawQRCode(const char* text, int x, int y, int size) {
  const int version = 4;  // 33x33 modules
  QRCode qrcode;
  uint8_t qrcodeData[qrcode_getBufferSize(version)];
  qrcode_initText(&qrcode, qrcodeData, version, ECC_LOW, text);

  int scale = size / qrcode.size;
  if (scale < 1) {
    scale = 1;
  }
  int drawSize = qrcode.size * scale;
  M5.Display.fillRect(x, y, drawSize, drawSize, TFT_WHITE);
  for (int row = 0; row < qrcode.size; ++row) {
    for (int col = 0; col < qrcode.size; ++col) {
      if (qrcode_getModule(&qrcode, col, row)) {
        M5.Display.fillRect(x + col * scale, y + row * scale, scale, scale, TFT_BLACK);
      }
    }
  }
  M5.Display.drawRect(x, y, drawSize, drawSize, TFT_BLACK);
}

bool hitTest(const Icon& icon, int x, int y) {
  return x >= icon.x && x <= (icon.x + icon.w) && y >= icon.y && y <= (icon.y + icon.h);
}

// ========================
// Screen drawing functions
// ========================

void drawWelcome() {
  M5.Display.clear(TFT_BLACK);

  int w = M5.Display.width();
  int h = M5.Display.height();

  // Large centered app name
  drawText(kAppName, w / 2, h / 2 - 50, TFT_WHITE, 42, Align::MiddleCenter, TFT_BLACK);

  // Chinese subtitle centered
  drawText("有趣的ESP32之旅", w / 2, h / 2 + 10, TFT_WHITE, 36, Align::MiddleCenter, TFT_BLACK);

  // Left-aligned version info
  char infoBuf[128];
  snprintf(infoBuf, sizeof(infoBuf), "Version: %s", kAppVersion);
  drawText(infoBuf, 20, h / 2 + 50, TFT_WHITE, 20, Align::TopLeft, TFT_BLACK);
  snprintf(infoBuf, sizeof(infoBuf), "Author: %s", kAuthor);
  drawText(infoBuf, 20, h / 2 + 75, TFT_WHITE, 20, Align::TopLeft, TFT_BLACK);
  snprintf(infoBuf, sizeof(infoBuf), "Build: %s %s", __DATE__, __TIME__);
  drawText(infoBuf, 20, h / 2 + 100, TFT_WHITE, 20, Align::TopLeft, TFT_BLACK);

  // Show SD card status
  snprintf(infoBuf, sizeof(infoBuf), "SD Card: %s", g_sdMounted ? "OK" : "Not Found");
  drawText(infoBuf, 20, h / 2 + 125, g_sdMounted ? TFT_GREEN : TFT_RED, 20, Align::TopLeft, TFT_BLACK);

  // Show WiFi / web server status
  if (g_wifiConnected) {
    snprintf(infoBuf, sizeof(infoBuf), "WiFi: %s", WiFi.localIP().toString().c_str());
    drawText(infoBuf, 20, h / 2 + 150, TFT_GREEN, 20, Align::TopLeft, TFT_BLACK);
    snprintf(infoBuf, sizeof(infoBuf), "Screenshot: http://%s/screenshot", WiFi.localIP().toString().c_str());
    drawText(infoBuf, 20, h / 2 + 175, TFT_WHITE, 20, Align::TopLeft, TFT_BLACK);
  } else {
    drawText("WiFi: Not Connected", 20, h / 2 + 150, TFT_RED, 20, Align::TopLeft, TFT_BLACK);
  }

  int qrSize = 140;
  int logoX = 150;
  int logoY = 150;
  int qrX = w - qrSize - 20;
  int qrY = h - qrSize - 20;

  // Draw logo
  M5.Display.setSwapBytes(true);
  M5.Display.pushImage(logoX, logoY, kLogoWidth, kLogoHeight, kLogoData);
  M5.Display.setSwapBytes(false);

  // Draw QR code
  drawQRCode(kGithubUrl, qrX, qrY, qrSize);
  drawText("GitHub", qrX, qrY - 14, TFT_WHITE, 16, Align::TopLeft, TFT_BLACK);

  drawStatusBar(TFT_BLACK);
}

void drawDashboard() {
  M5.Display.clear(TFT_BLACK);
  M5.Display.setTextColor(TFT_WHITE);
  layoutIcons();

  for (int i = 0; i < kIconCount; ++i) {
    const auto& icon = g_icons[i];
    bool iconDrawn = false;

    // Use PSRAM-cached icon sprite (no SD access at runtime)
    if (s_iconSprites[i]) {
      int srcWidth = s_iconSprites[i]->width();
      int srcHeight = s_iconSprites[i]->height();
      int imgX = icon.x + (icon.w - kIconDisplaySize) / 2;
      int imgY = icon.y + (icon.h - kIconDisplaySize) / 2;
      float scaleX = (float)kIconDisplaySize / srcWidth;
      float scaleY = (float)kIconDisplaySize / srcHeight;
      float scale = min(scaleX, scaleY);
      int displayW = srcWidth * scale;
      int displayH = srcHeight * scale;
      int finalX = imgX + (kIconDisplaySize - displayW) / 2;
      int finalY = imgY + (kIconDisplaySize - displayH) / 2;
      s_iconSprites[i]->pushRotateZoom(finalX + displayW / 2, finalY + displayH / 2,
                                       0, scale, scale);
      iconDrawn = true;
    }

    // Always draw label below the icon
    int labelY = icon.y + icon.h - 35;
    drawText(icon.label, icon.x + icon.w / 2, labelY, TFT_WHITE, 24, Align::TopCenter);

    // Draw border if icon not loaded
    if (!iconDrawn) {
      M5.Display.drawRect(icon.x, icon.y, icon.w, icon.h, TFT_WHITE);
    }
  }

  // Status bar overlay (on dashboard, just time + battery, no back button)
  drawStatusBar(TFT_BLACK);
}

void drawAppScreen(int index) {
  M5.Display.clear(TFT_BLACK);
  char appBuf[16];
  snprintf(appBuf, sizeof(appBuf), "App %d", index + 1);
  drawText(appBuf, 20, 40, TFT_WHITE, 36, Align::TopLeft, TFT_BLACK);
  drawText("Tap anywhere to return", 20, 80, TFT_WHITE, 20, Align::TopLeft, TFT_BLACK);
  drawStatusBar(TFT_BLACK);
  drawBackButton(TFT_BLACK);
}

// ========================
// setup() and loop()
// ========================

void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  M5.Display.setRotation(kRotationLandscape);
  M5.Display.setBrightness(kBrightness);

  // Initialize SD card with M5Stack Tab 5 pins (SD_MMC)
  SD_MMC.setPins(43, 44, 39, 40, 41, 42); // CLK, CMD, D0, D1, D2, D3
  g_sdMounted = SD_MMC.begin("/sdcard", true); // One bit mode

  // Delete macOS dot files from SD card
  if (g_sdMounted) cleanMacDotFiles("/");

  // Load TTF font from SD card
  loadTTFFont();

  // Load mahjong tile sprites from SD card PNGs into PSRAM
  loadMjSprites();

  // Load dashboard icon sprites from SD card PNGs into PSRAM
  loadIconSprites();

  // USB MSC is activated on-demand from the Setup screen.
  // With USB_MODE=1, Serial uses USB-Serial-JTAG (always works for
  // upload/debug). When user taps "Enable MSC", we swap the FSLS PHY
  // and call USB.begin() to start TinyUSB with MSC on the USB-C port.

  // Load persisted settings (timezone, etc.)
  loadSavedSettings();

  // Initialize random seed
  randomSeed(esp_random());

  g_screen = Screen::Welcome;
  g_needsRedraw = false;

  // Draw welcome screen immediately
  drawWelcome();

  startWebServer();
}

void loop() {
  M5.update();

  tryConnectWiFi();
  if (g_wifiConnected) g_webServer.handleClient();

  // Poll Mac Stats server
  if (g_screen == Screen::App6) pollMacStats();

  if (g_needsRedraw) {
    g_needsRedraw = false;
    switch (g_screen) {
      case Screen::Dashboard:
        drawDashboard();
        break;
      case Screen::App1:
        if (g_calNeedsLoad) {
          // Show loading screen first
          M5.Display.clear(TFT_BLACK);
          drawText("Loading calendar...", M5.Display.width() / 2, M5.Display.height() / 2,
                   TFT_WHITE, 32, Align::TopCenter);
          drawStatusBar(TFT_BLACK);
          drawBackButton(TFT_BLACK);
          // Fetch will happen on next loop iteration
          break;
        }
        if (g_calDetailDay >= 0) {
          drawCalendarDetail();
        } else {
          drawCalendar();
        }
        break;
      case Screen::App2:
        drawTodoList();
        break;
      case Screen::App3:
        drawPhotoFrame();
        break;
      case Screen::App4:
        drawMahjongCalculator();
        break;
      case Screen::App5:
        drawToys();
        break;
      case Screen::App6:
        drawMacStats();
        break;
      case Screen::App7:
        drawSetup();
        if (g_tzPopupActive) drawTimezonePopup();
        if (g_photoFolderPopupActive) drawPhotoFolderPopup();
        if (g_statsIpPopupActive) drawStatsIpPopup();
        break;
      case Screen::App8:
        drawWelcome();
        break;
      case Screen::Welcome:
        drawWelcome();
        break;
    }
  }

  // Deferred calendar fetch — runs after "Loading..." screen was drawn
  if (g_calNeedsLoad && g_screen == Screen::App1) {
    g_calNeedsLoad = false;
    loadCalendarEvents();
    g_needsRedraw = true;
    return;  // redraw calendar on next loop
  }

  // Toys sub-apps: continuous animation redraw
  if (g_screen == Screen::App5) {
    ToySubApp sub = getToySubApp();
    if (sub == ToySubApp::Clock || sub == ToySubApp::Sky || sub == ToySubApp::Terminal || sub == ToySubApp::PwCrack) {
      drawToys();
    }
  }

  // Keep updating photo frame for slideshow (only when timer expires or forced)
  if (g_screen == Screen::App3 &&
      (g_forcePhotoRedraw || g_currentPhotoIndex < 0 ||
       millis() - g_lastPhotoChange >= kPhotoInterval)) {
    drawPhotoFrame();
  }

  auto t = M5.Touch.getDetail();
  if (t.wasPressed()) {
    int tx = t.x;
    int ty = t.y;

    // Debounce: skip touch events within 500ms of a screen transition
    static unsigned long lastScreenChange = 0;
    unsigned long now = millis();
    if (now - lastScreenChange < 500) {
      Serial.printf("Touch debounced at (%d,%d) dt=%lu\n", tx, ty, now - lastScreenChange);
      return;
    }

    Serial.printf("Touch at (%d,%d) screen=%d\n", tx, ty, (int)g_screen);

    // Welcome screen: tap anywhere to enter dashboard
    if (g_screen == Screen::Welcome) {
      g_screen = Screen::Dashboard;
      g_needsRedraw = true;
      lastScreenChange = millis();
      return;
    }

    // Universal back button (lower-right corner) — any non-dashboard screen returns to dashboard
    if (g_screen != Screen::Dashboard && g_screen != Screen::Welcome && hitBackButton(tx, ty)) {
      if (g_screen == Screen::App4) g_mjFirstDraw = true; // mahjong: force full clear on re-entry
      // Toys sub-apps: back goes to Toys menu first
      if (g_screen == Screen::App5 && handleToyBackButton()) {
        lastScreenChange = millis();
        return;
      }
      g_screen = Screen::Dashboard;
      g_needsRedraw = true;
      lastScreenChange = millis();
      return;
    }

    // Toys menu touch handling
    if (g_screen == Screen::App5) {
      if (handleToysTouch(tx, ty)) {
        lastScreenChange = millis();
        return;
      }
    }

    if (g_screen == Screen::Dashboard) {
      for (int i = 0; i < 8; ++i) {
        if (hitTest(g_icons[i], tx, ty)) {
          g_screen = static_cast<Screen>(static_cast<int>(Screen::App1) + i);
          Serial.printf("Icon %d hit -> screen %d\n", i, (int)g_screen);
          // Load calendar events when entering calendar
          if (i == 0) {
            g_calDetailDay = -1;
            g_calDetailScroll = 0;
            g_calNeedsLoad = true;  // defer fetch to next loop so Loading screen shows first
          }
          // Load tasks when entering todo
          if (i == 1) {
            loadTodoTasks();
            g_taskScrollOffset = 0;
          }
          // Load photo list when entering photo frame
          if (i == 2) {
            loadPhotoList();
            g_currentPhotoIndex = -1;
          }
          // Set first-draw flag when entering mahjong
          if (i == 3) {
            g_mjFirstDraw = true;
          }
          // Init Toys menu when entering App5
          if (i == 4) {
            initToys();
          }
          // Init Mac Stats when entering App6
          if (i == 5) {
            initMacStats();
          }
          g_needsRedraw = true;
          lastScreenChange = millis();
          return;
        }
      }
      return;
    }

    // Calendar navigation
    if (g_screen == Screen::App1) {
      // Top-left corner (100x100 area) = back (detail->week or week->dashboard)
      if (tx < 100 && ty < 100) {
        if (g_calDetailDay >= 0) {
          g_calDetailDay = -1;
          g_calDetailScroll = 0;
        } else {
          g_screen = Screen::Dashboard;
          lastScreenChange = millis();
        }
        g_needsRedraw = true;
        return;
      }

      if (g_calDetailDay >= 0) {
        // Detail view: tap back button area or top half = scroll up, bottom half = scroll down
        if (ty < M5.Display.height() / 2) {
          g_calDetailScroll -= 3;
          if (g_calDetailScroll < 0) g_calDetailScroll = 0;
        } else {
          g_calDetailScroll += 3;
        }
        g_needsRedraw = true;
        return;
      }

      // Week view
      int headerHeight = 50;
      int footerHeight = 25;
      int availableHeight = M5.Display.height() - headerHeight - footerHeight;
      int cellH = availableHeight / 7;

      // Tap on day row (right side, x >= 180 = event area) -> enter detail view
      if (tx >= 180 && ty >= headerHeight && ty < headerHeight + 7 * cellH) {
        int tappedDow = (ty - headerHeight) / cellH;
        if (tappedDow >= 0 && tappedDow < 7) {
          g_calDetailDay = tappedDow;
          g_calDetailScroll = 0;
          g_needsRedraw = true;
          return;
        }
      }

      // Left side or footer = week navigation
      if (tx < M5.Display.width() / 2) {
        g_weekOffset--;
      } else {
        g_weekOffset++;
      }
      g_needsRedraw = true;
      return;
    }

    // Todo list navigation
    if (g_screen == Screen::App2) {
      // Top-left corner (100x100 area) = back to dashboard
      if (tx < 100 && ty < 100) {
        g_screen = Screen::Dashboard;
        g_needsRedraw = true;
        lastScreenChange = millis();
        return;
      }

      int visibleTasks = (M5.Display.height() - 80) / 80;

      // Left half = scroll up
      if (tx < M5.Display.width() / 2) {
        if (g_taskScrollOffset > 0) {
          g_taskScrollOffset--;
          g_needsRedraw = true;
        }
        return;
      }

      // Right half = scroll down
      if (tx >= M5.Display.width() / 2) {
        if (g_taskScrollOffset + visibleTasks < g_taskCount) {
          g_taskScrollOffset++;
          g_needsRedraw = true;
        }
        return;
      }
      return;
    }

    // Mahjong calculator navigation
    if (g_screen == Screen::App4) {
      // Language switch button (before battery area)
      {
        int hitX = M5.Display.width() - 210, hitY = 0;
        int hitW = 100, hitH = 48;
        if (tx >= hitX && tx <= hitX + hitW && ty <= hitH) {
          g_mjLang = (MjLang)(((int)g_mjLang + 1) % 3);
          // Immediate visual feedback: redraw just the button
          {
            const char* langNames[] = {"\xe4\xb8\xad", "\xe6\x97\xa5", "EN"};
            int lbW = 52, lbH = 32;
            int lbX = M5.Display.width() - 170, lbY = 8;
            M5.Display.fillRoundRect(lbX, lbY, lbW, lbH, 6, 0x4E8A);
            drawText(langNames[(int)g_mjLang], lbX + lbW / 2, lbY + lbH / 2, TFT_WHITE, 20, Align::MiddleCenter, 0x4E8A);
          }
          // Re-calculate on result page so yaku/limit names update to new language
          if (g_mjPage == 1) {
            mjTryCalculate();
            g_mjPage = 1; // ensure we stay on result page
          }
          g_mjFirstDraw = true;
          g_needsRedraw = true;
          return;
        }
      }

      // Results page: tap anywhere to go back to picker
      if (g_mjPage == 1) {
        g_mjPage = 0;
        g_mjFirstDraw = true; // force full screen clear when returning to picker
        g_needsRedraw = true;
        return;
      }

      // Condition buttons (y = kMjCondY to kMjCondY + kMjCondH)
      if (ty >= kMjCondY && ty <= kMjCondY + kMjCondH) {
        int cx = 65;
        for (int ci = 0; ci < 6; ci++) {
          if (tx >= cx && tx <= cx + kMjCondW) {
            switch (ci) {
              case 0: // Round wind: toggle East/South
                g_mjRoundWind = (g_mjRoundWind == 27) ? 28 : 27;
                break;
              case 1: // Seat wind: cycle E->S->W->N
                g_mjSeatWind++;
                if (g_mjSeatWind > 30) g_mjSeatWind = 27;
                break;
              case 2: // Riichi: cycle 無->立直->立直一發->雙立直->雙立直一發
                g_mjRiichi = (g_mjRiichi + 1) % kMjRiichiModeCount;
                break;
              case 3: // Win method: cycle through 9 methods
                g_mjWinMethod = (g_mjWinMethod + 1) % kMjWinMethodCount;
                break;
              case 4: // Honba: left half -, right half +
                if (tx < cx + kMjCondW / 2) {
                  if (g_mjHonba > 0) g_mjHonba--;
                } else {
                  if (g_mjHonba < 20) g_mjHonba++;
                }
                break;
              case 5: // Dora: left half -, right half +
                if (tx < cx + kMjCondW / 2) {
                  if (g_mjDora > 0) g_mjDora--;
                } else {
                  if (g_mjDora < 13) g_mjDora++;
                }
                break;
            }
            g_mjCondRedraw = true;
            g_needsRedraw = true;
            return;
          }
          cx += kMjCondW + kMjCondGap;
        }
      }

      // Clear/Calculate button hit test (must be before tile grid since it overlaps row 4)
      int btnX = kMjGridX + 7 * (kMjTileW + kMjGapX) + 10;
      int btnY2 = kMjGridY + 3 * (kMjTileH + kMjGapY);
      int btnW = (M5.Display.width() - btnX - 10) / 2 - 5;
      if (ty >= btnY2 && ty <= btnY2 + kMjTileH) {
        if (tx >= btnX && tx <= btnX + btnW) {
          // Clear button - reset everything
          memset(g_mjHand, 0, sizeof(g_mjHand));
          g_mjWinTile = -1;
          g_mjMeldCount = 0;
          g_mjErrMsg[0] = '\0';
          g_mjSelMode = 0;       // reset mode to 手牌
          g_mjWinMethod = 0;     // reset 和牌 to 榮和
          g_mjRoundWind = 27;    // reset 場風 to 東場
          g_mjSeatWind = 27;     // reset 自風 to 東家
          g_mjRiichi = 0;
          g_mjHonba = 0;
          g_mjDora = 0;
          g_mjFirstDraw = true;  // force full redraw
          g_needsRedraw = true;
          return;
        }
        int calcBtnX = btnX + btnW + 10;
        if (tx >= calcBtnX && tx <= calcBtnX + btnW) {
          // Calculate button
          mjTryCalculate();
          return;
        }
      }

      // Tile picker grid hit test
      if (ty >= kMjGridY && ty < kMjGridY + 4 * (kMjTileH + kMjGapY)) {
        int row = (ty - kMjGridY) / (kMjTileH + kMjGapY);
        int col = (tx - kMjGridX) / (kMjTileW + kMjGapX);
        int maxCol = (row < 3) ? 9 : 7;
        if (col >= 0 && col < maxCol && row >= 0 && row < 4) {
          int tileX = kMjGridX + col * (kMjTileW + kMjGapX);
          int tileY = kMjGridY + row * (kMjTileH + kMjGapY);
          if (tx >= tileX && tx < tileX + kMjTileW &&
              ty >= tileY && ty < tileY + kMjTileH) {
            int tile = (row < 3) ? row * 9 + col : 27 + col;
            g_mjErrMsg[0] = '\0';
            int prevMode = g_mjSelMode;
            switch (g_mjSelMode) {
              case 0: // 手牌 - add to hand
                if (mjTotalUsed(tile) < 4 && mjHandCount() < mjMaxHandTiles())
                  g_mjHand[tile]++;
                break;
              case 1: { // 吃 - add chi meld (3 consecutive)
                if (tile >= 27 || tile % 9 > 6) break; // invalid
                bool canChi = true;
                for (int k = 0; k < 3; k++)
                  if (mjTotalUsed(tile + k) >= 4) { canChi = false; break; }
                if (canChi && g_mjMeldCount < kMjMaxMelds) {
                  g_mjMelds[g_mjMeldCount] = {1, tile};
                  g_mjMeldCount++;
                }
                break;
              }
              case 2: // 碰 - add pon meld (3 same)
                if ((4 - mjTotalUsed(tile)) >= 3 && g_mjMeldCount < kMjMaxMelds) {
                  g_mjMelds[g_mjMeldCount] = {2, tile};
                  g_mjMeldCount++;
                }
                break;
              case 3: // 明槓 - add minkan meld (4 same)
                if ((4 - mjTotalUsed(tile)) >= 4 && g_mjMeldCount < kMjMaxMelds) {
                  g_mjMelds[g_mjMeldCount] = {3, tile};
                  g_mjMeldCount++;
                }
                break;
              case 4: // 暗槓 - add ankan meld (4 same)
                if ((4 - mjTotalUsed(tile)) >= 4 && g_mjMeldCount < kMjMaxMelds) {
                  g_mjMelds[g_mjMeldCount] = {4, tile};
                  g_mjMeldCount++;
                }
                break;
              case 5: // 和了牌
                g_mjWinTile = tile;
                g_mjSelMode = 0; // switch back to 手牌
                break;
            }
            if (g_mjSelMode != prevMode)
              g_mjPartialRedraw = false; // mode changed – full redraw for tab highlight
            else
              g_mjPartialRedraw = true;
            g_needsRedraw = true;
          }
        }
        return;
      }

      // Mode tabs hit test (7 tabs at bottom)
      {
        int tabH = 42, tabGap = 6;
        int tabY = M5.Display.height() - tabH - 8;
        const int tabWidths[] = {120, 80, 80, 110, 110, 130};
        if (ty >= tabY && ty <= tabY + tabH) {
          int tabX = 5;
          for (int i = 0; i < 6; i++) {
            int tw = tabWidths[i];
            if (tx >= tabX && tx <= tabX + tw) {
              g_mjSelMode = i;
              g_needsRedraw = true;
              return;
            }
            tabX += tw + tabGap;
          }
        }
      }

      // Hand display area: tap to remove tiles or melds
      {
        int handY = 120;
        int miniW = 80, miniH = 95;
        if (ty >= handY && ty <= handY + miniH) {
          int hx = 5 + 40; // skip "手牌" label
          int maxH = mjMaxHandTiles();
          // Hand tiles
          for (int t = 0; t < 34; t++) {
            for (int c = 0; c < g_mjHand[t]; c++) {
              if (tx >= hx && tx <= hx + miniW) {
                g_mjHand[t]--;
                g_mjPartialRedraw = true;
                g_needsRedraw = true;
                return;
              }
              hx += miniW;
            }
          }
          // Meld groups: right-aligned (tap to remove entire meld)
          int meldMiniW = 60;
          if (g_mjMeldCount > 0) {
            int totalMeldW = 0;
            for (int mi = 0; mi < g_mjMeldCount; mi++) {
              int meldSize = (g_mjMelds[mi].type >= 3) ? 4 : 3;
              totalMeldW += meldSize * meldMiniW;
              if (mi > 0) totalMeldW += 6;
            }
            int mx = M5.Display.width() - totalMeldW - 5;
            for (int mi = 0; mi < g_mjMeldCount; mi++) {
              if (mi > 0) mx += 6;
              int meldSize = (g_mjMelds[mi].type >= 3) ? 4 : 3;
              int meldTotalW = meldSize * meldMiniW;
              if (tx >= mx && tx <= mx + meldTotalW) {
                for (int j = mi; j < g_mjMeldCount - 1; j++)
                  g_mjMelds[j] = g_mjMelds[j + 1];
                g_mjMeldCount--;
                g_mjPartialRedraw = true;
                g_needsRedraw = true;
                return;
              }
              mx += meldTotalW;
            }
          }
          // Check if tapping on winning tile to clear it
          if (g_mjWinTile >= 0) {
            hx += 8 + 18; // gap + "和" label
            if (tx >= hx && tx <= hx + miniW) {
              g_mjWinTile = -1;
              g_needsRedraw = true;
              return;
            }
          }
        }
      }
      return;
    }

    // Setup screen navigation
    if (g_screen == Screen::App7) {
      if (g_tzPopupActive) {
        handleTimezonePopupTouch(tx, ty);
      } else if (g_photoFolderPopupActive) {
        handlePhotoFolderPopupTouch(tx, ty);
      } else if (g_statsIpPopupActive) {
        handleStatsIpPopupTouch(tx, ty);
      } else {
        handleSetupTouch(tx, ty);
      }
      lastScreenChange = millis();
      return;
    }

    // Photo frame navigation
    if (g_screen == Screen::App3) {
      // Lower-right corner = back to dashboard (same area as back button)
      if (hitBackButton(tx, ty)) {
        g_screen = Screen::Dashboard;
        g_needsRedraw = true;
        lastScreenChange = millis();
        return;
      }

      // Left half = previous photo
      if (tx < M5.Display.width() / 2) {
        if (g_photoCount > 0) {
          g_currentPhotoIndex--;
          if (g_currentPhotoIndex < 0) {
            g_currentPhotoIndex = g_photoCount - 1;
          }
          g_lastPhotoChange = millis(); // Reset timer
          g_forcePhotoRedraw = true;
        }
        return;
      }

      // Right half = next photo
      if (tx >= M5.Display.width() / 2) {
        if (g_photoCount > 0) {
          g_currentPhotoIndex++;
          if (g_currentPhotoIndex >= g_photoCount) {
            g_currentPhotoIndex = 0;
          }
          g_lastPhotoChange = millis(); // Reset timer
          g_forcePhotoRedraw = true;
        }
        return;
      }
      return;
    }

    // Mac Stats: back button
    if (g_screen == Screen::App6) {
      if (hitBackButton(tx, ty)) {
        stopMacStats();
        g_screen = Screen::Dashboard;
        g_needsRedraw = true;
        lastScreenChange = millis();
      }
      return;
    }

    // Other apps: tap anywhere to go back to dashboard
    if (g_screen != Screen::Welcome && g_screen != Screen::Dashboard) {
      g_screen = Screen::Dashboard;
      g_needsRedraw = true;
      lastScreenChange = millis();
      return;
    }
  }

  vTaskDelay(pdMS_TO_TICKS(10));  // yield CPU when idle
}
