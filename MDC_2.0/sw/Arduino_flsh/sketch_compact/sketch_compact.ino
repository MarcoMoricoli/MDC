#include <SPI.h>
#include <SD.h>

// Pin definitions
#define CS_PIN 10
#define MISO_ALT 8
#define CS_PIN_SD 7

// Memory selection for dual W25Q64
uint8_t currentMemory = 1;
uint8_t currentCS = CS_PIN;

// W25Q64 Commands
#define CMD_READ_JEDEC_ID     0x9F
#define CMD_READ_STATUS       0x05
#define CMD_WRITE_ENABLE      0x06
#define CMD_PAGE_PROGRAM      0x02
#define CMD_READ_DATA         0x03
#define CMD_SECTOR_ERASE      0x20

// Status register bits
#define STATUS_WIP_BIT        0x01
#define STATUS_WEL_BIT        0x02

// Memory mapping for W25Q64 (8MB total)
#define SLOT_SIZE           0x10000   // 64KB per slot
#define MAX_SLOTS_PER_BANK  32        // 32 slots per bank
#define MAX_BANKS           4         // 4 banks total

// Bank addresses
#define BANK1_BASE          0x000000

void setup() {
  Serial.begin(9600);
  delay(2000);
  
  Serial.println(F("W25Q64 COMPACT - MEMORY + SD"));
  Serial.println(F("============================="));
  
  // Pin setup
  pinMode(CS_PIN, OUTPUT);
  pinMode(9, OUTPUT);
  pinMode(CS_PIN_SD, OUTPUT);
  pinMode(13, OUTPUT);
  pinMode(11, OUTPUT);
  pinMode(MISO_ALT, INPUT);
  
  digitalWrite(CS_PIN, HIGH);
  digitalWrite(9, HIGH);
  digitalWrite(CS_PIN_SD, HIGH);
  delay(100);
  
  Serial.println(F("Pins OK"));
  
  // Try to initialize SD card
  if (!initializeSD()) {
    Serial.println(F("SD not available"));
  }
  
  showMenu();
}

void showMenu() {
  Serial.println(F("\n=== COMPACT MENU ==="));
  Serial.println(F("TEST - Run W25Q64 Tests"));
  Serial.println(F("LISTSD - List SD Files"));
  Serial.println(F("COPYPCM - Copy PCM Files"));
  Serial.println(F("READ - Read PCM File"));
  Serial.println(F("SWITCH - Switch Memory"));
  
  waitForCommand();
}

void waitForCommand() {
  while (true) {
    if (Serial.available()) {
      String cmd = Serial.readStringUntil('\n');
      cmd.trim();
      cmd.toUpperCase();
      
      if (cmd == "TEST") {
        runTests();
        showMenu();
      } else if (cmd == "LISTSD") {
        listSDFiles();
        showMenu();
      } else if (cmd == "COPYPCM") {
        copyPCMFilesFromSD();
        showMenu();
      } else if (cmd == "READ") {
        readPCMFile();
        showMenu();
      } else if (cmd == "SWITCH") {
        switchMemory();
        showMenu();
      } else {
        Serial.println(F("Unknown. Use: TEST, LISTSD, COPYPCM, READ, SWITCH"));
      }
    }
  }
}

void runTests() {
  Serial.println(F("\n=== TESTS ==="));
  
  // Disable SD
  digitalWrite(CS_PIN_SD, HIGH);
  delay(10);
  
  // Reset SPI for W25Q64 bit-banging
  SPI.end();
  delay(100);
  
  pinMode(11, OUTPUT);
  pinMode(13, OUTPUT);
  pinMode(MISO_ALT, INPUT);
  digitalWrite(11, LOW);
  digitalWrite(13, LOW);
  delay(50);
  
  Serial.print(F("Memory "));
  Serial.print(currentMemory);
  Serial.print(F(" CS="));
  Serial.println(currentCS);
  
  // Test JEDEC ID
  uint32_t jedec = readJedecId();
  Serial.print(F("JEDEC: 0x"));
  Serial.println(jedec, HEX);
  
  if (jedec == 0xEF4017) {
    Serial.println(F("W25Q64 OK"));
  } else {
    Serial.println(F("WRONG CHIP"));
  }
}

uint32_t readJedecId() {
  digitalWrite(currentCS, HIGH);
  delay(10);
  digitalWrite(currentCS, LOW);
  delay(1);
  
  shiftOut(11, 13, MSBFIRST, CMD_READ_JEDEC_ID);
  delay(1);
  
  uint8_t mfg = shiftIn(MISO_ALT, 13, MSBFIRST);
  uint8_t type = shiftIn(MISO_ALT, 13, MSBFIRST);
  uint8_t cap = shiftIn(MISO_ALT, 13, MSBFIRST);
  
  digitalWrite(currentCS, HIGH);
  delay(1);
  
  return ((uint32_t)mfg << 16) | ((uint32_t)type << 8) | cap;
}

uint8_t readStatus() {
  digitalWrite(currentCS, LOW);
  delay(1);
  
  shiftOut(11, 13, MSBFIRST, CMD_READ_STATUS);
  uint8_t status = shiftIn(MISO_ALT, 13, MSBFIRST);
  
  digitalWrite(currentCS, HIGH);
  delay(1);
  
  return status;
}

bool writeEnable() {
  digitalWrite(currentCS, LOW);
  delay(1);
  shiftOut(11, 13, MSBFIRST, CMD_WRITE_ENABLE);
  digitalWrite(currentCS, HIGH);
  delay(5);
  
  uint8_t status = readStatus();
  return (status & STATUS_WEL_BIT) != 0;
}

bool waitReady(uint32_t timeoutMs = 5000) {
  unsigned long startTime = millis();
  
  while (millis() - startTime < timeoutMs) {
    uint8_t status = readStatus();
    if (!(status & STATUS_WIP_BIT)) {
      return true;
    }
    delay(1);
  }
  return false;
}

bool sectorErase(uint32_t address) {
  if (!writeEnable()) return false;
  
  digitalWrite(currentCS, LOW);
  delay(1);
  
  shiftOut(11, 13, MSBFIRST, CMD_SECTOR_ERASE);
  shiftOut(11, 13, MSBFIRST, (address >> 16) & 0xFF);
  shiftOut(11, 13, MSBFIRST, (address >> 8) & 0xFF);
  shiftOut(11, 13, MSBFIRST, address & 0xFF);
  
  digitalWrite(currentCS, HIGH);
  
  return waitReady(10000);
}

bool writePage(uint32_t address, uint8_t* data, size_t length) {
  if (length > 256) return false;
  if (!writeEnable()) return false;
  
  digitalWrite(currentCS, LOW);
  delayMicroseconds(1);
  
  shiftOut(11, 13, MSBFIRST, CMD_PAGE_PROGRAM);
  delayMicroseconds(1);
  
  shiftOut(11, 13, MSBFIRST, (address >> 16) & 0xFF);
  delayMicroseconds(1);
  shiftOut(11, 13, MSBFIRST, (address >> 8) & 0xFF);
  delayMicroseconds(1);
  shiftOut(11, 13, MSBFIRST, address & 0xFF);
  delayMicroseconds(1);
  
  for (size_t i = 0; i < length; i++) {
    shiftOut(11, 13, MSBFIRST, data[i]);
    if (i % 8 == 7) delayMicroseconds(1);
  }
  
  digitalWrite(currentCS, HIGH);
  delayMicroseconds(5);
  
  return waitReady(1000);
}

void readData_func(uint32_t address, uint8_t* buffer, size_t length) {
  digitalWrite(currentCS, LOW);
  delay(1);
  
  shiftOut(11, 13, MSBFIRST, CMD_READ_DATA);
  shiftOut(11, 13, MSBFIRST, (address >> 16) & 0xFF);
  shiftOut(11, 13, MSBFIRST, (address >> 8) & 0xFF);
  shiftOut(11, 13, MSBFIRST, address & 0xFF);
  
  for (size_t i = 0; i < length; i++) {
    buffer[i] = shiftIn(MISO_ALT, 13, MSBFIRST);
  }
  
  digitalWrite(currentCS, HIGH);
  delay(1);
}

bool reinitializeSDAfterW25Q64() {
  Serial.println(F("Reinit SD..."));
  
  // Disable all devices
  digitalWrite(CS_PIN, HIGH);
  digitalWrite(9, HIGH);
  digitalWrite(CS_PIN_SD, HIGH);
  delay(200);
  
  // Reset SPI
  SPI.end();
  delay(200);
  SPI.begin();
  delay(100);
  
  // Try different speeds
  if (SD.begin(CS_PIN_SD, SPI_QUARTER_SPEED)) {
    Serial.println(F("SD OK"));
    return true;
  }
  if (SD.begin(CS_PIN_SD, SPI_HALF_SPEED)) {
    Serial.println(F("SD OK"));
    return true;
  }
  if (SD.begin(CS_PIN_SD)) {
    Serial.println(F("SD OK"));
    return true;
  }
  
  Serial.println(F("SD FAIL"));
  return false;
}

bool initializeSD() {
  digitalWrite(CS_PIN, HIGH);
  digitalWrite(9, HIGH);
  digitalWrite(CS_PIN_SD, HIGH);
  delay(200);
  
  if (SD.begin(CS_PIN_SD, SPI_QUARTER_SPEED)) {
    return true;
  }
  return false;
}

void listSDFiles() {
  Serial.println(F("\n=== SD FILES ==="));
  
  if (!reinitializeSDAfterW25Q64()) {
    Serial.println(F("No SD"));
    return;
  }
  
  // Check root
  File root = SD.open("/");
  if (!root) {
    Serial.println(F("No root"));
    return;
  }
  
  // Look for PCM folder and files
  File entry = root.openNextFile();
  int count = 0;
  
  while (entry) {
    String name = entry.name();
    name.toUpperCase();
    
    if (entry.isDirectory() && (name == "PCM" || name == "AUDIO")) {
      Serial.print(F("Found folder: "));
      Serial.println(entry.name());
    } else if (name.endsWith(".PCM") || name.endsWith(".WAV")) {
      count++;
      Serial.print(count);
      Serial.print(F(". "));
      Serial.print(entry.name());
      Serial.print(F(" ("));
      Serial.print(entry.size());
      Serial.println(F("b)"));
    }
    entry.close();
    entry = root.openNextFile();
  }
  root.close();
  
  // Also check PCM folder if exists
  File pcmDir = SD.open("/pcm");
  if (!pcmDir) pcmDir = SD.open("pcm");
  if (!pcmDir) pcmDir = SD.open("/PCM");
  if (!pcmDir) pcmDir = SD.open("PCM");
  
  if (pcmDir) {
    Serial.println(F("In PCM folder:"));
    File entry2 = pcmDir.openNextFile();
    while (entry2) {
      String name = entry2.name();
      name.toUpperCase();
      if (name.endsWith(".PCM") || name.endsWith(".WAV")) {
        count++;
        Serial.print(count);
        Serial.print(F(". "));
        Serial.print(entry2.name());
        Serial.print(F(" ("));
        Serial.print(entry2.size());
        Serial.println(F("b)"));
      }
      entry2.close();
      entry2 = pcmDir.openNextFile();
    }
    pcmDir.close();
  }
  
  Serial.print(F("Total: "));
  Serial.println(count);
}

void copyPCMFilesFromSD() {
  Serial.println(F("\n=== COPY PCM ==="));
  
  if (!reinitializeSDAfterW25Q64()) {
    Serial.println(F("SD error"));
    return;
  }
  
  // Find PCM files
  String files[4];
  uint32_t sizes[4];
  int count = 0;
  
  // Check root first
  File root = SD.open("/");
  if (root) {
    File entry = root.openNextFile();
    while (entry && count < 4) {
      String name = entry.name();
      name.toUpperCase();
      if (name.endsWith(".PCM") || name.endsWith(".WAV")) {
        files[count] = entry.name();
        sizes[count] = entry.size();
        count++;
      }
      entry.close();
      entry = root.openNextFile();
    }
    root.close();
  }
  
  // Check PCM folder
  File pcmDir = SD.open("/pcm");
  if (!pcmDir) pcmDir = SD.open("pcm");
  if (!pcmDir) pcmDir = SD.open("/PCM");
  if (!pcmDir) pcmDir = SD.open("PCM");
  
  if (pcmDir && count < 4) {
    File entry = pcmDir.openNextFile();
    while (entry && count < 4) {
      String name = entry.name();
      name.toUpperCase();
      if (name.endsWith(".PCM") || name.endsWith(".WAV")) {
        files[count] = String("pcm/") + entry.name();
        sizes[count] = entry.size();
        count++;
      }
      entry.close();
      entry = pcmDir.openNextFile();
    }
    pcmDir.close();
  }
  
  if (count == 0) {
    Serial.println(F("No files"));
    return;
  }
  
  Serial.print(F("Found "));
  Serial.print(count);
  Serial.println(F(" files"));
  Serial.println(F("Copy? (Y/N)"));
  
  while (!Serial.available()) delay(10);
  String confirm = Serial.readStringUntil('\n');
  confirm.trim();
  confirm.toUpperCase();
  
  if (confirm != "Y") {
    Serial.println(F("Cancelled"));
    return;
  }
  
  // Copy files
  for (int i = 0; i < count; i++) {
    Serial.print(F("Copying "));
    Serial.print(i + 1);
    Serial.print(F("/"));
    Serial.println(count);
    
    copyFileToSlot(files[i], 1, i, sizes[i]);
  }
  
  Serial.println(F("DONE"));
}

void copyFileToSlot(String filename, uint8_t bank, uint8_t slot, uint32_t fileSize) {
  if (fileSize > SLOT_SIZE) {
    Serial.println(F("File too big"));
    return;
  }
  
  // Read file
  File file = SD.open(filename.c_str());
  if (!file) {
    Serial.print(F("Can't open "));
    Serial.println(filename);
    return;
  }
  
  uint8_t* buffer = (uint8_t*)malloc(fileSize);
  if (!buffer) {
    Serial.println(F("No memory"));
    file.close();
    return;
  }
  
  uint32_t bytesRead = 0;
  while (file.available() && bytesRead < fileSize) {
    int result = file.read(buffer + bytesRead, min(512UL, fileSize - bytesRead));
    if (result > 0) {
      bytesRead += result;
    } else {
      break;
    }
  }
  file.close();
  
  // Switch to W25Q64
  SPI.end();
  delay(100);
  
  pinMode(11, OUTPUT);
  pinMode(13, OUTPUT);
  pinMode(MISO_ALT, INPUT);
  digitalWrite(11, LOW);
  digitalWrite(13, LOW);
  digitalWrite(CS_PIN_SD, HIGH);
  delay(50);
  
  // Calculate address
  uint32_t addr = BANK1_BASE + (slot * SLOT_SIZE);
  
  // Erase sectors
  uint32_t sectorsNeeded = (fileSize + 4095) / 4096;
  for (uint32_t i = 0; i < sectorsNeeded; i++) {
    sectorErase(addr + (i * 4096));
  }
  
  // Write data
  uint32_t written = 0;
  uint8_t pageBuffer[256];
  
  while (written < fileSize) {
    uint32_t toWrite = min(256UL, fileSize - written);
    memcpy(pageBuffer, buffer + written, toWrite);
    
    if (!writePage(addr + written, pageBuffer, toWrite)) {
      Serial.println(F("Write error"));
      free(buffer);
      return;
    }
    
    written += toWrite;
    if (written % 4096 == 0) Serial.print(F("."));
  }
  
  free(buffer);
  Serial.println(F(" OK"));
}

void readPCMFile() {
  Serial.println(F("\n=== READ PCM ==="));
  Serial.print(F("Memory "));
  Serial.println(currentMemory);
  Serial.println(F("Enter: bank,slot"));
  
  while (!Serial.available()) delay(10);
  String input = Serial.readStringUntil('\n');
  input.trim();
  
  int comma = input.indexOf(',');
  if (comma == -1) {
    Serial.println(F("Use: bank,slot"));
    return;
  }
  
  uint8_t bank = input.substring(0, comma).toInt();
  uint8_t slot = input.substring(comma + 1).toInt();
  
  if (bank < 1 || bank > MAX_BANKS || slot >= MAX_SLOTS_PER_BANK) {
    Serial.println(F("Invalid"));
    return;
  }
  
  uint32_t addr = BANK1_BASE + (slot * SLOT_SIZE);
  
  Serial.print(F("Reading slot "));
  Serial.print(slot);
  Serial.print(F(" @ 0x"));
  Serial.println(addr, HEX);
  
  // Read first 128 bytes
  uint8_t buffer[128];
  readData_func(addr, buffer, 128);
  
  Serial.println(F("First 128 bytes:"));
  for (int i = 0; i < 128; i++) {
    if (i % 16 == 0) {
      Serial.print(F("\n"));
      Serial.print(addr + i, HEX);
      Serial.print(F(": "));
    }
    if (buffer[i] < 16) Serial.print(F("0"));
    Serial.print(buffer[i], HEX);
    Serial.print(F(" "));
  }
  Serial.println();
}

void switchMemory() {
  uint8_t newMem = (currentMemory == 1) ? 2 : 1;
  uint8_t newCS = (newMem == 1) ? CS_PIN : 9;
  
  Serial.print(F("Switch "));
  Serial.print(currentMemory);
  Serial.print(F(" -> "));
  Serial.println(newMem);
  
  currentMemory = newMem;
  currentCS = newCS;
  
  Serial.print(F("Now: Memory "));
  Serial.print(currentMemory);
  Serial.print(F(" CS="));
  Serial.println(currentCS);
}

void loop() {
  // Empty
}