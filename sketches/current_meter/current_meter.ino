// Standalone firmware for the Mini Current Meter board (ESP32-C3, INA228 sensor, SSD1306 screen).
// Shows current, voltage, power, mAh, Wh, time and battery level. It also logs current and voltage to
// its own flash, and has a web page for the logs that works while WiFi is on.
//
// The button is behind the small hole in the front:
//   short press   start a new log, with mAh, Wh and the time from zero
//   hold 2 s      turn WiFi on or off
//   hold 5 s      zero calibration, with nothing connected to the input
//   hold 10 s     erase the zero calibration
//
// Board:     ESP32C3 Dev Module, with USB CDC On Boot enabled
// Libraries: Adafruit SSD1306 (it also installs Adafruit GFX and Adafruit BusIO)

#include <Adafruit_SSD1306.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <Wire.h>
#include <esp_partition.h>
#include <esp_rom_crc.h>
#include <esp_timer.h>

#include "page.h"

// ===== Board =====

const int SDA_PIN = 8;
const int SCL_PIN = 7;
const int BUTTON_PIN = 9;   // low while pressed
const int SUPPLY_PIN = 3;   // half of the battery voltage, or of the USB voltage when plugged in

float shuntOhms = 0.005;    // a 5 mOhm part. Each board's measured value is saved on its chip.
const float MAX_AMPS = 10;  // the board's limits, from its README
const float MAX_VOLTS = 35;

Adafruit_SSD1306 screen(128, 64, &Wire, -1);
Preferences settings;

// ===== INA228 sensor =====

struct Reading {
  float amps = 0;
  float volts = 0;
};

const uint8_t SENSOR_ADDRESS = 0x40;

const uint8_t REG_CONFIG = 0x00;
const uint8_t REG_ADC_CONFIG = 0x01;
const uint8_t REG_SHUNT_CAL = 0x02;
const uint8_t REG_SHUNT_TEMPCO = 0x03;
const uint8_t REG_VOLTAGE = 0x05;
const uint8_t REG_CURRENT = 0x07;
const uint8_t REG_STATUS = 0x0B;

// Step sizes for the sensor's +-163.84 mV range. The shunt's step is 62.5 uA with 5 mOhm.
const float SHUNT_VOLTS_PER_STEP = 312.5e-9;
const float VOLTS_PER_STEP = 195.3125e-6;

// Measure current for 4120 us, voltage for 1052 us and temperature for 150 us, and average 64 rounds.
// That gives a new reading every 0.34 s.
const uint16_t ADC_SETTINGS = 0xF << 12 | 5 << 9 | 7 << 6 | 2 << 3 | 3;

void writeRegister(uint8_t reg, uint16_t value) {
  Wire.beginTransmission(SENSOR_ADDRESS);
  Wire.write(reg);
  Wire.write(highByte(value));
  Wire.write(lowByte(value));
  Wire.endTransmission();
}

// Returns false if the sensor doesn't answer.
bool readRegister(uint8_t reg, uint8_t bytes, uint32_t &value) {
  Wire.beginTransmission(SENSOR_ADDRESS);
  Wire.write(reg);
  Wire.endTransmission(false);
  if (Wire.requestFrom(SENSOR_ADDRESS, bytes) != bytes) return false;

  value = 0;
  while (Wire.available()) value = value << 8 | Wire.read();
  return true;
}

bool startSensor() {
  Wire.beginTransmission(SENSOR_ADDRESS);
  if (Wire.endTransmission() != 0) return false;

  writeRegister(REG_CONFIG, 1 << 5);    // +-163.84 mV range, and correct for the shunt's temperature
  writeRegister(REG_SHUNT_CAL, lroundf(13107.2e6 * SHUNT_VOLTS_PER_STEP));
  writeRegister(REG_SHUNT_TEMPCO, 50);  // the shunt's drift, in ppm per degree C
  writeRegister(REG_ADC_CONFIG, ADC_SETTINGS);
  return true;
}

// Fetches a reading. Returns false if the sensor hasn't finished a new one yet.
bool newReading(Reading &reading) {
  const uint32_t READY = 1 << 1;
  uint32_t status, current, voltage;
  if (!readRegister(REG_STATUS, 2, status) || !(status & READY)) return false;
  if (!readRegister(REG_CURRENT, 3, current) || !readRegister(REG_VOLTAGE, 3, voltage)) return false;

  // Both are 20-bit numbers at the top of 24 bits. The current is signed.
  reading.amps = ((int32_t)(current << 8) >> 12) * SHUNT_VOLTS_PER_STEP / shuntOhms;
  reading.volts = (voltage >> 4) * VOLTS_PER_STEP;
  return true;
}

// Waits for the next reading. Returns false if there is none within a second.
bool waitForReading(Reading &reading) {
  for (unsigned long start = millis(); millis() - start < 1000; delay(5)) {
    if (newReading(reading)) return true;
  }
  return false;
}

// ===== Log =====
// Saves the average of every second to the flash space that Arduino sets aside for files. The space is
// used in blocks of 4 KB, the smallest part of the flash that can be erased. When they are all used, the
// oldest block makes room for the new one. At one entry per second, that is after about 2 days.

const int BLOCK_BYTES = 4096;
const uint32_t NO_DATE = 0xFFFFFFFF;  // unused flash, so that the date can be filled in later

const esp_partition_t *logFlash = nullptr;

// The start of a block
struct LogBlock {
  uint32_t order;        // counts up with every block, to find the newest one after a restart
  uint32_t log;          // the number of the log it belongs to
  uint32_t logStart;     // when that log started, in seconds since power-on
  uint32_t firstSecond;  // when its first entry was, in seconds since the log started
  uint32_t interval;     // seconds between entries
  uint32_t check;        // checksum of the numbers above. It is wrong in a block that was never used.
  uint32_t date;         // when the log started, in Unix time, or NO_DATE

  uint32_t checksum() const {
    return esp_rom_crc32_le(0, (const uint8_t *)this, offsetof(LogBlock, check));
  }

  // Returns false if the block was never used.
  bool read(int index) {
    esp_partition_read(logFlash, index * BLOCK_BYTES, this, sizeof(*this));
    return check == checksum();
  }
};

struct LogEntry {
  float amps;  // not a number where nothing was saved, because unused flash reads as all ones
  float volts;
};

const int BLOCK_ENTRIES = (BLOCK_BYTES - sizeof(LogBlock)) / sizeof(LogEntry);

int blockCount = 0;
int newestIndex = -1;
LogBlock newest = {};

uint32_t logNumber = 1;
uint32_t firstLog = 1;       // the first one since power-on
uint32_t logStart = 0;       // secondsUp()
uint32_t logInterval = 1;    // seconds between entries. Start a new log to change it.
uint32_t powerOnDate = 0;    // in Unix time, or 0 until the web page has told the time
uint32_t latestDate = 0;     // the best guess at it so far
int timesTold = 0;

// The entry that is being averaged
uint32_t entrySecond = 0;    // since the log started
double entryAmps = 0;
double entryVolts = 0;
int entryCount = 0;

// Seconds since power-on. Unlike millis(), it doesn't start over after 50 days.
uint32_t secondsUp() {
  return esp_timer_get_time() / 1000000;
}

// Finds the newest block, to carry on after it.
void openLog() {
  logFlash = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, nullptr);
  if (logFlash) blockCount = logFlash->size / BLOCK_BYTES;

  for (int i = 0; i < blockCount; i++) {
    LogBlock block;
    if (block.read(i) && block.order > newest.order) {
      newest = block;
      newestIndex = i;
    }
  }
  firstLog = newest.log + 1;
}

void startBlock(uint32_t firstSecond) {
  newestIndex = (newestIndex + 1) % blockCount;
  newest.order++;
  newest.log = logNumber;
  newest.logStart = logStart;
  newest.firstSecond = firstSecond;
  newest.interval = logInterval;
  newest.check = newest.checksum();
  newest.date = powerOnDate ? powerOnDate + logStart : NO_DATE;
  esp_partition_erase_range(logFlash, newestIndex * BLOCK_BYTES, BLOCK_BYTES);
  esp_partition_write(logFlash, newestIndex * BLOCK_BYTES, &newest, sizeof(newest));
}

void saveEntry() {
  if (blockCount == 0 || entryCount == 0) return;

  LogEntry entry = {(float)(entryAmps / entryCount), (float)(entryVolts / entryCount)};
  entryAmps = entryVolts = entryCount = 0;

  uint32_t position = (entrySecond - newest.firstSecond) / logInterval;
  if (newest.log != logNumber || position >= BLOCK_ENTRIES) {
    startBlock(entrySecond);
    position = 0;
  }
  esp_partition_write(logFlash, newestIndex * BLOCK_BYTES + sizeof(LogBlock) + position * sizeof(LogEntry),
                      &entry, sizeof(entry));
}

void addToLog(float a, float v) {
  uint32_t second = secondsUp() - logStart;
  second -= second % logInterval;
  if (second != entrySecond) saveEntry();
  entrySecond = second;
  entryAmps += a;
  entryVolts += v;
  entryCount++;
}

void startLog() {
  saveEntry();
  logNumber = newest.log + 1;
  logStart = secondsUp();
}

// The board has no clock, so the web page tells it the time. A request can arrive late, such as from a phone
// that was asleep, but never early. So this goes by the latest of 5, and then dates every log since power-on.
void setDate(uint32_t now) {
  if (powerOnDate || now < 1700000000) return;
  latestDate = max(latestDate, now - secondsUp());
  if (++timesTold < 5) return;
  powerOnDate = latestDate;

  for (int i = 0; i < blockCount; i++) {
    LogBlock block;
    if (!block.read(i) || block.log < firstLog) continue;
    uint32_t date = powerOnDate + block.logStart;
    esp_partition_write(logFlash, i * BLOCK_BYTES + offsetof(LogBlock, date), &date, sizeof(date));
  }
}

// ===== Measurements =====

// Averages up to 8 readings while they hold steady, and starts again when one jumps.
struct Average {
  float value = 0;
  int count = 0;

  void add(float x, float jump) {
    if (fabsf(x - value) > jump) count = 0;
    if (count < 8) count++;
    value += (x - value) / count;
  }
};

Average amps;
Average volts;
Average supply;

Reading zero;  // what the sensor reads with nothing connected

double mAh = 0;
double Wh = 0;
unsigned long lastReading = 0;  // millis()

void resetTotals() {
  mAh = 0;
  Wh = 0;
  startLog();
}

void addReading(const Reading &reading) {
  float a = reading.amps - zero.amps;
  float v = reading.volts - zero.volts;

  unsigned long now = millis();
  double hours = (now - lastReading) / 3600000.0;
  lastReading = now;
  mAh += a * 1000 * hours;
  Wh += a * v * hours;

  amps.add(a, 0.0003 + 0.002 * fabsf(a));
  volts.add(v, 0.005 + 0.001 * fabsf(v));
  addToLog(a, v);
}

void measure() {
  Reading reading;
  if (newReading(reading)) addReading(reading);
}

// Leaves out the time that a message was on the screen, and any readings from before the zero changed.
void resumeReadings() {
  amps.count = 0;
  volts.count = 0;
  lastReading = millis();
}

// ===== WiFi =====
// Off until the button turns it on. The meter joins your WiFi once you have picked it on the web page.
// Before that, or if it can't join, it makes its own hotspot.

const unsigned long JOIN_MS = 15000;

WebServer server(80);
char meterName[] = "meter-00";  // ends with the last byte of the chip's address, to tell boards apart

bool wifiOn = false;
bool hotspot = false;
bool joined = false;
bool wifiChanged = false;       // a network was picked on the web page
unsigned long joiningSince = 0;  // millis()

// Random, so that it isn't in this code. The screen shows it.
String hotspotPassword() {
  String password = settings.getString("hotspot_pass");
  if (password == "") {
    password = String(10000000 + esp_random() % 90000000);
    settings.putString("hotspot_pass", password);
  }
  return password;
}

void startHotspot() {
  hotspot = true;
  WiFi.mode(WIFI_AP);
  WiFi.softAP(meterName, hotspotPassword());
  WiFi.scanNetworks(true);  // before a phone joins, because a scan can interrupt the hotspot
}

void startWifi() {
  wifiOn = true;
  joined = false;
  joiningSince = millis();

  WiFi.setHostname(meterName);
  String name = settings.getString("wifi_name");
  if (name == "") {
    startHotspot();
  } else {
    WiFi.mode(WIFI_STA);
    WiFi.begin(name, settings.getString("wifi_password"));
  }
  MDNS.begin(meterName);  // makes http://meter-00.local work
  server.begin();
}

void stopWifi() {
  wifiOn = false;
  hotspot = false;
  server.stop();
  MDNS.end();
  WiFi.mode(WIFI_OFF);
}

void checkWifi() {
  if (!wifiOn) return;

  if (WiFi.status() == WL_CONNECTED) joined = true;
  if (!joined && !hotspot && millis() - joiningSince > JOIN_MS) startHotspot();

  server.handleClient();

  if (wifiChanged) {
    wifiChanged = false;
    delay(500);  // lets the page get its answer first
    stopWifi();
    startWifi();
  }
}

String wifiAddress() {
  if (hotspot) return WiFi.softAPIP().toString();
  if (WiFi.status() == WL_CONNECTED) return WiFi.localIP().toString();
  return "Joining WiFi...";
}

// ===== Screen =====

// Like String(value, decimals), but never "-0.00".
String numberText(double value, int decimals) {
  String text(value, decimals);
  if (text.startsWith("-") && text.toFloat() == 0) text.remove(0, 1);
  return text;
}

// Shows a value in mA or A, mV or V, mW or W. It goes up at 2 and back down at 1.5, so it doesn't flicker.
struct Unit {
  const char *milliName;
  int milliDecimals;
  bool milli = true;

  void pick(float value) {
    if (fabsf(value) >= 2) milli = false;
    if (fabsf(value) < 1.5) milli = true;
  }

  String number(float value) const {
    return milli ? numberText(value * 1000, milliDecimals) : numberText(value, 3);
  }

  const char *name() const {
    return milli ? milliName : milliName + 1;  // without the "m"
  }
};

Unit ampUnit{"mA", 2};
Unit voltUnit{"mV", 1};
Unit wattUnit{"mW", 2};

// Drops decimals as the number grows: 1.234, 12.34, 123.4, 1234
String totalText(double value, int decimals) {
  for (double size = fabs(value); size >= 10 && decimals > 0; size /= 10) decimals--;
  return numberText(value, decimals);
}

String timeText(unsigned long seconds) {
  char text[16];
  snprintf(text, sizeof(text), "%lu:%02lu:%02lu", seconds / 3600, seconds / 60 % 60, seconds % 60);
  return text;
}

// Prints text that ends at x. Each character is 6 pixels wide, times the size.
void printRight(int x, int y, int size, const String &text) {
  screen.setTextSize(size);
  screen.setCursor(x - (int)text.length() * 6 * size, y);
  screen.print(text);
}

void printCentered(int y, int size, const String &text) {
  printRight(64 + text.length() * 3 * size, y, size, text);
}

void showMessage(const String &top, const String &big, const String &bottom) {
  screen.clearDisplay();
  printCentered(6, 1, top);
  printCentered(25, 2, big);
  printCentered(50, 1, bottom);
  screen.display();
}

void drawLarge(int y, const String &number, const char *unit) {
  printRight(100, y, 2, number);
  screen.setCursor(104, y);
  screen.print(unit);
}

void drawBattery(int x, int y) {
  // Plugged in, the board runs from USB and can't see the battery.
  if (supply.value > 4.35) {
    screen.setCursor(x, y);
    screen.print("USB");
    return;
  }

  int percent = constrain((supply.value - 3.55) * 200, 0, 100);
  screen.drawRect(x, y, 14, 7, SSD1306_WHITE);
  screen.fillRect(x + 14, y + 2, 1, 3, SSD1306_WHITE);
  screen.fillRect(x + 2, y + 2, percent / 10, 3, SSD1306_WHITE);
  screen.setCursor(x + 19, y);
  screen.print(numberText(supply.value, 2) + " V");
}

void drawWarning(int y) {
  String text;
  if (fabsf(amps.value) > MAX_AMPS) text = "OVER " + String(MAX_AMPS, 0) + " A";
  else if (volts.value > MAX_VOLTS) text = "OVER " + String(MAX_VOLTS, 0) + " V";
  else if (supply.value < 3.5) text = "LOW BATTERY";
  else return;

  int width = text.length() * 6;
  screen.fillRect(127 - width, y - 1, width + 1, 9, SSD1306_WHITE);
  screen.setTextColor(SSD1306_BLACK);
  printRight(128, y, 1, text);
  screen.setTextColor(SSD1306_WHITE);
}

void showReadings() {
  float watts = amps.value * volts.value;
  ampUnit.pick(amps.value);
  voltUnit.pick(volts.value);
  wattUnit.pick(watts);

  screen.clearDisplay();
  drawLarge(0, ampUnit.number(amps.value), ampUnit.name());
  drawLarge(18, voltUnit.number(volts.value), voltUnit.name());

  screen.setTextSize(1);
  screen.setCursor(0, 37);
  screen.print(wattUnit.number(watts) + " " + wattUnit.name());
  printRight(128, 37, 1, timeText(secondsUp() - logStart));

  screen.setCursor(0, 47);
  screen.print(totalText(mAh, 3) + " mAh");
  printRight(128, 47, 1, totalText(Wh, 4) + " Wh");

  if (wifiOn) {
    screen.setCursor(0, 56);
    screen.print(wifiAddress());
  } else {
    drawBattery(0, 56);
  }
  drawWarning(56);
  screen.display();
}

// How to join the hotspot, until a phone or PC has done so.
void showHotspot() {
  showMessage("Password for " + String(meterName), hotspotPassword(), "Open " + wifiAddress());
}

// ===== Zero calibration =====
// This is the original firmware's method, with the same saved names. With nothing connected, it
// averages the readings for about 3 seconds, saves the result, and subtracts it from then on.

void loadCalibration() {
  zero.amps = settings.getFloat("current_offset", 0);
  zero.volts = settings.getFloat("voltage_offset", 0);
  shuntOhms = settings.getFloat("shunt_ohms", shuntOhms);
}

void calibrate() {
  showMessage("Leave the input open", "CALIBRATE", "Measuring...");
  writeRegister(REG_ADC_CONFIG, ADC_SETTINGS);  // drop the reading in progress

  const int COUNT = 10;
  Reading average;
  for (int i = 0; i < COUNT; i++) {
    Reading reading;
    if (!waitForReading(reading)) return;
    average.amps += reading.amps / COUNT;
    average.volts += reading.volts / COUNT;
  }

  // The sensor's own error is well under 1 mA and 50 mV. More than that means something is connected.
  if (fabsf(average.amps) > 0.001 || fabsf(average.volts) > 0.05) {
    showMessage("Not calibrated", "NOT ZERO", "Disconnect the input");
  } else {
    zero = average;
    settings.putFloat("current_offset", zero.amps);
    settings.putFloat("voltage_offset", zero.volts);
    showMessage("Calibrated", "SAVED", numberText(zero.amps * 1000, 3) + " mA " + numberText(zero.volts * 1000, 1) + " mV");
  }
  delay(2500);
  resumeReadings();
}

// Keeps the shunt value, because measuring it again takes a multimeter.
void eraseSettings() {
  settings.remove("current_offset");
  settings.remove("voltage_offset");
  loadCalibration();
  showMessage("", "ERASED", "");
  delay(1500);
  resumeReadings();
}

// ===== Shunt value =====
// Each board's shunt is slightly off, so its measured value is saved on the chip. To set it, send it
// in milliohms over USB, such as 4.94. Sending anything else only replies with the value in use.
// The web page can set it too.

// Returns false if the value can't be right.
bool saveShunt(float milliohms) {
  if (!(milliohms > 4.5 && milliohms < 5.5)) return false;
  settings.putFloat("shunt_ohms", milliohms / 1000);
  loadCalibration();
  return true;
}

void checkSerial() {
  if (!Serial.available()) return;

  saveShunt(Serial.readStringUntil('\n').toFloat());
  Serial.println("Shunt: " + String(shuntOhms * 1000, 3) + " mOhm");
}

// ===== Web page =====
// The page is in page.h. It asks for /now every second, and for /logs, /log and /networks when it needs them.

struct FullBlock {
  LogBlock start;
  LogEntry entries[BLOCK_ENTRIES];
};
FullBlock fullBlock;

String jsonText(String text) {
  text.replace("\\", "\\\\");
  text.replace("\"", "\\\"");
  for (char &c : text) {
    if ((uint8_t)c < ' ') c = '?';  // JSON can't have control characters, but the name of a network can
  }
  return "\"" + text + "\"";
}

// Sends the readings and settings.
void sendNow() {
  if (server.hasArg("time")) setDate(strtoul(server.arg("time").c_str(), nullptr, 10));

  String text = "{\"name\":" + jsonText(meterName);
  text += ",\"amps\":" + String(amps.value, 6);
  text += ",\"volts\":" + String(volts.value, 4);
  text += ",\"mAh\":" + String(mAh, 4);
  text += ",\"Wh\":" + String(Wh, 5);
  text += ",\"seconds\":" + String(secondsUp() - logStart);
  text += ",\"dated\":" + String(powerOnDate ? "true" : "false");
  text += ",\"supply\":" + String(supply.value, 2);
  text += ",\"log\":" + String(logNumber);
  text += ",\"interval\":" + String(logInterval);
  text += ",\"shunt\":" + String(shuntOhms * 1000, 3);
  text += ",\"wifi\":" + jsonText(settings.getString("wifi_name")) + "}";
  server.send(200, "application/json", text);
}

// Sends the log number, date, first second and last second of every block, oldest first.
void sendLogList() {
  String text = "[";
  for (int i = 1; i <= blockCount; i++) {
    int index = (newestIndex + i) % blockCount;
    if (!fullBlock.start.read(index)) continue;

    esp_partition_read(logFlash, index * BLOCK_BYTES, &fullBlock, sizeof(fullBlock));
    int used = BLOCK_ENTRIES;
    while (used > 0 && isnan(fullBlock.entries[used - 1].amps)) used--;

    const LogBlock &block = fullBlock.start;
    if (text.length() > 1) text += ",";
    text += "[" + String(block.log) + "," + String(block.date == NO_DATE ? 0 : block.date) + ","
            + String(block.firstSecond) + "," + String(block.firstSecond + used * block.interval) + "]";
  }
  server.send(200, "application/json", text + "]");
}

// Sends the blocks of one log, just as they are in the flash. The page turns them into graphs and CSV.
void sendLog() {
  uint32_t log = strtoul(server.arg("number").c_str(), nullptr, 10);
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "application/octet-stream", "");

  int oldest = newestIndex + 1;
  for (int i = 0; i < blockCount && server.client().connected(); i++) {
    int index = (oldest + i) % blockCount;
    if (!fullBlock.start.read(index) || fullBlock.start.log != log) continue;

    esp_partition_read(logFlash, index * BLOCK_BYTES, &fullBlock, sizeof(fullBlock));
    server.sendContent((const char *)&fullBlock, sizeof(fullBlock));
    measure();  // sending a long log takes a few seconds
  }
  server.sendContent("");
}

void saveSettings() {
  uint32_t interval = server.arg("interval").toInt();
  if (interval < 1 || interval > 3600) {
    server.send(400, "text/plain", "The log interval has to be from 1 to 3600 seconds.");
    return;
  }
  if (!saveShunt(server.arg("shunt").toFloat())) {
    server.send(400, "text/plain", "The shunt value has to be between 4.5 and 5.5 mOhm.");
    return;
  }
  if (interval != logInterval) {
    settings.putUInt("log_interval", interval);
    resetTotals();
    logInterval = interval;
  }

  server.send(200, "text/plain", "Saved.");
}

// Sends the name, signal in dBm and whether it's open for every network in range, or null during a scan.
void sendNetworks() {
  int count = WiFi.scanComplete();
  if (count == WIFI_SCAN_FAILED || server.hasArg("again")) {
    count = WiFi.scanNetworks(true);  // in the background, so the meter keeps measuring
  }

  String text = "null";
  if (count >= 0) {
    text = "[";
    for (int i = 0; i < count; i++) {
      if (i > 0) text += ",";
      text += "[" + jsonText(WiFi.SSID(i)) + "," + String(WiFi.RSSI(i)) + ","
              + (WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "true" : "false") + "]";
    }
    text += "]";
  }
  server.send(200, "application/json", text);
}

// Saves which network to join, and joins it.
void saveWifi() {
  String name = server.arg("wifi_name");
  String password = server.arg("wifi_password");
  if (name != settings.getString("wifi_name") || password != "") {  // otherwise keep the saved password
    settings.putString("wifi_name", name);
    settings.putString("wifi_password", password);
  }
  wifiChanged = true;
  if (name == "") server.send(200, "text/plain", "The meter is going back to its own hotspot.");
  else server.send(200, "text/plain", "The meter is joining " + name + " now. Its new address will be on its screen.");
}

void setupPage() {
  server.on("/", [] { server.send_P(200, "text/html", PAGE); });
  server.on("/now", sendNow);
  server.on("/logs", sendLogList);
  server.on("/log", sendLog);
  server.on("/new", HTTP_POST, [] {
    resetTotals();
    sendNow();
  });
  server.on("/settings", HTTP_POST, saveSettings);
  server.on("/networks", sendNetworks);
  server.on("/wifi", HTTP_POST, saveWifi);
}

// ===== Button =====

const unsigned long SHOW_HOLD_MS = 1000;
const unsigned long CALIBRATE_MS = 5000;
const unsigned long ERASE_MS = 10000;

// Acts when the button is let go. Returns how long it has been held so far, or 0 if it's up.
unsigned long checkButton() {
  static bool wasDown = false;
  static unsigned long pressedAt = 0;

  bool down = digitalRead(BUTTON_PIN) == LOW;
  if (down && !wasDown) pressedAt = millis();
  unsigned long held = millis() - pressedAt;

  if (!down && wasDown) {
    if (held >= ERASE_MS) eraseSettings();
    else if (held >= CALIBRATE_MS) calibrate();
    else if (held >= SHOW_HOLD_MS) wifiOn ? stopWifi() : startWifi();
    else if (held > 50) resetTotals();  // shorter is contact bounce
  }
  wasDown = down;
  return down ? held : 0;
}

void showHold(unsigned long held) {
  if (held < CALIBRATE_MS) {
    showMessage("Let go now to turn", wifiOn ? "WIFI OFF" : "WIFI ON", "Calibrate in " + String((CALIBRATE_MS - held) / 1000 + 1));
  } else if (held < ERASE_MS) {
    showMessage("Let go now to", "CALIBRATE", "Erase in " + String((ERASE_MS - held) / 1000 + 1));
  } else {
    showMessage("Let go now to", "ERASE", "the zero calibration");
  }
}

// ===== Main =====

void setup() {
  setCpuFrequencyMhz(80);  // the least that WiFi needs, and easier on the battery
  Serial.begin(115200);
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  // An upload can leave the radio on, and its heat shifts the current reading. This turns it off.
  WiFi.persistent(false);  // the WiFi details are saved with our own settings
  WiFi.mode(WIFI_STA);
  WiFi.mode(WIFI_OFF);

  Wire.begin(SDA_PIN, SCL_PIN);
  screen.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  screen.setTextColor(SSD1306_WHITE);

  settings.begin("storage");
  loadCalibration();
  logInterval = settings.getUInt("log_interval", 1);
  openLog();

  snprintf(meterName, sizeof(meterName), "meter-%02x", (uint8_t)(ESP.getEfuseMac() >> 40));
  setupPage();

  while (!startSensor()) {
    showMessage("INA228 sensor", "NO ANSWER", "Trying again...");
    delay(1000);
  }
  lastReading = millis();
  resetTotals();
}

void loop() {
  measure();
  checkWifi();
  checkSerial();
  unsigned long held = checkButton();

  static unsigned long drawnAt = 0;
  if (millis() - drawnAt >= 200) {
    drawnAt = millis();
    supply.add(analogReadMilliVolts(SUPPLY_PIN) * 2 / 1000.0, 0.15);

    if (held > SHOW_HOLD_MS) showHold(held);
    else if (millis() - lastReading > 2000) showMessage("INA228 sensor", "NO READING", "");
    else if (hotspot && WiFi.softAPgetStationNum() == 0) showHotspot();
    else showReadings();
  }
  delay(5);
}
