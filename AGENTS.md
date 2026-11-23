# Repository Guidelines

## Project Structure & Module Organization

This is a single-sketch Arduino/C++ firmware project for the M5Stack Cardputer-Adv.

- `mp3_player_winamp.ino`: firmware entry point, UI, SD-card discovery, audio pipeline, and FreeRTOS tasks.
- `font.h`: seven-segment display font data used by the interface.
- `README.md`, `QUICKSTART.md`, `TESTING.md`, `LIBRARY_VERSIONS.md`, and `CHANGES.md`: setup, compatibility, validation, and release notes.
- `screenshots/`: device screenshots and image guidance.

There is currently no test suite, Makefile, or `platformio.ini` in the repository.

## Build, Test, and Development Commands

Install the M5Cardputer library, the M5Stack/ESP32 board package, and **ESP8266Audio 1.9.7**. Do not upgrade ESP8266Audio to 2.x; it requires an incompatible ESP-IDF I2S API.

1. Open `mp3_player_winamp.ino` in Arduino IDE.
2. Select the M5Stack Cardputer-Adv board and the correct serial port.
3. Use **Verify** to compile and **Upload** to flash the device.
4. Open Serial Monitor at `115200` baud to inspect SD-card and file-scan output.

For the full hardware test, follow `TESTING.md`. Format the SD card as FAT32, place test MP3 files in its root, and verify boot, discovery, playback, next/previous controls, volume, brightness, and track completion.

## Coding Style & Naming Conventions

Use four-space indentation, same-line opening braces, and direct Arduino APIs. Follow existing naming: lower camel case for functions and variables (`resetClock`, `audioFiles`), PascalCase for classes and tasks (`AudioOutputM5CardputerSpeaker`, `Task_Audio`), and uppercase names for macros (`SD_CS`, `MAX_FILES`). Keep display work in `Task_TFT`, audio work in `Task_Audio`, and avoid blocking the UI loop. Preserve the triple-buffered mono audio output and audio-object cleanup. No formatter or linter configuration is checked in; match surrounding code and treat `font.h` as static data unless changing the font.

## Testing Guidelines

There are no automated tests or coverage targets. Every firmware change should compile for the Cardputer target and receive a physical-device smoke test. Test at least one MP3 with clean playback, then exercise `A`, `N`, `P`, `V`, `L`, `B`, `ENTER`, `;`, and `.`. Record failures and hardware details using the template in `TESTING.md`.

## Commit & Pull Request Guidelines

Use short Conventional Commit subjects, as in `fix: correct audio buffer handling` or `docs: update setup steps`. Pull requests should explain the change, note linked issues, list the board/library versions used, and state which hardware checks passed. Include a screenshot for visible UI changes and update relevant documentation and `CHANGES.md`. Preserve the existing credits and license notices.
