#include "app.h"
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

// Calendar state
CalendarEvent g_events[800];
int g_eventCount = 0;
int g_calendarYear = 2026;
int g_calendarMonth = 2;
int g_calendarDay = 9;
int g_weekOffset = 0;
char g_gcalUrl[256] = "";
int g_calDetailDay = -1;        // -1 = week view, 0-6 = day detail
int g_calDetailScroll = 0;      // scroll offset in detail view
bool g_calNeedsLoad = false;    // deferred fetch flag

// Parse date from YYYYMMDD format
static void parseDate(const String& dateStr, int& year, int& month, int& day) {
  if (dateStr.length() >= 8) {
    year = dateStr.substring(0, 4).toInt();
    month = dateStr.substring(4, 6).toInt();
    day = dateStr.substring(6, 8).toInt();
  }
}

// Parse time from HHMMSS format
static String parseTime(const String& timeStr) {
  if (timeStr.length() >= 6) {
    int hour = timeStr.substring(0, 2).toInt();
    int minute = timeStr.substring(2, 4).toInt();
    char buf[10];
    snprintf(buf, sizeof(buf), "%02d:%02d", hour, minute);
    return String(buf);
  }
  return "";
}

void loadCalendarEvents() {
  g_eventCount = 0;

  // Update calendar base date from system time (NTP) if available
  time_t now = time(nullptr);
  struct tm tmNow;
  localtime_r(&now, &tmNow);
  if (tmNow.tm_year + 1900 >= 2024) {
    g_calendarYear = tmNow.tm_year + 1900;
    g_calendarMonth = tmNow.tm_mon + 1;
    g_calendarDay = tmNow.tm_mday;
  }
  g_weekOffset = 0;

  // Try fetching from Google Calendar if configured
  bool wifiReady = g_wifiConnected || (WiFi.status() == WL_CONNECTED);
  if (wifiReady && g_gcalUrl[0] != '\0') {
    Serial.println("[Calendar] Fetching Google Calendar...");
    Serial.printf("[Calendar] URL: %s\n", g_gcalUrl);
    Serial.printf("[Calendar] WiFi status: %d, IP: %s\n", WiFi.status(), WiFi.localIP().toString().c_str());
    HTTPClient http;
    WiFiClientSecure secClient;
    secClient.setInsecure();  // skip cert verification for IoT device

    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    http.setTimeout(30000);  // 30s timeout for large ICS files
    http.begin(secClient, g_gcalUrl);
    int httpCode = http.GET();
    Serial.printf("[Calendar] HTTP response code: %d\n", httpCode);

    if (httpCode == HTTP_CODE_OK) {
      WiFiClient* stream = http.getStreamPtr();
      String currentSummary = "";
      String currentDate = "";
      String currentTime = "";
      String currentRRule = "";

      // Use connected() || available() to avoid exiting on empty TCP buffer
      while (http.connected() || stream->available()) {
        if (!stream->available()) {
          delay(1);
          continue;
        }
        String line = stream->readStringUntil('\n');
        line.trim();
        if (line.length() == 0) continue;

        // Only process the ICS properties we care about
        if (line.startsWith("SUMMARY:")) {
          currentSummary = line.substring(8);
        } else if (line.startsWith("RRULE:")) {
          currentRRule = line.substring(6);
        } else if (line.startsWith("DTSTART")) {
          int colonPos = line.indexOf(':');
          if (colonPos > 0) {
            String datetime = line.substring(colonPos + 1);
            if (datetime.length() >= 8) {
              currentDate = datetime.substring(0, 8);
              if (datetime.length() >= 15 && datetime.charAt(8) == 'T') {
                currentTime = parseTime(datetime.substring(9, 15));
              }
            }
          }
        } else if (line.startsWith("END:VEVENT")) {
          if (currentSummary.length() > 0 && currentDate.length() >= 8) {
            int year, month, day;
            parseDate(currentDate, year, month, day);
            if (g_eventCount < 800) {
              g_events[g_eventCount] = {currentSummary, year, month, day, currentTime, currentRRule};
              g_eventCount++;
            }
          }
          currentSummary = "";
          currentDate = "";
          currentTime = "";
          currentRRule = "";
        }
      }
      http.end();
      Serial.printf("[Calendar] Loaded %d events from Google Calendar\n", g_eventCount);
      return;
    } else {
      Serial.printf("[Calendar] Google Calendar fetch failed: %d\n", httpCode);
    }
    http.end();
  } else {
    Serial.printf("[Calendar] Skip fetch: wifiReady=%d, url='%s'\n", wifiReady, g_gcalUrl);
  }

  // Fall back to local ICS file on SD card
  if (!g_sdMounted || g_usbMscActive) return;

  File file = SD_MMC.open("/calendar/calendar.ics");
  if (!file) return;

  String currentSummary = "";
  String currentDate = "";
  String currentTime = "";
  String currentRRule = "";

  while (file.available() && g_eventCount < 800) {
    String line = file.readStringUntil('\n');
    line.trim();

    if (line.startsWith("SUMMARY:")) {
      currentSummary = line.substring(8);
    } else if (line.startsWith("RRULE:")) {
      currentRRule = line.substring(6);
    } else if (line.startsWith("DTSTART")) {
      int colonPos = line.indexOf(':');
      if (colonPos > 0) {
        String datetime = line.substring(colonPos + 1);
        if (datetime.length() >= 8) {
          currentDate = datetime.substring(0, 8);
          if (datetime.length() >= 15 && datetime.charAt(8) == 'T') {
            currentTime = parseTime(datetime.substring(9, 15));
          }
        }
      }
    } else if (line.startsWith("END:VEVENT")) {
      if (currentSummary.length() > 0 && currentDate.length() >= 8) {
        int year, month, day;
        parseDate(currentDate, year, month, day);
        g_events[g_eventCount] = {currentSummary, year, month, day, currentTime, currentRRule};
        g_eventCount++;
      }
      currentSummary = "";
      currentDate = "";
      currentTime = "";
      currentRRule = "";
    }
  }
  file.close();
}

// Calendar helper functions
static int getDaysInMonth(int year, int month) {
  if (month == 2) {
    bool isLeap = (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
    return isLeap ? 29 : 28;
  }
  if (month == 4 || month == 6 || month == 9 || month == 11) {
    return 30;
  }
  return 31;
}

static int getFirstDayOfMonth(int year, int month) {
  if (month < 3) {
    month += 12;
    year -= 1;
  }
  int q = 1;
  int m = month;
  int k = year % 100;
  int j = year / 100;
  int h = (q + ((13 * (m + 1)) / 5) + k + (k / 4) + (j / 4) - (2 * j)) % 7;
  return (h + 6) % 7;
}

static int getDayOfWeek(int year, int month, int day) {
  if (month < 3) {
    month += 12;
    year -= 1;
  }
  int q = day;
  int m = month;
  int k = year % 100;
  int j = year / 100;
  int h = (q + ((13 * (m + 1)) / 5) + k + (k / 4) + (j / 4) - (2 * j)) % 7;
  return (h + 6) % 7;
}

static void advanceDate(int& year, int& month, int& day, int days) {
  day += days;
  while (day > getDaysInMonth(year, month)) {
    day -= getDaysInMonth(year, month);
    month++;
    if (month > 12) {
      month = 1;
      year++;
    }
  }
  while (day < 1) {
    month--;
    if (month < 1) {
      month = 12;
      year--;
    }
    day += getDaysInMonth(year, month);
  }
}

// Check if an event occurs on a specific date (considering recurrence)
static bool eventOccursOnDate(const CalendarEvent& event, int year, int month, int day) {
  if (event.year == year && event.month == month && event.day == day) {
    return true;
  }

  if (event.rrule.length() == 0) return false;

  // Must be on or after the event start date
  if (year < event.year ||
      (year == event.year && month < event.month) ||
      (year == event.year && month == event.month && day < event.day)) {
    return false;
  }

  // Check UNTIL expiry
  int untilPos = event.rrule.indexOf("UNTIL=");
  if (untilPos >= 0) {
    String untilStr = event.rrule.substring(untilPos + 6);
    int semicolon = untilStr.indexOf(';');
    if (semicolon > 0) untilStr = untilStr.substring(0, semicolon);
    if (untilStr.length() >= 8) {
      int uY = untilStr.substring(0, 4).toInt();
      int uM = untilStr.substring(4, 6).toInt();
      int uD = untilStr.substring(6, 8).toInt();
      if (year > uY || (year == uY && month > uM) ||
          (year == uY && month == uM && day > uD)) {
        return false;
      }
    }
  }

  // Check COUNT (if COUNT=1, it only happens once — already matched above)
  int countPos = event.rrule.indexOf("COUNT=");
  if (countPos >= 0) {
    String countStr = event.rrule.substring(countPos + 6);
    int semicolon = countStr.indexOf(';');
    if (semicolon > 0) countStr = countStr.substring(0, semicolon);
    if (countStr.toInt() <= 1) return false;
  }

  if (event.rrule.indexOf("FREQ=YEARLY") >= 0) {
    return (event.month == month && event.day == day);
  }

  if (event.rrule.indexOf("FREQ=MONTHLY") >= 0) {
    // BYMONTHDAY=N — same day of month
    int bmdPos = event.rrule.indexOf("BYMONTHDAY=");
    if (bmdPos >= 0) {
      String bmdStr = event.rrule.substring(bmdPos + 11);
      int semicolon = bmdStr.indexOf(';');
      if (semicolon > 0) bmdStr = bmdStr.substring(0, semicolon);
      return (bmdStr.toInt() == day);
    }
    // No BYMONTHDAY — repeat on same day number as start
    return (event.day == day);
  }

  if (event.rrule.indexOf("FREQ=WEEKLY") >= 0) {
    // Check if same day of week as original event
    int eventDow = getDayOfWeek(event.year, event.month, event.day);
    int targetDow = getDayOfWeek(year, month, day);
    return (eventDow == targetDow);
  }

  return false;
}

void drawCalendar() {
  M5.Display.clear(TFT_BLACK);
  M5.Display.setTextColor(TFT_WHITE);

  int year = g_calendarYear;
  int month = g_calendarMonth;
  int day = g_calendarDay;

  advanceDate(year, month, day, g_weekOffset * 7);

  int startDow = getDayOfWeek(year, month, day);
  int startYear = year, startMonth = month, startDay = day;

  advanceDate(startYear, startMonth, startDay, -startDow);

  int endYear = startYear, endMonth = startMonth, endDay = startDay;
  advanceDate(endYear, endMonth, endDay, 6);

  M5.Display.setTextSize(2);
  M5.Display.setTextDatum(TC_DATUM);
  const char* monthNames[] = {"", "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                               "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  char header[64];
  if (startMonth == endMonth) {
    snprintf(header, sizeof(header), "%s %d-%d, %d", monthNames[startMonth], startDay, endDay, startYear);
  } else {
    snprintf(header, sizeof(header), "%s %d - %s %d, %d",
             monthNames[startMonth], startDay, monthNames[endMonth], endDay, endYear);
  }
  drawText(header, M5.Display.width() / 2, 10, TFT_WHITE, 28, Align::TopCenter);

  const char* dayNames[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

  int w = M5.Display.width();
  int headerHeight = 50;
  int footerHeight = 25;
  int availableHeight = M5.Display.height() - headerHeight - footerHeight;
  int cellH = availableHeight / 7;
  int gridStartY = headerHeight;

  for (int dow = 0; dow < 7; dow++) {
    int dayYear = startYear;
    int dayMonth = startMonth;
    int dayDay = startDay;
    advanceDate(dayYear, dayMonth, dayDay, dow);

    int y = gridStartY + (dow * cellH);

    bool isToday = (dayYear == g_calendarYear && dayMonth == g_calendarMonth && dayDay == g_calendarDay);
    if (isToday) {
      M5.Display.fillRect(2, y + 2, w - 4, cellH - 4, TFT_DARKGREY);
    }

    M5.Display.setTextDatum(TL_DATUM);
    M5.Display.setTextSize(2);
    char dayLabel[32];
    snprintf(dayLabel, sizeof(dayLabel), "%s %d/%d", dayNames[dow], dayMonth, dayDay);
    drawText(dayLabel, 10, y + 5, TFT_WHITE, 28);

    int eventX = 200;
    int eventY = y + 10;
    int lineHeight = 30;
    M5.Display.setTextSize(1);

    for (int i = 0; i < g_eventCount; i++) {
      if (eventOccursOnDate(g_events[i], dayYear, dayMonth, dayDay)) {
        if (eventX > w - 300 && eventY < y + cellH - lineHeight - 5) {
          eventX = 200;
          eventY += lineHeight;
        }

        if (eventY > y + cellH - lineHeight - 5) {
          break;
        }

        if (g_events[i].time.length() > 0) {
          drawText(g_events[i].time.c_str(), eventX, eventY, TFT_CYAN, 24);
          eventX += 80;
        }

        String eventText = g_events[i].summary;
        if (eventText.length() > 20) {
          eventText = eventText.substring(0, 20) + "...";
        }
        drawText(eventText.c_str(), eventX, eventY, TFT_YELLOW, 24);

        eventX += 250;
      }
    }

    M5.Display.drawRect(0, y, w, cellH, TFT_DARKGREY);
  }

  drawText("< Prev Week | Next Week >",
           M5.Display.width() / 2, M5.Display.height() - 5, TFT_WHITE, 16, Align::BottomCenter);

  drawStatusBar(TFT_BLACK);
  drawBackButton(TFT_BLACK);
}

void drawCalendarDetail() {
  M5.Display.clear(TFT_BLACK);

  int w = M5.Display.width();
  int h = M5.Display.height();

  // Calculate which day we're showing
  int year = g_calendarYear;
  int month = g_calendarMonth;
  int day = g_calendarDay;
  advanceDate(year, month, day, g_weekOffset * 7);
  int startDow = getDayOfWeek(year, month, day);
  int startYear = year, startMonth = month, startDay = day;
  advanceDate(startYear, startMonth, startDay, -startDow);
  // Advance to the selected day of week
  int dayYear = startYear, dayMonth = startMonth, dayDay = startDay;
  advanceDate(dayYear, dayMonth, dayDay, g_calDetailDay);

  const char* dayNames[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
  const char* monthNames[] = {"", "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                               "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

  // Header
  char header[64];
  snprintf(header, sizeof(header), "%s, %s %d, %d", dayNames[g_calDetailDay], monthNames[dayMonth], dayDay, dayYear);
  drawText(header, w / 2, 10, TFT_WHITE, 32, Align::TopCenter);

  // Collect matching events for this day
  int matchIndices[100];
  int matchCount = 0;
  for (int i = 0; i < g_eventCount && matchCount < 100; i++) {
    if (eventOccursOnDate(g_events[i], dayYear, dayMonth, dayDay)) {
      matchIndices[matchCount++] = i;
    }
  }

  if (matchCount == 0) {
    drawText("No events", w / 2, h / 2, TFT_DARKGREY, 32, Align::TopCenter);
  } else {
    int topY = 55;
    int lineH = 40;
    int maxVisible = (h - topY - 30) / lineH;
    // Clamp scroll
    if (g_calDetailScroll > matchCount - maxVisible) g_calDetailScroll = matchCount - maxVisible;
    if (g_calDetailScroll < 0) g_calDetailScroll = 0;

    for (int i = g_calDetailScroll; i < matchCount && (i - g_calDetailScroll) < maxVisible; i++) {
      int y = topY + (i - g_calDetailScroll) * lineH;
      int idx = matchIndices[i];

      // Alternating background
      if ((i - g_calDetailScroll) % 2 == 0) {
        M5.Display.fillRect(5, y - 2, w - 10, lineH - 2, 0x1082); // dark blue-grey
      }

      int textX = 15;

      // Show time if available
      if (g_events[idx].time.length() > 0) {
        drawText(g_events[idx].time.c_str(), textX, y + 5, TFT_CYAN, 28);
        textX += 100;
      }

      // Show full summary — wrap if too long
      String summary = g_events[idx].summary;
      int maxChars = (w - textX - 20) / 14;  // rough char width at size 28
      if ((int)summary.length() <= maxChars) {
        drawText(summary.c_str(), textX, y + 5, TFT_YELLOW, 28);
      } else {
        // First line
        drawText(summary.substring(0, maxChars).c_str(), textX, y + 2, TFT_YELLOW, 24);
        // Second line (smaller)
        String rest = summary.substring(maxChars);
        if ((int)rest.length() > maxChars + 10) rest = rest.substring(0, maxChars + 10) + "...";
        drawText(rest.c_str(), textX, y + 22, TFT_YELLOW, 20);
      }
    }

    // Scroll indicator
    if (matchCount > maxVisible) {
      char scrollInfo[32];
      snprintf(scrollInfo, sizeof(scrollInfo), "%d-%d of %d events",
               g_calDetailScroll + 1, min(g_calDetailScroll + maxVisible, matchCount), matchCount);
      drawText(scrollInfo, w / 2, h - 5, TFT_WHITE, 16, Align::BottomCenter);
    }
  }

  drawStatusBar(TFT_BLACK);
  drawBackButton(TFT_BLACK);
}
