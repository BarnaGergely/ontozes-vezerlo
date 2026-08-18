// Sonoff Basic R2 irrigation control

// The configuration page HTML is embedded in program memory (PROGMEM) as
// a plain string — it is not stored in EEPROM, only the two numeric
// settings are.

#include <Arduino.h>
#include <EEPROM.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>

// ---------------------------------------------------------------------------
// Hardware pins (Sonoff Basic R2)
// ---------------------------------------------------------------------------
const uint8_t RELAY_PIN = 12; // Active HIGH
const uint8_t LED_PIN = 13;   // Active LOW
const uint8_t BUTTON_PIN = 0; // Active LOW, internal pull-up

// ---------------------------------------------------------------------------
// Persistent configuration (stored in EEPROM / emulated flash)
// ---------------------------------------------------------------------------
struct IrrigationConfig {
  uint8_t magic;
  uint16_t intervalMinutes;
  uint16_t durationSeconds;
};

const uint8_t CONFIG_MAGIC = 0xA5;
const uint16_t DEFAULT_INTERVAL_MINUTES = 60;
const uint16_t DEFAULT_DURATION_SECONDS = 5;
const int EEPROM_SIZE = 16;
const int EEPROM_CONFIG_ADDRESS = 0;

IrrigationConfig irrigationConfig;

// ---------------------------------------------------------------------------
// WiFi access point / web server
// ---------------------------------------------------------------------------
const char *AP_SSID = "Ontozo-Vezerlo";
const char *AP_PASSWORD = "ontozo1234";

ESP8266WebServer server(80);

// ---------------------------------------------------------------------------
// Runtime state
// ---------------------------------------------------------------------------
bool configModeActive = false;

unsigned long irrigationCycleStart = 0;
bool relayActive = false;

unsigned long ledCycleStart = 0;
bool ledOn = false;

int lastButtonReading = HIGH;
unsigned long lastDebounceTime = 0;
bool buttonPressHandled = false;
const unsigned long DEBOUNCE_DELAY_MS = 50;

// ---------------------------------------------------------------------------
// Embedded configuration page (placeholders replaced at request time)
// ---------------------------------------------------------------------------
const char HTML_TEMPLATE[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="hu">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>Öntözés vézerlő</title>
  <style>
    body { font-family: sans-serif; max-width: 400px; margin: 40px auto; padding: 0 16px; }
    h1 { font-size: 1.3em; }
    label { display: block; margin-top: 16px; font-weight: bold; }
    input { width: 100%; padding: 8px; margin-top: 4px; box-sizing: border-box; }
    button { margin-top: 20px; padding: 10px; width: 100%; font-size: 1em; }
    .message { margin-top: 16px; padding: 10px; border-radius: 4px; }
    .success { background: #d4edda; color: #155724; }
    .error { background: #f8d7da; color: #721c24; }
    .restart-form { margin-top: 30px; }
    .restart-button { background: #dc3545; color: white; border: none; }
  </style>
</head>
<body>
  <h1>Öntözés vézerlő beállításai</h1>
  %MESSAGE%
  <form action="/save" method="POST">
    <label for="interval">Öntözési időköz (perc)</label>
    <input type="number" id="interval" name="interval" min="1" max="1440" value="%INTERVAL%" required>

    <label for="duration">Öntözés időtartama (masodperc)</label>
    <input type="number" id="duration" name="duration" min="1" max="3600" value="%DURATION%" required>

    <button type="submit">Mentés</button>
  </form>

  <form class="restart-form" action="/restart" method="POST">
    <button type="submit" class="restart-button">Újraindítás</button>
  </form>
</body>
</html>
)rawliteral";

// ---------------------------------------------------------------------------
// Function prototypes
// ---------------------------------------------------------------------------
void initializeHardware();
void loadConfigFromEeprom();
void saveConfigToEeprom();

void updateIrrigationCycle();
void updateStatusLed();
void updateConfigButton();

void toggleConfigMode();
void enterConfigMode();
void exitConfigMode();

String buildConfigPageHtml(const String &message);
void handleRootRequest();
void handleSaveRequest();
void handleRestartRequest();

// ---------------------------------------------------------------------------
// Setup / loop
// ---------------------------------------------------------------------------
void setup() {
  Serial.begin(115200);

  initializeHardware();
  loadConfigFromEeprom();

  server.on("/", HTTP_GET, handleRootRequest);
  server.on("/save", HTTP_POST, handleSaveRequest);
  server.on("/restart", HTTP_POST, handleRestartRequest);

  irrigationCycleStart = millis();
  ledCycleStart = millis();
}

void loop() {
  updateIrrigationCycle();
  updateStatusLed();
  updateConfigButton();

  if (configModeActive) {
    server.handleClient();
  }
}

// ---------------------------------------------------------------------------
// Hardware setup
// ---------------------------------------------------------------------------
void initializeHardware() {
  pinMode(RELAY_PIN, OUTPUT);
  pinMode(LED_PIN, OUTPUT);
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  digitalWrite(RELAY_PIN, LOW);
  digitalWrite(LED_PIN, HIGH); // LED off (active low)
}

// ---------------------------------------------------------------------------
// EEPROM configuration
// ---------------------------------------------------------------------------
void loadConfigFromEeprom() {
  EEPROM.begin(EEPROM_SIZE);
  EEPROM.get(EEPROM_CONFIG_ADDRESS, irrigationConfig);

  if (irrigationConfig.magic != CONFIG_MAGIC) {
    irrigationConfig.magic = CONFIG_MAGIC;
    irrigationConfig.intervalMinutes = DEFAULT_INTERVAL_MINUTES;
    irrigationConfig.durationSeconds = DEFAULT_DURATION_SECONDS;
    saveConfigToEeprom();
  }
}

void saveConfigToEeprom() {
  EEPROM.put(EEPROM_CONFIG_ADDRESS, irrigationConfig);
  EEPROM.commit();
}

// ---------------------------------------------------------------------------
// Irrigation scheduler (non-blocking)
// ---------------------------------------------------------------------------
void updateIrrigationCycle() {
  unsigned long now = millis();
  unsigned long intervalMs = (unsigned long)irrigationConfig.intervalMinutes * 60000UL;
  unsigned long durationMs = (unsigned long)irrigationConfig.durationSeconds * 1000UL;
  unsigned long elapsedInCycle = now - irrigationCycleStart;

  if (elapsedInCycle >= intervalMs) {
    irrigationCycleStart = now;
    elapsedInCycle = 0;
  }

  bool shouldRelayBeOn = elapsedInCycle < durationMs;
  if (shouldRelayBeOn != relayActive) {
    relayActive = shouldRelayBeOn;
    digitalWrite(RELAY_PIN, relayActive ? HIGH : LOW);
  }
}

// ---------------------------------------------------------------------------
// Status LED (non-blocking)
// ---------------------------------------------------------------------------
void updateStatusLed() {
  unsigned long now = millis();
  unsigned long periodMs = configModeActive ? 2000UL : 5000UL;
  unsigned long onDurationMs = configModeActive ? 500UL : 200UL;
  unsigned long elapsedInCycle = now - ledCycleStart;

  if (elapsedInCycle >= periodMs) {
    ledCycleStart = now;
    elapsedInCycle = 0;
  }

  bool shouldLedBeOn = elapsedInCycle < onDurationMs;
  if (shouldLedBeOn != ledOn) {
    ledOn = shouldLedBeOn;
    digitalWrite(LED_PIN, ledOn ? LOW : HIGH); // active low
  }
}

// ---------------------------------------------------------------------------
// Onboard button (debounced, toggles configuration mode on press)
// ---------------------------------------------------------------------------
void updateConfigButton() {
  int reading = digitalRead(BUTTON_PIN);

  if (reading != lastButtonReading) {
    lastDebounceTime = millis();
  }

  if ((millis() - lastDebounceTime) > DEBOUNCE_DELAY_MS) {
    if (reading == LOW && !buttonPressHandled) {
      buttonPressHandled = true;
      toggleConfigMode();
    } else if (reading == HIGH) {
      buttonPressHandled = false;
    }
  }

  lastButtonReading = reading;
}

// ---------------------------------------------------------------------------
// Configuration mode (WiFi access point + web server)
// ---------------------------------------------------------------------------
void toggleConfigMode() {
  configModeActive = !configModeActive;

  if (configModeActive) {
    enterConfigMode();
  } else {
    exitConfigMode();
  }
}

void enterConfigMode() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASSWORD);
  server.begin();

  Serial.print("Config mode ON, AP IP: ");
  Serial.println(WiFi.softAPIP());
}

void exitConfigMode() {
  server.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);

  Serial.println("Config mode OFF");
}

// ---------------------------------------------------------------------------
// Web page rendering and request handlers
// ---------------------------------------------------------------------------
String buildConfigPageHtml(const String &message) {
  String page = FPSTR(HTML_TEMPLATE);
  page.replace("%MESSAGE%", message);
  page.replace("%INTERVAL%", String(irrigationConfig.intervalMinutes));
  page.replace("%DURATION%", String(irrigationConfig.durationSeconds));
  return page;
}

void handleRootRequest() {
  server.send(200, "text/html; charset=utf-8", buildConfigPageHtml(""));
}

void handleSaveRequest() {
  long newInterval = server.hasArg("interval") ? server.arg("interval").toInt() : 0;
  long newDuration = server.hasArg("duration") ? server.arg("duration").toInt() : 0;

  bool isValid = (newInterval >= 1 && newInterval <= 1440) &&
                 (newDuration >= 1 && newDuration <= 3600);

  String message;
  if (isValid) {
    irrigationConfig.intervalMinutes = (uint16_t)newInterval;
    irrigationConfig.durationSeconds = (uint16_t)newDuration;
    saveConfigToEeprom();
    message = "<div class=\"message success\">Mentes sikeres! Az uj ertekek azonnal aktivak.</div>";
  } else {
    message = "<div class=\"message error\">Ervenytelen ertek(ek). 1-1440 kozotti percet "
               "es 1-3600 kozotti masodpercet adj meg.</div>";
  }

  server.send(200, "text/html; charset=utf-8", buildConfigPageHtml(message));
}

void handleRestartRequest() {
  server.send(200, "text/html; charset=utf-8",
              "<html><body><p>Ujraindul az eszkoz...</p></body></html>");
  delay(500);
  ESP.restart();
}