#include "app.h"

// To-Do state
TodoTask g_tasks[50];
int g_taskCount = 0;
int g_taskScrollOffset = 0;

void loadTodoTasks() {
  g_taskCount = 0;
  if (!g_sdMounted || g_usbMscActive) return;

  File file = SD_MMC.open("/tasks/tasks.json");
  if (!file) return;

  size_t fileSize = file.size();
  uint8_t* buffer = (uint8_t*)malloc(fileSize + 1);
  if (!buffer) {
    file.close();
    return;
  }

  file.read(buffer, fileSize);
  buffer[fileSize] = 0;
  String content = String((char*)buffer);
  free(buffer);
  file.close();

  int pos = 0;
  while (pos < (int)content.length() && g_taskCount < 50) {
    int titlePos = content.indexOf("\"title\"", pos);
    if (titlePos < 0) break;

    int valueStart = content.indexOf(":", titlePos);
    if (valueStart < 0) break;
    valueStart = content.indexOf("\"", valueStart);
    if (valueStart < 0) break;
    valueStart++;

    int valueEnd = valueStart;
    while (valueEnd < (int)content.length()) {
      if (content.charAt(valueEnd) == '"' && content.charAt(valueEnd - 1) != '\\') {
        break;
      }
      valueEnd++;
    }

    String title = content.substring(valueStart, valueEnd);

    bool completed = false;
    int statusPos = content.indexOf("\"status\"", valueEnd);
    int nextTaskPos = content.indexOf("\"title\"", valueEnd + 1);
    if (statusPos > 0 && (nextTaskPos < 0 || statusPos < nextTaskPos)) {
      int statusStart = content.indexOf("\"", statusPos + 8);
      if (statusStart > 0) {
        statusStart++;
        int statusEnd = content.indexOf("\"", statusStart);
        if (statusEnd > 0) {
          String status = content.substring(statusStart, statusEnd);
          completed = (status == "completed");
        }
      }
    }

    if (title.length() > 0) {
      g_tasks[g_taskCount] = {title, completed};
      g_taskCount++;
    }

    pos = valueEnd + 1;
  }
}

void drawTodoList() {
  M5.Display.clear(TFT_BLACK);

  drawText("To-Do List", M5.Display.width() / 2, 10, TFT_WHITE, 28, Align::TopCenter);

  int y = 50;
  int taskHeight = 80;
  int visibleTasks = (M5.Display.height() - 80) / taskHeight;

  if (g_taskCount == 0) {
    drawText("No tasks found", M5.Display.width() / 2, M5.Display.height() / 2, TFT_WHITE, 28, Align::MiddleCenter);
  } else {
    for (int i = g_taskScrollOffset; i < g_taskCount && i < g_taskScrollOffset + visibleTasks; i++) {
      int taskY = y + (i - g_taskScrollOffset) * taskHeight;

      int cbSize = 40;
      int cbX = 20;
      int cbY = taskY + 10;
      M5.Display.drawRect(cbX, cbY, cbSize, cbSize, TFT_WHITE);
      if (g_tasks[i].completed) {
        M5.Display.fillRect(cbX + 3, cbY + 3, cbSize - 6, cbSize - 6, TFT_GREEN);
      }

      String title = g_tasks[i].title;
      if (title.length() > 28) {
        title = title.substring(0, 28) + "...";
      }
      uint32_t textColor = g_tasks[i].completed ? TFT_DARKGREY : TFT_WHITE;
      drawText(title.c_str(), cbX + cbSize + 10, taskY + 15, textColor, 36);

      M5.Display.drawLine(10, taskY + taskHeight - 2, M5.Display.width() - 10,
                         taskY + taskHeight - 2, TFT_DARKGREY);
    }
  }

  if (g_taskCount > visibleTasks) {
    char scrollInfo[32];
    snprintf(scrollInfo, sizeof(scrollInfo), "Task %d-%d of %d",
             g_taskScrollOffset + 1,
             min(g_taskScrollOffset + visibleTasks, g_taskCount),
             g_taskCount);
    drawText(scrollInfo, M5.Display.width() / 2, M5.Display.height() - 20, TFT_WHITE, 16, Align::BottomCenter);
  }
  drawText("Left: Scroll Up | Right: Scroll Down",
           M5.Display.width() / 2, M5.Display.height() - 5, TFT_WHITE, 16, Align::BottomCenter);

  drawStatusBar(TFT_BLACK);
  drawBackButton(TFT_BLACK);
}
