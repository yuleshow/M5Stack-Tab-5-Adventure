/**
 * Mac Stats Monitor — App 6 for M5Stack Tab 5 Adventure
 *
 * Displays real-time macOS system statistics fetched over WiFi from
 * the companion Python script (companion/mac_stats_server.py).
 */

#include "app.h"
#include <HTTPClient.h>
#include <ArduinoJson.h>

// ═══════════ Stats URL (loaded from SD settings) ═════════
char g_statsUrl[128] = "";

// ═══════════ Colour palette (RGB888) ═════════════════════
static const uint32_t C_BG      = 0x0D1117;
static const uint32_t C_CARD    = 0x161B22;
static const uint32_t C_TEXT    = 0xC9D1D9;
static const uint32_t C_DIM     = 0x8B949E;
static const uint32_t C_ARC_BG  = 0x21262D;
static const uint32_t C_DIV     = 0x30363D;
static const uint32_t C_CPU     = 0x58A6FF;
static const uint32_t C_MEM     = 0x3FB950;
static const uint32_t C_DISK    = 0xD29922;
static const uint32_t C_GPU     = 0xBC8CFF;
static const uint32_t C_NET_UP  = 0xF85149;
static const uint32_t C_NET_DN  = 0x79C0FF;
static const uint32_t C_BAT_OK  = 0x3FB950;
static const uint32_t C_BAT_LOW = 0xF85149;
static const uint32_t C_BAT_CHG = 0xD29922;

// ═══════════ Stats data ══════════════════════════════════
static const int MAX_CORES = 64;
static const int MAX_TEMPS = 8;
static const int MAX_FANS  = 4;

struct MacStats {
  char     hostname[64];
  char     os[32];
  uint32_t uptime;
  float    loadAvg[3];
  int      procCount;

  struct { char name[64]; float usage; float perCore[MAX_CORES];
           int cores; int physCores; float freq; } cpu;

  struct { uint64_t total; uint64_t used; uint64_t available; float percent;
           uint64_t swapTotal; uint64_t swapUsed; } mem;

  struct { char name[64]; float usage; } gpu;

  struct { uint64_t total; uint64_t used; float percent;
           float readSpd; float writeSpd; } disk;

  struct { float upSpd; float dnSpd;
           uint64_t totalSent; uint64_t totalRecv; } net;

  struct { float percent; bool charging; int secsLeft; } bat;

  struct {
    struct { char name[32]; float value; } temps[MAX_TEMPS];
    int tempCnt;
    struct { char name[32]; int rpm; }     fans[MAX_FANS];
    int fanCnt;
  } sens;

  bool valid;
};

static MacStats s_st = {};
bool  g_macStatsActive = false;   // true while the app is on-screen
static unsigned long s_lastPoll  = 0;
static int  s_failCnt = 0;
static const unsigned long kPollMs = 1500;

// ═══════════ Helpers ═════════════════════════════════════

static void fmtBytes(uint64_t b, char* buf, int n) {
  if      (b >= 1099511627776ULL) snprintf(buf,n,"%.1f TB", b/1099511627776.0);
  else if (b >= 1073741824ULL)    snprintf(buf,n,"%.1f GB", b/1073741824.0);
  else if (b >= 1048576ULL)       snprintf(buf,n,"%.0f MB", b/1048576.0);
  else if (b >= 1024ULL)          snprintf(buf,n,"%.0f KB", b/1024.0);
  else                            snprintf(buf,n,"%llu B", (unsigned long long)b);
}

static void fmtSpeed(float bps, char* buf, int n) {
  if      (bps >= 1073741824.f) snprintf(buf,n,"%.1f GB/s", bps/1073741824.f);
  else if (bps >= 1048576.f)    snprintf(buf,n,"%.1f MB/s", bps/1048576.f);
  else if (bps >= 1024.f)       snprintf(buf,n,"%.1f KB/s", bps/1024.f);
  else                          snprintf(buf,n,"%.0f B/s",  bps);
}

static void fmtUptime(uint32_t s, char* buf, int n) {
  int d = s/86400, h = (s%86400)/3600, m = (s%3600)/60;
  if (d > 0)      snprintf(buf,n,"%dd %dh %dm", d, h, m);
  else if (h > 0) snprintf(buf,n,"%dh %dm", h, m);
  else             snprintf(buf,n,"%dm", m);
}

static uint32_t usageCol(float p) {
  if (p >= 90) return C_NET_UP;
  if (p >= 70) return C_DISK;
  return C_CPU;
}

// ═══════════ Drawing ═════════════════════════════════════

static M5Canvas s_canvas(&M5.Display);
static bool s_canvasReady = false;
static int SW, SH;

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

static void drawGauge(int cx, int cy, int rO, int rI,
                      float pct, uint32_t col, const char* label,
                      const char* d1 = nullptr,
                      const char* d2 = nullptr,
                      const char* d3 = nullptr)
{
  s_canvas.fillArc(cx, cy, rO, rI, 135.f, 405.f, C_ARC_BG);
  if (pct > 0.5f) {
    float end = 135.f + 270.f * fminf(pct, 100.f) / 100.f;
    s_canvas.fillArc(cx, cy, rO, rI, 135.f, end, col);
  }

  // label above
  s_canvas.setFont(&fonts::FreeSansBold9pt7b);
  s_canvas.setTextDatum(middle_center);
  s_canvas.setTextColor(col);
  s_canvas.drawString(label, cx, cy - rO - 22);

  // percentage centre
  char buf[16];
  if (pct >= 0) snprintf(buf, sizeof buf, "%.0f%%", pct);
  else          strncpy(buf, "N/A", sizeof buf);
  s_canvas.setFont(&fonts::FreeSansBold18pt7b);
  s_canvas.setTextColor(C_TEXT);
  s_canvas.drawString(buf, cx, cy);

  // detail lines
  s_canvas.setFont(&fonts::FreeSans9pt7b);
  s_canvas.setTextColor(C_DIM);
  int y = cy + rO + 15;
  if (d1) { s_canvas.drawString(d1, cx, y); y += 22; }
  if (d2) { s_canvas.drawString(d2, cx, y); y += 22; }
  if (d3) { s_canvas.drawString(d3, cx, y); }
}

// ═══════════ Card-based Layout ═══════════════════════════

static const int kPad  = 8;
static const int kHdrH = 52;
static const int kR    = 12;

// Draw a rounded card with optional colored accent stripe at top
static void drawCard(int x, int y, int w, int h, uint32_t accent = 0) {
  s_canvas.fillRoundRect(x, y, w, h, kR, C_CARD);
  s_canvas.drawRoundRect(x, y, w, h, kR, C_DIV);
  if (accent)
    s_canvas.fillRect(x + kR, y + 1, w - 2 * kR, 3, accent);
}

// Section title with colored dot indicator
static void drawDot(int x, int y, const char* title, uint32_t col) {
  s_canvas.fillCircle(x + 8, y, 5, col);
  s_canvas.setFont(&fonts::FreeSansBold9pt7b);
  s_canvas.setTextDatum(middle_left);
  s_canvas.setTextColor(col);
  s_canvas.drawString(title, x + 20, y);
}

// ── Header with multi-color accent ──────────────────────
static void drawStatsHeader() {
  s_canvas.fillRect(0, 0, SW, kHdrH, C_CARD);
  s_canvas.drawFastHLine(0, kHdrH - 1, SW, C_DIV);

  // Green status dot
  s_canvas.fillCircle(18, kHdrH / 2, 5, C_MEM);

  s_canvas.setFont(&fonts::FreeSansBold12pt7b);
  s_canvas.setTextDatum(middle_left);
  s_canvas.setTextColor(C_TEXT);
  s_canvas.drawString(s_st.hostname, 32, kHdrH / 2);

  s_canvas.setFont(&fonts::FreeSans9pt7b);
  s_canvas.setTextDatum(middle_center);
  s_canvas.setTextColor(C_DIM);
  s_canvas.drawString(s_st.os, SW / 2, kHdrH / 2);

  char buf[48], up[64];
  fmtUptime(s_st.uptime, buf, sizeof buf);
  snprintf(up, sizeof up, "up %s", buf);
  s_canvas.setTextDatum(middle_right);
  s_canvas.drawString(up, SW - 20, kHdrH / 2);

  // 4-color accent bar under header
  int cw = (SW - 5 * kPad) / 4;
  uint32_t acs[] = { C_CPU, C_MEM, C_DISK, C_GPU };
  for (int c = 0; c < 4; c++)
    s_canvas.fillRect(kPad + c * (cw + kPad), kHdrH, cw, 3, acs[c]);
}

// ── Four gauge cards ────────────────────────────────────
static void drawStatsGauges() {
  int cw = (SW - 5 * kPad) / 4;
  int cy0 = kHdrH + 3 + kPad;
  int ch  = 370;
  int rO  = 85, rI = 64;

  // Draw card backgrounds with accent stripes
  uint32_t acs[] = { C_CPU, C_MEM, C_DISK, C_GPU };
  for (int i = 0; i < 4; i++)
    drawCard(kPad + i * (cw + kPad), cy0, cw, ch, acs[i]);

  // CPU
  {
    int cx = kPad + cw / 2, cy = cy0 + 155;
    char d1[24]; strncpy(d1, s_st.cpu.name, 22); d1[22] = '\0';
    char d2[24]; snprintf(d2, sizeof d2, "%.0f MHz", s_st.cpu.freq);
    char d3[32]; snprintf(d3, sizeof d3, "%d cores (%d phys)",
                          s_st.cpu.cores, s_st.cpu.physCores);
    drawGauge(cx, cy, rO, rI, s_st.cpu.usage, C_CPU, "CPU", d1, d2, d3);
  }

  // Memory
  {
    int cx = kPad + (cw + kPad) + cw / 2, cy = cy0 + 155;
    char ub[16], tb[16], avb[16];
    fmtBytes(s_st.mem.used, ub, sizeof ub);
    fmtBytes(s_st.mem.total, tb, sizeof tb);
    fmtBytes(s_st.mem.available, avb, sizeof avb);
    char d1[32]; snprintf(d1, sizeof d1, "%s / %s", ub, tb);
    char d2[32]; snprintf(d2, sizeof d2, "Avail: %s", avb);
    char d3[32] = {};
    if (s_st.mem.swapUsed > 0) {
      char sb[16]; fmtBytes(s_st.mem.swapUsed, sb, sizeof sb);
      snprintf(d3, sizeof d3, "Swap: %s", sb);
    }
    drawGauge(cx, cy, rO, rI, s_st.mem.percent, C_MEM, "MEMORY",
              d1, d2, d3[0] ? d3 : nullptr);
  }

  // Disk
  {
    int cx = kPad + 2 * (cw + kPad) + cw / 2, cy = cy0 + 155;
    char ub[16], tb[16], rb[16], wb[16];
    fmtBytes(s_st.disk.used, ub, sizeof ub);
    fmtBytes(s_st.disk.total, tb, sizeof tb);
    fmtSpeed(s_st.disk.readSpd, rb, sizeof rb);
    fmtSpeed(s_st.disk.writeSpd, wb, sizeof wb);
    char d1[32]; snprintf(d1, sizeof d1, "%s / %s", ub, tb);
    char d2[32]; snprintf(d2, sizeof d2, "R %s  W %s", rb, wb);
    drawGauge(cx, cy, rO, rI, s_st.disk.percent, C_DISK, "DISK", d1, d2);
  }

  // GPU
  {
    int cx = kPad + 3 * (cw + kPad) + cw / 2, cy = cy0 + 155;
    char d1[24]; strncpy(d1, s_st.gpu.name, 22); d1[22] = '\0';
    drawGauge(cx, cy, rO, rI, s_st.gpu.usage, C_GPU, "GPU", d1);
  }
}

// ── CPU cores: vertical bars ────────────────────────────
static void drawStatsCpuCores() {
  int cardW = SW - 2 * kPad;
  int cy0 = kHdrH + 3 + kPad + 370 + kPad;
  int ch  = 145;
  drawCard(kPad, cy0, cardW, ch, C_CPU);

  s_canvas.setFont(&fonts::FreeSansBold9pt7b);
  s_canvas.setTextDatum(middle_left);
  s_canvas.setTextColor(C_CPU);
  s_canvas.drawString("CPU CORES", kPad + 20, cy0 + 16);

  int cores = s_st.cpu.cores;
  if (cores <= 0) return;
  if (cores > MAX_CORES) cores = MAX_CORES;

  int barTop = cy0 + 32, barBot = cy0 + ch - 20;
  int maxH = barBot - barTop;
  int gap = 4;
  int barW = (cardW - 40 - (cores - 1) * gap) / cores;
  if (barW > 60) barW = 60;
  int totalW = cores * barW + (cores - 1) * gap;
  int startX = kPad + (cardW - totalW) / 2;

  for (int i = 0; i < cores; i++) {
    int x = startX + i * (barW + gap);
    float pct = s_st.cpu.perCore[i];
    int h = (int)(maxH * pct / 100.f);
    if (h < 2) h = 2;

    // Background column
    s_canvas.fillRoundRect(x, barTop, barW, maxH, 3, C_ARC_BG);
    // Filled portion rising from bottom
    s_canvas.fillRoundRect(x, barBot - h, barW, h, 3, usageCol(pct));

    // Core number
    char lbl[4]; snprintf(lbl, sizeof lbl, "%d", i);
    s_canvas.setFont(&fonts::Font0);
    s_canvas.setTextDatum(top_center);
    s_canvas.setTextColor(C_DIM);
    s_canvas.drawString(lbl, x + barW / 2, barBot + 3);
  }
}

// ── Bottom info cards (Network, System+Battery, Sensors) ─
static void drawStatsBottomCards() {
  int bw = (SW - 4 * kPad) / 3;
  int by0 = kHdrH + 3 + kPad + 370 + kPad + 145 + kPad;
  int bh  = SH - by0 - kPad;

  // ── Card 1: Network ──
  {
    int cx = kPad;
    drawCard(cx, by0, bw, bh, C_NET_DN);
    drawDot(cx + 12, by0 + 20, "NETWORK", C_NET_DN);

    int ax = cx + 15;
    char buf[32];

    // Upload speed
    int ay = by0 + 48;
    s_canvas.fillTriangle(ax, ay+10, ax+7, ay, ax+14, ay+10, C_NET_UP);
    s_canvas.setFont(&fonts::FreeSans9pt7b);
    s_canvas.setTextDatum(middle_left);
    s_canvas.setTextColor(C_NET_UP);
    fmtSpeed(s_st.net.upSpd, buf, sizeof buf);
    s_canvas.drawString(buf, ax + 22, ay + 5);

    // Download speed
    ay += 28;
    s_canvas.fillTriangle(ax, ay, ax+7, ay+10, ax+14, ay, C_NET_DN);
    s_canvas.setTextColor(C_NET_DN);
    fmtSpeed(s_st.net.dnSpd, buf, sizeof buf);
    s_canvas.drawString(buf, ax + 22, ay + 5);

    // Divider
    ay += 28;
    s_canvas.drawFastHLine(cx + 15, ay, bw - 30, C_DIV);

    // Total sent/received
    ay += 16;
    char sb[16], rb[16];
    fmtBytes(s_st.net.totalSent, sb, sizeof sb);
    fmtBytes(s_st.net.totalRecv, rb, sizeof rb);
    s_canvas.setTextDatum(middle_left);
    s_canvas.setTextColor(C_DIM);
    s_canvas.drawString("Sent", ax, ay);
    s_canvas.setTextDatum(middle_right);
    s_canvas.setTextColor(C_NET_UP);
    s_canvas.drawString(sb, cx + bw - 15, ay);

    ay += 22;
    s_canvas.setTextDatum(middle_left);
    s_canvas.setTextColor(C_DIM);
    s_canvas.drawString("Recv", ax, ay);
    s_canvas.setTextDatum(middle_right);
    s_canvas.setTextColor(C_NET_DN);
    s_canvas.drawString(rb, cx + bw - 15, ay);
  }

  // ── Card 2: System + Battery ──
  {
    int cx = kPad + bw + kPad;
    drawCard(cx, by0, bw, bh, C_CPU);
    drawDot(cx + 12, by0 + 20, "SYSTEM", C_CPU);

    int ax = cx + 15;
    char buf[48];

    // Load average
    int ay = by0 + 48;
    s_canvas.setFont(&fonts::FreeSans9pt7b);
    s_canvas.setTextDatum(middle_left);
    s_canvas.setTextColor(C_DIM);
    s_canvas.drawString("Load", ax, ay);
    snprintf(buf, sizeof buf, "%.2f  %.2f  %.2f",
             s_st.loadAvg[0], s_st.loadAvg[1], s_st.loadAvg[2]);
    uint32_t loadCol = C_TEXT;
    if (s_st.cpu.physCores > 0) {
      float r = s_st.loadAvg[0] / s_st.cpu.physCores;
      loadCol = r >= 1.5f ? C_NET_UP : r >= 0.8f ? C_DISK : C_MEM;
    }
    s_canvas.setTextDatum(middle_right);
    s_canvas.setTextColor(loadCol);
    s_canvas.drawString(buf, cx + bw - 15, ay);

    // Processes
    ay += 25;
    s_canvas.setTextDatum(middle_left);
    s_canvas.setTextColor(C_DIM);
    s_canvas.drawString("Processes", ax, ay);
    snprintf(buf, sizeof buf, "%d", s_st.procCount);
    s_canvas.setTextDatum(middle_right);
    s_canvas.setTextColor(C_TEXT);
    s_canvas.drawString(buf, cx + bw - 15, ay);

    // Divider
    ay += 20;
    s_canvas.drawFastHLine(cx + 15, ay, bw - 30, C_DIV);

    // Battery
    ay += 16;
    if (s_st.bat.percent >= 0) {
      uint32_t bc = s_st.bat.charging ? C_BAT_CHG
                  : (s_st.bat.percent < 20 ? C_BAT_LOW : C_BAT_OK);

      s_canvas.fillCircle(ax + 5, ay + 2, 5, bc);
      s_canvas.setFont(&fonts::FreeSansBold9pt7b);
      s_canvas.setTextDatum(middle_left);
      s_canvas.setTextColor(bc);
      snprintf(buf, sizeof buf, "%.0f%%", s_st.bat.percent);
      s_canvas.drawString(buf, ax + 16, ay + 2);

      // Status text
      s_canvas.setFont(&fonts::FreeSans9pt7b);
      s_canvas.setTextColor(C_DIM);
      if (s_st.bat.charging) {
        s_canvas.drawString("Charging", ax + 72, ay + 2);
      } else if (s_st.bat.secsLeft > 0) {
        char tb[32]; fmtUptime(s_st.bat.secsLeft, tb, sizeof tb);
        snprintf(buf, sizeof buf, "%s left", tb);
        s_canvas.drawString(buf, ax + 72, ay + 2);
      }

      // Battery bar
      ay += 24;
      int bx2 = ax, bw2 = bw - 30, bh2 = 12;
      s_canvas.drawRoundRect(bx2, ay, bw2, bh2, 3, C_DIM);
      int fw = (int)(bw2 * s_st.bat.percent / 100.f);
      if (fw > 2) s_canvas.fillRoundRect(bx2+1, ay+1, fw-2, bh2-2, 2, bc);
    } else {
      s_canvas.setFont(&fonts::FreeSans9pt7b);
      s_canvas.setTextDatum(middle_left);
      s_canvas.setTextColor(C_DIM);
      s_canvas.drawString("No battery", ax, ay + 2);
    }
  }

  // ── Card 3: Sensors ──
  {
    int cx = kPad + 2 * (bw + kPad);
    uint32_t sensCol = s_st.sens.tempCnt > 0 ? C_DISK : C_DIM;
    drawCard(cx, by0, bw, bh, sensCol);
    drawDot(cx + 12, by0 + 20, "SENSORS", sensCol);

    int ax = cx + 15, ay = by0 + 48;
    char buf[48];

    if (s_st.sens.tempCnt > 0) {
      s_canvas.setFont(&fonts::FreeSans9pt7b);
      for (int i = 0; i < s_st.sens.tempCnt && i < 4; i++) {
        uint32_t tc = s_st.sens.temps[i].value > 80 ? C_NET_UP
                    : s_st.sens.temps[i].value > 60 ? C_DISK : C_MEM;
        s_canvas.setTextDatum(middle_left);
        s_canvas.setTextColor(C_DIM);
        s_canvas.drawString(s_st.sens.temps[i].name, ax, ay);

        snprintf(buf, sizeof buf, "%.1f C", s_st.sens.temps[i].value);
        s_canvas.setTextDatum(middle_right);
        s_canvas.setTextColor(tc);
        s_canvas.drawString(buf, cx + bw - 15, ay);
        ay += 24;
      }
    } else {
      s_canvas.setFont(&fonts::FreeSans9pt7b);
      s_canvas.setTextDatum(middle_left);
      s_canvas.setTextColor(C_DIM);
      s_canvas.drawString("No sensors detected", ax, ay);
      ay += 22;
      s_canvas.setFont(&fonts::Font0);
      s_canvas.drawString("brew install osx-cpu-temp", ax, ay);
    }

    if (s_st.sens.fanCnt > 0) {
      ay += 6;
      s_canvas.drawFastHLine(cx + 15, ay, bw - 30, C_DIV);
      ay += 14;
      s_canvas.setFont(&fonts::FreeSans9pt7b);
      for (int i = 0; i < s_st.sens.fanCnt && i < 3; i++) {
        s_canvas.setTextDatum(middle_left);
        s_canvas.setTextColor(C_DIM);
        s_canvas.drawString(s_st.sens.fans[i].name, ax, ay);
        snprintf(buf, sizeof buf, "%d RPM", s_st.sens.fans[i].rpm);
        s_canvas.setTextDatum(middle_right);
        s_canvas.setTextColor(C_TEXT);
        s_canvas.drawString(buf, cx + bw - 15, ay);
        ay += 24;
      }
    }
  }
}

static void drawStatsMsg(const char* title, const char* msg, uint32_t col) {
  ensureCanvas();
  s_canvas.fillScreen(C_BG);
  s_canvas.setFont(&fonts::FreeSansBold18pt7b);
  s_canvas.setTextDatum(middle_center);
  s_canvas.setTextColor(col);
  s_canvas.drawString(title, SW / 2, SH / 2 - 30);
  s_canvas.setFont(&fonts::FreeSans12pt7b);
  s_canvas.setTextColor(C_DIM);
  s_canvas.drawString(msg, SW / 2, SH / 2 + 30);
  s_canvas.pushSprite(0, 0);
}

// ═══════════ Network ═════════════════════════════════════

bool fetchMacStats() {
  if (g_statsUrl[0] == '\0') return false;
  if (!g_wifiConnected && WiFi.status() != WL_CONNECTED) return false;

  HTTPClient http;
  http.setTimeout(5000);
  if (!http.begin(g_statsUrl)) {
    Serial.println("[MacStats] http.begin failed");
    return false;
  }
  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    Serial.printf("[MacStats] HTTP %d\n", code);
    http.end();
    return false;
  }

  String payload = http.getString();
  http.end();

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, payload);
  if (err) {
    Serial.printf("[MacStats] JSON: %s\n", err.c_str());
    return false;
  }

  strlcpy(s_st.hostname, doc["hostname"] | "Unknown", sizeof s_st.hostname);
  strlcpy(s_st.os,       doc["os"]       | "",        sizeof s_st.os);
  s_st.uptime = doc["uptime"] | (uint32_t)0;
  JsonArray jla = doc["load_avg"];
  for (int i = 0; i < 3 && i < (int)jla.size(); i++)
    s_st.loadAvg[i] = jla[i].as<float>();
  s_st.procCount = doc["process_count"] | 0;

  JsonObject jcpu = doc["cpu"];
  strlcpy(s_st.cpu.name, jcpu["name"] | "", sizeof s_st.cpu.name);
  s_st.cpu.usage     = jcpu["usage"]          | 0.f;
  s_st.cpu.cores     = jcpu["cores"]          | 0;
  s_st.cpu.physCores = jcpu["physical_cores"] | 0;
  s_st.cpu.freq      = jcpu["frequency"]      | 0.f;
  JsonArray jpc = jcpu["per_core"];
  for (int i = 0; i < (int)jpc.size() && i < MAX_CORES; i++)
    s_st.cpu.perCore[i] = jpc[i].as<float>();

  JsonObject jm = doc["memory"];
  s_st.mem.total     = jm["total"].as<uint64_t>();
  s_st.mem.used      = jm["used"].as<uint64_t>();
  s_st.mem.available = jm["available"].as<uint64_t>();
  s_st.mem.percent   = jm["percent"]    | 0.f;
  s_st.mem.swapTotal = jm["swap_total"].as<uint64_t>();
  s_st.mem.swapUsed  = jm["swap_used"].as<uint64_t>();

  JsonObject jg = doc["gpu"];
  strlcpy(s_st.gpu.name, jg["name"] | "N/A", sizeof s_st.gpu.name);
  s_st.gpu.usage = jg["usage"] | -1.f;

  JsonObject jd = doc["disk"];
  s_st.disk.total    = jd["total"].as<uint64_t>();
  s_st.disk.used     = jd["used"].as<uint64_t>();
  s_st.disk.percent  = jd["percent"]     | 0.f;
  s_st.disk.readSpd  = jd["read_speed"]  | 0.f;
  s_st.disk.writeSpd = jd["write_speed"] | 0.f;

  JsonObject jn = doc["network"];
  s_st.net.upSpd = jn["upload_speed"]   | 0.f;
  s_st.net.dnSpd = jn["download_speed"] | 0.f;
  s_st.net.totalSent = jn["bytes_sent"].as<uint64_t>();
  s_st.net.totalRecv = jn["bytes_recv"].as<uint64_t>();

  JsonObject jb = doc["battery"];
  s_st.bat.percent  = jb["percent"]  | -1.f;
  s_st.bat.charging = jb["charging"] | false;
  s_st.bat.secsLeft = jb["secs_left"]| -1;

  JsonArray jt = doc["sensors"]["temperatures"];
  s_st.sens.tempCnt = 0;
  for (int i = 0; i < (int)jt.size() && i < MAX_TEMPS; i++) {
    strlcpy(s_st.sens.temps[i].name, jt[i]["name"]|"", sizeof s_st.sens.temps[i].name);
    s_st.sens.temps[i].value = jt[i]["value"] | 0.f;
    s_st.sens.tempCnt++;
  }
  JsonArray jf = doc["sensors"]["fans"];
  s_st.sens.fanCnt = 0;
  for (int i = 0; i < (int)jf.size() && i < MAX_FANS; i++) {
    strlcpy(s_st.sens.fans[i].name, jf[i]["name"]|"", sizeof s_st.sens.fans[i].name);
    s_st.sens.fans[i].rpm = jf[i]["rpm"] | 0;
    s_st.sens.fanCnt++;
  }

  s_st.valid = true;
  return true;
}

// ═══════════ Public API ══════════════════════════════════

void initMacStats() {
  memset(&s_st, 0, sizeof s_st);
  s_st.gpu.usage   = -1;
  s_st.bat.percent = -1;
  s_lastPoll = 0;
  s_failCnt  = 0;
  g_macStatsActive = true;
}

void stopMacStats() {
  g_macStatsActive = false;
  if (s_canvasReady) {
    s_canvas.deleteSprite();
    s_canvasReady = false;
  }
}

void drawMacStats() {
  ensureCanvas();

  // Check URL configured
  if (g_statsUrl[0] == '\0') {
    drawStatsMsg("Mac Stats", "Set stats_url in /settings.txt", C_NET_UP);
    return;
  }

  // Check WiFi
  if (!g_wifiConnected && WiFi.status() != WL_CONNECTED) {
    drawStatsMsg("Mac Stats", "WiFi not connected - check Setup", C_NET_UP);
    return;
  }

  // Show loading on first draw
  if (!s_st.valid && s_failCnt == 0) {
    drawStatsMsg("Mac Stats", "Connecting to server...", C_CPU);
  }

  // Render dashboard if we have data
  if (s_st.valid) {
    s_canvas.fillScreen(C_BG);
    drawStatsHeader();
    drawStatsGauges();
    drawStatsCpuCores();
    drawStatsBottomCards();
    s_canvas.pushSprite(0, 0);
  } else if (s_failCnt > 3) {
    char msg[128];
    snprintf(msg, sizeof msg, "Cannot reach %s", g_statsUrl);
    drawStatsMsg("Server Offline", msg, C_NET_UP);
  }
}

void pollMacStats() {
  if (!g_macStatsActive) return;
  unsigned long now = millis();
  if (now - s_lastPoll < kPollMs) return;
  s_lastPoll = now;

  if (fetchMacStats()) {
    s_failCnt = 0;
    g_needsRedraw = true;
  } else {
    s_failCnt++;
    if (s_failCnt > 3) g_needsRedraw = true;
  }
}
