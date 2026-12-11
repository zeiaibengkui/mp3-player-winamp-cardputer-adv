# 🎵 M5Mp3 Winamp Player for Cardputer-Adv

Winamp-style MP3 player for M5Stack Cardputer-Adv with ES8311 audio codec support.

## 🙏 Credits

This project is adapted from the original **M5Mp3** by [VolosR](https://github.com/VolosR/M5Mp3).

**Original Project:** https://github.com/VolosR/M5Mp3  
**Original Author:** VolosR  
**License:** Same as original M5Mp3 project

Many thanks to VolosR for creating the original Winamp-style interface and audio playback implementation! This adaptation adds support for M5Stack Cardputer-Adv with ES8311 audio codec.

## 📸 Screenshots

### Main Interface
![Main Interface](screenshots/2025-11-13%2016.40.08.jpg)

Winamp-style MP3 player running on M5Stack Cardputer-Adv

## ✨ Features

- ✅ **Winamp-style interface** - Classic retro look
- ✅ **MP3 playback** from SD card
- ✅ **ES8311 audio codec** support via M5Cardputer.Speaker
- ✅ **Yazi-style browser** - Parent, current-folder, and preview columns
- ✅ **Pinyin search** - Open with `/` or `\`; match full pinyin or initials
- ✅ **Chinese filenames** - UTF-8 folder and track names using M5GFX CJK font
- ✅ **Manual playlist** - Start empty, add selected tracks, or add a folder
- ✅ **Volume control** - 5 levels (0-20)
- ✅ **Brightness control** - 5 levels
- ✅ **Battery indicator**
- ✅ **Visual equalizer** - Animated bars
- ✅ **FreeRTOS tasks** - Separate TFT and Audio tasks

## ⚠️ Important: Library Version Compatibility

**ESP8266Audio 2.0+ is NOT compatible** with the standard M5Stack Arduino board package (ESP-IDF 4.4).
You will get `fatal error: driver/i2s_std.h: No such file or directory` if you install the latest version.

**You MUST use ESP8266Audio version 1.9.7.**

See [LIBRARY_VERSIONS.md](LIBRARY_VERSIONS.md) for detailed installation instructions.

## 📦 Required Libraries

Install via Arduino Library Manager:

| Library | Version | Notes |
|---------|---------|-------|
| **ESP8266Audio** | **1.9.7** (NOT 2.x!) | [Install guide](LIBRARY_VERSIONS.md) |
| **M5Cardputer** | 1.1.1+ | Board support package |
| **M5Unified** | 0.2.10+ | Auto-installed with M5Cardputer |
| **M5GFX** | 0.2.17+ | Auto-installed with M5Cardputer |

~~**ESP32Time**~~ - Not required (replaced with simple millis() based timer)

## 🎮 Controls

| Key | Function |
|-----|----------|
| `A` | Play/Pause ▶️⏸️ |
| `N` | Next track ⏭️ |
| `P` | Previous track ⏮️ |
| `F` | Open file browser 📁 |
| `/` or `\` | Open browser search 🔎 |
| `V` | Volume up 🔊 (cycles 5→10→15→20→5) |
| `L` | Brightness control 💡 |
| `B` | Random track 🎲 |
| `ENTER` | Restart current track 🔄 |
| `;` | Scroll up in list |
| `.` | Scroll down in list |

The browser uses Yazi-style columns: parent directory, current directory, and
preview. The playlist starts empty. Use `j`/`k` (or `.`/`;`) to move, `l` to
open a folder, `ENTER` to add the selection, `SPACE` to play it immediately,
and `a` to add every MP3 in the current folder. Press `/` or `\` to search by
filename or pinyin; `gequ` and `gq` both match `歌曲.mp3`.

## 💾 SD Card Setup

1. Format SD card as **FAT32**
2. Copy MP3 files to the root directory or subfolders:
```
/
├── 歌曲一.mp3
└── Albums/
    ├── song2.mp3
    └── song3.mp3
```

3. Insert SD card into Cardputer-Adv
4. Power on, press `F`, then build a playlist with `ENTER` or `a`.

## 🔧 Hardware Configuration

### SD Card Pins (SPI)
- SCK: GPIO 40
- MISO: GPIO 39
- MOSI: GPIO 14
- CS: GPIO 12

### Audio
- Uses built-in **ES8311** codec
- Output: Built-in speaker or 3.5mm jack (auto-switch)

## 📝 Technical Details

### Architecture

- **FreeRTOS Tasks:**
  - `Task_TFT` (Core 0) - Display and keyboard handling
  - `Task_Audio` (Core 1) - MP3 decoding and playback

- **Audio Pipeline:**
  ```
  SD Card → AudioFileSourceSD → AudioFileSourceID3 → 
  AudioGeneratorMP3 → AudioOutputM5CardputerSpeaker → 
  M5Cardputer.Speaker (ES8311)
  ```

- **Custom AudioOutput:**
  - Triple buffering for smooth playback
  - Uses `M5Cardputer.Speaker.playRaw()` for PCM output
  - Automatic buffer management

### Key Adaptations from Original M5Mp3

1. **Replaced ESP32-audioI2S** → **ESP8266Audio**
   - Better compatibility with M5Cardputer API
   - Cleaner integration

2. **Custom AudioOutput class:**
   - `AudioOutputM5CardputerSpeaker` wraps `M5Cardputer.Speaker`
   - Handles triple buffering
   - Manages playback state

3. **Removed I2S pins:**
   - No need for I2S_DOUT, I2S_BCLK, I2S_LRCK
   - Uses ES8311 via M5Cardputer.Speaker API

4. **Battery reading:**
   - Uses `M5Cardputer.Power.getBatteryVoltage()` instead of `analogRead(10)`

## 🐛 Troubleshooting

### No sound?
- Check SD card is inserted correctly
- Open the file browser with `F` and select an MP3
- Check volume level (press `V` to increase)

### SD card not detected?
- Format as FAT32
- Check card is inserted fully
- Try different SD card

### Playback stuttering?
- Use lower bitrate MP3 files (128-192 kbps recommended)
- Check SD card speed class (Class 10 recommended)

### Files not showing?
- Only `.mp3` files are scanned
- Navigate subfolders with `F`, `ENTER`, and `BACKSPACE`
- Maximum 100 MP3 files supported

## 📚 Based On

- Original: https://github.com/VolosR/M5Mp3
- Adapted for: M5Stack Cardputer-Adv (ES8311)

## 📄 License

Same as original M5Mp3 project.

## 📋 Changelog

### Unreleased
- **Added:** Yazi-style three-column SD-card file manager
- **Added:** Pinyin search by full spelling or initials via `/` and `\`
- **Added:** Chinese UTF-8 filename and folder rendering
- **Added:** Manual playlist mode with `ENTER`, `SPACE`, and folder add via `a`
- **Changed:** Startup no longer scans the SD card or autoplays a track
- **Changed:** Rotated the display 90° clockwise from the previous orientation
- **Fixed:** Corrected list wraparound for `;` and `.` controls

### v1.1.0 (2026-03-01)
- **Fixed:** Compilation error with ESP8266Audio 2.x (`driver/i2s_std.h` missing)
  - Root cause: ESP8266Audio 2.0+ requires ESP-IDF 5.x I2S API, incompatible with M5Stack board package
  - Solution: Pin ESP8266Audio to version 1.9.7
- **Fixed:** `setFreeFont()` deprecation warning in newer M5GFX versions (replaced with `setFont()`)
- **Added:** `LIBRARY_VERSIONS.md` with detailed version compatibility guide
- **Updated:** README with library version requirements

### v1.0.0 (Initial Release)
- Adapted from original M5Mp3 by VolosR
- ESP8266Audio instead of ESP32-audioI2S
- Custom AudioOutput for M5Cardputer.Speaker (ES8311)
- FreeRTOS dual-core architecture

## 🎯 Future Improvements

- [ ] WAV file support
- [ ] ID3 tag display (artist, title)
- [ ] Playlist support
- [ ] External display support (ILI9488)
- [ ] Shuffle mode
- [ ] Repeat mode

