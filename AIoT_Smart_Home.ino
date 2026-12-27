
#include <Wire.h>
#include <SPI.h>
#include <MFRC522.h>
#include <ESP32Servo.h>
#include <DHT.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SH110X.h>

// ========== PIN CONFIGURATION ==========

#define SS_PIN 5
#define RST_PIN 13

#define SERVO_PIN 17

#define PIR_PIN 27
#define LDR_PIN 32
#define DHT_PIN 4

#define BUZZER_PIN 25

#define RED_LED 2
#define GREEN_LED 15

#define RELAY1 16
#define RELAY2 26
#define RELAY3 33
#define RELAY4 14

#define BUTTON_PIN 34

// ========== SETTINGS ==========

#define DHTTYPE DHT22

#define RELAY_ON LOW
#define RELAY_OFF HIGH

#define DARK_STATE HIGH

// ========== OBJECTS ==========

MFRC522 rfid(SS_PIN, RST_PIN);
Servo doorServo;
DHT dht(DHT_PIN, DHTTYPE);

Adafruit_SH1106G display(128, 64, &Wire, -1);

// ========== VARIABLES ==========

float temperature = NAN;
float humidity = NAN;

bool oledAvailable = false;
bool automationStarted = false;
bool doorOpen = false;
bool sleepMode = false;

unsigned long doorOpenTime = 0;
unsigned long lastDHTRead = 0;
unsigned long lastDisplayUpdate = 0;

int lastButtonReading = HIGH;
int buttonState = HIGH;

unsigned long lastDebounceTime = 0;
const unsigned long debounceDelay = 50;

// Authorized RFID Cards

byte card1[] = {0x3E, 0xBE, 0x0A, 0x05};
byte card2[] = {0x9B, 0x10, 0xE7, 0x00};

// ========== OLED FUNCTION ==========

void updateOLED(
  bool motion,
  bool dark,
  bool light1,
  bool light2,
  bool light3
) {

  if (!oledAvailable) return;

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SH110X_WHITE);

  display.setCursor(0, 0);
  display.println("SMART HOME SYSTEM");

  display.setCursor(0, 10);
  display.print("Motion: ");
  display.println(motion ? "DETECTED" : "NO");

  display.setCursor(0, 20);
  display.print("Room: ");
  display.println(dark ? "DARK" : "BRIGHT");

  display.setCursor(0, 30);
  display.print("Temp: ");

  if (isnan(temperature)) {
    display.println("--");
  } else {
    display.print(temperature, 1);
    display.println(" C");
  }

  display.setCursor(0, 40);
  display.print("Humidity: ");

  if (isnan(humidity)) {
    display.println("--");
  } else {
    display.print(humidity, 1);
    display.println("%");
  }

  display.setCursor(0, 53);
  display.print("1:");
  display.print(light1 ? "ON " : "OFF");

  display.print(" 2:");
  display.print(light2 ? "ON " : "OFF");

  display.print(" 3:");
  display.print(light3 ? "ON" : "OFF");

  display.display();
}

// ========== RFID CHECK ==========

bool authorizedCard() {

  if (rfid.uid.size != 4) {
    return false;
  }

  bool match1 = true;
  bool match2 = true;

  for (byte i = 0; i < 4; i++) {

    if (rfid.uid.uidByte[i] != card1[i]) {
      match1 = false;
    }

    if (rfid.uid.uidByte[i] != card2[i]) {
      match2 = false;
    }
  }

  return match1 || match2;
}

// ========== RFID DISPLAY ==========

void showRFIDMessage(const char* line1, const char* line2) {

  if (!oledAvailable) return;

  display.clearDisplay();
  display.setTextSize(2);
  display.setTextColor(SH110X_WHITE);

  display.setCursor(0, 15);
  display.println(line1);

  display.setCursor(0, 38);
  display.println(line2);

  display.display();
}

// ========== SETUP ==========

void setup() {

  Serial.begin(115200);

  // RELAY

  pinMode(RELAY1, OUTPUT);
  pinMode(RELAY2, OUTPUT);
  pinMode(RELAY3, OUTPUT);
  pinMode(RELAY4, OUTPUT);

  digitalWrite(RELAY1, RELAY_OFF);
  digitalWrite(RELAY2, RELAY_OFF);
  digitalWrite(RELAY3, RELAY_OFF);
  digitalWrite(RELAY4, RELAY_OFF);

  // SENSORS

  pinMode(PIR_PIN, INPUT);
  pinMode(LDR_PIN, INPUT);
  pinMode(BUTTON_PIN, INPUT);

  // LED AND BUZZER

  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(RED_LED, OUTPUT);
  pinMode(GREEN_LED, OUTPUT);

  digitalWrite(BUZZER_PIN, LOW);
  digitalWrite(RED_LED, HIGH);
  digitalWrite(GREEN_LED, LOW);

  // DHT22

  dht.begin();

  // SERVO

  doorServo.setPeriodHertz(50);
  doorServo.attach(SERVO_PIN, 500, 2400);
  doorServo.write(0);

  // OLED

  Wire.begin(21, 22);

  oledAvailable = display.begin(0x3C, true);

  if (oledAvailable) {

    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SH110X_WHITE);

    display.setCursor(0, 0);
    display.println("SMART HOME SYSTEM");

    display.setCursor(0, 25);
    display.println("SCAN YOUR CARD");

    display.display();

  } else {

    Serial.println("OLED ERROR");
  }

  // RFID

  SPI.begin(18, 19, 23, SS_PIN);
  rfid.PCD_Init();

  delay(100);

  Serial.println();
  Serial.println("SMART HOME SYSTEM READY");
  Serial.println("RFID VERSION:");

  rfid.PCD_DumpVersionToSerial();

  Serial.println("SCAN YOUR CARD");
}

// ========== LOOP ==========

void loop() {

  // =================================
  // STEP 1: RFID ACCESS
  // =================================

  if (!automationStarted && !doorOpen) {

    if (rfid.PICC_IsNewCardPresent()) {

      Serial.println("CARD DETECTED");

      if (rfid.PICC_ReadCardSerial()) {

        Serial.print("Card UID: ");

        for (byte i = 0; i < rfid.uid.size; i++) {

          if (rfid.uid.uidByte[i] < 0x10) {
            Serial.print("0");
          }

          Serial.print(rfid.uid.uidByte[i], HEX);
          Serial.print(" ");
        }

        Serial.println();

        if (authorizedCard()) {

          Serial.println("ACCESS GRANTED");

          showRFIDMessage("ACCESS", "GRANTED");

          digitalWrite(RED_LED, LOW);
          digitalWrite(GREEN_LED, HIGH);

          doorServo.write(180);

          doorOpen = true;
          doorOpenTime = millis();

        } else {

          Serial.println("ACCESS DENIED");

          showRFIDMessage("ACCESS", "DENIED");

          digitalWrite(BUZZER_PIN, HIGH);
          delay(300);
          digitalWrite(BUZZER_PIN, LOW);

          showRFIDMessage("SCAN", "CARD");
        }

        rfid.PICC_HaltA();
        rfid.PCD_StopCrypto1();
      }
    }
  }

  // =================================
  // STEP 2: CLOSE DOOR AFTER 3 SEC
  // =================================

  if (doorOpen && millis() - doorOpenTime >= 3000) {

    doorServo.write(0);

    doorOpen = false;
    automationStarted = true;

    digitalWrite(RED_LED, HIGH);
    digitalWrite(GREEN_LED, LOW);

    Serial.println("DOOR CLOSED");
    Serial.println("SMART HOME AUTOMATION STARTED");
  }

  // =================================
  // STEP 3: AUTOMATION START
  // =================================

  if (!automationStarted) {
    return;
  }

  // =================================
// =================================
// STEP 4: SLEEP BUTTON
// =================================

int reading = digitalRead(BUTTON_PIN);

if (reading != lastButtonReading) {
  lastDebounceTime = millis();
}

if (millis() - lastDebounceTime > debounceDelay) {

  if (reading != buttonState) {

    buttonState = reading;

    if (buttonState == LOW) {

      sleepMode = !sleepMode;

      Serial.print("SLEEP MODE: ");
      Serial.println(sleepMode ? "ON" : "OFF");

      if (sleepMode) {
        showRFIDMessage("SLEEP", "MODE ON");
      } else {
        showRFIDMessage("SLEEP", "MODE OFF");
      }

      delay(1000);
    }
  }
}

lastButtonReading = reading;
  // =================================
  // STEP 5: PIR + LDR LIGHT CONTROL
  // =================================

  bool motion = digitalRead(PIR_PIN) == HIGH;

  bool dark = (digitalRead(LDR_PIN) == DARK_STATE);

  // LIGHT ON ONLY WHEN DARK AND MOTION DETECTED

  bool light1 = motion && dark && !sleepMode;

  digitalWrite(
    RELAY1,
    light1 ? RELAY_ON : RELAY_OFF
  );

  // =================================
  // STEP 6: DHT22 TEMPERATURE
  // =================================

  if (millis() - lastDHTRead >= 2000) {

    lastDHTRead = millis();

    float newTemp = dht.readTemperature();
    float newHumidity = dht.readHumidity();

    if (!isnan(newTemp)) {
      temperature = newTemp;
    }

    if (!isnan(newHumidity)) {
      humidity = newHumidity;
    }
  }

  // =================================
  // STEP 7: TEMPERATURE RELAYS
  // =================================

  bool light2 =
    !isnan(temperature) && temperature >= 26.0;

  bool light3 =
    !isnan(temperature) && temperature >= 27.0;

  digitalWrite(
    RELAY2,
    light2 ? RELAY_ON : RELAY_OFF
  );

  digitalWrite(
    RELAY3,
    light3 ? RELAY_ON : RELAY_OFF
  );

  // RELAY 4 ALWAYS OFF

  digitalWrite(RELAY4, RELAY_OFF);

  // SERIAL MONITOR DEBUG

  Serial.print("Temperature: ");
  Serial.print(temperature);

  Serial.print(" | IN2: ");
  Serial.print(light2 ? "ON" : "OFF");

  Serial.print(" | IN3: ");
  Serial.print(light3 ? "ON" : "OFF");

  Serial.print(" | Motion: ");
  Serial.print(motion ? "YES" : "NO");

  Serial.print(" | Room: ");
  Serial.print(dark ? "DARK" : "BRIGHT");

  Serial.print(" | IN1: ");
  Serial.println(light1 ? "ON" : "OFF");

  // =================================
  // STEP 8: OLED UPDATE
  // =================================

  if (millis() - lastDisplayUpdate >= 500) {

    lastDisplayUpdate = millis();

    updateOLED(
      motion,
      dark,
      light1,
      light2,
      light3
    );
  }
}
