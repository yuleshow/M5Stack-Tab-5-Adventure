#include "app.h"
#include "tusb.h"
#include "soc/lp_system_struct.h"
#include "soc/usb_wrap_struct.h"
#include "esp_timer.h"

// ── Timer to enforce USB_WRAP register state ──
static esp_timer_handle_t s_pullupTimer = nullptr;
static volatile bool s_pullupTimerActive = false;
// Only clear exchg(5-6) + pullup controls(12-17).
static const uint32_t kWrapClear = (0x3u << 5) | (0x3Fu << 12);
static volatile uint32_t s_timerWrapBits = 0;

static void IRAM_ATTR pullupTimerCb(void* arg) {
  uint32_t bits = s_timerWrapBits;
  uint32_t val = USB_WRAP.otg_conf.val;
  val &= ~kWrapClear;
  val |= bits;
  USB_WRAP.otg_conf.val = val;
}

static const char* kSettingsPath = "/M5Tab-settings.txt";

// Setup screen state
int g_setupSel = -1;
int g_setupTimezone = 20;      // index into timezone list (default UTC+8)
int g_setupUsbMode = 0;        // 0=CDC, 1=MSC
bool g_setupWebServer = true;
bool g_usbMscActive = false;
bool g_photoFolderPopupActive = false;
bool g_statsIpPopupActive = false;
static char s_statsIpBuf[16] = "";  // e.g. "192.168.1.123"
static int  s_statsIpCursor = 0;

static String s_photoFolderOptions[32];
static int s_photoFolderOptionCount = 0;

static USBMSC s_msc;
// The USBMSC() constructor registers the MSC interface with TinyUSB
// during static init (before app_main). With ARDUINO_USB_MODE=1,
// TinyUSB is NOT auto-started. We call USB.begin() manually when
// the user activates MSC from the Setup screen.

static const char* kSetupLabels[kSetupOptionCount] = {
  "WiFi",
  "Time Zone",
  "USB Mode",
  "Web Server",
  "Photo Mode",
  "Photo Folders",
  "Stats Server",
  "Reserved 4"
};

static const char* kTimezoneNames[] = {
  "UTC-12", "UTC-11", "UTC-10", "UTC-9", "UTC-8", "UTC-7", "UTC-6", "UTC-5",
  "UTC-4", "UTC-3", "UTC-2", "UTC-1", "UTC+0", "UTC+1", "UTC+2", "UTC+3",
  "UTC+4", "UTC+5", "UTC+6", "UTC+7", "UTC+8", "UTC+9", "UTC+10", "UTC+11", "UTC+12"
};
static constexpr int kTimezoneCount = 25;

static char s_setupValues[kSetupOptionCount][64];

static String photoFoldersToSetting() {
  if (g_photoRootOnly) return "/";
  if (g_photoAllFolders || g_photoSelectedFolderCount == 0) return "*";
  String value;
  for (int i = 0; i < g_photoSelectedFolderCount; i++) {
    if (i > 0) value += "|";
    value += g_photoSelectedFolders[i];
  }
  return value;
}

static void loadPhotoFoldersFromSetting(const String& value) {
  g_photoSelectedFolderCount = 0;
  g_photoRootOnly = (value == "/" || value == "root");
  if (g_photoRootOnly) {
    g_photoAllFolders = false;
    return;
  }
  g_photoAllFolders = (value.length() == 0 || value == "*");
  if (g_photoAllFolders) return;

  int start = 0;
  while (start <= value.length() && g_photoSelectedFolderCount < 20) {
    int sep = value.indexOf('|', start);
    String folder = (sep >= 0) ? value.substring(start, sep) : value.substring(start);
    folder.trim();
    if (folder.length() > 0) {
      g_photoSelectedFolders[g_photoSelectedFolderCount++] = folder;
    }
    if (sep < 0) break;
    start = sep + 1;
  }
  if (g_photoSelectedFolderCount == 0) g_photoAllFolders = true;
}

void saveSettingsToSd() {
  if (!g_sdMounted) return;

  extern char s_wifiSsid[64];
  extern char s_wifiPass[64];
  File f = SD_MMC.open(kSettingsPath, "w");
  if (f) {
    f.printf("tz=%d\n", g_setupTimezone);
    if (s_wifiSsid[0]) f.printf("ssid=%s\n", s_wifiSsid);
    if (s_wifiPass[0]) f.printf("pass=%s\n", s_wifiPass);
    if (g_gcalUrl[0]) f.printf("gcal_url=%s\n", g_gcalUrl);
    if (g_statsUrl[0]) f.printf("stats_url=%s\n", g_statsUrl);
    f.printf("photo_transition=%d\n", g_photoTransitionMode);
    f.printf("photo_folders=%s\n", photoFoldersToSetting().c_str());
    f.close();
  } else {
    Serial.println("[Settings] ERROR: failed to write settings file!");
  }
}

static void loadPhotoFolderOptions() {
  s_photoFolderOptionCount = 0;
  if (!g_sdMounted) return;

  File dir = SD_MMC.open("/photo-frame");
  if (!dir || !dir.isDirectory()) {
    if (dir) dir.close();
    return;
  }

  File entry = dir.openNextFile();
  while (entry && s_photoFolderOptionCount < 32) {
    if (entry.isDirectory()) {
      String folderName = String(entry.name());
      int slash = folderName.lastIndexOf('/');
      if (slash >= 0) folderName = folderName.substring(slash + 1);
      s_photoFolderOptions[s_photoFolderOptionCount++] = folderName;
    }
    entry.close();
    entry = dir.openNextFile();
  }
  dir.close();
}

static bool isPhotoFolderSelected(const String& folderName) {
  if (g_photoRootOnly) return false;
  if (g_photoAllFolders) return true;
  for (int i = 0; i < g_photoSelectedFolderCount; i++) {
    if (g_photoSelectedFolders[i] == folderName) return true;
  }
  return false;
}

static void setPhotoFolderSelected(const String& folderName, bool selected) {
  if (g_photoAllFolders || g_photoRootOnly) {
    g_photoAllFolders = false;
    g_photoRootOnly = false;
    g_photoSelectedFolderCount = 0;
  }

  int index = -1;
  for (int i = 0; i < g_photoSelectedFolderCount; i++) {
    if (g_photoSelectedFolders[i] == folderName) {
      index = i;
      break;
    }
  }

  if (selected && index < 0 && g_photoSelectedFolderCount < 20) {
    g_photoSelectedFolders[g_photoSelectedFolderCount++] = folderName;
  } else if (!selected && index >= 0) {
    for (int i = index; i < g_photoSelectedFolderCount - 1; i++) {
      g_photoSelectedFolders[i] = g_photoSelectedFolders[i + 1];
    }
    g_photoSelectedFolderCount--;
  }

  if (g_photoSelectedFolderCount == 0) g_photoAllFolders = true;
}

// Timezone popup state
bool g_tzPopupActive = false;

// Layout
static constexpr int kSetupMargin = 30;
static constexpr int kSetupGapX = 20;
static constexpr int kSetupGapY = 16;
static constexpr int kSetupCols = 2;
static constexpr int kSetupRows = 4;
static constexpr int kSetupHeaderH = 60;

// ---- USB Mass Storage (SD card as USB thumb drive) ----
static int      s_mscSectorSize = 0;
static uint32_t s_mscSectorCount = 0;

static int32_t mscOnRead(uint32_t lba, uint32_t offset, void* buffer, uint32_t bufsize) {
  uint32_t count = bufsize / s_mscSectorSize;
  for (uint32_t i = 0; i < count; i++) {
    if (!SD_MMC.readRAW((uint8_t*)buffer + i * s_mscSectorSize, lba + i)) return -1;
  }
  return bufsize;
}

static int32_t mscOnWrite(uint32_t lba, uint32_t offset, uint8_t* buffer, uint32_t bufsize) {
  uint32_t count = bufsize / s_mscSectorSize;
  for (uint32_t i = 0; i < count; i++) {
    if (!SD_MMC.writeRAW(buffer + i * s_mscSectorSize, lba + i)) return -1;
  }
  return bufsize;
}

static bool mscOnStartStop(uint8_t power_condition, bool start, bool load_eject) {
  Serial.printf("[MSC] StartStop: power=%d start=%d eject=%d\n", power_condition, start, load_eject);
  return true;
}

static bool s_mscInitDone = false;

void loadSavedSettings() {
  if (!g_sdMounted) {
    Serial.println("[Settings] SD not mounted, using defaults");
    return;
  }

  // Debug: list root directory to help diagnose file issues
  File root = SD_MMC.open("/");
  if (root && root.isDirectory()) {
    Serial.println("[Settings] SD root listing:");
    File entry = root.openNextFile();
    while (entry) {
      Serial.printf("  %s%s (%d bytes)\n", entry.name(),
                    entry.isDirectory() ? "/" : "", (int)entry.size());
      entry = root.openNextFile();
    }
    root.close();
  }

  File f = SD_MMC.open(kSettingsPath, "r");
  if (!f) {
    Serial.printf("[Settings] File '%s' not found on SD card\n", kSettingsPath);
    Serial.println("[Settings] Creating default settings file...");
    // Create default settings file so user can edit it
    File def = SD_MMC.open(kSettingsPath, "w");
    if (def) {
      def.println("ssid=");
      def.println("pass=");
      def.printf("tz=%d\n", g_setupTimezone);
      def.println("gcal_url=");
      def.printf("photo_transition=%d\n", g_photoTransitionMode);
      def.println("photo_folders=*");
      def.close();
      Serial.println("[Settings] Default file created. Please edit it on the SD card.");
    } else {
      Serial.println("[Settings] Failed to create default file!");
    }
    return;
  }
  Serial.printf("[Settings] Reading settings from '%s'\n", kSettingsPath);
  while (f.available()) {
    String line = f.readStringUntil('\n');
    line.trim();
    int eq = line.indexOf('=');
    if (eq < 0) continue;
    String key = line.substring(0, eq);
    String val = line.substring(eq + 1);
    key.trim(); val.trim();
    if (key == "tz") {
      int tz = val.toInt();
      if (tz >= 0 && tz < kTimezoneCount) {
        g_setupTimezone = tz;
        Serial.printf("[Settings] Loaded timezone: %d (%s)\n", tz, kTimezoneNames[tz]);
      }
    } else if (key == "ssid") {
      extern char s_wifiSsid[64];
      strncpy(s_wifiSsid, val.c_str(), sizeof(s_wifiSsid) - 1);
      s_wifiSsid[sizeof(s_wifiSsid) - 1] = '\0';
      Serial.printf("[Settings] Loaded SSID: %s\n", s_wifiSsid);
    } else if (key == "pass") {
      extern char s_wifiPass[64];
      strncpy(s_wifiPass, val.c_str(), sizeof(s_wifiPass) - 1);
      s_wifiPass[sizeof(s_wifiPass) - 1] = '\0';
      Serial.println("[Settings] Loaded WiFi password");
    } else if (key == "gcal_url") {
      strncpy(g_gcalUrl, val.c_str(), sizeof(g_gcalUrl) - 1);
      g_gcalUrl[sizeof(g_gcalUrl) - 1] = '\0';
      Serial.printf("[Settings] Loaded Google Calendar URL: %s\n", g_gcalUrl);
    } else if (key == "photo_transition") {
      int mode = val.toInt();
      g_photoTransitionMode = (mode == 0) ? 0 : 1;
      Serial.printf("[Settings] Loaded photo transition mode: %d\n", g_photoTransitionMode);
    } else if (key == "photo_folders") {
      loadPhotoFoldersFromSetting(val);
      Serial.printf("[Settings] Loaded photo folders: %s\n", val.c_str());
    } else if (key == "stats_url") {
      strncpy(g_statsUrl, val.c_str(), sizeof(g_statsUrl) - 1);
      g_statsUrl[sizeof(g_statsUrl) - 1] = '\0';
      Serial.printf("[Settings] Loaded stats URL: %s\n", g_statsUrl);
    }
  }
  f.close();
}

void initUsbMsc() {
  if (s_mscInitDone) return;
  if (!g_sdMounted) return;

  s_mscSectorSize  = SD_MMC.sectorSize();
  s_mscSectorCount = SD_MMC.numSectors();
  if (s_mscSectorSize == 0 || s_mscSectorCount == 0) return;

  // Configure MSC device
  s_msc.vendorID("M5Stack");
  s_msc.productID("Tab5 SD Card");
  s_msc.productRevision("1.0");
  s_msc.onRead(mscOnRead);
  s_msc.onWrite(mscOnWrite);
  s_msc.onStartStop(mscOnStartStop);
  s_msc.isWritable(true);
  s_msc.begin(s_mscSectorCount, s_mscSectorSize);
  s_msc.mediaPresent(true);

  volatile uint32_t* dwc2 = (volatile uint32_t*)0x50040000;

  // Start TinyUSB
  USB.begin();

  // SftDiscon while we reconfigure PHY
  dwc2[0x804/4] |= (1 << 1);
  delay(100);

  // PHY swap: route DWC2 → PHY 0 (USB-C port)
  LP_SYS.usb_ctrl.sw_hw_usb_phy_sel = 1;
  LP_SYS.usb_ctrl.sw_usb_phy_sel = 1;
  delay(50);

  // VBUS override (device mode, B-device)
  uint32_t gotgctl = dwc2[0];
  gotgctl |= (1 << 2) | (1 << 3) | (1 << 6) | (1 << 7);
  dwc2[0] = gotgctl;

  // Create dp_pullup enforcement timer
  if (!s_pullupTimer) {
    esp_timer_create_args_t args = {};
    args.callback = pullupTimerCb;
    args.name = "usb_pullup";
    args.dispatch_method = ESP_TIMER_TASK;
    esp_timer_create(&args, &s_pullupTimer);
  }

  // Force DCFG.DevSpd=1 (Full-Speed)
  {
    uint32_t dcfg = dwc2[0x800/4];
    dcfg &= ~(0x3);
    dcfg |= 1;
    dwc2[0x800/4] = dcfg;
  }

  // Apply USB_WRAP: dp_pullup + pad_pull_override
  {
    uint32_t val = USB_WRAP.otg_conf.val;
    val &= ~kWrapClear;
    val |= (1u<<12)|(1u<<13);
    USB_WRAP.otg_conf.val = val;
  }
  USB_WRAP.otg_conf.usb_pad_enable = 1;
  USB_WRAP.otg_conf.phy_clk_force_on = 1;

  // Start timer to enforce dp_pullup (PHY init can clear it)
  s_timerWrapBits = (1u<<12)|(1u<<13);
  esp_timer_start_periodic(s_pullupTimer, 500);
  s_pullupTimerActive = true;

  // SftConnect — device appears on bus
  dwc2[0x804/4] &= ~(1 << 1);

  // Wait for mount (up to 5 seconds)
  auto& lcd = M5.Display;
  lcd.fillScreen(TFT_BLACK);
  lcd.setTextColor(TFT_GREEN, TFT_BLACK);
  lcd.setTextSize(2);
  lcd.drawString("USB MSC: Connecting...", 10, 10);

  bool mounted = false;
  for (int i = 0; i < 50; i++) {
    delay(100);
    if (g_wifiConnected) g_webServer.handleClient();
    if (tud_mounted()) { mounted = true; break; }
  }

  if (s_pullupTimerActive) {
    esp_timer_stop(s_pullupTimer);
    s_pullupTimerActive = false;
  }

  lcd.fillScreen(TFT_BLACK);
  if (mounted) {
    lcd.setTextColor(TFT_GREEN, TFT_BLACK);
    lcd.drawString("USB MSC: Mounted!", 10, 10);
  } else {
    lcd.setTextColor(TFT_YELLOW, TFT_BLACK);
    lcd.drawString("USB MSC: Active", 10, 10);
    lcd.drawString("(connect USB cable)", 10, 35);
  }

  s_mscInitDone = true;
  g_usbMscActive = true;
  g_setupUsbMode = 1;
}

void startUsbMsc() {
  if (!s_mscInitDone) {
    initUsbMsc();  // First time: full setup + PHY swap
  } else if (!g_usbMscActive) {
    // Re-enable media after previous stop (USB already running)
    s_msc.mediaPresent(true);
    g_usbMscActive = true;
    g_setupUsbMode = 1;
  }
}

void stopUsbMsc() {
  // Once USB MSC is active, the PHY is swapped and SD is shared.
  // The only clean way back is a reboot.
  if (!g_usbMscActive) return;
  s_msc.mediaPresent(false);
  delay(500);  // Let host process the eject
  ESP.restart();
}

static void updateSetupValues() {
  if (g_wifiConnected) {
    snprintf(s_setupValues[0], sizeof(s_setupValues[0]), "Connected: %s",
             WiFi.localIP().toString().c_str());
  } else {
    snprintf(s_setupValues[0], sizeof(s_setupValues[0]), "Disconnected");
  }
  snprintf(s_setupValues[1], sizeof(s_setupValues[1]), "%s",
           kTimezoneNames[g_setupTimezone]);
  snprintf(s_setupValues[2], sizeof(s_setupValues[2]), "%s",
           g_usbMscActive ? "MSC Active (SD Drive)" : "Tap to share SD");
  if (g_wifiConnected) {
    snprintf(s_setupValues[3], sizeof(s_setupValues[3]), "%s",
             g_setupWebServer ? "Running" : "Stopped");
  } else {
    snprintf(s_setupValues[3], sizeof(s_setupValues[3]), "No WiFi");
  }
  snprintf(s_setupValues[4], sizeof(s_setupValues[4]), "%s",
           g_photoTransitionMode == 0 ? "Direct" : "Random effect");
  if (g_photoRootOnly) {
    snprintf(s_setupValues[5], sizeof(s_setupValues[5]), "Root only");
  } else if (g_photoAllFolders || g_photoSelectedFolderCount == 0) {
    snprintf(s_setupValues[5], sizeof(s_setupValues[5]), "All folders");
  } else if (g_photoSelectedFolderCount == 1) {
    snprintf(s_setupValues[5], sizeof(s_setupValues[5]), "%s",
             g_photoSelectedFolders[0].c_str());
  } else {
    snprintf(s_setupValues[5], sizeof(s_setupValues[5]), "%d folders",
             g_photoSelectedFolderCount);
  }
  if (g_statsUrl[0]) {
    // Show just host:port portion for readability
    const char* p = strstr(g_statsUrl, "://");
    const char* display = p ? p + 3 : g_statsUrl;
    snprintf(s_setupValues[6], sizeof(s_setupValues[6]), "%s", display);
  } else {
    snprintf(s_setupValues[6], sizeof(s_setupValues[6]), "Not set");
  }
  snprintf(s_setupValues[7], sizeof(s_setupValues[7]), "N/A");
}

static void getSetupCardRect(int index, int& x, int& y, int& w, int& h) {
  int dispW = M5.Display.width();
  int dispH = M5.Display.height();
  int cardW = (dispW - kSetupMargin * 2 - kSetupGapX * (kSetupCols - 1)) / kSetupCols;
  int cardH = (dispH - kSetupHeaderH - kSetupMargin - kSetupGapY * (kSetupRows - 1)) / kSetupRows;
  int col = index % kSetupCols;
  int row = index / kSetupCols;
  x = kSetupMargin + col * (cardW + kSetupGapX);
  y = kSetupHeaderH + row * (cardH + kSetupGapY);
  w = cardW;
  h = cardH;
}

void drawSetup() {
  M5.Display.clear(TFT_BLACK);
  updateSetupValues();

  int dispW = M5.Display.width();

  // Title
  drawText("Setup", dispW / 2, 16, TFT_WHITE, 32, Align::TopCenter, TFT_BLACK);

  // Draw 8 option cards (2 columns x 4 rows)
  for (int i = 0; i < kSetupOptionCount; i++) {
    int cx, cy, cw, ch;
    getSetupCardRect(i, cx, cy, cw, ch);

    uint16_t bgColor = 0x2104;  // dark gray
    uint16_t borderColor = (i == g_setupSel) ? TFT_CYAN : 0x4208;
    M5.Display.fillRoundRect(cx, cy, cw, ch, 8, bgColor);
    M5.Display.drawRoundRect(cx, cy, cw, ch, 8, borderColor);
    if (i == g_setupSel) {
      M5.Display.drawRoundRect(cx + 1, cy + 1, cw - 2, ch - 2, 7, borderColor);
    }

    // Number badge
    char numBuf[4];
    snprintf(numBuf, sizeof(numBuf), "%d", i + 1);
    M5.Display.fillCircle(cx + 24, cy + 24, 14, TFT_NAVY);
    drawText(numBuf, cx + 24, cy + 24, TFT_WHITE, 18, Align::MiddleCenter, TFT_NAVY);

    // Label
    drawText(kSetupLabels[i], cx + 48, cy + 14, TFT_WHITE, 24, Align::TopLeft, bgColor);

    // Value (color-coded)
    uint16_t valColor = TFT_LIGHTGREY;
    if (i == 0) valColor = g_wifiConnected ? TFT_GREEN : TFT_RED;
    if (i == 2) valColor = g_usbMscActive ? TFT_CYAN : TFT_LIGHTGREY;
    if (i == 3) valColor = g_setupWebServer ? TFT_GREEN : TFT_YELLOW;
    if (i == 4 || i == 5) valColor = TFT_CYAN;
    if (i == 6) valColor = g_statsUrl[0] ? TFT_GREEN : TFT_YELLOW;
    if (i >= 7) valColor = 0x6B6D;
    drawText(s_setupValues[i], cx + 48, cy + 48, valColor, 20, Align::TopLeft, bgColor);

    // Action hint
    const char* hint = "";
    switch (i) {
      case 0: hint = g_wifiConnected ? "Tap to reconnect" : "Tap to connect"; break;
      case 1: hint = "Tap to select"; break;
      case 2: hint = g_usbMscActive ? "Tap to reboot" : "Tap to enable"; break;
      case 3: hint = g_setupWebServer ? "Tap to stop" : "Tap to start"; break;
      case 4: hint = "Tap to toggle"; break;
      case 5: hint = "Tap to select"; break;
      case 6: hint = g_statsUrl[0] ? "Tap to change IP" : "Tap to set IP"; break;
      default: hint = "Reserved"; break;
    }
    drawText(hint, cx + cw / 2, cy + ch - 12, 0x6B6D, 16, Align::BottomCenter, bgColor);
  }

  drawStatusBar(TFT_BLACK);
  drawBackButton(TFT_BLACK);
}

bool handleSetupTouch(int tx, int ty) {
  // Check which card was tapped
  for (int i = 0; i < kSetupOptionCount; i++) {
    int cx, cy, cw, ch;
    getSetupCardRect(i, cx, cy, cw, ch);
    if (tx >= cx && tx <= cx + cw && ty >= cy && ty <= cy + ch) {
      g_setupSel = i;
      switch (i) {
        case 0: // WiFi: reconnect
          startWebServer();
          g_setupWebServer = g_wifiConnected;
          break;
        case 1: // Time Zone: open popup
          g_tzPopupActive = true;
          break;
        case 2: // USB Mode: toggle MSC
          if (!g_usbMscActive) {
            startUsbMsc();
          } else {
            stopUsbMsc();
          }
          break;
        case 3: // Web Server: toggle
          if (g_wifiConnected) {
            if (g_setupWebServer) {
              g_webServer.stop();
              g_setupWebServer = false;
            } else {
              g_webServer.begin();
              g_setupWebServer = true;
            }
          }
          break;
        case 4: // Photo Mode: direct / random effect
          g_photoTransitionMode = (g_photoTransitionMode == 0) ? 1 : 0;
          saveSettingsToSd();
          break;
        case 5: // Photo Folders: open selector
          loadPhotoFolderOptions();
          g_photoFolderPopupActive = true;
          break;
        case 6: { // Stats Server: open IP input popup
          g_statsIpPopupActive = true;
          // Pre-fill with current URL's IP, or device subnet
          if (g_statsUrl[0]) {
            const char* p = strstr(g_statsUrl, "://");
            if (p) p += 3; else p = g_statsUrl;
            // Extract IP part (before ':')
            int len = 0;
            while (p[len] && p[len] != ':' && len < 15) len++;
            memcpy(s_statsIpBuf, p, len);
            s_statsIpBuf[len] = '\0';
          } else if (g_wifiConnected) {
            IPAddress lip = WiFi.localIP();
            snprintf(s_statsIpBuf, sizeof(s_statsIpBuf), "%d.%d.%d.%d",
                     lip[0], lip[1], lip[2], lip[3]);
            // Remove last octet so user can type it
            char* lastDot = strrchr(s_statsIpBuf, '.');
            if (lastDot) *(lastDot + 1) = '\0';
          } else {
            strcpy(s_statsIpBuf, "192.168.1.");
          }
          s_statsIpCursor = strlen(s_statsIpBuf);
          break;
        }
        default:
          break;
      }
      g_needsRedraw = true;
      return true;
    }
  }
  return false;
}

// ========================
// Timezone popup selector
// ========================
static constexpr int kTzCols = 5;
static constexpr int kTzRows = 5;
static constexpr int kTzPopupMargin = 60;
static constexpr int kTzBtnGap = 8;

static void getTzBtnRect(int index, int popX, int popY, int popW, int popH,
                         int headerH, int& bx, int& by, int& bw, int& bh) {
  int gridW = popW - 40;
  int gridH = popH - headerH - 30;
  bw = (gridW - (kTzCols - 1) * kTzBtnGap) / kTzCols;
  bh = (gridH - (kTzRows - 1) * kTzBtnGap) / kTzRows;
  int col = index % kTzCols;
  int row = index / kTzCols;
  bx = popX + 20 + col * (bw + kTzBtnGap);
  by = popY + headerH + 10 + row * (bh + kTzBtnGap);
}

void drawTimezonePopup() {
  int w = M5.Display.width();
  int h = M5.Display.height();
  int popX = kTzPopupMargin;
  int popY = 40;
  int popW = w - kTzPopupMargin * 2;
  int popH = h - 80;
  int headerH = 50;

  // Dim background
  for (int y = 0; y < h; y += 2) {
    M5.Display.drawFastHLine(0, y, w, TFT_BLACK);
  }

  // Popup panel
  M5.Display.fillRoundRect(popX, popY, popW, popH, 16, 0x1082);
  M5.Display.drawRoundRect(popX, popY, popW, popH, 16, TFT_CYAN);

  // Title
  drawText("Select Time Zone", popX + popW / 2, popY + 14, TFT_WHITE, 28, Align::TopCenter, 0x1082);

  // Grid of timezone buttons
  for (int i = 0; i < kTimezoneCount; i++) {
    int bx, by, bw, bh;
    getTzBtnRect(i, popX, popY, popW, popH, headerH, bx, by, bw, bh);

    bool selected = (i == g_setupTimezone);
    uint16_t bg = selected ? 0x03E0 : 0x2945;
    uint16_t border = selected ? TFT_CYAN : 0x4A69;
    M5.Display.fillRoundRect(bx, by, bw, bh, 6, bg);
    M5.Display.drawRoundRect(bx, by, bw, bh, 6, border);

    uint16_t tc = selected ? TFT_WHITE : TFT_LIGHTGREY;
    int fontSize = (bw > 100) ? 22 : 18;
    drawText(kTimezoneNames[i], bx + bw / 2, by + bh / 2, tc, fontSize, Align::MiddleCenter, bg);
  }
}

bool handleTimezonePopupTouch(int tx, int ty) {
  int w = M5.Display.width();
  int h = M5.Display.height();
  int popX = kTzPopupMargin;
  int popY = 40;
  int popW = w - kTzPopupMargin * 2;
  int popH = h - 80;
  int headerH = 50;

  // Outside popup = close
  if (tx < popX || tx > popX + popW || ty < popY || ty > popY + popH) {
    g_tzPopupActive = false;
    g_needsRedraw = true;
    return true;
  }

  // Check timezone buttons
  for (int i = 0; i < kTimezoneCount; i++) {
    int bx, by, bw, bh;
    getTzBtnRect(i, popX, popY, popW, popH, headerH, bx, by, bw, bh);
    if (tx >= bx && tx <= bx + bw && ty >= by && ty <= by + bh) {
      g_setupTimezone = i;
      // Persist to SD card (preserve all settings)
      if (g_sdMounted) {
        extern char s_wifiSsid[64];
        extern char s_wifiPass[64];
        saveSettingsToSd();
        Serial.printf("[Settings] Saved timezone: %d (%s) to SD\n", i, kTimezoneNames[i]);
      }
      if (g_wifiConnected) {
        int utcOffset = (g_setupTimezone - 12) * 3600;
        configTime(utcOffset, 0, "pool.ntp.org", "time.nist.gov");
      }
      g_tzPopupActive = false;
      g_needsRedraw = true;
      return true;
    }
  }
  return true; // absorb all touches while popup is open
}

// ========================
// Photo folder popup selector
// ========================
static constexpr int kPhotoFolderPopupMargin = 50;
static constexpr int kPhotoFolderCols = 3;
static constexpr int kPhotoFolderGap = 10;

static void getPhotoFolderBtnRect(int index, int popX, int popY, int popW,
                                  int headerH, int& bx, int& by, int& bw, int& bh) {
  int gridW = popW - 40;
  bw = (gridW - (kPhotoFolderCols - 1) * kPhotoFolderGap) / kPhotoFolderCols;
  bh = 48;
  int col = index % kPhotoFolderCols;
  int row = index / kPhotoFolderCols;
  bx = popX + 20 + col * (bw + kPhotoFolderGap);
  by = popY + headerH + 12 + row * (bh + kPhotoFolderGap);
}

void drawPhotoFolderPopup() {
  int w = M5.Display.width();
  int h = M5.Display.height();
  int popX = kPhotoFolderPopupMargin;
  int popY = 36;
  int popW = w - kPhotoFolderPopupMargin * 2;
  int popH = h - 72;
  int headerH = 58;

  for (int y = 0; y < h; y += 2) {
    M5.Display.drawFastHLine(0, y, w, TFT_BLACK);
  }

  M5.Display.fillRoundRect(popX, popY, popW, popH, 16, 0x1082);
  M5.Display.drawRoundRect(popX, popY, popW, popH, 16, TFT_CYAN);
  drawText("Photo Folders", popX + popW / 2, popY + 14, TFT_WHITE, 28, Align::TopCenter, 0x1082);

  int allX = popX + 20;
  int allY = popY + headerH + 12;
  int allW = popW - 40;
  int allH = 48;
  uint16_t allBg = g_photoAllFolders ? 0x03E0 : 0x2945;
  M5.Display.fillRoundRect(allX, allY, allW, allH, 6, allBg);
  M5.Display.drawRoundRect(allX, allY, allW, allH, 6, g_photoAllFolders ? TFT_CYAN : 0x4A69);
  drawText("All folders", allX + allW / 2, allY + allH / 2, TFT_WHITE, 22, Align::MiddleCenter, allBg);

  int rootY = allY + allH + 10;
  uint16_t rootBg = g_photoRootOnly ? 0x03E0 : 0x2945;
  M5.Display.fillRoundRect(allX, rootY, allW, allH, 6, rootBg);
  M5.Display.drawRoundRect(allX, rootY, allW, allH, 6, g_photoRootOnly ? TFT_CYAN : 0x4A69);
  drawText("Root only", allX + allW / 2, rootY + allH / 2, TFT_WHITE, 22, Align::MiddleCenter, rootBg);

  if (s_photoFolderOptionCount == 0) {
    drawText("No subfolders found", popX + popW / 2, rootY + 86, TFT_LIGHTGREY, 22, Align::MiddleCenter, 0x1082);
  }

  for (int i = 0; i < s_photoFolderOptionCount; i++) {
    int bx, by, bw, bh;
    getPhotoFolderBtnRect(i, popX, popY + allH * 2 + 20, popW, headerH, bx, by, bw, bh);
    bool selected = isPhotoFolderSelected(s_photoFolderOptions[i]);
    uint16_t bg = selected ? 0x03E0 : 0x2945;
    uint16_t border = selected ? TFT_CYAN : 0x4A69;
    M5.Display.fillRoundRect(bx, by, bw, bh, 6, bg);
    M5.Display.drawRoundRect(bx, by, bw, bh, 6, border);
    drawText(s_photoFolderOptions[i].c_str(), bx + bw / 2, by + bh / 2, TFT_WHITE, 18, Align::MiddleCenter, bg);
  }

  int doneW = 160;
  int doneH = 48;
  int doneX = popX + popW - doneW - 20;
  int doneY = popY + popH - doneH - 16;
  M5.Display.fillRoundRect(doneX, doneY, doneW, doneH, 6, TFT_NAVY);
  M5.Display.drawRoundRect(doneX, doneY, doneW, doneH, 6, TFT_CYAN);
  drawText("Done", doneX + doneW / 2, doneY + doneH / 2, TFT_WHITE, 22, Align::MiddleCenter, TFT_NAVY);
}

bool handlePhotoFolderPopupTouch(int tx, int ty) {
  int w = M5.Display.width();
  int h = M5.Display.height();
  int popX = kPhotoFolderPopupMargin;
  int popY = 36;
  int popW = w - kPhotoFolderPopupMargin * 2;
  int popH = h - 72;
  int headerH = 58;

  if (tx < popX || tx > popX + popW || ty < popY || ty > popY + popH) {
    g_photoFolderPopupActive = false;
    saveSettingsToSd();
    g_needsRedraw = true;
    return true;
  }

  int doneW = 160;
  int doneH = 48;
  int doneX = popX + popW - doneW - 20;
  int doneY = popY + popH - doneH - 16;
  if (tx >= doneX && tx <= doneX + doneW && ty >= doneY && ty <= doneY + doneH) {
    g_photoFolderPopupActive = false;
    saveSettingsToSd();
    g_currentPhotoIndex = -1;
    g_forcePhotoRedraw = true;
    g_needsRedraw = true;
    return true;
  }

  int allX = popX + 20;
  int allY = popY + headerH + 12;
  int allW = popW - 40;
  int allH = 48;
  if (tx >= allX && tx <= allX + allW && ty >= allY && ty <= allY + allH) {
    g_photoAllFolders = true;
    g_photoRootOnly = false;
    g_photoSelectedFolderCount = 0;
    g_needsRedraw = true;
    return true;
  }

  int rootY = allY + allH + 10;
  if (tx >= allX && tx <= allX + allW && ty >= rootY && ty <= rootY + allH) {
    g_photoAllFolders = false;
    g_photoRootOnly = true;
    g_photoSelectedFolderCount = 0;
    g_needsRedraw = true;
    return true;
  }

  for (int i = 0; i < s_photoFolderOptionCount; i++) {
    int bx, by, bw, bh;
    getPhotoFolderBtnRect(i, popX, popY + allH * 2 + 20, popW, headerH, bx, by, bw, bh);
    if (tx >= bx && tx <= bx + bw && ty >= by && ty <= by + bh) {
      bool selected = isPhotoFolderSelected(s_photoFolderOptions[i]);
      setPhotoFolderSelected(s_photoFolderOptions[i], !selected);
      g_needsRedraw = true;
      return true;
    }
  }

  return true;
}

// ========================
// Stats IP address input popup
// ========================
static const char* kIpKeys[] = {
  "1", "2", "3",
  "4", "5", "6",
  "7", "8", "9",
  ".", "0", "<"
};
static constexpr int kIpKeyCols = 3;
static constexpr int kIpKeyRows = 4;
static constexpr int kIpKeyCount = 12;
static constexpr int kIpPopupMargin = 120;

static void getIpKeyRect(int index, int popX, int popY, int popW, int popH,
                         int headerH, int& bx, int& by, int& bw, int& bh) {
  int gridW = popW - 60;
  int gridH = popH - headerH - 80; // leave room for display + OK/Cancel
  int gap = 8;
  bw = (gridW - (kIpKeyCols - 1) * gap) / kIpKeyCols;
  bh = (gridH - (kIpKeyRows - 1) * gap) / kIpKeyRows;
  int col = index % kIpKeyCols;
  int row = index / kIpKeyCols;
  int gridX = popX + 30;
  int gridY = popY + headerH + 10;
  bx = gridX + col * (bw + gap);
  by = gridY + row * (bh + gap);
}

void drawStatsIpPopup() {
  int w = M5.Display.width();
  int h = M5.Display.height();
  int popW = 400;
  int popH = 440;
  int popX = (w - popW) / 2;
  int popY = (h - popH) / 2;
  int headerH = 80;

  // Dim background
  for (int y = 0; y < h; y += 2) {
    M5.Display.drawFastHLine(0, y, w, TFT_BLACK);
  }

  // Popup panel
  M5.Display.fillRoundRect(popX, popY, popW, popH, 16, 0x1082);
  M5.Display.drawRoundRect(popX, popY, popW, popH, 16, TFT_CYAN);

  // Title
  drawText("Stats Server IP", popX + popW / 2, popY + 10, TFT_WHITE, 24, Align::TopCenter, 0x1082);

  // IP display field
  int fieldX = popX + 20;
  int fieldY = popY + 42;
  int fieldW = popW - 40;
  int fieldH = 32;
  M5.Display.fillRoundRect(fieldX, fieldY, fieldW, fieldH, 6, 0x0000);
  M5.Display.drawRoundRect(fieldX, fieldY, fieldW, fieldH, 6, TFT_LIGHTGREY);
  char displayBuf[20];
  snprintf(displayBuf, sizeof(displayBuf), "%s_", s_statsIpBuf);
  drawText(displayBuf, fieldX + fieldW / 2, fieldY + fieldH / 2, TFT_GREEN, 22, Align::MiddleCenter, 0x0000);

  // Numpad keys
  for (int i = 0; i < kIpKeyCount; i++) {
    int bx, by, bw, bh;
    getIpKeyRect(i, popX, popY, popW, popH, headerH, bx, by, bw, bh);
    M5.Display.fillRoundRect(bx, by, bw, bh, 8, 0x2945);
    M5.Display.drawRoundRect(bx, by, bw, bh, 8, 0x4A69);
    drawText(kIpKeys[i], bx + bw / 2, by + bh / 2, TFT_WHITE, 28, Align::MiddleCenter, 0x2945);
  }

  // OK and Cancel buttons at bottom
  int btnW = (popW - 60) / 2;
  int btnH = 44;
  int btnY = popY + popH - btnH - 12;
  int cancelX = popX + 20;
  int okX = popX + popW - 20 - btnW;

  M5.Display.fillRoundRect(cancelX, btnY, btnW, btnH, 8, 0x4000);
  M5.Display.drawRoundRect(cancelX, btnY, btnW, btnH, 8, TFT_RED);
  drawText("Cancel", cancelX + btnW / 2, btnY + btnH / 2, TFT_WHITE, 22, Align::MiddleCenter, 0x4000);

  M5.Display.fillRoundRect(okX, btnY, btnW, btnH, 8, 0x0320);
  M5.Display.drawRoundRect(okX, btnY, btnW, btnH, 8, TFT_GREEN);
  drawText("OK", okX + btnW / 2, btnY + btnH / 2, TFT_WHITE, 22, Align::MiddleCenter, 0x0320);
}

bool handleStatsIpPopupTouch(int tx, int ty) {
  int w = M5.Display.width();
  int h = M5.Display.height();
  int popW = 400;
  int popH = 440;
  int popX = (w - popW) / 2;
  int popY = (h - popH) / 2;
  int headerH = 80;

  // Outside popup = close
  if (tx < popX || tx > popX + popW || ty < popY || ty > popY + popH) {
    g_statsIpPopupActive = false;
    g_needsRedraw = true;
    return true;
  }

  // Check numpad keys
  for (int i = 0; i < kIpKeyCount; i++) {
    int bx, by, bw, bh;
    getIpKeyRect(i, popX, popY, popW, popH, headerH, bx, by, bw, bh);
    if (tx >= bx && tx <= bx + bw && ty >= by && ty <= by + bh) {
      if (i == 11) { // Backspace '<'
        if (s_statsIpCursor > 0) {
          s_statsIpCursor--;
          s_statsIpBuf[s_statsIpCursor] = '\0';
        }
      } else {
        // Append digit or dot (max 15 chars for IP)
        if (s_statsIpCursor < 15) {
          s_statsIpBuf[s_statsIpCursor++] = kIpKeys[i][0];
          s_statsIpBuf[s_statsIpCursor] = '\0';
        }
      }
      g_needsRedraw = true;
      return true;
    }
  }

  // OK / Cancel buttons
  int btnW = (popW - 60) / 2;
  int btnH = 44;
  int btnY = popY + popH - btnH - 12;
  int cancelX = popX + 20;
  int okX = popX + popW - 20 - btnW;

  // Cancel
  if (tx >= cancelX && tx <= cancelX + btnW && ty >= btnY && ty <= btnY + btnH) {
    g_statsIpPopupActive = false;
    g_needsRedraw = true;
    return true;
  }

  // OK — save
  if (tx >= okX && tx <= okX + btnW && ty >= btnY && ty <= btnY + btnH) {
    snprintf(g_statsUrl, sizeof(g_statsUrl), "http://%s:5555/stats", s_statsIpBuf);
    saveSettingsToSd();
    Serial.printf("[Setup] Stats URL set to: %s\n", g_statsUrl);
    g_statsIpPopupActive = false;
    g_needsRedraw = true;
    return true;
  }

  return true; // absorb touches while popup open
}
