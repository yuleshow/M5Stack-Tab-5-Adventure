#pragma once

#include <Arduino.h>
#include <M5Unified.h>
#include <SD_MMC.h>
#include <WiFi.h>
#include <WebServer.h>
#include "USB.h"
#include "USBMSC.h"
#include "OpenFontRender.h"
#include "mj_lang.h"

// --- Constants ---
extern const char* kAppName;
extern const char* kAppVersion;
extern const char* kAuthor;
extern const char* kGithubUrl;

constexpr uint8_t kBrightness = 50;
constexpr int kRotationLandscape = 3;

// --- Screen enum ---
enum class Screen {
  Welcome,
  Dashboard,
  App1,
  App2,
  App3,
  App4,
  App5,
  App6,
  App7,
  App8
};

// --- Icon struct ---
struct Icon {
  const char* label;
  int x;
  int y;
  int w;
  int h;
};

// --- Shared globals ---
extern Screen g_screen;
extern bool g_needsRedraw;
extern bool g_sdMounted;
extern Icon g_icons[8];

constexpr int kIconCount = 8;
constexpr int kIconDisplaySize = 200;
extern const char* kIconLabels[kIconCount];

// --- OpenFontRender ---
extern OpenFontRender g_ofr;
extern bool g_ofrReady;

void loadTTFFont();
void drawText(const char* str, int x, int y, uint16_t color, int size,
              Align align = Align::TopLeft, uint16_t bg = 0xFFFF);

// --- Utility ---
const char* getIconPath(int index);
void layoutIcons();
void drawQRCode(const char* text, int x, int y, int size);
bool hitTest(const Icon& icon, int x, int y);

// --- WiFi & Web Server ---
extern const char* kWifiSsid;
extern const char* kWifiPass;
extern WebServer g_webServer;
extern bool g_wifiConnected;

void startWebServer();
void tryConnectWiFi();

// --- Calendar (App1) ---
struct CalendarEvent {
  String summary;
  int year;
  int month;
  int day;
  String time;
  String rrule;
};
extern CalendarEvent g_events[800];
extern int g_eventCount;
extern int g_calendarYear;
extern int g_calendarMonth;
extern int g_calendarDay;
extern int g_weekOffset;
extern char g_gcalUrl[256];
extern int g_calDetailDay;       // -1 = week view, 0-6 = day detail
extern int g_calDetailScroll;    // scroll offset in detail view
extern bool g_calNeedsLoad;      // deferred fetch flag

void loadCalendarEvents();
void drawCalendar();
void drawCalendarDetail();

// --- To-Do (App2) ---
struct TodoTask {
  String title;
  bool completed;
};
extern TodoTask g_tasks[50];
extern int g_taskCount;
extern int g_taskScrollOffset;

void loadTodoTasks();
void drawTodoList();

// --- Photo Frame (App3) ---
extern String g_photoFiles[100];
extern int g_photoCount;
extern int g_currentPhotoIndex;
extern unsigned long g_lastPhotoChange;
extern const unsigned long kPhotoInterval;
extern bool g_forcePhotoRedraw;
extern int g_photoTransitionMode;
extern bool g_photoAllFolders;
extern bool g_photoRootOnly;
extern String g_photoSelectedFolders[20];
extern int g_photoSelectedFolderCount;

void loadPhotoList();
void drawPhotoFrame();

// --- Mahjong Calculator (App4) ---
#include "mahjong.h"

struct MjMeld {
  int type;   // 1=吃(chi), 2=碰(pon), 3=明槓(minkan), 4=暗槓(ankan)
  int tile;   // starting tile for chi, or the tile for pon/kan
};

constexpr int kMjMaxMelds = 4;
constexpr int kMjFaceW = 99;
constexpr int kMjFaceH = 120;

// Mahjong tile picker layout constants
constexpr int kMjGridX = 0;
constexpr int kMjGridY = 225;
constexpr int kMjTileW = 105;
constexpr int kMjTileH = 105;
constexpr int kMjGapX = 0;
constexpr int kMjGapY = 0;
constexpr int kMjCondY = 48;
constexpr int kMjCondH = 58;
constexpr int kMjCondW = 165;
constexpr int kMjCondGap = 14;

extern int g_mjHand[34];
extern int g_mjWinTile;
extern int g_mjPage;
extern int g_mjSelMode;
extern MjMeld g_mjMelds[kMjMaxMelds];
extern int g_mjMeldCount;
extern int g_mjRoundWind;
extern int g_mjSeatWind;
extern int g_mjRiichi;
constexpr int kMjRiichiModeCount = 5;
extern int g_mjWinMethod;
constexpr int kMjWinMethodCount = 9;
bool mjIsTsumo();
extern int g_mjHonba;
extern int g_mjDora;
extern int g_mjPlayerCount;
extern mj::Result g_mjResult;
extern bool g_mjFirstDraw;
extern bool g_mjPartialRedraw;
extern bool g_mjCondRedraw;
extern char g_mjErrMsg[48];
extern MjLang g_mjLang;

extern M5Canvas* g_mjSprites[34];
extern bool g_mjSpritesLoaded;

void loadMjSprites();
void drawMahjongCalculator();
// Mahjong internal helpers (used by touch handler in main.cpp)
int mjHandCount();
int mjMeldTileCount(int tile);
int mjTotalUsed(int tile);
int mjMaxHandTiles();
void mjTryCalculate();

// --- Setup (App7) ---
constexpr int kSetupOptionCount = 8;
extern int g_setupSel;
extern int g_setupTimezone;
extern int g_setupUsbMode;
extern bool g_setupWebServer;
extern bool g_usbMscActive;
extern bool g_photoFolderPopupActive;

// Stats IP popup
extern bool g_statsIpPopupActive;
void drawStatsIpPopup();
bool handleStatsIpPopupTouch(int tx, int ty);

void drawSetup();
bool handleSetupTouch(int tx, int ty);
void loadSavedSettings();
void initUsbMsc();
void startUsbMsc();
void stopUsbMsc();
void saveSettingsToSd();
void drawPhotoFolderPopup();
bool handlePhotoFolderPopupTouch(int tx, int ty);

// Timezone popup
extern bool g_tzPopupActive;
void drawTimezonePopup();
bool handleTimezonePopupTouch(int tx, int ty);

// --- Nixie Clock (App5 sub-app) ---
void initNixieClock();
void drawNixieClock();

// --- Sky Simulator (App5 sub-app) ---
void initSkySim();
void drawSkySim();

// --- Terminal Scroll (App5 sub-app) ---
void initTermScroll();
void drawTermScroll();

// --- Password Cracker (App5 sub-app) ---
void initPwCrack();
void drawPwCrack();

// --- Toys menu (App5) ---
enum class ToySubApp { Menu, Clock, Sky, Terminal, PwCrack };
void initToys();
void drawToys();
ToySubApp getToySubApp();
bool handleToyBackButton();
bool handleToysTouch(int tx, int ty);

// --- Mac Stats (App6) ---
extern char g_statsUrl[128];
extern bool g_macStatsActive;

void initMacStats();
void stopMacStats();
void drawMacStats();
void pollMacStats();

// --- About / Welcome (App8) ---
void drawWelcome();

// --- Status bar & back button ---
void drawStatusBar(uint16_t bgColor = TFT_BLACK);
void drawBackButton(uint16_t bgColor = TFT_BLACK);
bool hitBackButton(int tx, int ty);

// --- Dashboard ---
void drawDashboard();

// --- Generic placeholder apps ---
void drawAppScreen(int index);
