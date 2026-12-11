/*
 * M5Mp3 Winamp-style MP3 Player for M5Stack Cardputer-Adv
 * 
 * ============================================================================
 * CREDITS
 * ============================================================================
 * 
 * This project is adapted from the original M5Mp3 by VolosR:
 * - Original Project: https://github.com/VolosR/M5Mp3
 * - Original Author: VolosR
 * - License: Same as original M5Mp3 project
 * 
 * Many thanks to VolosR for creating the original Winamp-style interface
 * and audio playback implementation!
 * 
 * ============================================================================
 * CHANGES FROM ORIGINAL
 * ============================================================================
 * 
 * - Replaced ESP32-audioI2S with ESP8266Audio
 * - Uses M5Cardputer.Speaker (ES8311) instead of I2S
 * - Custom AudioOutput class for M5Cardputer
 * - Removed ESP32Time dependency (uses millis() instead)
 * - Added ES8311 audio codec support
 * 
 * ============================================================================
 * LIBRARIES REQUIRED
 * ============================================================================
 * 
 * - ESP8266Audio (https://github.com/earlephilhower/ESP8266Audio)
 * - M5Cardputer (included with M5Stack board support)
 */

#include <SPI.h>
#include <FS.h>
#include <SD.h>
#include <M5Cardputer.h>

// ESP8266Audio libraries
#include <AudioOutput.h>
#include <AudioFileSourceSD.h>
#include <AudioFileSourceID3.h>
#include <AudioGeneratorMP3.h>

#include "font.h"
#include "pinyin_data.h"

M5Canvas sprite(&M5Cardputer.Display);
M5Canvas spr(&M5Cardputer.Display);

// microSD card pins
#define SD_SCK 40
#define SD_MISO 39
#define SD_MOSI 14
#define SD_CS 12

// Custom AudioOutput for M5Cardputer.Speaker
class AudioOutputM5CardputerSpeaker : public AudioOutput {
public:
    AudioOutputM5CardputerSpeaker(m5::Speaker_Class* m5sound) {
        _m5sound = m5sound;
    }
    
    virtual ~AudioOutputM5CardputerSpeaker(void) {};
    
    virtual bool begin(void) override { 
        return true; 
    }
    
    virtual bool ConsumeSample(int16_t sample[2]) override {
        if (_tri_buffer_index < tri_buf_size) {
            // Convert stereo to mono (average L+R) to prevent overflow
            int32_t sum = (int32_t)sample[0] + (int32_t)sample[1];
            int16_t mono = (int16_t)(sum / 2);
            _tri_buffer[_tri_index][_tri_buffer_index] = mono;
            _tri_buffer_index++;
            return true;
        }
        flush();
        return false;
    }
    
    virtual void flush(void) override {
        if (_tri_buffer_index > 0) {
            // Wait for previous playback to finish (non-blocking check)
            uint32_t waitCount = 0;
            while (_m5sound->isPlaying() && waitCount < 1000) {
                vTaskDelay(1 / portTICK_PERIOD_MS);
                waitCount++;
            }
            // playRaw(buffer, size, sampleRate, stereo=false for mono)
            if (_tri_buffer_index > 0) {
                _m5sound->playRaw(_tri_buffer[_tri_index], _tri_buffer_index, hertz, false);
            }
            _tri_index = _tri_index < 2 ? _tri_index + 1 : 0;
            _tri_buffer_index = 0;
        }
    }
    
    virtual bool stop(void) override {
        flush();
        // M5Cardputer.Speaker doesn't have stop() method, just wait for playback to finish
        while (_m5sound->isPlaying()) {
            vTaskDelay(1 / portTICK_PERIOD_MS);
        }
        return true;
    }
    
    const int16_t* getBuffer(void) const { 
        return _tri_buffer[(_tri_index + 2) % 3]; 
    }

protected:
    m5::Speaker_Class* _m5sound;
    static constexpr size_t tri_buf_size = 1536;
    int16_t _tri_buffer[3][tri_buf_size];
    size_t _tri_buffer_index = 0;
    size_t _tri_index = 0;
};

// Global variables
unsigned short grays[18];
unsigned short gray;
unsigned short light;
int n = 0;
int m = 0;
int volume = 10;  // 0-21 (mapped to 0-255 for M5.Speaker)
int bri = 0;
int brightness[5] = {50, 100, 150, 200, 250};
bool isPlaying = false;
bool stoped = true;
bool nextS = 0;
bool volUp = 0;
int g[14] = {0}; 
int graphSpeed = 0;
int textPos = 60;
int sliderPos = 0;

// Task handle for audio task
TaskHandle_t handleAudioTask = NULL;

// Simple time tracking (replaces ESP32Time)
unsigned long trackStartTime = 0;
unsigned long trackElapsedSeconds = 0;

#define MAX_FILES 100
#define MAX_BROWSER_ENTRIES 100
#define BROWSER_ROWS 8

struct BrowserEntry {
    String name;
    String path;
    bool isDirectory;
    String searchText;
    String pinyin;
    String initials;
};

// Array to store file names
String audioFiles[MAX_FILES];
int fileCount = 0;

// SD-card file browser state
bool browserOpen = false;
bool browserSearchActive = false;
String browserDirectory = "/";
String browserSearchQuery;
BrowserEntry browserEntries[MAX_BROWSER_ENTRIES];
BrowserEntry browserResults[MAX_BROWSER_ENTRIES];
BrowserEntry parentEntries[MAX_BROWSER_ENTRIES];
int browserCount = 0;
int browserIndex = 0;
int browserResultCount = 0;
int parentCount = 0;
String browserStatus;
String browserPreviewLines[4];
int browserPreviewLineCount = 0;

// ESP8266Audio objects
AudioFileSourceSD* audioFile = nullptr;
AudioFileSourceID3* audioId3 = nullptr;
AudioGeneratorMP3* audioMp3 = nullptr;
AudioOutputM5CardputerSpeaker* audioOut = nullptr;

void Task_TFT(void *pvParameters);
void Task_Audio(void *pvParameters);

String baseName(const String& rawPath) {
    int slash = rawPath.lastIndexOf('/');
    return slash >= 0 ? rawPath.substring(slash + 1) : rawPath;
}

String joinPath(const String& directory, const String& name) {
    if (directory.length() == 0 || directory == "/") {
        return "/" + name;
    }
    return directory.endsWith("/") ? directory + name : directory + "/" + name;
}

String parentPath(const String& path) {
    if (path.length() <= 1) {
        return "/";
    }
    int slash = path.lastIndexOf('/');
    return slash <= 0 ? "/" : path.substring(0, slash);
}

int findAudioFile(const String& path) {
    for (int i = 0; i < fileCount; i++) {
        if (audioFiles[i] == path) {
            return i;
        }
    }
    return -1;
}

bool isMp3File(const String& name) {
    String lowerName = name;
    lowerName.toLowerCase();
    return lowerName.endsWith(".mp3");
}

int addAudioToPlaylist(const String& path) {
    int existing = findAudioFile(path);
    if (existing >= 0) {
        return existing;
    }
    if (fileCount >= MAX_FILES) {
        return -1;
    }
    audioFiles[fileCount] = path;
    return fileCount++;
}

bool addNewAudioToPlaylist(const String& path) {
    if (findAudioFile(path) >= 0) {
        return false;
    }
    return addAudioToPlaylist(path) >= 0;
}

int utf8SequenceLength(uint8_t leadByte) {
    if ((leadByte & 0x80) == 0) return 1;
    if ((leadByte & 0xE0) == 0xC0) return 2;
    if ((leadByte & 0xF0) == 0xE0) return 3;
    if ((leadByte & 0xF8) == 0xF0) return 4;
    return 1;
}

String truncateTextToWidth(const String& text, int maxWidth) {
    if (sprite.textWidth(text) <= maxWidth) {
        return text;
    }

    String visible;
    int index = 0;
    while (index < text.length()) {
        int charLength = utf8SequenceLength(static_cast<uint8_t>(text[index]));
        if (index + charLength > text.length()) {
            break;
        }

        bool validSequence = true;
        for (int i = 1; i < charLength; i++) {
            if ((static_cast<uint8_t>(text[index + i]) & 0xC0) != 0x80) {
                validSequence = false;
                break;
            }
        }
        if (!validSequence) {
            break;
        }

        String candidate = visible + text.substring(index, index + charLength);
        if (sprite.textWidth(candidate + "...") > maxWidth) {
            break;
        }
        visible = candidate;
        index += charLength;
    }
    return visible + "...";
}

uint32_t decodeUtf8Codepoint(const String& text, int index, int& charLength) {
    uint8_t leadByte = static_cast<uint8_t>(text[index]);
    charLength = utf8SequenceLength(leadByte);

    if (charLength == 1) {
        return leadByte;
    }
    if (index + charLength > text.length()) {
        charLength = 1;
        return leadByte;
    }

    uint32_t codepoint = leadByte & ((1 << (7 - charLength)) - 1);
    for (int offset = 1; offset < charLength; offset++) {
        uint8_t continuation = static_cast<uint8_t>(text[index + offset]);
        if ((continuation & 0xC0) != 0x80) {
            charLength = 1;
            return leadByte;
        }
        codepoint = (codepoint << 6) | (continuation & 0x3F);
    }
    return codepoint;
}

const char* pinyinForCodepoint(uint32_t codepoint) {
    int low = 0;
    int high = sizeof(PINYIN_RECORDS) / sizeof(PINYIN_RECORDS[0]) - 1;
    while (low <= high) {
        int middle = (low + high) / 2;
        if (PINYIN_RECORDS[middle].codepoint == codepoint) {
            return PINYIN_SYLLABLES[PINYIN_RECORDS[middle].syllableIndex];
        }
        if (PINYIN_RECORDS[middle].codepoint < codepoint) {
            low = middle + 1;
        } else {
            high = middle - 1;
        }
    }
    return nullptr;
}

void populateSearchKeys(BrowserEntry& entry) {
    entry.searchText = "";
    entry.pinyin = "";
    entry.initials = "";

    int index = 0;
    while (index < entry.name.length()) {
        int charLength = 0;
        uint32_t codepoint = decodeUtf8Codepoint(entry.name, index, charLength);
        if (codepoint < 0x80) {
            char value = static_cast<char>(tolower(static_cast<int>(codepoint)));
            if (isalnum(static_cast<int>(codepoint))) {
                entry.searchText += value;
            }
        } else {
            entry.searchText += entry.name.substring(index, index + charLength);
            const char* syllable = pinyinForCodepoint(codepoint);
            if (syllable && syllable[0]) {
                entry.pinyin += syllable;
                entry.initials += syllable[0];
            }
        }
        index += charLength;
    }
}

String normalizeSearchQuery(const String& query) {
    String normalized;
    int index = 0;
    while (index < query.length()) {
        int charLength = 0;
        uint32_t codepoint = decodeUtf8Codepoint(query, index, charLength);
        if (codepoint < 0x80) {
            if (isalnum(static_cast<int>(codepoint))) {
                normalized += static_cast<char>(tolower(static_cast<int>(codepoint)));
            }
        } else {
            normalized += query.substring(index, index + charLength);
        }
        index += charLength;
    }
    return normalized;
}

String formatFileSize(size_t size) {
    if (size >= 1024 * 1024) {
        return String(size / (1024.0 * 1024.0), 1) + " MB";
    }
    if (size >= 1024) {
        return String(size / 1024.0, 1) + " KB";
    }
    return String(size) + " B";
}

void resetClock() {
    trackStartTime = millis();
    trackElapsedSeconds = 0;
}

String getTimeString() {
    unsigned long elapsed = trackElapsedSeconds;
    if (trackStartTime > 0 && !stoped) {
        elapsed = (millis() - trackStartTime) / 1000;
    }
    int minutes = elapsed / 60;
    int seconds = elapsed % 60;
    char timeStr[6];
    snprintf(timeStr, sizeof(timeStr), "%02d:%02d", minutes, seconds);
    return String(timeStr);
}

void sortBrowserEntries(BrowserEntry* entries, int count) {
    for (int i = 0; i < count - 1; i++) {
        for (int j = i + 1; j < count; j++) {
            bool swap = false;
            if (entries[i].isDirectory != entries[j].isDirectory) {
                swap = entries[j].isDirectory;
            } else {
                swap = entries[i].searchText > entries[j].searchText;
            }

            if (swap) {
                BrowserEntry temp = entries[i];
                entries[i] = entries[j];
                entries[j] = temp;
            }
        }
    }
}

int loadDirectory(const String& directoryPath, BrowserEntry* entries) {
    int count = 0;
    File directory = SD.open(directoryPath.c_str());
    if (!directory) {
        return 0;
    }

    File file = directory.openNextFile();
    while (file && count < MAX_BROWSER_ENTRIES) {
        String name = baseName(String(file.name()));
        String lowerName = name;
        lowerName.toLowerCase();
        bool isDirectory = file.isDirectory();

        if (name.length() > 0 && name[0] != '.' &&
            (isDirectory || lowerName.endsWith(".mp3"))) {
            entries[count].name = name;
            entries[count].path = joinPath(directoryPath, name);
            entries[count].isDirectory = isDirectory;
            populateSearchKeys(entries[count]);
            count++;
        }
        file = directory.openNextFile();
    }
    directory.close();
    sortBrowserEntries(entries, count);
    return count;
}

BrowserEntry* currentBrowserEntry() {
    if (browserSearchActive) {
        return browserResultCount > 0 ? &browserResults[browserIndex] : nullptr;
    }
    return browserCount > 0 ? &browserEntries[browserIndex] : nullptr;
}

int currentBrowserEntryCount() {
    return browserSearchActive ? browserResultCount : browserCount;
}

int addDirectoryTracksToPlaylist(const String& directoryPath) {
    int added = 0;
    File directory = SD.open(directoryPath.c_str());
    if (!directory || !directory.isDirectory()) {
        if (directory) {
            directory.close();
        }
        return 0;
    }

    File file = directory.openNextFile();
    while (file && fileCount < MAX_FILES) {
        String name = baseName(String(file.name()));
        String fullPath = joinPath(directoryPath, name);
        if (file.isDirectory()) {
            added += addDirectoryTracksToPlaylist(fullPath);
        } else if (isMp3File(name) && addNewAudioToPlaylist(fullPath)) {
            added++;
        }
        file = directory.openNextFile();
    }
    directory.close();
    return added;
}

void addSelectedEntryToPlaylist() {
    BrowserEntry* selected = currentBrowserEntry();
    if (!selected) {
        return;
    }

    int added = 0;
    if (selected->isDirectory) {
        added = addDirectoryTracksToPlaylist(selected->path);
    } else if (addNewAudioToPlaylist(selected->path)) {
        added = 1;
    } else if (findAudioFile(selected->path) >= 0) {
        browserStatus = "ALREADY IN LIST";
        return;
    }
    browserStatus = added > 0 ? "ADDED " + String(added) :
                    (fileCount >= MAX_FILES ? "LIST FULL" : "NO TRACKS");
}

void addCurrentDirectoryToPlaylist() {
    int added = 0;
    for (int i = 0; i < browserCount && fileCount < MAX_FILES; i++) {
        if (!browserEntries[i].isDirectory &&
            addNewAudioToPlaylist(browserEntries[i].path)) {
            added++;
        }
    }
    browserStatus = added > 0 ? "ADDED FOLDER " + String(added) :
                    (fileCount >= MAX_FILES ? "LIST FULL" : "NO NEW TRACKS");
}

void playSelectedBrowserEntry() {
    BrowserEntry* selected = currentBrowserEntry();
    if (!selected || selected->isDirectory) {
        browserStatus = selected ? "SELECT AN MP3" : "NO MATCH";
        return;
    }

    int selectedFile = addAudioToPlaylist(selected->path);
    if (selectedFile < 0) {
        browserStatus = "LIST FULL";
        return;
    }

    resetClock();
    n = selectedFile;
    stoped = false;
    isPlaying = false;
    textPos = 90;
    nextS = true;
    browserOpen = false;
    browserSearchActive = false;
    browserSearchQuery = "";
}

void refreshBrowserPreview() {
    browserPreviewLineCount = 0;
    BrowserEntry* entry = currentBrowserEntry();
    if (!entry) {
        return;
    }

    if (entry->isDirectory) {
        browserPreviewLines[browserPreviewLineCount++] = "DIRECTORY";
        File directory = SD.open(entry->path.c_str());
        if (directory) {
            File child = directory.openNextFile();
            while (child && browserPreviewLineCount < 4) {
                String childName = baseName(String(child.name()));
                if (childName.length() > 0 && childName[0] != '.') {
                    browserPreviewLines[browserPreviewLineCount++] =
                        String(child.isDirectory() ? "/ " : "  ") + childName;
                }
                child = directory.openNextFile();
            }
            directory.close();
        }
    } else {
        browserPreviewLines[browserPreviewLineCount++] = "MP3 FILE";
        File file = SD.open(entry->path.c_str());
        if (file) {
            browserPreviewLines[browserPreviewLineCount++] = formatFileSize(file.size());
            file.close();
        }
    }
}

void filterBrowserResults() {
    String normalizedQuery = normalizeSearchQuery(browserSearchQuery);
    browserResultCount = 0;
    for (int i = 0; i < browserCount; i++) {
        BrowserEntry& entry = browserEntries[i];
        bool matches = normalizedQuery.length() == 0 ||
                       entry.searchText.indexOf(normalizedQuery) >= 0 ||
                       entry.pinyin.indexOf(normalizedQuery) >= 0 ||
                       entry.initials.indexOf(normalizedQuery) >= 0;
        if (matches) {
            browserResults[browserResultCount++] = entry;
        }
    }
    if (browserIndex >= browserResultCount) {
        browserIndex = browserResultCount > 0 ? browserResultCount - 1 : 0;
    }
    refreshBrowserPreview();
}

void beginBrowserSearch() {
    browserSearchActive = true;
    browserSearchQuery = "";
    browserIndex = 0;
    browserStatus = "";
    filterBrowserResults();
}

void endBrowserSearch() {
    browserSearchActive = false;
    browserSearchQuery = "";
    browserResultCount = 0;
    if (browserIndex >= browserCount) {
        browserIndex = browserCount > 0 ? browserCount - 1 : 0;
    }
    refreshBrowserPreview();
}

void appendBrowserSearchText(char value) {
    if (value < 32 || value > 126) {
        return;
    }
    browserSearchQuery += value;
    browserIndex = 0;
    filterBrowserResults();
}

void eraseBrowserSearchCharacter() {
    if (browserSearchQuery.length() == 0) {
        endBrowserSearch();
        return;
    }

    int index = browserSearchQuery.length() - 1;
    while (index > 0 &&
           (static_cast<uint8_t>(browserSearchQuery[index]) & 0xC0) == 0x80) {
        index--;
    }
    browserSearchQuery.remove(index);
    browserIndex = 0;
    filterBrowserResults();
}

void refreshBrowser() {
    File directory = SD.open(browserDirectory.c_str());
    if (!directory || !directory.isDirectory()) {
        if (directory) {
            directory.close();
        }
        browserDirectory = "/";
    } else {
        directory.close();
    }

    browserCount = loadDirectory(browserDirectory, browserEntries);
    parentCount = browserDirectory == "/" ? 0 :
                  loadDirectory(parentPath(browserDirectory), parentEntries);

    if (browserIndex >= browserCount) {
        browserIndex = browserCount > 0 ? browserCount - 1 : 0;
    }
    browserResultCount = 0;
    browserSearchActive = false;
    browserSearchQuery = "";
    browserStatus = "";
    refreshBrowserPreview();
}

void moveBrowserSelection(int delta) {
    int count = currentBrowserEntryCount();
    if (count == 0) {
        return;
    }
    browserIndex = (browserIndex + delta + count) % count;
    browserStatus = "";
    refreshBrowserPreview();
}

void navigateToParentDirectory() {
    if (browserDirectory == "/") {
        return;
    }
    browserDirectory = parentPath(browserDirectory);
    browserIndex = 0;
    refreshBrowser();
}

void openSelectedBrowserEntry() {
    BrowserEntry* selected = currentBrowserEntry();
    if (!selected) {
        return;
    }

    BrowserEntry entry = *selected;
    if (entry.isDirectory) {
        browserDirectory = entry.path;
        browserIndex = 0;
        browserSearchActive = false;
        browserSearchQuery = "";
        refreshBrowser();
        return;
    }
    playSelectedBrowserEntry();
}

int findSelectedParentEntry() {
    String currentName = baseName(browserDirectory);
    for (int i = 0; i < parentCount; i++) {
        if (parentEntries[i].isDirectory && parentEntries[i].name == currentName) {
            return i;
        }
    }
    return parentCount > 0 ? 0 : -1;
}

void drawBrowserColumn(BrowserEntry* entries, int count, int selectedIndex,
                       int x, int width, const char* title, bool active) {
    sprite.setTextFont(0);
    sprite.setTextColor(active ? GREEN : grays[8], BLACK);
    sprite.drawString(title, x + 2, 14);

    if (count == 0) {
        sprite.setFont(&fonts::efontCN_10);
        sprite.setTextColor(grays[8], BLACK);
        sprite.drawString("EMPTY", x + 3, 28);
        sprite.setFont(nullptr);
        return;
    }

    int firstRow = selectedIndex >= BROWSER_ROWS ? selectedIndex - BROWSER_ROWS + 1 : 0;
    for (int row = 0; row < BROWSER_ROWS && firstRow + row < count; row++) {
        int index = firstRow + row;
        int y = 25 + row * 11;
        bool selected = index == selectedIndex;
        if (selected) {
            sprite.fillRect(x + 1, y - 1, width - 2, 10,
                            active ? grays[4] : grays[7]);
        }

        String label = String(entries[index].isDirectory ? "/ " : "  ") + entries[index].name;
        sprite.setFont(&fonts::efontCN_10);
        label = truncateTextToWidth(label, width - 5);
        sprite.setTextColor(selected ? BLACK :
                            (entries[index].isDirectory ? YELLOW : GREEN),
                            selected ? (active ? grays[4] : grays[7]) : BLACK);
        sprite.drawString(label, x + 2, y);
        sprite.setFont(nullptr);
    }
}

void drawBrowser() {
    sprite.fillScreen(BLACK);
    sprite.setTextDatum(0);

    sprite.setFont(&fonts::efontCN_10);
    String header = browserSearchActive ? String("/") + browserSearchQuery : browserDirectory;
    header = truncateTextToWidth(header, 232);
    sprite.setTextColor(browserSearchActive ? YELLOW : WHITE, BLACK);
    sprite.drawString(header, 4, 0);
    sprite.setFont(nullptr);

    sprite.drawFastHLine(0, 12, 240, grays[5]);
    sprite.drawFastVLine(54, 12, 106, grays[5]);
    sprite.drawFastVLine(160, 12, 106, grays[5]);

    drawBrowserColumn(parentEntries, parentCount, findSelectedParentEntry(),
                      0, 53, "PARENT", false);
    drawBrowserColumn(browserSearchActive ? browserResults : browserEntries,
                      currentBrowserEntryCount(), browserIndex, 55, 104,
                      browserSearchActive ? "RESULTS" : "FILES", true);

    sprite.setTextFont(0);
    sprite.setTextColor(GREEN, BLACK);
    sprite.drawString("PREVIEW", 162, 14);
    BrowserEntry* selected = currentBrowserEntry();
    sprite.setFont(&fonts::efontCN_10);
    if (selected) {
        sprite.setTextColor(WHITE, BLACK);
        sprite.drawString(truncateTextToWidth(selected->name, 74), 162, 25);
        for (int i = 0; i < browserPreviewLineCount; i++) {
            sprite.setTextColor(i == 0 ? YELLOW : grays[8], BLACK);
            sprite.drawString(truncateTextToWidth(browserPreviewLines[i], 74),
                              162, 37 + i * 11);
        }
    } else {
        sprite.setTextColor(grays[8], BLACK);
        sprite.drawString("NO MATCH", 162, 28);
    }
    sprite.setFont(nullptr);

    sprite.drawFastHLine(0, 120, 240, grays[5]);
    sprite.setTextFont(0);
    if (browserStatus.length() > 0) {
        sprite.setTextColor(YELLOW, BLACK);
        sprite.drawString(browserStatus, 4, 124);
    } else if (browserSearchActive) {
        sprite.setTextColor(grays[8], BLACK);
        sprite.drawString("TYPE  BS DEL  SPC PLAY  ENT ADD  / EXIT", 2, 124);
    } else {
        sprite.setTextColor(grays[8], BLACK);
        sprite.drawString("J/K  L OPEN  ENT ADD  SPC PLAY  A ALL", 5, 124);
    }
    sprite.pushSprite(0, 0);
}

void setup() {
    Serial.begin(115200);
    Serial.println("M5Mp3 Winamp Player for Cardputer-Adv");
    delay(500);
    
    resetClock();

    // Initialize M5Cardputer
    auto cfg = M5.config();
    M5Cardputer.begin(cfg, true);
    M5Cardputer.Display.setRotation(0);
    M5Cardputer.Display.setBrightness(brightness[bri]);
    
    sprite.createSprite(240, 135);
    spr.createSprite(86, 16);

    // Initialize SD card
    SPI.begin(SD_SCK, SD_MISO, SD_MOSI);
    if (!SD.begin(SD_CS)) {
        Serial.println(F("ERROR: SD Mount Failed!"));
        M5Cardputer.Display.fillScreen(BLACK);
        M5Cardputer.Display.setTextColor(RED);
        M5Cardputer.Display.setCursor(10, 60);
        M5Cardputer.Display.println("SD Card Error!");
        while(1) delay(1000);
    }
    
    // Initialize audio output
    M5Cardputer.Speaker.begin();
    uint8_t m5Volume = map(volume, 0, 21, 0, 255);
    M5Cardputer.Speaker.setVolume(m5Volume);
    audioOut = new AudioOutputM5CardputerSpeaker(&M5Cardputer.Speaker);
    audioOut->SetGain((float)volume / 21.0f);  // 0-21 -> 0.0-1.0

    // Initialize grayscale colors
    int co = 214;
    for (int i = 0; i < 18; i++) {
        grays[i] = M5Cardputer.Display.color565(co, co, co + 40);
        co = co - 13;
    }

    // Create tasks
    xTaskCreatePinnedToCore(Task_TFT, "Task_TFT", 20480, NULL, 2, NULL, 0);            // Core 0
    xTaskCreatePinnedToCore(Task_Audio, "Task_Audio", 10240, NULL, 3, &handleAudioTask, 1); // Core 1
    
    Serial.println("Setup complete!");
}

void loop() {
    // Empty - everything runs in tasks
}

void draw() {
    if (browserOpen) {
        drawBrowser();
        return;
    }

    if (graphSpeed == 0) {
        gray = grays[15];
        light = grays[11];
        sprite.fillRect(0, 0, 240, 135, gray);
        sprite.fillRect(4, 8, 130, 122, BLACK);

        sprite.fillRect(129, 8, 5, 122, 0x0841);

        if (fileCount > 1) {
            sliderPos = map(n, 0, fileCount - 1, 8, 110);
            sprite.fillRect(129, sliderPos, 5, 20, grays[2]);
            sprite.fillRect(131, sliderPos + 4, 1, 12, grays[16]);
        }

        sprite.fillRect(4, 2, 50, 2, ORANGE);
        sprite.fillRect(84, 2, 50, 2, ORANGE);
        sprite.fillRect(190, 2, 45, 2, ORANGE);
        sprite.fillRect(190, 6, 45, 3, grays[4]);
        sprite.drawFastVLine(3, 9, 120, light);
        sprite.drawFastVLine(134, 9, 120, light);
        sprite.drawFastHLine(3, 129, 130, light);
       
        sprite.drawFastHLine(0, 0, 240, light);
        sprite.drawFastHLine(0, 134, 240, light);

        sprite.fillRect(139, 0, 3, 135, BLACK);
        sprite.fillRect(148, 14, 86, 42, BLACK);
        sprite.fillRect(148, 59, 86, 16, BLACK);

        sprite.fillTriangle(162, 18, 162, 26, 168, 22, GREEN);
        sprite.fillRect(162, 30, 6, 6, RED);
        
        sprite.drawFastVLine(143, 0, 135, light);
        sprite.drawFastVLine(238, 0, 135, light);
        sprite.drawFastVLine(138, 0, 135, light);
        sprite.drawFastVLine(148, 14, 42, light);
        sprite.drawFastHLine(148, 14, 86, light);

        //buttons
        for (int i = 0; i < 4; i++)
            sprite.fillRoundRect(148 + (i * 22), 94, 18, 18, 3, grays[4]);

        //button icons
        sprite.fillRect(220, 104, 8, 2, grays[13]);
        sprite.fillRect(220, 108, 8, 2, grays[13]);
        sprite.fillTriangle(228, 102, 228, 106, 231, 105, grays[13]);
        sprite.fillTriangle(220, 106, 220, 110, 217, 109, grays[13]);

        if (!stoped) {
            sprite.fillRect(152, 104, 3, 6, grays[13]);
            sprite.fillRect(157, 104, 3, 6, grays[13]);
        } else {
            sprite.fillTriangle(156, 102, 156, 110, 160, 106, grays[13]);
        }
        
        //volume bar
        sprite.fillRoundRect(172, 82, 60, 3, 2, YELLOW);
        sprite.fillRoundRect(155 + ((volume / 5) * 17), 80, 10, 8, 2, grays[2]);
        sprite.fillRoundRect(157 + ((volume / 5) * 17), 82, 6, 4, 2, grays[10]);
       
        // brightness
        sprite.fillRoundRect(172, 124, 30, 3, 2, MAGENTA);
        sprite.fillRoundRect(172 + (bri * 5), 122, 10, 8, 2, grays[2]);
        sprite.fillRoundRect(174 + (bri * 5), 124, 6, 4, 2, grays[10]);

        //BATTERY
        sprite.drawRect(206, 119, 28, 12, GREEN);
        sprite.fillRect(234, 122, 3, 6, GREEN);

        //graph
        for (int i = 0; i < 14; i++) { 
            if (!stoped)  
                g[i] = random(1, 5);
            for (int j = 0; j < g[i]; j++)
                sprite.fillRect(172 + (i * 4), 50 - j * 3, 3, 2, grays[4]);
        }
        
        sprite.setFont(&fonts::efontCN_10);
        sprite.setTextDatum(0);

        if (fileCount == 0) {
            sprite.setTextColor(grays[8], BLACK);
            sprite.drawString("LIST EMPTY", 36, 38);
            sprite.drawString("F BROWSE", 40, 56);
        } else if (n < 5) {
            for (int i = 0; i < 10; i++) {
                if (i == n) sprite.setTextColor(WHITE, BLACK); 
                else sprite.setTextColor(GREEN, BLACK); 
                if (i < fileCount)
                    sprite.drawString(truncateTextToWidth(baseName(audioFiles[i]), 122),
                                      8, 10 + (i * 12));
            }
        }

        int yos = 0;
        if (fileCount > 0 && n >= 5) {
            for (int i = n - 5; i < n - 5 + 10; i++) {
                if (i == n) sprite.setTextColor(WHITE, BLACK); 
                else sprite.setTextColor(GREEN, BLACK); 
                if (i < fileCount)
                    sprite.drawString(truncateTextToWidth(baseName(audioFiles[i]), 122),
                                      8, 10 + (yos * 12));
                yos++;
            }
        }

        sprite.setFont(nullptr);
        sprite.setTextColor(grays[1], gray);
        sprite.drawString("WINAMP", 150, 4);
        sprite.setTextColor(grays[2], gray);
        sprite.drawString("LIST", 58, 0);
        sprite.setTextColor(grays[4], gray);
        sprite.drawString("VOL", 150, 80);
        sprite.drawString("LIG", 150, 122);
       
        if (isPlaying) {
            sprite.setTextColor(grays[8], BLACK);
            sprite.drawString("P", 152, 18);
            sprite.drawString("L", 152, 27);
            sprite.drawString("A", 152, 36);
            sprite.drawString("Y", 152, 45);
        } else {
            sprite.setTextColor(grays[8], BLACK);
            sprite.drawString("S", 152, 18);
            sprite.drawString("T", 152, 27);
            sprite.drawString("O", 152, 36);
            sprite.drawString("P", 152, 45);
        }

        sprite.setTextColor(GREEN, BLACK); 
        sprite.setFont(&DSEG7_Classic_Mini_Regular_16);
        if (!stoped) {
            // Update elapsed time
            if (trackStartTime > 0) {
                trackElapsedSeconds = (millis() - trackStartTime) / 1000;
            }
            sprite.drawString(getTimeString(), 172, 18);
        }
        sprite.setTextFont(0);

        // Battery percentage
        int percent = 0;
        float batteryVoltage = M5Cardputer.Power.getBatteryVoltage();
        if (batteryVoltage > 4.2)
            percent = 100;
        else if (batteryVoltage < 3.0)
            percent = 1;
        else
            percent = map((int)(batteryVoltage * 100), 300, 420, 1, 100);
       
        sprite.setTextDatum(3);
        sprite.drawString(String(percent) + "%", 220, 121);

        sprite.setTextColor(BLACK, grays[4]);
        sprite.drawString("B", 220, 96); 
        sprite.drawString("N", 198, 96); 
        sprite.drawString("P", 176, 96); 
        sprite.drawString("A", 154, 96); 

        sprite.setTextColor(BLACK, grays[5]);
        sprite.drawString(">>", 202, 103); 
        sprite.drawString("<<", 180, 103); 
        
        spr.fillSprite(BLACK);
        spr.setFont(&fonts::efontCN_10);
        spr.setTextColor(GREEN, BLACK);
        if (!stoped && n < fileCount)  
            spr.drawString(baseName(audioFiles[n]), textPos, 2);
        textPos = textPos - 2; 
        if (textPos < -300) textPos = 90;
        spr.pushSprite(&sprite, 148, 59);
        
        sprite.pushSprite(0, 0);
    }
    graphSpeed++; 
    if (graphSpeed == 4) graphSpeed = 0;
}

void Task_TFT(void *pvParameters) {
    while (1) {
        M5Cardputer.update();
        
        // Check for key press events
        if (M5Cardputer.Keyboard.isChange()) {
            if (browserOpen) {
                if (browserSearchActive) {
                    if (M5Cardputer.Keyboard.isKeyPressed(KEY_BACKSPACE)) {
                        eraseBrowserSearchCharacter();
                    } else if (M5Cardputer.Keyboard.isKeyPressed(' ')) {
                        playSelectedBrowserEntry();
                    } else if (M5Cardputer.Keyboard.isKeyPressed(KEY_ENTER)) {
                        addSelectedEntryToPlaylist();
                    } else if (M5Cardputer.Keyboard.isKeyPressed('/') ||
                               M5Cardputer.Keyboard.isKeyPressed('\\')) {
                        endBrowserSearch();
                    } else {
                        for (char value : M5Cardputer.Keyboard.keysState().word) {
                            appendBrowserSearchText(value);
                        }
                    }
                } else if (M5Cardputer.Keyboard.isKeyPressed('f')) {
                    browserOpen = false;
                } else if (M5Cardputer.Keyboard.isKeyPressed('/') ||
                           M5Cardputer.Keyboard.isKeyPressed('\\')) {
                    beginBrowserSearch();
                } else if (M5Cardputer.Keyboard.isKeyPressed('j') ||
                           M5Cardputer.Keyboard.isKeyPressed('.')) {
                    moveBrowserSelection(1);
                } else if (M5Cardputer.Keyboard.isKeyPressed('k') ||
                           M5Cardputer.Keyboard.isKeyPressed(';')) {
                    moveBrowserSelection(-1);
                } else if (M5Cardputer.Keyboard.isKeyPressed('l')) {
                    openSelectedBrowserEntry();
                } else if (M5Cardputer.Keyboard.isKeyPressed(KEY_ENTER)) {
                    addSelectedEntryToPlaylist();
                } else if (M5Cardputer.Keyboard.isKeyPressed(' ')) {
                    playSelectedBrowserEntry();
                } else if (M5Cardputer.Keyboard.isKeyPressed('a')) {
                    addCurrentDirectoryToPlaylist();
                } else if (M5Cardputer.Keyboard.isKeyPressed('h') ||
                           M5Cardputer.Keyboard.isKeyPressed(KEY_BACKSPACE)) {
                    navigateToParentDirectory();
                }
            } else if (M5Cardputer.Keyboard.isKeyPressed('/') ||
                       M5Cardputer.Keyboard.isKeyPressed('\\')) {
                browserOpen = true;
                browserIndex = 0;
                refreshBrowser();
                beginBrowserSearch();
            } else if (M5Cardputer.Keyboard.isKeyPressed('f')) {
                browserOpen = true;
                browserIndex = 0;
                refreshBrowser();
            } else if (M5Cardputer.Keyboard.isKeyPressed('a')) {
                if (fileCount > 0) {
                    if (!audioMp3) {
                        resetClock();
                        stoped = false;
                        isPlaying = false;
                        textPos = 90;
                        nextS = true;
                    } else {
                        isPlaying = !isPlaying;
                        stoped = !stoped;
                    }
                }
            } else if (M5Cardputer.Keyboard.isKeyPressed('v')) {
                isPlaying = false;
                volUp = true;
                volume = volume + 5;
                if (volume > 20) volume = 5;
            } else if (M5Cardputer.Keyboard.isKeyPressed('l')) {
                bri++; 
                if (bri == 5) bri = 0;
                M5Cardputer.Display.setBrightness(brightness[bri]);
            } else if (M5Cardputer.Keyboard.isKeyPressed('n')) {
                if (fileCount > 0) {
                    resetClock();
                    isPlaying = false;
                    textPos = 90;
                    n++;
                    if (n >= fileCount) n = 0;
                    nextS = 1;
                }
            } else if (M5Cardputer.Keyboard.isKeyPressed('p')) {
                if (fileCount > 0) {
                    resetClock();
                    isPlaying = false;
                    textPos = 90;
                    n--;
                    if (n < 0) n = fileCount - 1;
                    nextS = 1;
                }
            } else if (M5Cardputer.Keyboard.isKeyPressed(';')) {
                if (fileCount > 0) {
                    n--;
                    if (n < 0) n = fileCount - 1;
                }
            } else if (M5Cardputer.Keyboard.isKeyPressed('.')) {
                if (fileCount > 0) {
                    n++;
                    if (n >= fileCount) n = 0;
                }
            } else if (M5Cardputer.Keyboard.isKeyPressed(KEY_ENTER)) {
                if (fileCount > 0) {
                    resetClock();
                    stoped = false;
                    isPlaying = false;
                    textPos = 90;
                    nextS = 1;
                }
            } else if (M5Cardputer.Keyboard.isKeyPressed('b')) {
                if (fileCount > 0) {
                    resetClock();
                    isPlaying = false;
                    textPos = 90;
                    n = random(0, fileCount);
                    nextS = 1;
                }
            } 
        }
        draw();  
        vTaskDelay(40 / portTICK_PERIOD_MS);
    }
}

void Task_Audio(void *pvParameters) {
    while (1) {
        if (volUp) {
            if (audioOut) {
                audioOut->SetGain((float)volume / 21.0f);
            }
            // Also set M5.Speaker volume (0-255)
            uint8_t m5Volume = map(volume, 0, 21, 0, 255);
            M5Cardputer.Speaker.setVolume(m5Volume);
            isPlaying = 1;
            volUp = 0;
        }

        if (nextS) {
            // Stop current playback
            if (audioMp3 && audioMp3->isRunning()) {
                audioMp3->stop();
            }
            if (audioId3) {
                delete audioId3;
                audioId3 = nullptr;
            }
            if (audioFile) {
                delete audioFile;
                audioFile = nullptr;
            }
            
            // Load new file
            if (n < fileCount) {
                audioFile = new AudioFileSourceSD(audioFiles[n].c_str());
                audioId3 = new AudioFileSourceID3(audioFile);
                audioMp3 = new AudioGeneratorMP3();
                audioMp3->begin(audioId3, audioOut);
            }
            
            isPlaying = 1;
            nextS = 0;
        }

        if (isPlaying && audioMp3) {
            if (!stoped) {
                if (audioMp3->isRunning()) {
                    if (!audioMp3->loop()) {
                        // End of file - play next
                        resetClock();
                        n++;
                        if (n >= fileCount) n = 0;
                        nextS = 1;
                    }
                } else {
                    // Not running - start next
                    resetClock();
                    n++;
                    if (n >= fileCount) n = 0;
                    nextS = 1;
                }
            }
        }
        
        vTaskDelay(10 / portTICK_PERIOD_MS);
    }
}

void listFiles(fs::FS &fs, const char *dirname, uint8_t levels) {
    Serial.printf("Listing directory: %s\n", dirname);

    File root = fs.open(dirname);
    if (!root) {
        Serial.println("Failed to open directory");
        return;
    }
    if (!root.isDirectory()) {
        Serial.println("Not a directory");
        root.close();
        return;
    }

    File file = root.openNextFile();
    while (file && fileCount < MAX_FILES) {
        String name = baseName(String(file.name()));
        String fullPath = joinPath(dirname, name);
        if (file.isDirectory()) {
            Serial.print("DIR : ");
            Serial.println(fullPath);
            if (levels) {
                listFiles(fs, fullPath.c_str(), levels - 1);
            }
        } else {
            String filename = name;
            filename.toLowerCase();
            if (filename.endsWith(".mp3")) {
                Serial.print("FILE: ");
                Serial.println(fullPath);
                audioFiles[fileCount] = fullPath;
                fileCount++;
            }
        }
        file = root.openNextFile();
    }
    
    root.close();
    Serial.printf("Found %d MP3 files\n", fileCount);
}

