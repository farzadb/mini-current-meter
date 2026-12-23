// Standalone firmware for the Mini Current Meter board (ESP32-C3, INA228 sensor, SSD1306 screen).
// Shows current, voltage, power, mAh, Wh, time and battery level. No WiFi.
//
// The button is behind the small hole in the front:
//   short press   start mAh, Wh and the time from zero
//   hold 5 s      zero calibration, with nothing connected to the input
//   hold 10 s     erase the zero calibration
//
// Board:     ESP32C3 Dev Module, with USB CDC On Boot enabled
// Libraries: Adafruit SSD1306 (it also installs Adafruit GFX and Adafruit BusIO)

#include <Adafruit_SSD1306.h>
#include <Preferences.h>
#include <Wire.h>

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
unsigned long totalsStart = 0;  // millis()
unsigned long lastReading = 0;  // millis()

void resetTotals() {
  mAh = 0;
  Wh = 0;
  totalsStart = millis();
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
}

// Leaves out the time that a message was on the screen, and any readings from before the zero changed.
void resumeReadings() {
  amps.count = 0;
  volts.count = 0;
  lastReading = millis();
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
  printRight(128, 37, 1, timeText((millis() - totalsStart) / 1000));

  screen.setCursor(0, 47);
  screen.print(totalText(mAh, 3) + " mAh");
  printRight(128, 47, 1, totalText(Wh, 4) + " Wh");

  drawBattery(0, 56);
  drawWarning(56);
  screen.display();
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

void checkSerial() {
  if (!Serial.available()) return;

  float milliohms = Serial.readStringUntil('\n').toFloat();
  if (milliohms > 4.5 && milliohms < 5.5) {
    settings.putFloat("shunt_ohms", milliohms / 1000);
    loadCalibration();
  }
  Serial.println("Shunt: " + String(shuntOhms * 1000, 3) + " mOhm");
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
    else if (held < SHOW_HOLD_MS && held > 50) resetTotals();  // shorter is contact bounce
  }
  wasDown = down;
  return down ? held : 0;
}

void showHold(unsigned long held) {
  if (held < CALIBRATE_MS) {
    showMessage("Keep holding to", "CALIBRATE", String((CALIBRATE_MS - held) / 1000 + 1));
  } else if (held < ERASE_MS) {
    showMessage("Let go now to", "CALIBRATE", "Erase in " + String((ERASE_MS - held) / 1000 + 1));
  } else {
    showMessage("Let go now to", "ERASE", "the zero calibration");
  }
}

// ===== Main =====

void setup() {
  setCpuFrequencyMhz(80);  // plenty without WiFi, and easier on the battery
  Serial.begin(115200);
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  Wire.begin(SDA_PIN, SCL_PIN);
  screen.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  screen.setTextColor(SSD1306_WHITE);

  settings.begin("storage");
  loadCalibration();

  while (!startSensor()) {
    showMessage("INA228 sensor", "NO ANSWER", "Trying again...");
    delay(1000);
  }
  lastReading = millis();
  resetTotals();
}

void loop() {
  Reading reading;
  if (newReading(reading)) addReading(reading);

  checkSerial();
  unsigned long held = checkButton();

  static unsigned long drawnAt = 0;
  if (millis() - drawnAt >= 200) {
    drawnAt = millis();
    supply.add(analogReadMilliVolts(SUPPLY_PIN) * 2 / 1000.0, 0.15);

    if (held > SHOW_HOLD_MS) showHold(held);
    else if (millis() - lastReading > 2000) showMessage("INA228 sensor", "NO READING", "");
    else showReadings();
  }
  delay(5);
}
