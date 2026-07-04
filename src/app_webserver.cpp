#include "app.h"

// WiFi & Web Server globals
char s_wifiSsid[64] = "";
char s_wifiPass[64] = "";
const char* kWifiSsid = s_wifiSsid;
const char* kWifiPass = s_wifiPass;
WebServer g_webServer(80);
bool g_wifiConnected = false;

// ---------- Web Server with Screenshot ----------
static void handleRoot() {
  g_webServer.sendHeader("Location", "/ls?path=/");
  g_webServer.send(302, "text/plain", "Redirecting...");
}

// File manager CSS + JS (shared across pages)
static const char* kFmStyle =
  "<style>"
  "body{font-family:monospace;background:#1e1e2e;color:#cdd6f4;padding:20px;max-width:900px;margin:auto}"
  "a{color:#89b4fa;text-decoration:none}a:hover{text-decoration:underline}"
  "h2{color:#f5c2e7;border-bottom:1px solid #45475a;padding-bottom:8px}"
  ".file{padding:4px 0}.dir{color:#fab387;font-weight:bold}"
  ".size{color:#6c7086;margin-left:10px}"
  ".actions{float:right}"
  ".btn{background:#45475a;color:#cdd6f4;border:none;padding:4px 10px;border-radius:4px;cursor:pointer;margin-left:4px}"
  ".btn:hover{background:#585b70}"
  ".btn-del{background:#f38ba8;color:#1e1e2e}.btn-del:hover{background:#eba0ac}"
  ".upload-box{background:#313244;border:2px dashed #585b70;padding:20px;border-radius:8px;margin:15px 0;text-align:center}"
  ".nav{margin-bottom:10px;padding:8px;background:#313244;border-radius:4px}"
  ".links{margin-top:15px;padding-top:10px;border-top:1px solid #45475a}"
  "</style>";

static void handleLs() {
  if (g_usbMscActive) {
    g_webServer.send(503, "text/plain", "SD card is in USB Mass Storage mode. Disable MSC first.");
    return;
  }
  String path = "/";
  if (g_webServer.hasArg("path")) path = g_webServer.arg("path");
  if (path.length() > 1 && path.endsWith("/")) path.remove(path.length() - 1);

  String html = "<html><head><title>SD File Manager</title>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'>";
  html += kFmStyle;
  html += "</head><body>";

  // Breadcrumb navigation
  html += "<div class='nav'>";
  html += "<a href='/ls?path=/'>/ root</a>";
  String accum = "";
  int start = 1;
  while (start < (int)path.length()) {
    int slash = path.indexOf('/', start);
    if (slash < 0) slash = path.length();
    String part = path.substring(start, slash);
    accum += "/" + part;
    html += " / <a href='/ls?path=" + accum + "'>" + part + "</a>";
    start = slash + 1;
  }
  html += "</div>";

  html += "<h2>SD: " + path + "</h2>";

  // Upload form
  html += "<div class='upload-box'>"
    "<form method='POST' action='/upload' enctype='multipart/form-data'>"
    "<input type='hidden' name='path' value='" + path + "'>"
    "<input type='file' name='file' multiple style='margin:5px'><br>"
    "<button type='submit' class='btn' style='margin-top:8px'>Upload Files</button>"
    "</form></div>";

  // Create directory form
  html += "<form method='POST' action='/mkdir' style='margin:10px 0'>"
    "<input type='hidden' name='path' value='" + path + "'>"
    "<input type='text' name='name' placeholder='New folder name' style='padding:4px;background:#313244;color:#cdd6f4;border:1px solid #585b70;border-radius:4px'>"
    "<button type='submit' class='btn' style='margin-left:4px'>Create Dir</button>"
    "</form>";

  // List directory contents
  File dir = SD_MMC.open(path);
  if (!dir) {
    html += "<p style='color:#f38ba8'>ERROR: cannot open " + path + "</p>";
  } else if (!dir.isDirectory()) {
    html += "<p>Not a directory (size=" + String(dir.size()) + ")</p>";
  } else {
    html += "<div style='margin-top:10px'>";
    File f = dir.openNextFile();
    while (f) {
      String fname = f.name();
      String fullPath = path + (path.endsWith("/") ? "" : "/") + fname;
      html += "<div class='file'>";
      if (f.isDirectory()) {
        html += "<span class='dir'>[DIR]</span> <a href='/ls?path=" + fullPath + "'>" + fname + "/</a>";
      } else {
        html += "      <a href='/download?path=" + fullPath + "'>" + fname + "</a>";
        html += "<span class='size'>(" + String(f.size()) + " bytes)</span>";
      }
      html += "<span class='actions'>"
        "<form method='POST' action='/delete' style='display:inline'>"
        "<input type='hidden' name='path' value='" + fullPath + "'>"
        "<input type='hidden' name='parent' value='" + path + "'>"
        "<button type='submit' class='btn btn-del' onclick='return confirm(\"Delete " + fname + "?\")'>Del</button>"
        "</form></span>";
      html += "</div>";
      f = dir.openNextFile();
    }
    html += "</div>";
  }
  if (dir) dir.close();

  // Links
  html += "<div class='links'>"
    "<a href='/screenshot'>Screenshot (Preview)</a> | "
    "<a href='/screenshot?save=1'>Save Screenshot</a>"
    "</div>";

  html += "</body></html>";
  g_webServer.send(200, "text/html", html);
}

// File upload handler
static File g_uploadFile;
static String g_uploadDir;

static void handleUploadStart() {
  g_webServer.sendHeader("Location", "/ls?path=" + g_uploadDir);
  g_webServer.send(303, "text/plain", "Upload complete");
}

static void handleUploadData() {
  if (g_usbMscActive) return;  // silently ignore uploads while MSC active
  HTTPUpload& upload = g_webServer.upload();
  if (upload.status == UPLOAD_FILE_START) {
    g_uploadDir = g_webServer.arg("path");
    if (!g_uploadDir.endsWith("/")) g_uploadDir += "/";
    String filePath = g_uploadDir + upload.filename;
    g_uploadFile = SD_MMC.open(filePath, FILE_WRITE);
  } else if (upload.status == UPLOAD_FILE_WRITE) {
    if (g_uploadFile) g_uploadFile.write(upload.buf, upload.currentSize);
  } else if (upload.status == UPLOAD_FILE_END) {
    if (g_uploadFile) g_uploadFile.close();
  }
}

// Recursively delete a file or directory from SD card
static void deleteRecursive(const String& path) {
  File f = SD_MMC.open(path);
  if (!f) return;
  if (f.isDirectory()) {
    File child = f.openNextFile();
    while (child) {
      String childPath = String(child.path());
      child.close();
      deleteRecursive(childPath);
      child = f.openNextFile();
    }
    f.close();
    SD_MMC.rmdir(path.c_str());
  } else {
    f.close();
    SD_MMC.remove(path.c_str());
  }
}

// Delete handler
static void handleDelete() {
  if (g_usbMscActive) { g_webServer.send(503, "text/plain", "SD in USB MSC mode"); return; }
  String path = g_webServer.arg("path");
  String parent = g_webServer.arg("parent");
  if (path.length() > 1) {
    deleteRecursive(path);
  }
  g_webServer.sendHeader("Location", "/ls?path=" + parent);
  g_webServer.send(303, "text/plain", "Deleted");
}

// Create directory handler
static void handleMkdir() {
  if (g_usbMscActive) { g_webServer.send(503, "text/plain", "SD in USB MSC mode"); return; }
  String path = g_webServer.arg("path");
  String name = g_webServer.arg("name");
  if (name.length() > 0) {
    String full = path + (path.endsWith("/") ? "" : "/") + name;
    SD_MMC.mkdir(full);
  }
  g_webServer.sendHeader("Location", "/ls?path=" + path);
  g_webServer.send(303, "text/plain", "Created");
}

// Download file handler
static void handleDownload() {
  if (g_usbMscActive) { g_webServer.send(503, "text/plain", "SD in USB MSC mode"); return; }
  String path = g_webServer.arg("path");
  File file = SD_MMC.open(path);
  if (!file || file.isDirectory()) {
    g_webServer.send(404, "text/plain", "File not found");
    if (file) file.close();
    return;
  }
  String fname = path.substring(path.lastIndexOf('/') + 1);
  g_webServer.sendHeader("Content-Disposition", "attachment; filename=\"" + fname + "\"");
  g_webServer.streamFile(file, "application/octet-stream");
  file.close();
}

// Persistent screenshot buffer in PSRAM (allocated once, reused)
static uint8_t* g_ssBuf = nullptr;
static int g_ssSize = 0;
static volatile bool g_screenshotBusy = false;

static void handleScreenshot() {
  bool save = g_webServer.hasArg("save");
  if (!save && !g_webServer.hasArg("raw")) {
    String html = "<html><head><title>Screenshot</title>"
      "<meta name='viewport' content='width=device-width,initial-scale=1'>"
      "<style>body{font-family:sans-serif;text-align:center;background:#1e1e2e;color:#cdd6f4;padding:20px}"
      "img,canvas{max-width:100%;border:2px solid #555;margin:10px}"
      ".btn{display:inline-block;padding:12px 30px;margin:10px;border-radius:8px;text-decoration:none;font-size:1.2em;color:#fff;cursor:pointer;border:none}"
      ".save{background:#03E0;}.refresh{background:#45475a;}</style></head><body>"
      "<h2>Screenshot</h2>"
      "<p><img src='/screenshot?raw=1' id='img' crossorigin='anonymous'/></p>"
      "<button class='btn save' id='savePng'>Save PNG</button>"
      "<button class='btn save' id='saveJpg' style='background:#f38ba8'>Save JPG</button>"
      "<a class='btn refresh' href='/screenshot'>Refresh</a>"
      "<script>"
      "function ts(){var d=new Date();return d.getFullYear()"
      "+('0'+(d.getMonth()+1)).slice(-2)+('0'+d.getDate()).slice(-2)"
      "+'_'+('0'+d.getHours()).slice(-2)+('0'+d.getMinutes()).slice(-2)"
      "+('0'+d.getSeconds()).slice(-2)}"
      "function dl(ext,mime){var img=document.getElementById('img');"
      "var c=document.createElement('canvas');c.width=img.naturalWidth;c.height=img.naturalHeight;"
      "c.getContext('2d').drawImage(img,0,0);"
      "c.toBlob(function(b){var a=document.createElement('a');"
      "a.href=URL.createObjectURL(b);a.download='screenshot_'+ts()+'.'+ext;a.click();"
      "URL.revokeObjectURL(a.href)},mime,0.95)}"
      "document.getElementById('savePng').onclick=function(){dl('png','image/png')};"
      "document.getElementById('saveJpg').onclick=function(){dl('jpg','image/jpeg')};"
      "</script>"
      "</body></html>";
    g_webServer.send(200, "text/html", html);
    return;
  }

  // Guard against re-entrant / overlapping calls
  if (g_screenshotBusy) {
    g_webServer.send(503, "text/plain", "Screenshot in progress, try again");
    return;
  }
  g_screenshotBusy = true;

  int w = M5.Display.width();
  int h = M5.Display.height();
  int rowBytes = ((w * 3 + 3) / 4) * 4;
  int imgSize = rowBytes * h;
  int fileSize = 54 + imgSize;

  // Allocate persistent buffer once (never freed)
  if (!g_ssBuf || g_ssSize < fileSize) {
    if (g_ssBuf) heap_caps_free(g_ssBuf);
    g_ssBuf = (uint8_t*)heap_caps_malloc(fileSize, MALLOC_CAP_SPIRAM);
    g_ssSize = g_ssBuf ? fileSize : 0;
  }
  if (!g_ssBuf) {
    g_screenshotBusy = false;
    g_webServer.send(503, "text/plain", "Out of memory");
    return;
  }

  // BMP header
  memset(g_ssBuf, 0, 54);
  g_ssBuf[0] = 'B'; g_ssBuf[1] = 'M';
  g_ssBuf[2] = fileSize; g_ssBuf[3] = fileSize >> 8; g_ssBuf[4] = fileSize >> 16; g_ssBuf[5] = fileSize >> 24;
  g_ssBuf[10] = 54;
  g_ssBuf[14] = 40;
  g_ssBuf[18] = w; g_ssBuf[19] = w >> 8; g_ssBuf[20] = w >> 16; g_ssBuf[21] = w >> 24;
  int32_t negH = -h;
  memcpy(&g_ssBuf[22], &negH, 4);
  g_ssBuf[26] = 1;
  g_ssBuf[28] = 24;
  g_ssBuf[34] = imgSize; g_ssBuf[35] = imgSize >> 8; g_ssBuf[36] = imgSize >> 16; g_ssBuf[37] = imgSize >> 24;

  // ---- Phase 1: Capture screen into persistent PSRAM buffer ----
  uint16_t* rowRGB = (uint16_t*)malloc(w * 2);
  if (!rowRGB) { g_screenshotBusy = false; g_webServer.send(503, "text/plain", "OOM"); return; }

  uint8_t* dst = g_ssBuf + 54;
  for (int y = 0; y < h; y++) {
    M5.Display.readRect(0, y, w, 1, rowRGB);
    for (int x = 0; x < w; x++) {
      uint16_t c = rowRGB[x];
      c = (c >> 8) | (c << 8);
      dst[x * 3 + 0] = (c & 0x1F) << 3;
      dst[x * 3 + 1] = ((c >> 5) & 0x3F) << 2;
      dst[x * 3 + 2] = ((c >> 11) & 0x1F) << 3;
    }
    dst += rowBytes;
    if ((y & 7) == 0) vTaskDelay(1);
  }
  free(rowRGB);

  // ---- Phase 2: Send BMP using raw client.write with proper yields ----
  g_webServer.setContentLength(fileSize);
  if (save) {
    g_webServer.sendHeader("Content-Disposition", "attachment; filename=\"screenshot.bmp\"");
  }
  g_webServer.send(200, "image/bmp", "");

  WiFiClient client = g_webServer.client();
  const int CHUNK = 2048;
  for (int off = 0; off < fileSize && client.connected(); off += CHUNK) {
    int sz = fileSize - off;
    if (sz > CHUNK) sz = CHUNK;
    int written = client.write(g_ssBuf + off, sz);
    if (written <= 0) break;  // write error, client likely gone
    vTaskDelay(pdMS_TO_TICKS(5));  // 5ms yield — lets WiFi stack + watchdog breathe
  }
  client.stop();  // explicitly close so stale connection doesn't linger
  g_screenshotBusy = false;
}

static bool s_wifiPinsSet = false;
static bool s_webServerStarted = false;

static void setupWebRoutes() {
  if (s_webServerStarted) return;
  g_webServer.on("/", handleRoot);
  g_webServer.on("/screenshot", handleScreenshot);
  g_webServer.on("/ls", handleLs);
  g_webServer.on("/upload", HTTP_POST, handleUploadStart, handleUploadData);
  g_webServer.on("/delete", HTTP_POST, handleDelete);
  g_webServer.on("/mkdir", HTTP_POST, handleMkdir);
  g_webServer.on("/download", handleDownload);
  g_webServer.begin();
  s_webServerStarted = true;
  Serial.printf("WiFi OK: http://%s/screenshot\n", WiFi.localIP().toString().c_str());
}

static void onWiFiConnected() {
  g_wifiConnected = true;
  // Sync time via NTP
  int utcOffset = (g_setupTimezone - 12) * 3600;
  configTime(utcOffset, 0, "pool.ntp.org", "time.nist.gov");

  // Wait for NTP to actually set the system clock
  struct tm timeinfo;
  for (int i = 0; i < 20; i++) {  // up to 10 seconds
    if (getLocalTime(&timeinfo, 500)) {
      M5.Rtc.setDateTime({{(int16_t)(timeinfo.tm_year + 1900),
                           (int8_t)(timeinfo.tm_mon + 1),
                           (int8_t)timeinfo.tm_mday},
                          {(int8_t)timeinfo.tm_hour,
                           (int8_t)timeinfo.tm_min,
                           (int8_t)timeinfo.tm_sec}});
      Serial.printf("[NTP] Time set: %04d-%02d-%02d %02d:%02d:%02d\n",
                    timeinfo.tm_year + 1900, timeinfo.tm_mon + 1, timeinfo.tm_mday,
                    timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec);
      break;
    }
  }
  setupWebRoutes();
}

void startWebServer() {
  // WiFi credentials are loaded from /settings.txt by loadSavedSettings()
  if (s_wifiSsid[0] == '\0') {
    Serial.println("[WiFi] No SSID configured, skipping WiFi");
    return;
  }

  Serial.printf("[WiFi] Connecting to SSID: '%s' (pass len=%d)\n", s_wifiSsid, (int)strlen(s_wifiPass));

  // Configure SDIO2 pins for ESP32-C6 WiFi coprocessor (Tab 5 specific)
  if (!s_wifiPinsSet) {
    WiFi.setPins(GPIO_NUM_12, GPIO_NUM_13, GPIO_NUM_11, GPIO_NUM_10,
                 GPIO_NUM_9, GPIO_NUM_8, GPIO_NUM_15);
    s_wifiPinsSet = true;
    Serial.println("[WiFi] Pins configured");
    delay(500);
  }

  WiFi.disconnect(true);
  delay(200);
  WiFi.mode(WIFI_STA);
  WiFi.begin(s_wifiSsid, s_wifiPass);

  Serial.println("[WiFi] Connecting (non-blocking)...");
}

void tryConnectWiFi() {
  if (g_wifiConnected) return;
  if (s_wifiSsid[0] == '\0') return;

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("[WiFi] Connected!");
    onWiFiConnected();
  }
}
