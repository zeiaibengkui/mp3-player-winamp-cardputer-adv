# 🚀 Quick Start Guide

## 📋 Prerequisites

1. **Arduino IDE** or **PlatformIO**
2. **M5Stack Cardputer-Adv**
3. **microSD card** (FAT32 format)
4. **MP3 files** for testing

## 📦 Installation Steps

### Step 1: Install Libraries

Install via Arduino IDE Library Manager:

1. **ESP8266Audio**
   - Sketch → Include Library → Manage Libraries
   - Search: "ESP8266Audio"
   - Install by earlephilhower

2. ~~**ESP32Time**~~ - Not required (uses built-in timer)

3. **M5Cardputer** (should already be installed)

### Step 2: Prepare SD Card

1. Format SD card as **FAT32**
2. Copy MP3 files to the root directory or subfolders:
   ```
   /song1.mp3
   /song2.mp3
   /song3.mp3
   ```
3. Insert SD card into Cardputer-Adv

Chinese MP3 and folder names are supported as UTF-8.

### Step 3: Upload Code

1. Open `mp3_player_winamp.ino` in Arduino IDE
2. Select board: **M5Stack Cardputer-Adv**
3. Select port (COM port of your device)
4. Click **Upload** ⬆️

### Step 4: Build a Playlist

After upload, the playlist starts empty and no track auto-plays. Press **F** to
browse, **ENTER** to add the selected item, **SPACE** to play it immediately,
or **a** to add all MP3s in the current folder.

## 🎮 Basic Controls

- **A** - Play/Pause
- **N** - Next track
- **P** - Previous track  
- **F** - Open the file browser
- **/** or **\** - Open pinyin file search
- **V** - Volume up (cycles: 5→10→15→20→5)
- **L** - Brightness control
- **B** - Random track

The browser has parent, current-directory, and preview columns. Use **j/k** or
**.**/**;** to move, **l** to open a folder, and **h/BACKSPACE** to go up.
**ENTER** adds the selection, **SPACE** plays it, and **a** adds all MP3s in
the current folder. Search accepts filename text, full pinyin (`gequ`), or
initials (`gq`). Press **/** to cancel search and **F** to close the browser.

## ⚠️ Troubleshooting

### No sound?
- Check SD card is inserted correctly
- Increase volume (press **V** key)
- Check file format (MP3 only)

### SD card not detected?
- Format as FAT32
- Check card insertion
- Try different SD card

### Files not showing?
- Only `.mp3` files are shown
- Use **F** to browse folders
- Maximum 100 files
- Check file names (no spaces recommended)

## 📝 Notes

- Winamp interface fully preserved
- Uses ES8311 codec via M5Cardputer.Speaker
- FreeRTOS tasks for smooth operation
- Triple buffering for smooth playback

## 🎯 Next Steps

After successful launch you can:
- Add more MP3 files
- Adjust screen brightness (press **L** key)
- Experiment with controls

---

**Good luck! 🎵**
