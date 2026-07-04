#include "app.h"

// Photo frame state
String g_photoFiles[100];
int g_photoCount = 0;
int g_currentPhotoIndex = -1;
unsigned long g_lastPhotoChange = 0;
const unsigned long kPhotoInterval = 15000; // 15 seconds
bool g_forcePhotoRedraw = false;
int g_photoTransitionMode = 1; // 0=direct, 1=random transition effect
bool g_photoAllFolders = true;
bool g_photoRootOnly = false;
String g_photoSelectedFolders[20];
int g_photoSelectedFolderCount = 0;

static bool isPhotoFile(const String& path) {
  String name = path;
  name.toLowerCase();
  return name.endsWith(".jpg") || name.endsWith(".png") || name.endsWith(".jpeg");
}

static bool isPngPhotoFile(const char* path) {
  String name = String(path);
  name.toLowerCase();
  return name.endsWith(".png");
}

static bool isSelectedPhotoFolder(const String& folderName) {
  if (g_photoRootOnly) return false;
  if (g_photoAllFolders) return true;
  for (int i = 0; i < g_photoSelectedFolderCount; i++) {
    if (g_photoSelectedFolders[i] == folderName) return true;
  }
  return false;
}

static void addPhotosFromDir(const char* path) {
  File dir = SD_MMC.open(path);
  if (!dir || !dir.isDirectory()) {
    if (dir) dir.close();
    return;
  }

  File file = dir.openNextFile();
  while (file && g_photoCount < 100) {
    if (!file.isDirectory() && isPhotoFile(file.name())) {
      g_photoFiles[g_photoCount++] = String(file.path());
    }
    file.close();
    file = dir.openNextFile();
  }
  dir.close();
}

void loadPhotoList() {
  g_photoCount = 0;
  if (!g_sdMounted) {
    Serial.println("[Photo] Skip: SD not mounted");
    return;
  }

  File dir = SD_MMC.open("/photo-frame");
  if (!dir || !dir.isDirectory()) {
    Serial.printf("[Photo] Cannot open /photo-frame (dir=%d isDir=%d)\n", (bool)dir, dir ? dir.isDirectory() : 0);
    if (dir) dir.close();
    return;
  }

  File file = dir.openNextFile();
  while (file && g_photoCount < 100) {
    if (file.isDirectory()) {
      String folderName = String(file.name());
      int slash = folderName.lastIndexOf('/');
      if (slash >= 0) folderName = folderName.substring(slash + 1);
      if (isSelectedPhotoFolder(folderName)) {
        addPhotosFromDir(file.path());
      }
    } else if ((g_photoRootOnly || g_photoAllFolders || g_photoSelectedFolderCount == 0) && isPhotoFile(file.name())) {
      g_photoFiles[g_photoCount++] = String(file.path());
    }
    file.close();
    file = dir.openNextFile();
  }
  dir.close();
  Serial.printf("[Photo] Found %d photos (folders=%s)\n", g_photoCount,
                g_photoRootOnly ? "root" : (g_photoAllFolders ? "all" : "selected"));
}

// Extract JPEG dimensions from buffer (scan for SOF0/SOF2 marker)
static bool getJpgSize(const uint8_t* data, size_t len, int& w, int& h) {
  size_t i = 2; // skip FFD8
  while (i + 4 < len) {
    if (data[i] != 0xFF) return false;
    uint8_t marker = data[i + 1];
    if (marker == 0xC0 || marker == 0xC2) { // SOF0 or SOF2
      if (i + 9 < len) {
        h = (data[i + 5] << 8) | data[i + 6];
        w = (data[i + 7] << 8) | data[i + 8];
        return true;
      }
      return false;
    }
    uint16_t segLen = (data[i + 2] << 8) | data[i + 3];
    i += 2 + segLen;
  }
  return false;
}

// Extract PNG dimensions from IHDR chunk
static bool getPngSize(const uint8_t* data, size_t len, int& w, int& h) {
  if (len < 24) return false;
  // PNG header: 8 bytes signature, then IHDR chunk: 4 len + 4 "IHDR" + 4 width + 4 height
  w = (data[16] << 24) | (data[17] << 16) | (data[18] << 8) | data[19];
  h = (data[20] << 24) | (data[21] << 16) | (data[22] << 8) | data[23];
  return (w > 0 && h > 0);
}

// ── Transition effects ──────────────────────────────────────────────────────
// Decode new image into an offscreen M5Canvas, then reveal it with a random
// visual effect instead of a jarring black-flash redraw.

static constexpr int kFxCount = 9; // number of transition effects (1..9)

// Push only the clipped region of the canvas to the display (efficient with
// LovyanGFX — only the intersection pixels are transferred).
static void pushRegion(M5Canvas& c, int x, int y, int w, int h) {
  M5.Display.setClipRect(x, y, w, h);
  c.pushSprite(&M5.Display, 0, 0);
  M5.Display.clearClipRect();
}

static void doTransition(M5Canvas& canvas, int dw, int dh, int fx) {
  switch (fx) {

    // ── 1  Wipe right ──
    case 1: {
      int n = 40, sw = (dw + n - 1) / n;
      for (int i = 0; i < n; i++) { pushRegion(canvas, i * sw, 0, sw, dh); delay(18); }
      break;
    }

    // ── 2  Wipe left ──
    case 2: {
      int n = 40, sw = (dw + n - 1) / n;
      for (int i = n - 1; i >= 0; i--) { pushRegion(canvas, i * sw, 0, sw, dh); delay(18); }
      break;
    }

    // ── 3  Wipe down ──
    case 3: {
      int n = 30, sh = (dh + n - 1) / n;
      for (int i = 0; i < n; i++) { pushRegion(canvas, 0, i * sh, dw, sh); delay(22); }
      break;
    }

    // ── 4  Wipe up ──
    case 4: {
      int n = 30, sh = (dh + n - 1) / n;
      for (int i = n - 1; i >= 0; i--) { pushRegion(canvas, 0, i * sh, dw, sh); delay(22); }
      break;
    }

    // ── 5  Horizontal blinds ──
    case 5: {
      int blinds = 8, blindH = (dh + blinds - 1) / blinds;
      int sub = 16, stepH = (blindH + sub - 1) / sub;
      for (int s = 0; s < sub; s++) {
        int h = (s + 1) * stepH;
        if (h > blindH) h = blindH;
        for (int b = 0; b < blinds; b++)
          pushRegion(canvas, 0, b * blindH, dw, h);
        delay(35);
      }
      break;
    }

    // ── 6  Vertical blinds ──
    case 6: {
      int blinds = 10, blindW = (dw + blinds - 1) / blinds;
      int sub = 16, stepW = (blindW + sub - 1) / sub;
      for (int s = 0; s < sub; s++) {
        int w = (s + 1) * stepW;
        if (w > blindW) w = blindW;
        for (int b = 0; b < blinds; b++)
          pushRegion(canvas, b * blindW, 0, w, dh);
        delay(35);
      }
      break;
    }

    // ── 7  Random blocks ──
    case 7: {
      int cols = 16, rows = 9;
      int bw = (dw + cols - 1) / cols, bh = (dh + rows - 1) / rows;
      int total = cols * rows;                       // 144
      uint8_t order[144];
      for (int i = 0; i < total; i++) order[i] = i;
      for (int i = total - 1; i > 0; i--) {         // Fisher-Yates shuffle
        int j = random(i + 1);
        uint8_t t = order[i]; order[i] = order[j]; order[j] = t;
      }
      int batch = total / 20; if (batch < 1) batch = 1;
      for (int i = 0; i < total; i += batch) {
        for (int b = 0; b < batch && (i + b) < total; b++) {
          int idx = order[i + b];
          pushRegion(canvas, (idx % cols) * bw, (idx / cols) * bh, bw, bh);
        }
        delay(30);
      }
      break;
    }

    // ── 8  Expand from center ──
    case 8: {
      int n = 24;
      for (int i = 1; i <= n; i++) {
        int w = dw * i / n, h = dh * i / n;
        pushRegion(canvas, (dw - w) / 2, (dh - h) / 2, w, h);
        delay(28);
      }
      break;
    }

    // ── 9  Dissolve (fine random blocks) ──
    case 9: {
      int cols = 32, rows = 18;
      int bw = (dw + cols - 1) / cols, bh = (dh + rows - 1) / rows;
      int total = cols * rows;                       // 576
      uint16_t order[576];
      for (int i = 0; i < total; i++) order[i] = i;
      for (int i = total - 1; i > 0; i--) {
        int j = random(i + 1);
        uint16_t t = order[i]; order[i] = order[j]; order[j] = t;
      }
      int batch = total / 20; if (batch < 1) batch = 1;
      for (int i = 0; i < total; i += batch) {
        for (int b = 0; b < batch && (i + b) < total; b++) {
          int idx = order[i + b];
          pushRegion(canvas, (idx % cols) * bw, (idx / cols) * bh, bw, bh);
        }
        delay(35);
      }
      break;
    }

    default:
      canvas.pushSprite(&M5.Display, 0, 0);
      break;
  }
}

// ─────────────────────────────────────────────────────────────────────────────

void drawPhotoFrame() {
  if (g_photoCount == 0 || g_usbMscActive) {
    if (g_usbMscActive) {
      M5.Display.clear(TFT_BLACK);
      drawText("SD card in USB mode", M5.Display.width() / 2, M5.Display.height() / 2, TFT_YELLOW, 24, Align::MiddleCenter);
      return;
    }
    M5.Display.clear(TFT_BLACK);
    drawText("No photos found in", M5.Display.width() / 2, M5.Display.height() / 2 - 20, TFT_WHITE, 20, Align::MiddleCenter);
    drawText("/photo-frame", M5.Display.width() / 2, M5.Display.height() / 2 + 20, TFT_WHITE, 20, Align::MiddleCenter);
    return;
  }

  unsigned long now = millis();
  bool timerExpired = g_currentPhotoIndex >= 0 && (now - g_lastPhotoChange >= kPhotoInterval);
  bool firstLoad   = g_currentPhotoIndex < 0;
  bool shouldChange = firstLoad || timerExpired || g_forcePhotoRedraw;

  if (!shouldChange) return;
  g_forcePhotoRedraw = false;

  // Pick a new (different) photo for timer or first load
  if (firstLoad || timerExpired) {
    if (g_photoCount <= 1) {
      g_currentPhotoIndex = 0;
    } else {
      int newIdx;
      do { newIdx = random(g_photoCount); } while (newIdx == g_currentPhotoIndex);
      g_currentPhotoIndex = newIdx;
    }
  }
  g_lastPhotoChange = now;

  const char* photoPath = g_photoFiles[g_currentPhotoIndex].c_str();
  Serial.printf("[Photo] Loading: %s\n", photoPath);

  // Read file into PSRAM buffer
  File file = SD_MMC.open(photoPath);
  if (!file) return;
  size_t fileSize = file.size();
  Serial.printf("[Photo] File size: %u\n", fileSize);
  uint8_t* buffer = (uint8_t*)heap_caps_malloc(fileSize, MALLOC_CAP_SPIRAM);
  if (!buffer) { file.close(); return; }
  size_t bytesRead = file.read(buffer, fileSize);
  file.close();
  if (bytesRead != fileSize) { heap_caps_free(buffer); return; }

  bool isPng = isPngPhotoFile(photoPath);
  int dw = M5.Display.width();
  int dh = M5.Display.height();

  // Calculate scaled position (fit, preserve aspect ratio)
  int imgW = 0, imgH = 0;
  bool gotSize = isPng ? getPngSize(buffer, fileSize, imgW, imgH)
                       : getJpgSize(buffer, fileSize, imgW, imgH);
  float scale = 1.0f;
  int drawX = 0, drawY = 0;
  if (gotSize && imgW > 0 && imgH > 0) {
    float sx = (float)dw / imgW;
    float sy = (float)dh / imgH;
    scale = (sx < sy) ? sx : sy;
    drawX = (dw - (int)(imgW * scale)) / 2;
    drawY = (dh - (int)(imgH * scale)) / 2;
  }

  // Try to decode into an offscreen canvas for transition effects
  M5Canvas canvas(&M5.Display);
  canvas.setColorDepth(16);
  bool canTransition = canvas.createSprite(dw, dh);

  if (canTransition) {
    canvas.fillSprite(TFT_BLACK);
    bool decoded = isPng ? canvas.drawPng(buffer, fileSize, drawX, drawY, dw, dh, 0, 0, scale, scale, datum_t::top_left)
                         : canvas.drawJpg(buffer, fileSize, drawX, drawY, dw, dh, 0, 0, scale, scale, datum_t::top_left);
    heap_caps_free(buffer);

    if (!decoded) {
      Serial.printf("[Photo] Decode failed, skipping: %s\n", photoPath);
      canvas.deleteSprite();
      if (g_photoCount > 1) {
        g_currentPhotoIndex = (g_currentPhotoIndex + 1) % g_photoCount;
        g_forcePhotoRedraw = true;
      }
      return;
    }

    // Use a random transition for timer changes; instant for first load / redraw
    if (timerExpired && g_photoTransitionMode == 1) {
      int fx = 1 + random(kFxCount);
      Serial.printf("[Photo] Transition effect: %d\n", fx);
      doTransition(canvas, dw, dh, fx);
    } else {
      canvas.pushSprite(&M5.Display, 0, 0);
    }
    canvas.deleteSprite();
  } else {
    // Fallback: draw directly (sprite alloc failed)
    Serial.println("[Photo] Sprite alloc failed, direct draw");
    M5.Display.clear(TFT_BLACK);
    if (isPng) M5.Display.drawPng(buffer, fileSize, drawX, drawY, dw, dh, 0, 0, scale, scale, datum_t::top_left);
    else       M5.Display.drawJpg(buffer, fileSize, drawX, drawY, dw, dh, 0, 0, scale, scale, datum_t::top_left);
    heap_caps_free(buffer);
  }
}
