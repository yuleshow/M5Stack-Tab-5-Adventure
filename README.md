# M5Stack Tab 5 Adventure

M5Stack Tab 5 Adventure is a personal firmware project for the M5Stack Tab 5. It turns the device into a compact lifestyle dashboard with a polished launcher UI, local media and asset support, and a collection of small interactive apps for everyday use.

## What it does

The firmware is organized as a multi-app experience rather than a single static screen. It includes:

- A home dashboard with icon-based navigation
- A calendar view for local or imported events
- A to-do/task interface
- A photo frame mode that uses images stored on the SD card
- A Mahjong app with custom face assets and language support
- A toy/utility section for fun experiments and small tools
- A companion macOS stats utility for system information

## Hardware and platform

- Target device: M5Stack Tab 5
- Platform: ESP32-P4 based firmware
- Framework: Arduino via PlatformIO
- Storage: SD card content for fonts, icons, images, and app data

## Project structure

- src/ - main firmware code, app modules, and UI logic
- assets/ - application assets such as icons, fonts, images, and SD card content
- companion/ - Python helper scripts and related tools
- platformio.ini - PlatformIO build and upload configuration
- partitions.csv - custom partition layout for the firmware build

## Development setup

### Requirements

- PlatformIO Core
- Visual Studio Code with the PlatformIO extension (recommended)
- A compatible USB connection to the M5Stack Tab 5 device

### Build and upload

1. Install PlatformIO and open the project folder in VS Code.
2. Connect the device to your computer.
3. Build and upload the firmware with the PlatformIO interface or run:

```bash
pio run -t upload
```

If you need serial output while debugging, you can also open the monitor with:

```bash
pio device monitor
```

## Asset preparation

The firmware expects a prepared SD card layout under:

- assets/SD_card/M5Stack-Tab-5-Adventure/

This directory contains the files used by the UI, photo frame, and other apps. If you are preparing your own device, make sure the SD card content matches the expected structure.

## Companion tools

The companion directory contains Python utilities that support local workflows such as macOS system stats. These are separate from the firmware itself and can be used as helpers during development or testing.

## Notes

This project is still evolving. Some interfaces and assets are being refined over time, and the firmware is intended for personal experimentation and tinkering as much as for polished production use.

## License

This project is provided as-is for personal and experimental use.
