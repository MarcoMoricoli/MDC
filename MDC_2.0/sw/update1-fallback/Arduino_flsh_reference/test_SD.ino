#include <SPI.h>
#include <SD.h>

// Pin definitions
#define CS_PIN 10
#define MISO_ALT 8
#define CS_PIN_SD 7  // Pin CS per micro SD

// Memory selection for dual W25Q64
uint8_t currentMemory = 1;  // Memoria corrente (1 o 2)
uint8_t currentCS = CS_PIN; // CS attuale

// W25Q64 Commands
#define CMD_READ_JEDEC_ID     0x9F
#define CMD_READ_STATUS       0x05
#define CMD_WRITE_ENABLE      0x06
#define CMD_WRITE_DISABLE     0x04
#define CMD_PAGE_PROGRAM      0x02
#define CMD_READ_DATA         0x03
#define CMD_SECTOR_ERASE      0x20

// Status register bits
#define STATUS_WIP_BIT        0x01
#define STATUS_WEL_BIT        0x02

// Memory mapping for W25Q64 (8MB total)
#define BANK_SIZE           0x200000  // 2MB per bank
#define SLOT_SIZE           0x10000   // 64KB per slot
#define MAX_SLOTS_PER_BANK  32        // 32 slots per bank
#define MAX_BANKS           4         // 4 banks total

// Bank addresses
#define BANK1_BASE          0x000000  // Bank 1: 0x000000 - 0x1FFFFF
#define BANK2_BASE          0x200000  // Bank 2: 0x200000 - 0x3FFFFF  
#define BANK3_BASE          0x400000  // Bank 3: 0x400000 - 0x5FFFFF
#define BANK4_BASE          0x600000  // Bank 4: 0x600000 - 0x7FFFFF

// Upload commands
#define CMD_UPLOAD          "UPLOAD"
#define CMD_EXIT            "EXIT"
#define CMD_LIST_BANKS      "LIST"

void setup() {
  Serial.begin(9600);
  delay(2000);
  
  Serial.println(F("W25Q64 DUAL MEMORY + SD SYSTEM"));
  Serial.println(F("=============================="));
  
  // Pin setup
  pinMode(CS_PIN, OUTPUT);
  pinMode(9, OUTPUT);        // CS per seconda memoria
  pinMode(CS_PIN_SD, OUTPUT); // CS per SD card
  pinMode(13, OUTPUT);
  pinMode(11, OUTPUT);
  pinMode(MISO_ALT, INPUT);
  
  digitalWrite(CS_PIN, HIGH);
  digitalWrite(9, HIGH);
  digitalWrite(CS_PIN_SD, HIGH);
  delay(100);
  
  Serial.println(F("Pins OK"));
  
  // Initialize SD card
  if (!initializeSD()) {
    Serial.println(F("SD card not available - some functions disabled"));
  }
  
  // Show menu
  showMenu();
}

void showMenu() {
  Serial.println(F("\n=== MENU ==="));
  Serial.println(F("1. Run W25Q64 Tests"));
  Serial.println(F("2. WAV Upload Mode"));
  Serial.println(F("3. List Bank Contents"));
  Serial.println(F("4. Load HEX File Data"));
  Serial.println(F("5. List SD Card Files"));
  Serial.println(F("6. Copy PCM Files from SD"));
  Serial.println(F("7. Switch Memory (1/2)"));
  Serial.println(F("8. Read PCM File"));
  Serial.println(F("9. Debug SD Card"));
  Serial.println(F("10. Test SD Card Isolated"));
  Serial.println(F("Send: TEST, UPLOAD, LIST, HEX, LISTSD, COPYPCM, SWITCH, READ, DEBUG, or SDTEST"));
  
  waitForCommand();
}

void waitForCommand() {
  while (true) {
    if (Serial.available()) {
      String command = Serial.readStringUntil('\n');
      command.trim();
      command.toUpperCase();
      
      if (command == "TEST") {
        runTests();
        showMenu();
      } else if (command == "UPLOAD") {
        wavUploadMode();
        showMenu();
      } else if (command == "LIST") {
        listBankContents();
        showMenu();
      } else if (command == "HEX") {
        hexFileLoader();
        showMenu();
      } else if (command == "LISTSD") {
        listSDFiles();
        showMenu();
      } else if (command == "COPYPCM") {
        copyPCMFilesFromSD();
        showMenu();
      } else if (command == "SWITCH") {
        switchMemory();
        showMenu();
      } else if (command == "READ") {
        readPCMFile();
        showMenu();
      } else if (command == "DEBUG") {
        debugSDCard();
        showMenu();
      } else if (command == "SDTEST") {
        testSDCardIsolated();
        showMenu();
      } else {
        Serial.println(F("Unknown command. Use: TEST, UPLOAD, LIST, HEX, LISTSD, COPYPCM, SWITCH, READ, DEBUG, or SDTEST"));
      }
    }
  }
}

void runTests() {
  Serial.println(F("\n=== TESTS ==="));
  
  // Reset SPI to ensure clean state for W25Q64
  Serial.println(F("Resetting SPI for W25Q64..."));
  
  // Disable SD card first
  digitalWrite(CS_PIN_SD, HIGH);
  delay(10);
  
  // Reset SPI completely
  SPI.end();
  delay(100);
  
  // Reinitialize for bit-banging W25Q64 (no SPI.begin needed for manual control)
  pinMode(11, OUTPUT);     // MOSI
  pinMode(13, OUTPUT);     // SCK  
  pinMode(MISO_ALT, INPUT); // MISO for W25Q64
  digitalWrite(11, LOW);
  digitalWrite(13, LOW);
  delay(50);
  
  Serial.println(F("SPI reset complete"));
  
  // Test pin connectivity first
  Serial.println(F("\nTesting W25Q64 connectivity..."));
  Serial.print(F("Current memory: "));
  Serial.print(currentMemory);
  Serial.print(F(" (CS pin "));
  Serial.print(currentCS);
  Serial.println(F(")"));
  
  // Test CS pin control
  Serial.print(F("Testing CS control... "));
  digitalWrite(currentCS, HIGH);
  Serial.print(digitalRead(currentCS));
  digitalWrite(currentCS, LOW);
  Serial.print(F(" -> "));
  Serial.print(digitalRead(currentCS));
  digitalWrite(currentCS, HIGH);
  Serial.print(F(" -> "));
  Serial.println(digitalRead(currentCS));
  
  // Test 1: JEDEC ID
  Serial.println(F("\n1. JEDEC ID"));
  uint32_t jedec = readJedecId();
  Serial.print(F("ID: 0x"));
  Serial.println(jedec, HEX);
  
  if (jedec == 0xEF4017) {
    Serial.println(F("W25Q64 OK"));
  } else {
    Serial.println(F("WRONG CHIP"));
    return;
  }
  
  // Test 2: Basic Write/Read
  Serial.println(F("\n2. Write/Read Test"));
  testWriteRead();
  
  // Test 3: Performance
  Serial.println(F("\n3. Performance Test"));
  testPerformance();
  
  Serial.println(F("\nTESTS COMPLETE"));
}

void testWriteRead() {
  uint32_t addr = 0x1000;
  uint8_t writeData[8] = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF, 0x12, 0x34};
  uint8_t readData[8];
  
  Serial.print(F("Address: 0x"));
  Serial.println(addr, HEX);
  
  // Erase sector
  Serial.print(F("Erase... "));
  if (sectorErase(addr)) {
    Serial.println(F("OK"));
  } else {
    Serial.println(F("FAIL"));
    return;
  }
  
  // Write data
  Serial.print(F("Write... "));
  if (writePage(addr, writeData, 8)) {
    Serial.println(F("OK"));
  } else {
    Serial.println(F("FAIL"));
    return;
  }
  
  // Read back
  Serial.print(F("Read... "));
  readData_func(addr, readData, 8);
  
  // Verify
  bool ok = true;
  for (int i = 0; i < 8; i++) {
    if (readData[i] != writeData[i]) {
      ok = false;
      break;
    }
  }
  
  if (ok) {
    Serial.println(F("PASS"));
    Serial.print(F("Data: "));
    printHex(readData, 8);
  } else {
    Serial.println(F("FAIL"));
  }
}

void testPerformance() {
  uint32_t addr = 0x2000;
  uint8_t buffer[64];  // Reduced buffer size
  
  // Fill test data
  for (int i = 0; i < 64; i++) {
    buffer[i] = i;
  }
  
  // Write test
  Serial.print(F("Write 64 bytes... "));
  unsigned long start = millis();
  
  if (writePage(addr, buffer, 64)) {
    unsigned long writeTime = millis() - start;
    Serial.print(writeTime);
    Serial.println(F(" ms"));
    
    // Read test
    Serial.print(F("Read 64 bytes... "));
    start = millis();
    
    readData_func(addr, buffer, 64);
    unsigned long readTime = millis() - start;
    
    Serial.print(readTime);
    Serial.println(F(" ms"));
    
    // Calculate speeds
    Serial.print(F("Write: "));
    Serial.print(64000 / writeTime);
    Serial.println(F(" B/s"));
    
    Serial.print(F("Read: "));
    Serial.print(64000 / readTime);
    Serial.println(F(" B/s"));
    
  } else {
    Serial.println(F("FAIL"));
  }
}

// Helper functions
uint32_t readJedecId() {
  Serial.print(F("Reading JEDEC ID from CS pin "));
  Serial.print(currentCS);
  Serial.println(F("..."));
  
  // Ensure pin states are correct
  digitalWrite(currentCS, HIGH);
  delay(10);
  
  digitalWrite(currentCS, LOW);
  delay(1);
  
  Serial.print(F("Sending CMD_READ_JEDEC_ID (0x"));
  Serial.print(CMD_READ_JEDEC_ID, HEX);
  Serial.println(F(")"));
  
  shiftOut(11, 13, MSBFIRST, CMD_READ_JEDEC_ID);
  delay(1);
  
  uint8_t mfg = shiftIn(MISO_ALT, 13, MSBFIRST);
  uint8_t type = shiftIn(MISO_ALT, 13, MSBFIRST);
  uint8_t cap = shiftIn(MISO_ALT, 13, MSBFIRST);
  
  digitalWrite(currentCS, HIGH);
  delay(1);
  
  Serial.print(F("Raw bytes: MFG=0x"));
  Serial.print(mfg, HEX);
  Serial.print(F(" TYPE=0x"));
  Serial.print(type, HEX);
  Serial.print(F(" CAP=0x"));
  Serial.println(cap, HEX);
  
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

void printHex(uint8_t* data, size_t length) {
  for (size_t i = 0; i < length; i++) {
    Serial.print(F("0x"));
    if (data[i] < 16) Serial.print(F("0"));
    Serial.print(data[i], HEX);
    if (i < length - 1) Serial.print(F(" "));
  }
  Serial.println();
}

// === WAV UPLOAD SYSTEM ===

void wavUploadMode() {
  Serial.println(F("\n=== WAV UPLOAD MODE ==="));
  Serial.println(F("Commands:"));
  Serial.println(F("  UPLOAD,bank,slot,size - Upload WAV file"));
  Serial.println(F("  EXIT - Return to main menu"));
  Serial.println(F("Example: UPLOAD,1,0,2048"));
  
  while (true) {
    if (Serial.available()) {
      String command = Serial.readStringUntil('\n');
      command.trim();
      
      if (command.startsWith("UPLOAD,")) {
        handleUploadCommand(command);
      } else if (command.equalsIgnoreCase("EXIT")) {
        Serial.println(F("Exiting upload mode"));
        break;
      } else {
        Serial.println(F("Invalid command"));
      }
    }
  }
}

void handleUploadCommand(String command) {
  // Parse: UPLOAD,bank,slot,size
  int firstComma = command.indexOf(',');
  int secondComma = command.indexOf(',', firstComma + 1);
  int thirdComma = command.indexOf(',', secondComma + 1);
  
  if (firstComma == -1 || secondComma == -1 || thirdComma == -1) {
    Serial.println(F("ERROR: Invalid format. Use UPLOAD,bank,slot,size"));
    return;
  }
  
  uint8_t bank = command.substring(firstComma + 1, secondComma).toInt();
  uint8_t slot = command.substring(secondComma + 1, thirdComma).toInt();
  uint32_t size = command.substring(thirdComma + 1).toInt();
  
  // Validate parameters
  if (bank < 1 || bank > MAX_BANKS) {
    Serial.println(F("ERROR: Bank must be 1-4"));
    return;
  }
  
  if (slot >= MAX_SLOTS_PER_BANK) {
    Serial.print(F("ERROR: Slot must be 0-"));
    Serial.println(MAX_SLOTS_PER_BANK - 1);
    return;
  }
  
  if (size > SLOT_SIZE) {
    Serial.print(F("ERROR: Size too large. Max "));
    Serial.print(SLOT_SIZE);
    Serial.println(F(" bytes"));
    return;
  }
  
  Serial.print(F("Ready bank="));
  Serial.print(bank);
  Serial.print(F(" slot="));
  Serial.print(slot);
  Serial.print(F(" size="));
  Serial.println(size);
  
  uint32_t flashAddr = calculateBankAddress(bank, slot);
  
  // Erase sectors if needed
  Serial.print(F("Erasing sectors... "));
  if (!eraseSectorsForSize(flashAddr, size)) {
    Serial.println(F("ERASE_FAIL"));
    return;
  }
  Serial.println(F("OK"));
  
  Serial.println(F("SEND_DATA"));
  
  // Receive binary data
  uint32_t bytesReceived = 0;
  uint8_t buffer[64];  // Small buffer to save RAM
  int bufferIndex = 0;
  unsigned long timeout = millis() + 30000; // 30 second timeout
  
  while (bytesReceived < size && millis() < timeout) {
    if (Serial.available()) {
      buffer[bufferIndex++] = Serial.read();
      bytesReceived++;
      
      if (bufferIndex == 64 || bytesReceived == size) {
        if (!writePage(flashAddr, buffer, bufferIndex)) {
          Serial.println(F("WRITE_FAIL"));
          return;
        }
        flashAddr += bufferIndex;
        bufferIndex = 0;
        
        // Progress indicator every 1KB
        if (bytesReceived % 1024 == 0) {
          Serial.print(F("."));
        }
      }
    }
  }
  
  if (bytesReceived < size) {
    Serial.println(F("TIMEOUT"));
    return;
  }
  
  Serial.println(F("\nUPLOAD_OK"));
}

uint32_t calculateBankAddress(uint8_t bank, uint8_t slot) {
  uint32_t bankBase;
  
  switch (bank) {
    case 1: bankBase = BANK1_BASE; break;
    case 2: bankBase = BANK2_BASE; break;
    case 3: bankBase = BANK3_BASE; break;
    case 4: bankBase = BANK4_BASE; break;
    default: return 0;
  }
  
  return bankBase + (slot * SLOT_SIZE);
}

bool eraseSectorsForSize(uint32_t startAddr, uint32_t size) {
  // W25Q64 has 4KB sectors, erase all sectors needed for the data
  uint32_t sectorsNeeded = (size + 4095) / 4096; // Round up
  
  for (uint32_t i = 0; i < sectorsNeeded; i++) {
    uint32_t sectorAddr = startAddr + (i * 4096);
    if (!sectorErase(sectorAddr)) {
      return false;
    }
  }
  
  return true;
}

void listBankContents() {
  Serial.println(F("\n=== BANK CONTENTS ==="));
  Serial.println(F("(Feature coming soon)"));
  Serial.println(F("Will show:"));
  Serial.println(F("  - Files per bank"));
  Serial.println(F("  - Slot usage"));  
  Serial.println(F("  - Free space"));
}

// === HEX FILE LOADER ===

void hexFileLoader() {
  Serial.println(F("\n=== HEX FILE LOADER ==="));
  Serial.println(F("Commands:"));
  Serial.println(F("  LOAD,bank,slot,filename - Load HEX file data"));
  Serial.println(F("  EXIT - Return to main menu"));
  Serial.println(F("Example: LOAD,1,0,kick.wav"));
  Serial.println(F("Then paste HEX data and press Enter"));
  
  while (true) {
    if (Serial.available()) {
      String command = Serial.readStringUntil('\n');
      command.trim();
      
      if (command.startsWith("LOAD,")) {
        handleHexLoad(command);
      } else if (command.equalsIgnoreCase("EXIT")) {
        Serial.println(F("Exiting HEX loader"));
        break;
      } else {
        Serial.println(F("Invalid command. Use LOAD,bank,slot,filename or EXIT"));
      }
    }
  }
}

void handleHexLoad(String command) {
  // Parse: LOAD,bank,slot,filename
  int firstComma = command.indexOf(',');
  int secondComma = command.indexOf(',', firstComma + 1);
  int thirdComma = command.indexOf(',', secondComma + 1);
  
  if (firstComma == -1 || secondComma == -1 || thirdComma == -1) {
    Serial.println(F("ERROR: Invalid format. Use LOAD,bank,slot,filename"));
    return;
  }
  
  uint8_t bank = command.substring(firstComma + 1, secondComma).toInt();
  uint8_t slot = command.substring(secondComma + 1, thirdComma).toInt();
  String filename = command.substring(thirdComma + 1);
  
  // Validate parameters
  if (bank < 1 || bank > MAX_BANKS) {
    Serial.println(F("ERROR: Bank must be 1-4"));
    return;
  }
  
  if (slot >= MAX_SLOTS_PER_BANK) {
    Serial.print(F("ERROR: Slot must be 0-"));
    Serial.println(MAX_SLOTS_PER_BANK - 1);
    return;
  }
  
  Serial.print(F("Loading file '"));
  Serial.print(filename);
  Serial.print(F("' to bank "));
  Serial.print(bank);
  Serial.print(F(" slot "));
  Serial.println(slot);
  
  Serial.println(F("Paste HEX data (end with empty line):"));
  
  // Read HEX data from serial
  String hexData = "";
  String line;
  int emptyLines = 0;
  
  while (emptyLines < 2) {  // Wait for 2 empty lines to end input
    if (Serial.available()) {
      line = Serial.readStringUntil('\n');
      line.trim();
      
      if (line.length() == 0) {
        emptyLines++;
      } else {
        emptyLines = 0;
        hexData += line;
      }
    }
  }
  
  if (hexData.length() == 0) {
    Serial.println(F("ERROR: No HEX data received"));
    return;
  }
  
  Serial.print(F("Received "));
  Serial.print(hexData.length());
  Serial.println(F(" HEX characters"));
  
  // Convert HEX to binary and write to W25Q64
  if (hexStringToBytes(hexData, bank, slot)) {
    Serial.println(F("HEX file loaded successfully!"));
  } else {
    Serial.println(F("ERROR: Failed to load HEX file"));
  }
}

bool hexStringToBytes(String hexData, uint8_t bank, uint8_t slot) {
  // Validate HEX string length (must be even)
  if (hexData.length() % 2 != 0) {
    Serial.println(F("ERROR: Invalid HEX length"));
    return false;
  }
  
  uint32_t dataSize = hexData.length() / 2;
  
  if (dataSize > SLOT_SIZE) {
    Serial.print(F("ERROR: Data too large ("));
    Serial.print(dataSize);
    Serial.print(F(" bytes > "));
    Serial.print(SLOT_SIZE);
    Serial.println(F(" bytes)"));
    return false;
  }
  
  uint32_t flashAddr = calculateBankAddress(bank, slot);
  
  // Erase sectors
  Serial.print(F("Erasing sectors... "));
  if (!eraseSectorsForSize(flashAddr, dataSize)) {
    Serial.println(F("FAIL"));
    return false;
  }
  Serial.println(F("OK"));
  
  Serial.print(F("Writing "));
  Serial.print(dataSize);
  Serial.println(F(" bytes..."));
  
  // Process HEX data in chunks
  uint8_t buffer[256];  // Page size buffer
  uint32_t hexIndex = 0;
  uint32_t bytesWritten = 0;
  
  while (hexIndex < hexData.length()) {
    int bufferIndex = 0;
    
    // Fill buffer with binary data from HEX
    while (bufferIndex < 256 && hexIndex < hexData.length()) {
      String hexByte = hexData.substring(hexIndex, hexIndex + 2);
      buffer[bufferIndex] = (uint8_t)strtol(hexByte.c_str(), NULL, 16);
      bufferIndex++;
      hexIndex += 2;
    }
    
    // Write page to flash
    if (!writePage(flashAddr, buffer, bufferIndex)) {
      Serial.println(F("Write failed"));
      return false;
    }
    
    flashAddr += bufferIndex;
    bytesWritten += bufferIndex;
    
    // Progress indicator
    if (bytesWritten % 1024 == 0) {
      Serial.print(F("."));
    }
  }
  
  Serial.println();
  Serial.print(F("Written "));
  Serial.print(bytesWritten);
  Serial.println(F(" bytes to flash"));
  
  return true;
}

// === SD CARD FUNCTIONS ===

// Function to reinitialize SD after W25Q64 operations
bool reinitializeSDAfterW25Q64() {
  Serial.println(F("Reinitializing SD after W25Q64 operations..."));
  
  // Disable all W25Q64 chips
  digitalWrite(CS_PIN, HIGH);
  digitalWrite(9, HIGH);
  digitalWrite(CS_PIN_SD, HIGH);
  delay(100);
  
  // Restart SPI for SD card
  SPI.end();
  delay(100);
  SPI.begin();
  
  // Try SD initialization with slow speed
  if (SD.begin(CS_PIN_SD, SPI_QUARTER_SPEED)) {
    Serial.println(F("SD reinitialized successfully"));
    return true;
  }
  
  Serial.println(F("SD reinitialization failed"));
  return false;
}

bool initializeSD() {
  Serial.println(F("\n=== SD CARD INITIALIZATION DEBUG ==="));
  
  // Check pin states before initialization
  Serial.print(F("CS_PIN_SD (7) state: "));
  Serial.println(digitalRead(CS_PIN_SD));
  
  // Ensure all CS pins are high
  digitalWrite(CS_PIN, HIGH);      // W25Q64 #1
  digitalWrite(9, HIGH);           // W25Q64 #2  
  digitalWrite(CS_PIN_SD, HIGH);   // SD card
  delay(200);
  
  Serial.println(F("All CS pins set HIGH"));
  
  // Try different SPI speeds and methods
  Serial.println(F("Attempting SD initialization..."));
  
  // Method 1: Default initialization
  Serial.print(F("Method 1 (default): "));
  if (SD.begin(CS_PIN_SD)) {
    Serial.println(F("SUCCESS!"));
    return true;
  }
  Serial.println(F("FAIL"));
  delay(500);
  
  // Method 2: Lower SPI speed
  Serial.print(F("Method 2 (slow SPI): "));
  if (SD.begin(CS_PIN_SD, SPI_QUARTER_SPEED)) {
    Serial.println(F("SUCCESS!"));
    return true;
  }
  Serial.println(F("FAIL"));
  delay(500);
  
  // Method 3: Explicit SPI settings
  Serial.print(F("Method 3 (explicit SPI): "));
  SPI.begin();
  SPI.setClockDivider(SPI_CLOCK_DIV64); // Very slow
  if (SD.begin(CS_PIN_SD)) {
    Serial.println(F("SUCCESS!"));
    return true;
  }
  Serial.println(F("FAIL"));
  
  Serial.println(F("\n=== TROUBLESHOOTING GUIDE ==="));
  Serial.println(F("1. Wiring check:"));
  Serial.println(F("   SD_CS=7, SD_MOSI=11, SD_MISO=12, SD_SCK=13"));
  Serial.println(F("   (NOT pin 8 - that's for W25Q64!)"));
  Serial.println(F("2. Power: SD card needs stable 3.3V or 5V"));
  Serial.println(F("3. SD card: Try FAT32 formatted card"));
  Serial.println(F("4. Module: Some cheap modules are unreliable"));
  Serial.println(F("5. Connections: Check for loose wires"));
  
  return false;
}

void listSDFiles() {
  Serial.println(F("\n=== SD CARD FILES ==="));
  
  // Ensure SD card is properly initialized
  if (!reinitializeSDAfterW25Q64()) {
    Serial.println(F("ERROR: Cannot access SD card"));
    return;
  }
  
  // First, let's scan the root directory to see what's there
  Serial.println(F("Scanning SD card root directory:"));
  
  File root = SD.open("/");
  if (!root) {
    Serial.println(F("ERROR: Cannot open SD root"));
    return;
  }
  
  // List all files and folders in root
  File entry = root.openNextFile();
  while (entry) {
    if (entry.isDirectory()) {
      Serial.print(F("  [DIR] "));
      Serial.println(entry.name());
    } else {
      Serial.print(F("  [FILE] "));
      Serial.print(entry.name());
      Serial.print(F(" ("));
      Serial.print(entry.size());
      Serial.println(F(" bytes)"));
    }
    entry.close();
    entry = root.openNextFile();
  }
  root.close();
  
  // Try different ways to access the PCM folder
  Serial.println(F("\nLooking for PCM files..."));
  
  // Try opening pcm folder with different paths
  File pcmDir = SD.open("/pcm");
  if (!pcmDir) {
    pcmDir = SD.open("pcm");  // Try without leading slash
  }
  if (!pcmDir) {
    pcmDir = SD.open("/PCM");  // Try uppercase
  }
  if (!pcmDir) {
    pcmDir = SD.open("PCM");   // Try uppercase without slash
  }
  
  if (!pcmDir) {
    Serial.println(F("PCM folder not found. Searching root for PCM files:"));
    // Search for PCM files in root directory
    searchPCMInRoot();
    return;
  }
  
  Serial.print(F("Found PCM folder: "));
  Serial.println(pcmDir.name());
  
  if (!pcmDir.isDirectory()) {
    Serial.println(F("ERROR: PCM is not a directory"));
    pcmDir.close();
    return;
  }
  
  Serial.println(F("Files in PCM folder:"));
  int fileCount = 0;
  
  File entry2 = pcmDir.openNextFile();
  while (entry2) {
    if (!entry2.isDirectory()) {
      String filename = entry2.name();
      filename.toUpperCase();
      
      if (filename.endsWith(".PCM") || filename.endsWith(".WAV")) {
        fileCount++;
        Serial.print(F("  "));
        Serial.print(fileCount);
        Serial.print(F(". "));
        Serial.print(entry2.name());
        Serial.print(F(" ("));
        Serial.print(entry2.size());
        Serial.println(F(" bytes)"));
      }
    }
    entry2.close();
    entry2 = pcmDir.openNextFile();
  }
  
  pcmDir.close();
  
  if (fileCount == 0) {
    Serial.println(F("No PCM/WAV files found in PCM folder"));
  } else {
    Serial.print(F("Total: "));
    Serial.print(fileCount);
    Serial.println(F(" audio files"));
  }
}

void searchPCMInRoot() {
  File root = SD.open("/");
  if (!root) {
    Serial.println(F("Cannot open root"));
    return;
  }
  
  int fileCount = 0;
  File entry = root.openNextFile();
  
  while (entry) {
    if (!entry.isDirectory()) {
      String filename = entry.name();
      filename.toUpperCase();
      
      if (filename.endsWith(".PCM") || filename.endsWith(".WAV")) {
        fileCount++;
        Serial.print(F("  "));
        Serial.print(fileCount);
        Serial.print(F(". "));
        Serial.print(entry.name());
        Serial.print(F(" ("));
        Serial.print(entry.size());
        Serial.println(F(" bytes)"));
      }
    }
    entry.close();
    entry = root.openNextFile();
  }
  
  root.close();
  
  if (fileCount == 0) {
    Serial.println(F("No PCM/WAV files found in root"));
  } else {
    Serial.print(F("Total: "));
    Serial.print(fileCount);
    Serial.println(F(" audio files in root"));
  }
}

void copyPCMFilesFromSD() {
  Serial.println(F("\n=== COPY PCM FILES FROM SD ==="));
  Serial.print(F("Current memory: "));
  Serial.println(currentMemory);
  
  // Ensure SD card is properly initialized after any W25Q64 operations
  if (!reinitializeSDAfterW25Q64()) {
    Serial.println(F("ERROR: Cannot access SD card"));
    return;
  }
  
  // Try to find PCM folder with multiple attempts
  File pcmDir;
  String pcmPath = "";
  
  // Try different paths
  if (SD.exists("/pcm")) {
    pcmDir = SD.open("/pcm");
    pcmPath = "/pcm/";
  } else if (SD.exists("pcm")) {
    pcmDir = SD.open("pcm");
    pcmPath = "pcm/";
  } else if (SD.exists("/PCM")) {
    pcmDir = SD.open("/PCM");
    pcmPath = "/PCM/";
  } else if (SD.exists("PCM")) {
    pcmDir = SD.open("PCM");
    pcmPath = "PCM/";
  }
  
  // If no PCM folder found, search in root
  if (!pcmDir) {
    Serial.println(F("No PCM folder found. Searching root directory..."));
    pcmDir = SD.open("/");
    pcmPath = "";
    if (!pcmDir) {
      Serial.println(F("ERROR: Cannot open SD card"));
      return;
    }
  } else {
    Serial.print(F("Found PCM folder: "));
    Serial.println(pcmPath);
  }
  
  // Collect PCM files
  String pcmFiles[4];
  uint32_t fileSizes[4];
  int fileCount = 0;
  
  Serial.println(F("Scanning for PCM files..."));
  
  File entry = pcmDir.openNextFile();
  while (entry && fileCount < 4) {
    if (!entry.isDirectory()) {
      String filename = entry.name();
      String upperFilename = filename;
      upperFilename.toUpperCase();
      
      if (upperFilename.endsWith(".PCM") || upperFilename.endsWith(".WAV")) {
        pcmFiles[fileCount] = filename;  // Keep original case
        fileSizes[fileCount] = entry.size();
        
        Serial.print(F("Found: "));
        Serial.print(pcmFiles[fileCount]);
        Serial.print(F(" ("));
        Serial.print(fileSizes[fileCount]);
        Serial.println(F(" bytes)"));
        
        fileCount++;
      }
    }
    entry.close();
    entry = pcmDir.openNextFile();
  }
  
  pcmDir.close();
  
  if (fileCount == 0) {
    Serial.println(F("No PCM files found!"));
    return;
  }
  
  Serial.print(F("Found "));
  Serial.print(fileCount);
  Serial.println(F(" PCM files"));
  Serial.println(F("Copy to memory? (Y/N)"));
  
  // Wait for confirmation
  while (!Serial.available()) { delay(10); }
  String confirm = Serial.readStringUntil('\n');
  confirm.trim();
  confirm.toUpperCase();
  
  if (confirm != "Y" && confirm != "YES") {
    Serial.println(F("Copy cancelled"));
    return;
  }
  
  // Copy each file to a different slot in bank 1
  for (int i = 0; i < fileCount; i++) {
    Serial.print(F("\n--- Copying file "));
    Serial.print(i + 1);
    Serial.print(F("/"));
    Serial.print(fileCount);
    Serial.println(F(" ---"));
    
    // Build full path
    String fullPath = pcmPath + pcmFiles[i];
    copyPCMFileToSlot(fullPath, pcmFiles[i], 1, i, fileSizes[i]);
  }
  
  Serial.println(F("\n=== COPY COMPLETE ==="));
  Serial.println(F("Files copied to bank 1, slots 0-3"));
  Serial.print(F("Memory "));
  Serial.print(currentMemory);
  Serial.println(F(" updated"));
}

void copyPCMFileToSlot(String fullPath, String filename, uint8_t bank, uint8_t slot, uint32_t fileSize) {
  Serial.print(F("Copying: "));
  Serial.print(filename);
  Serial.print(F(" -> Bank "));
  Serial.print(bank);
  Serial.print(F(", Slot "));
  Serial.println(slot);
  
  // Check file size
  if (fileSize > SLOT_SIZE) {
    Serial.print(F("ERROR: File too large ("));
    Serial.print(fileSize);
    Serial.print(F(" > "));
    Serial.print(SLOT_SIZE);
    Serial.println(F(" bytes)"));
    return;
  }
  
  // Ensure SD card SPI is active
  Serial.println(F("Preparing SD for file access..."));
  SPI.begin();
  digitalWrite(CS_PIN, HIGH);      // Disable W25Q64s
  digitalWrite(9, HIGH);
  digitalWrite(CS_PIN_SD, HIGH);
  delay(50);
  
  // Open file from SD
  Serial.print(F("Opening: "));
  Serial.println(fullPath);
  
  File sourceFile = SD.open(fullPath.c_str());
  if (!sourceFile) {
    Serial.println(F("ERROR: Cannot open file with full path"));
    // Try without path if fullPath fails
    Serial.print(F("Trying filename only: "));
    Serial.println(filename);
    sourceFile = SD.open(filename.c_str());
    if (!sourceFile) {
      Serial.println(F("ERROR: Cannot open file with any path"));
      return;
    }
  }
  
  Serial.print(F("File opened successfully, size: "));
  Serial.print(sourceFile.size());
  Serial.println(F(" bytes"));
  
  // Read entire file into buffer first (to avoid SPI switching issues)
  Serial.println(F("Reading file into memory..."));
  uint8_t* fileBuffer = (uint8_t*)malloc(fileSize);
  if (!fileBuffer) {
    Serial.println(F("ERROR: Cannot allocate memory for file"));
    sourceFile.close();
    return;
  }
  
  uint32_t bytesRead = 0;
  while (sourceFile.available() && bytesRead < fileSize) {
    int result = sourceFile.read(fileBuffer + bytesRead, min(512UL, fileSize - bytesRead));
    if (result > 0) {
      bytesRead += result;
    } else {
      Serial.println(F("ERROR: File read failed"));
      free(fileBuffer);
      sourceFile.close();
      return;
    }
  }
  
  sourceFile.close();
  Serial.print(F("File read complete: "));
  Serial.print(bytesRead);
  Serial.println(F(" bytes"));
  
  // Now switch to W25Q64 mode
  Serial.println(F("Switching to W25Q64 mode..."));
  SPI.end();
  delay(100);
  
  // Setup for bit-banging W25Q64
  pinMode(11, OUTPUT);     // MOSI
  pinMode(13, OUTPUT);     // SCK  
  pinMode(MISO_ALT, INPUT); // MISO for W25Q64
  digitalWrite(11, LOW);
  digitalWrite(13, LOW);
  digitalWrite(CS_PIN_SD, HIGH);  // Disable SD
  delay(50);
  
  // Calculate flash address
  uint32_t flashAddr = calculateBankAddress(bank, slot);
  
  Serial.print(F("Flash address: 0x"));
  Serial.println(flashAddr, HEX);
  
  // Erase sectors
  Serial.print(F("Erasing... "));
  if (!eraseSectorsForSize(flashAddr, fileSize)) {
    Serial.println(F("FAIL"));
    free(fileBuffer);
    return;
  }
  Serial.println(F("OK"));
  
  // Write data from buffer to flash
  Serial.print(F("Writing to flash... "));
  uint32_t bytesWritten = 0;
  uint8_t writeBuffer[256]; // Page size
  
  while (bytesWritten < fileSize) {
    uint32_t bytesToWrite = min(256UL, fileSize - bytesWritten);
    
    // Copy from file buffer to write buffer
    memcpy(writeBuffer, fileBuffer + bytesWritten, bytesToWrite);
    
    if (!writePage(flashAddr + bytesWritten, writeBuffer, bytesToWrite)) {
      Serial.println(F("WRITE ERROR"));
      free(fileBuffer);
      return;
    }
    
    bytesWritten += bytesToWrite;
    
    // Progress dots every 4KB
    if (bytesWritten % 4096 == 0) {
      Serial.print(F("."));
    }
  }
  
  free(fileBuffer);
  
  Serial.print(F(" OK ("));
  Serial.print(bytesWritten);
  Serial.println(F(" bytes)"));
  
  // Verify by reading back first few bytes
  uint8_t verifyBuffer[16];
  readData_func(flashAddr, verifyBuffer, 16);
  
  Serial.print(F("First 16 bytes: "));
  for (int i = 0; i < 16; i++) {
    if (verifyBuffer[i] < 16) Serial.print(F("0"));
    Serial.print(verifyBuffer[i], HEX);
    Serial.print(F(" "));
  }
  Serial.println();
}

void switchMemory() {
  uint8_t newMemory = (currentMemory == 1) ? 2 : 1;
  uint8_t newCS = (newMemory == 1) ? CS_PIN : 9;
  
  Serial.print(F("Switching from memory "));
  Serial.print(currentMemory);
  Serial.print(F(" to memory "));
  Serial.println(newMemory);
  
  currentMemory = newMemory;
  currentCS = newCS;
  
  Serial.print(F("Now using memory "));
  Serial.print(currentMemory);
  Serial.print(F(" (CS pin "));
  Serial.print(currentCS);
  Serial.println(F(")"));
}

void readPCMFile() {
  Serial.println(F("\n=== READ PCM FILE ==="));
  Serial.print(F("Current memory: "));
  Serial.println(currentMemory);
  Serial.println(F("Enter: bank,slot (e.g., 1,0)"));
  
  while (!Serial.available()) { delay(10); }
  String input = Serial.readStringUntil('\n');
  input.trim();
  
  int commaIndex = input.indexOf(',');
  if (commaIndex == -1) {
    Serial.println(F("ERROR: Use format bank,slot"));
    return;
  }
  
  uint8_t bank = input.substring(0, commaIndex).toInt();
  uint8_t slot = input.substring(commaIndex + 1).toInt();
  
  if (bank < 1 || bank > MAX_BANKS || slot >= MAX_SLOTS_PER_BANK) {
    Serial.println(F("ERROR: Invalid bank or slot"));
    return;
  }
  
  uint32_t flashAddr = calculateBankAddress(bank, slot);
  
  Serial.print(F("Reading from memory "));
  Serial.print(currentMemory);
  Serial.print(F(", bank "));
  Serial.print(bank);
  Serial.print(F(", slot "));
  Serial.print(slot);
  Serial.print(F(" (0x"));
  Serial.print(flashAddr, HEX);
  Serial.println(F(")"));
  
  // Read first 256 bytes and show as hex
  uint8_t buffer[256];
  readData_func(flashAddr, buffer, 256);
  
  Serial.println(F("First 256 bytes:"));
  for (int i = 0; i < 256; i++) {
    if (i % 16 == 0) {
      Serial.print(F("\n"));
      if (flashAddr + i < 0x10000) Serial.print(F("0"));
      if (flashAddr + i < 0x1000) Serial.print(F("0"));
      if (flashAddr + i < 0x100) Serial.print(F("0"));
      if (flashAddr + i < 0x10) Serial.print(F("0"));
      Serial.print(flashAddr + i, HEX);
      Serial.print(F(": "));
    }
    
    if (buffer[i] < 16) Serial.print(F("0"));
    Serial.print(buffer[i], HEX);
    Serial.print(F(" "));
  }
  Serial.println();
}

void debugSDCard() {
  Serial.println(F("\n=== SD CARD DEBUG ==="));
  
  // Test SD card initialization
  Serial.print(F("Re-initializing SD card... "));
  if (!SD.begin(CS_PIN_SD)) {
    Serial.println(F("FAIL"));
    return;
  }
  Serial.println(F("OK"));
  
  // List everything in root with detailed info
  Serial.println(F("\nDetailed root directory listing:"));
  
  File root = SD.open("/");
  if (!root) {
    Serial.println(F("Cannot open root"));
    return;
  }
  
  int itemCount = 0;
  File entry = root.openNextFile();
  
  while (entry) {
    itemCount++;
    Serial.print(itemCount);
    Serial.print(F(". "));
    
    if (entry.isDirectory()) {
      Serial.print(F("[DIR]  "));
    } else {
      Serial.print(F("[FILE] "));
    }
    
    Serial.print(F("Name: '"));
    Serial.print(entry.name());
    Serial.print(F("'"));
    
    if (!entry.isDirectory()) {
      Serial.print(F(", Size: "));
      Serial.print(entry.size());
      Serial.print(F(" bytes"));
    }
    
    Serial.println();
    
    // If it's a directory, try to open it
    if (entry.isDirectory()) {
      String dirName = entry.name();
      Serial.print(F("   Trying to open directory: "));
      Serial.println(dirName);
      
      File subDir = SD.open(dirName);
      if (subDir) {
        Serial.println(F("   Directory opened successfully"));
        
        File subEntry = subDir.openNextFile();
        int subCount = 0;
        while (subEntry && subCount < 5) {  // Limit to first 5 files
          subCount++;
          Serial.print(F("     "));
          Serial.print(subCount);
          Serial.print(F(". "));
          Serial.print(subEntry.name());
          if (!subEntry.isDirectory()) {
            Serial.print(F(" ("));
            Serial.print(subEntry.size());
            Serial.print(F(" bytes)"));
          }
          Serial.println();
          
          subEntry.close();
          subEntry = subDir.openNextFile();
        }
        
        if (subCount == 0) {
          Serial.println(F("     Directory is empty"));
        }
        
        subDir.close();
      } else {
        Serial.println(F("   Failed to open directory"));
      }
    }
    
    entry.close();
    entry = root.openNextFile();
  }
  
  root.close();
  
  if (itemCount == 0) {
    Serial.println(F("Root directory is empty"));
  } else {
    Serial.print(F("Total items in root: "));
    Serial.println(itemCount);
  }
  
  Serial.println(F("\nDebug complete"));
}

void testSDCardIsolated() {
  Serial.println(F("\n=== ISOLATED SD CARD TEST ==="));
  
  // Disable all other devices
  digitalWrite(CS_PIN, HIGH);     // W25Q64 #1 OFF
  digitalWrite(9, HIGH);          // W25Q64 #2 OFF
  digitalWrite(CS_PIN_SD, HIGH);  // SD card OFF initially
  delay(100);
  
  Serial.println(F("All devices disabled"));
  
  // Test basic pin control
  Serial.print(F("Testing CS control... "));
  digitalWrite(CS_PIN_SD, LOW);
  delay(10);
  digitalWrite(CS_PIN_SD, HIGH);
  Serial.println(F("OK"));
  
  // Try SD initialization in isolation
  Serial.println(F("Attempting SD init in isolation..."));
  
  // Reset SPI
  SPI.end();
  delay(100);
  SPI.begin();
  
  // Try multiple speeds
  const char* speedNames[] = {"FULL", "HALF", "QUARTER"};
  uint8_t speeds[] = {SPI_FULL_SPEED, SPI_HALF_SPEED, SPI_QUARTER_SPEED};
  
  for (int i = 0; i < 3; i++) {
    Serial.print(F("Trying "));
    Serial.print(speedNames[i]);
    Serial.print(F(" speed... "));
    
    if (SD.begin(CS_PIN_SD, speeds[i])) {
      Serial.println(F("SUCCESS!"));
      
      // Quick test
      File root = SD.open("/");
      if (root) {
        Serial.println(F("Root directory accessible!"));
        root.close();
        return;
      } else {
        Serial.println(F("Can't open root directory"));
      }
    } else {
      Serial.println(F("FAIL"));
    }
    delay(200);
  }
  
  Serial.println(F("All attempts failed. Check hardware!"));
}

void loop() {
  // Empty loop - all interaction through menu
}