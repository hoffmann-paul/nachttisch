
#include <WiFi.h>
#include <WebServer.h>
#include <IRremote.hpp>
#include <TM1637Display.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <time.h>
#include <math.h>

// =====================================
// WLAN
// =====================================

const char* ssid = "";
const char* password = "";

IPAddress expectedIP(192, 168, 178, 65);

// =====================================
// PINS
// =====================================

#define IR_SEND_PIN 4

#define CLK_PIN 15
#define DIO_PIN 16

#define BUTTON_PIN 17

#define OLED_SDA 21
#define OLED_SCL 22

// Snake-Steuerung
#define SNAKE_UP_PIN 5
#define SNAKE_DOWN_PIN 18
#define SNAKE_LEFT_PIN 19
#define SNAKE_RIGHT_PIN 23

// =====================================
// OLED
// =====================================

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_ADDRESS 0x3C

Adafruit_SSD1306 oled(
  SCREEN_WIDTH,
  SCREEN_HEIGHT,
  &Wire,
  -1
);

bool oledAvailable = false;

const int OLED_W = 64;
const int OLED_H = 128;

// =====================================
// TM1637
// =====================================

TM1637Display clockDisplay(CLK_PIN, DIO_PIN);

// =====================================
// WEBSERVER
// =====================================

WebServer server(80);

// =====================================
// ZEIT
// =====================================

const char* timezoneInfo =
  "CET-1CEST,M3.5.0,M10.5.0/3";

// =====================================
// WETTER
// =====================================

float temperature = 0;
float humidity = 0;
float windSpeed = 0;
float pressure = 0;

int weatherCode = -1;

bool weatherAvailable = false;

char weatherStatus[24] = "Wird geladen...";

unsigned long lastWeatherUpdate = 0;
const unsigned long weatherInterval = 600000;

const char* weatherURL =
  "https://api.open-meteo.com/v1/forecast?"
  "latitude=48.8324"
  "&longitude=9.3160"
  "&current=temperature_2m,relative_humidity_2m,"
  "weather_code,wind_speed_10m,pressure_msl"
  "&timezone=Europe%2FBerlin";

// =====================================
// MENÜ
// =====================================

// 0 = Wetter
// 1 = Datum
// 2 = WLAN
// 3 = System
// 4 = Animation
// 5 = Snake
// 6 = Stoppuhr
// 7 = Timer
// 8 = Flappy Bird

const int MENU_COUNT = 9;
int currentMenu = 0;

// =====================================
// BUTTON MENÜ
// =====================================

bool buttonLastReading = HIGH;
bool buttonStableState = HIGH;

unsigned long buttonLastDebounce = 0;
unsigned long buttonPressStart = 0;

bool longPressHandled = false;

const unsigned long debounceDelay = 35;
const unsigned long longPressTime = 800;

// =====================================
// ANIMATION
// =====================================

unsigned long lastAnimationFrame = 0;

const unsigned long animationInterval = 35;

const int starPositions[][2] = {
  {5, 23},
  {53, 20},
  {12, 42},
  {48, 37},
  {6, 105},
  {57, 110},
  {17, 119},
  {44, 18},
  {29, 29},
  {3, 83},
  {59, 65},
  {51, 123},
  {10, 16},
  {38, 108}
};

const int STAR_COUNT =
  sizeof(starPositions) / sizeof(starPositions[0]);

// =====================================
// SNAKE
// =====================================

// Spielfeld: 8 x 14 Felder
const int SNAKE_COLS = 8;
const int SNAKE_ROWS = 14;

const int SNAKE_CELL = 8;

const int SNAKE_START_Y = 16;

const int SNAKE_MAX_LENGTH =
  SNAKE_COLS * SNAKE_ROWS;

int snakeX[SNAKE_MAX_LENGTH];
int snakeY[SNAKE_MAX_LENGTH];

int snakeLength = 3;

int snakeFoodX = 4;
int snakeFoodY = 7;

int snakeDX = 1;
int snakeDY = 0;

bool snakeGameOver = false;

int snakeScore = 0;

unsigned long lastSnakeMove = 0;
const unsigned long snakeSpeed = 220;

// Letzten Zustand der Richtungstaster speichern
bool lastUpButton = HIGH;
bool lastDownButton = HIGH;
bool lastLeftButton = HIGH;
bool lastRightButton = HIGH;


// =====================================
// STOPPUHR
// =====================================

bool stopwatchRunning = false;
unsigned long stopwatchStartedAt = 0;
unsigned long stopwatchElapsed = 0;

// =====================================
// TIMER
// =====================================

int timerSetMinutes = 1;
unsigned long timerRemainingMs = 60000;
unsigned long timerLastUpdate = 0;
bool timerRunning = false;
bool timerFinished = false;

// =====================================
// FLAPPY BIRD
// =====================================

const int FLAPPY_PIPE_COUNT = 3;
float flappyBirdY = 62;
float flappyBirdVelocity = 0;
float flappyPipeX[FLAPPY_PIPE_COUNT];
int flappyGapY[FLAPPY_PIPE_COUNT];
bool flappyPipeScored[FLAPPY_PIPE_COUNT];
int flappyScore = 0;
bool flappyStarted = false;
bool flappyGameOver = false;
unsigned long flappyLastUpdate = 0;
unsigned long flappyLastDraw = 0;
bool lastFlappyUp = HIGH;


// =====================================
// IR
// =====================================

void sendIR(uint8_t address, uint8_t command) {

  IrSender.sendJVC(
    (uint16_t)address,
    (uint8_t)command,
    0
  );

  Serial.print("IR gesendet: ");
  Serial.print(address, HEX);
  Serial.print(" / ");
  Serial.println(command, HEX);
}

// =====================================
// WETTERTEXT
// =====================================

const char* getWeatherText(int code) {

  if (code == 0) return "Sonnig";
  if (code == 1) return "Heiter";
  if (code == 2) return "Wolkig";
  if (code == 3) return "Bewoelkt";
  if (code == 45 || code == 48) return "Nebel";
  if (code >= 51 && code <= 57) return "Niesel";
  if (code >= 61 && code <= 67) return "Regen";
  if (code >= 71 && code <= 77) return "Schnee";
  if (code >= 80 && code <= 82) return "Schauer";
  if (code == 85 || code == 86) return "Schneesch.";
  if (code >= 95) return "Gewitter";

  return "Unbekannt";
}

// =====================================
// DISPLAY KOPFZEILE
// =====================================

void drawHeader(const char* title) {

  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  oled.setTextSize(1);

  oled.setCursor(0, 0);
  oled.print(title);

  oled.drawLine(0, 11, 63, 11, SSD1306_WHITE);
}

// =====================================
// MENÜ 1: WETTER
// =====================================

void drawWeatherMenu() {

  drawHeader("WETTER");

  if (!weatherAvailable) {

    oled.setCursor(0, 35);
    oled.println(weatherStatus);

    oled.setCursor(0, 50);
    oled.println("Bitte warten...");

    return;
  }

  oled.setTextSize(2);
  oled.setCursor(0, 16);
  oled.printf("%.1f", temperature);
  oled.print("C");

  oled.setTextSize(1);
  oled.setCursor(0, 38);
  oled.print(getWeatherText(weatherCode));

  oled.drawLine(0, 50, 63, 50, SSD1306_WHITE);

  oled.setCursor(0, 55);
  oled.println("Luftfeuchtigkeit:");

  oled.setCursor(0, 65);
  oled.printf("%.0f%%", humidity);

  oled.setCursor(0, 79);
  oled.println("Wind:");

  oled.setCursor(0, 89);
  oled.printf("%.1f km/h", windSpeed);

  oled.setCursor(0, 103);
  oled.println("Luftdruck:");

  oled.setCursor(0, 113);
  oled.printf("%.0f hPa", pressure);
}

// =====================================
// MENÜ 2: DATUM / UHR
// =====================================

void drawClockMenu() {

  drawHeader("DATUM");

  struct tm timeinfo;

  if (getLocalTime(&timeinfo, 10)) {

    oled.setTextSize(2);
    oled.setCursor(0, 25);

    oled.printf(
      "%02d:%02d",
      timeinfo.tm_hour,
      timeinfo.tm_min
    );

    oled.setTextSize(1);

    oled.setCursor(0, 58);

    oled.printf(
      "%02d.%02d.%04d",
      timeinfo.tm_mday,
      timeinfo.tm_mon + 1,
      timeinfo.tm_year + 1900
    );

    oled.setCursor(0, 78);

    oled.printf(
      "Sek: %02d",
      timeinfo.tm_sec
    );

  } else {

    oled.setCursor(0, 40);
    oled.println("Zeit wird");
    oled.println("synchronisiert...");
  }
}

// =====================================
// MENÜ 3: WLAN
// =====================================

void drawWiFiMenu() {

  drawHeader("WLAN");

  oled.setCursor(0, 22);

  if (WiFi.status() == WL_CONNECTED) {

    oled.println("Verbunden");

    oled.setCursor(0, 43);
    oled.println("IP-Adresse:");

    oled.setCursor(0, 56);
    oled.println(WiFi.localIP().toString());

    oled.setCursor(0, 76);
    oled.println("Signal:");

    oled.setCursor(0, 89);
    oled.printf("%d dBm", WiFi.RSSI());

  } else {

    oled.println("Nicht verbunden");
  }
}

// =====================================
// MENÜ 4: SYSTEM
// =====================================

void drawSystemMenu() {

  drawHeader("SYSTEM");

  unsigned long uptime = millis() / 1000;

  unsigned long hours = uptime / 3600;
  unsigned long minutes = (uptime % 3600) / 60;
  unsigned long seconds = uptime % 60;

  oled.setCursor(0, 21);
  oled.println("Laufzeit:");

  oled.setCursor(0, 34);
  oled.printf(
    "%02lu:%02lu:%02lu",
    hours,
    minutes,
    seconds
  );

  oled.setCursor(0, 53);
  oled.println("Freier RAM:");

  oled.setCursor(0, 66);
  oled.printf("%u KB", ESP.getFreeHeap() / 1024);

  oled.setCursor(0, 85);
  oled.println("CPU:");

  oled.setCursor(0, 98);
  oled.printf("%u MHz", ESP.getCpuFreqMHz());
}

// =====================================
// MENÜ 5: ANIMATION
// =====================================

void drawAnimationMenu() {

  drawHeader("ANIMATION");

  float t = millis() / 1000.0;

  const int centerX = 32;
  const int centerY = 75;

  // Sterne
  for (int i = 0; i < STAR_COUNT; i++) {

    int x = starPositions[i][0];
    int y = starPositions[i][1];

    int brightness =
      ((millis() / 350 + i * 3) % 4);

    if (brightness == 0) {
      oled.drawPixel(x, y, SSD1306_WHITE);
    }

    else if (brightness == 1) {
      oled.drawPixel(x, y, SSD1306_WHITE);
      oled.drawPixel(x + 1, y, SSD1306_WHITE);
    }

    else {
      oled.drawPixel(x, y, SSD1306_WHITE);
    }
  }

  // Umlaufbahnen
  for (int angle = 0; angle < 360; angle += 4) {

    float rad = angle * PI / 180.0;

    int x1 = centerX + cos(rad) * 14;
    int y1 = centerY + sin(rad) * 24;

    oled.drawPixel(x1, y1, SSD1306_WHITE);

    int x2 = centerX + cos(rad) * 26;
    int y2 = centerY + sin(rad) * 43;

    if (x2 >= 0 && x2 < OLED_W &&
        y2 >= 13 && y2 < OLED_H) {

      oled.drawPixel(x2, y2, SSD1306_WHITE);
    }
  }

  // Pulsierende Sonne
  int sunRadius =
    5 + (sin(t * 3.0) + 1.0) * 1.5;

  oled.fillCircle(
    centerX,
    centerY,
    sunRadius,
    SSD1306_WHITE
  );

  oled.drawCircle(
    centerX,
    centerY,
    sunRadius + 2,
    SSD1306_WHITE
  );

  // Planet 1
  float angle1 = t * 1.8;

  int planet1X =
    centerX + cos(angle1) * 14;

  int planet1Y =
    centerY + sin(angle1) * 24;

  oled.fillCircle(
    planet1X,
    planet1Y,
    3,
    SSD1306_WHITE
  );

  // Planet 2
  float angle2 = t * -0.9;

  int planet2X =
    centerX + cos(angle2) * 26;

  int planet2Y =
    centerY + sin(angle2) * 43;

  if (planet2X >= 2 && planet2X <= 61 &&
      planet2Y >= 14 && planet2Y <= 125) {

    oled.fillCircle(
      planet2X,
      planet2Y,
      2,
      SSD1306_WHITE
    );
  }

  // Planet 3
  float angle3 = t * 2.5;

  int planet3X =
    centerX + cos(angle3) * 9;

  int planet3Y =
    centerY + sin(angle3) * 15;

  oled.fillCircle(
    planet3X,
    planet3Y,
    1,
    SSD1306_WHITE
  );

  oled.display();
}

// =====================================
// SNAKE: NEUES SPIEL
// =====================================

void resetSnake() {

  snakeLength = 3;

  snakeX[0] = 4;
  snakeY[0] = 7;

  snakeX[1] = 3;
  snakeY[1] = 7;

  snakeX[2] = 2;
  snakeY[2] = 7;

  snakeDX = 1;
  snakeDY = 0;

  snakeScore = 0;

  snakeGameOver = false;

  lastSnakeMove = millis();

  randomSeed(micros());

  // Essen platzieren
  bool validPosition = false;

  while (!validPosition) {

    snakeFoodX = random(SNAKE_COLS);
    snakeFoodY = random(SNAKE_ROWS);

    validPosition = true;

    for (int i = 0; i < snakeLength; i++) {

      if (
        snakeX[i] == snakeFoodX &&
        snakeY[i] == snakeFoodY
      ) {

        validPosition = false;
        break;
      }
    }
  }

  Serial.println("Snake gestartet.");
}

// =====================================
// SNAKE: ESSEN PLATZIEREN
// =====================================

void placeSnakeFood() {

  bool validPosition = false;

  while (!validPosition) {

    snakeFoodX = random(SNAKE_COLS);
    snakeFoodY = random(SNAKE_ROWS);

    validPosition = true;

    for (int i = 0; i < snakeLength; i++) {

      if (
        snakeX[i] == snakeFoodX &&
        snakeY[i] == snakeFoodY
      ) {

        validPosition = false;
        break;
      }
    }
  }
}

// =====================================
// SNAKE: RICHTUNG ÄNDERN
// =====================================

void setSnakeDirection(int dx, int dy) {

  if (snakeGameOver) return;

  // Keine direkte Umkehr erlauben
  if (dx == -snakeDX && dy == -snakeDY) {
    return;
  }

  snakeDX = dx;
  snakeDY = dy;
}

// =====================================
// SNAKE: TASTER AUSLESEN
// =====================================

void handleSnakeButtons() {

  bool up = digitalRead(SNAKE_UP_PIN);
  bool down = digitalRead(SNAKE_DOWN_PIN);
  bool left = digitalRead(SNAKE_LEFT_PIN);
  bool right = digitalRead(SNAKE_RIGHT_PIN);

  // Oben
  if (up == LOW && lastUpButton == HIGH) {

    if (snakeGameOver) {
      resetSnake();
    } else {
      setSnakeDirection(0, -1);
    }
  }

  // Unten
  if (down == LOW && lastDownButton == HIGH) {

    if (snakeGameOver) {
      resetSnake();
    } else {
      setSnakeDirection(0, 1);
    }
  }

  // Links
  if (left == LOW && lastLeftButton == HIGH) {

    if (snakeGameOver) {
      resetSnake();
    } else {
      setSnakeDirection(-1, 0);
    }
  }

  // Rechts
  if (right == LOW && lastRightButton == HIGH) {

    if (snakeGameOver) {
      resetSnake();
    } else {
      setSnakeDirection(1, 0);
    }
  }

  lastUpButton = up;
  lastDownButton = down;
  lastLeftButton = left;
  lastRightButton = right;
}

// =====================================
// SNAKE: BEWEGUNG
// =====================================

void updateSnake() {

  if (snakeGameOver) return;

  if (millis() - lastSnakeMove < snakeSpeed) {
    return;
  }

  lastSnakeMove = millis();

  int newX = snakeX[0] + snakeDX;
  int newY = snakeY[0] + snakeDY;

  // Wand-Kollision
  if (
    newX < 0 ||
    newX >= SNAKE_COLS ||
    newY < 0 ||
    newY >= SNAKE_ROWS
  ) {

    snakeGameOver = true;
    return;
  }

  bool eating =
    (newX == snakeFoodX && newY == snakeFoodY);

  // Selbst-Kollision
  // Wenn kein Essen gefressen wird, darf das letzte
  // Feld betreten werden, da der Schwanz weiterzieht.
  int collisionLength = snakeLength;

  if (!eating) {
    collisionLength--;
  }

  for (int i = 0; i < collisionLength; i++) {

    if (snakeX[i] == newX && snakeY[i] == newY) {

      snakeGameOver = true;
      return;
    }
  }

  // Wachstum
  if (eating && snakeLength < SNAKE_MAX_LENGTH) {
    snakeLength++;
    snakeScore++;
  }

  // Körper verschieben
  for (int i = snakeLength - 1; i > 0; i--) {

    snakeX[i] = snakeX[i - 1];
    snakeY[i] = snakeY[i - 1];
  }

  // Neuer Kopf
  snakeX[0] = newX;
  snakeY[0] = newY;

  // Neues Essen
  if (eating) {

    if (snakeLength >= SNAKE_MAX_LENGTH) {
      snakeGameOver = true;
    } else {
      placeSnakeFood();
    }
  }
}

// =====================================
// SNAKE: DISPLAY
// =====================================

void drawSnakeMenu() {

  drawHeader("SNAKE");

  // Punktestand
  oled.setCursor(39, 2);
  oled.printf("%02d", snakeScore);

  // Spielfeld
  for (int i = 0; i < snakeLength; i++) {

    int x = snakeX[i] * SNAKE_CELL;
    int y = SNAKE_START_Y + snakeY[i] * SNAKE_CELL;

    if (i == 0) {

      // Kopf
      oled.fillRect(
        x,
        y,
        7,
        7,
        SSD1306_WHITE
      );

      // Kleine Augen
      oled.drawPixel(x + 2, y + 2, SSD1306_BLACK);
      oled.drawPixel(x + 5, y + 2, SSD1306_BLACK);

    } else {

      // Körper
      oled.fillRect(
        x + 1,
        y + 1,
        6,
        6,
        SSD1306_WHITE
      );
    }
  }

  // Essen
  int foodX = snakeFoodX * SNAKE_CELL + 4;
  int foodY = SNAKE_START_Y + snakeFoodY * SNAKE_CELL + 4;

  oled.fillCircle(
    foodX,
    foodY,
    3,
    SSD1306_WHITE
  );

  // Game Over
  if (snakeGameOver) {

    oled.fillRect(
      2,
      49,
      60,
      30,
      SSD1306_BLACK
    );

    oled.drawRect(
      2,
      49,
      60,
      30,
      SSD1306_WHITE
    );

    oled.setTextSize(1);

    oled.setCursor(8, 55);
    oled.print("GAME OVER");

    oled.setCursor(7, 67);
    oled.print("Score: ");
    oled.print(snakeScore);

    oled.setCursor(7, 88);
    oled.print("Taste = Neustart");
  }

  oled.display();
}

// =====================================
// STOPPUHR: ZEIT FORMATIEREN UND DISPLAY
// =====================================

unsigned long getStopwatchTime() {
  if (stopwatchRunning) {
    return stopwatchElapsed + (millis() - stopwatchStartedAt);
  }
  return stopwatchElapsed;
}

void drawStopwatchMenu() {
  drawHeader("STOPPUHR");

  unsigned long total = getStopwatchTime() / 10;
  unsigned long minutes = total / 6000;
  unsigned long seconds = (total / 100) % 60;
  unsigned long centiseconds = total % 100;

  oled.setTextSize(2);
  oled.setCursor(0, 38);
  oled.printf("%02lu:%02lu", minutes, seconds);

  oled.setTextSize(1);
  oled.setCursor(18, 62);
  oled.printf(".%02lu", centiseconds);

  oled.setCursor(5, 91);
  oled.print(stopwatchRunning ? "OBEN: STOP" : "OBEN: START");
  oled.setCursor(5, 105);
  oled.print("UNTEN RESET");

  oled.display();
}

void handleStopwatchButtons() {
  bool up = digitalRead(SNAKE_UP_PIN);
  bool down = digitalRead(SNAKE_DOWN_PIN);

  if (up == LOW && lastUpButton == HIGH) {
    if (stopwatchRunning) {
      stopwatchElapsed += millis() - stopwatchStartedAt;
      stopwatchRunning = false;
    } else {
      stopwatchStartedAt = millis();
      stopwatchRunning = true;
    }
  }

  if (down == LOW && lastDownButton == HIGH) {
    stopwatchRunning = false;
    stopwatchElapsed = 0;
  }

  lastUpButton = up;
  lastDownButton = down;
}

// =====================================
// TIMER
// =====================================

void resetTimer() {
  timerRunning = false;
  timerFinished = false;
  timerRemainingMs = (unsigned long)timerSetMinutes * 60000UL;
  timerLastUpdate = millis();
}

void handleTimerButtons() {
  bool up = digitalRead(SNAKE_UP_PIN);
  bool down = digitalRead(SNAKE_DOWN_PIN);
  bool left = digitalRead(SNAKE_LEFT_PIN);
  bool right = digitalRead(SNAKE_RIGHT_PIN);

  if (left == LOW && lastLeftButton == HIGH && !timerRunning) {
    if (timerSetMinutes > 1) timerSetMinutes--;
    resetTimer();
  }

  if (right == LOW && lastRightButton == HIGH && !timerRunning) {
    if (timerSetMinutes < 99) timerSetMinutes++;
    resetTimer();
  }

  if (up == LOW && lastUpButton == HIGH && !timerFinished) {
    timerRunning = !timerRunning;
    timerLastUpdate = millis();
  }

  if (down == LOW && lastDownButton == HIGH) {
    resetTimer();
  }

  lastUpButton = up;
  lastDownButton = down;
  lastLeftButton = left;
  lastRightButton = right;
}

void updateTimer() {
  if (!timerRunning) return;

  unsigned long now = millis();
  unsigned long elapsed = now - timerLastUpdate;
  timerLastUpdate = now;

  if (elapsed >= timerRemainingMs) {
    timerRemainingMs = 0;
    timerRunning = false;
    timerFinished = true;
  } else {
    timerRemainingMs -= elapsed;
  }
}

void drawTimerMenu() {
  drawHeader("TIMER");

  unsigned long secondsLeft = (timerRemainingMs + 999) / 1000;
  unsigned long minutes = secondsLeft / 60;
  unsigned long seconds = secondsLeft % 60;

  oled.setTextSize(2);
  oled.setCursor(0, 39);
  oled.printf("%02lu:%02lu", minutes, seconds);

  oled.setTextSize(1);
  if (timerFinished) {
    oled.setCursor(13, 72);
    oled.print("FERTIG!");
  } else if (timerRunning) {
    oled.setCursor(15, 72);
    oled.print("LAEUFT");
  } else {
    oled.setCursor(10, 72);
    oled.printf("%d MIN", timerSetMinutes);
  }

  oled.setCursor(3, 94);
  oled.print("L/R MIN");
  oled.setCursor(3, 107);
  oled.print(timerRunning ? "OBEN PAUSE" : "OBEN START");
  oled.setCursor(3, 119);
  oled.print("UNTEN RESET");

  oled.display();
}

// =====================================
// FLAPPY BIRD
// =====================================

void resetFlappyBird() {
  flappyBirdY = 62;
  flappyBirdVelocity = 0;
  flappyScore = 0;
  flappyStarted = false;
  flappyGameOver = false;

  for (int i = 0; i < FLAPPY_PIPE_COUNT; i++) {
    flappyPipeX[i] = 72 + i * 48;
    flappyGapY[i] = random(42, 91);
    flappyPipeScored[i] = false;
  }

  flappyLastUpdate = millis();
  flappyLastDraw = 0;
}

void handleFlappyButtons() {
  bool up = digitalRead(SNAKE_UP_PIN);

  if (up == LOW && lastFlappyUp == HIGH) {
    if (flappyGameOver) {
      resetFlappyBird();
      flappyStarted = true;
      flappyBirdVelocity = -2.7;
    } else {
      flappyStarted = true;
      flappyBirdVelocity = -2.7;
    }
  }

  lastFlappyUp = up;
}

void updateFlappyBird() {
  unsigned long now = millis();
  if (now - flappyLastUpdate < 28) return;
  float dt = (now - flappyLastUpdate) / 28.0;
  flappyLastUpdate = now;

  if (!flappyStarted || flappyGameOver) return;

  flappyBirdVelocity += 0.13 * dt;
  if (flappyBirdVelocity > 2.8) flappyBirdVelocity = 2.8;
  flappyBirdY += flappyBirdVelocity * dt;

  if (flappyBirdY < 15 || flappyBirdY > 124) {
    flappyGameOver = true;
    return;
  }

  for (int i = 0; i < FLAPPY_PIPE_COUNT; i++) {
    flappyPipeX[i] -= 0.85 * dt;

    if (flappyPipeX[i] < -9) {
      float rightmost = flappyPipeX[0];
      for (int j = 1; j < FLAPPY_PIPE_COUNT; j++) {
        if (flappyPipeX[j] > rightmost) rightmost = flappyPipeX[j];
      }
      flappyPipeX[i] = rightmost + 48;
      flappyGapY[i] = random(40, 94);
      flappyPipeScored[i] = false;
    }

    int pipeLeft = (int)flappyPipeX[i];
    int pipeRight = pipeLeft + 8;
    int gapTop = flappyGapY[i] - 15;
    int gapBottom = flappyGapY[i] + 15;

    if (pipeRight >= 12 && pipeLeft <= 18) {
      if (flappyBirdY - 2 < gapTop || flappyBirdY + 2 > gapBottom) {
        flappyGameOver = true;
      }
    }

    if (!flappyPipeScored[i] && pipeRight < 12) {
      flappyScore++;
      flappyPipeScored[i] = true;
    }
  }
}

void drawFlappyBirdMenu() {
  drawHeader("FLAPPY");
  oled.setCursor(42, 2);
  oled.printf("%d", flappyScore);

  // Rohre mit Luecke
  for (int i = 0; i < FLAPPY_PIPE_COUNT; i++) {
    int x = (int)flappyPipeX[i];
    int gapTop = flappyGapY[i] - 15;
    int gapBottom = flappyGapY[i] + 15;

    if (x < 64 && x + 8 > 0) {
      if (gapTop > 13) oled.fillRect(x, 13, 8, gapTop - 13, SSD1306_WHITE);
      if (gapBottom < 128) oled.fillRect(x, gapBottom, 8, 128 - gapBottom, SSD1306_WHITE);
    }
  }

  // Vogel
  oled.fillCircle(15, (int)flappyBirdY, 3, SSD1306_WHITE);
  oled.drawPixel(16, (int)flappyBirdY - 1, SSD1306_BLACK);

  if (!flappyStarted && !flappyGameOver) {
    oled.fillRect(4, 48, 56, 30, SSD1306_BLACK);
    oled.drawRect(4, 48, 56, 30, SSD1306_WHITE);
    oled.setCursor(10, 55);
    oled.print("FLAPPY BIRD");
    oled.setCursor(10, 67);
    oled.print("OBEN = FLIEGEN");
  }

  if (flappyGameOver) {
    oled.fillRect(4, 49, 56, 34, SSD1306_BLACK);
    oled.drawRect(4, 49, 56, 34, SSD1306_WHITE);
    oled.setCursor(10, 55);
    oled.print("GAME OVER");
    oled.setCursor(10, 67);
    oled.printf("Punkte: %d", flappyScore);
    oled.setCursor(8, 73);
    oled.print("OBEN = NEU");
  }

  oled.display();
}

// =====================================
// AKTUELLE MENÜSEITE ZEICHNEN
// =====================================

void updateOLED() {

  if (!oledAvailable) return;

  switch (currentMenu) {

    case 0:
      drawWeatherMenu();
      break;

    case 1:
      drawClockMenu();
      break;

    case 2:
      drawWiFiMenu();
      break;

    case 3:
      drawSystemMenu();
      break;

    case 4:
      drawAnimationMenu();
      break;

    case 5:
      drawSnakeMenu();
      break;

    case 6:
      drawStopwatchMenu();
      break;

    case 7:
      drawTimerMenu();
      break;

    case 8:
      drawFlappyBirdMenu();
      break;
  }

  oled.display();
}

// =====================================
// BUTTON MENÜ AUSLESEN
// =====================================

void handleButton() {

  bool reading = digitalRead(BUTTON_PIN);

  if (reading != buttonLastReading) {

    buttonLastDebounce = millis();
    buttonLastReading = reading;
  }

  if (millis() - buttonLastDebounce < debounceDelay) {
    return;
  }

  if (reading != buttonStableState) {

    buttonStableState = reading;

    if (buttonStableState == LOW) {

      buttonPressStart = millis();
      longPressHandled = false;

    } else {

      if (!longPressHandled) {

        currentMenu++;

        if (currentMenu >= MENU_COUNT) {
          currentMenu = 0;
        }

        // Snake beim Aufrufen zurücksetzen
        if (currentMenu == 5) {
          resetSnake();
        }
        if (currentMenu == 6) {
          stopwatchRunning = false;
          stopwatchElapsed = 0;
          lastUpButton = digitalRead(SNAKE_UP_PIN);
          lastDownButton = digitalRead(SNAKE_DOWN_PIN);
          lastLeftButton = digitalRead(SNAKE_LEFT_PIN);
          lastRightButton = digitalRead(SNAKE_RIGHT_PIN);
        }
        if (currentMenu == 7) {
          resetTimer();
          lastUpButton = digitalRead(SNAKE_UP_PIN);
          lastDownButton = digitalRead(SNAKE_DOWN_PIN);
          lastLeftButton = digitalRead(SNAKE_LEFT_PIN);
          lastRightButton = digitalRead(SNAKE_RIGHT_PIN);
        }
        if (currentMenu == 8) {
          resetFlappyBird();
          lastFlappyUp = digitalRead(SNAKE_UP_PIN);
        }

        Serial.print("Menue: ");
        Serial.println(currentMenu);

        updateOLED();
      }
    }
  }

  // Langer Tastendruck
  if (
    buttonStableState == LOW &&
    !longPressHandled &&
    millis() - buttonPressStart >= longPressTime
  ) {

    longPressHandled = true;
    currentMenu = 0;

    Serial.println("Zurueck zum Wetter.");

    updateOLED();
  }
}

// =====================================
// WETTER ABRUFEN
// =====================================

void updateWeather() {

  if (WiFi.status() != WL_CONNECTED) {

    strcpy(weatherStatus, "Kein WLAN");
    updateOLED();

    return;
  }

  Serial.println("Lade Wetterdaten...");

  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;

  http.setConnectTimeout(5000);
  http.setTimeout(5000);

  if (!http.begin(client, weatherURL)) {

    strcpy(weatherStatus, "Verbindungsfehler");
    updateOLED();

    return;
  }

  int httpCode = http.GET();

  if (httpCode == HTTP_CODE_OK) {

    String payload = http.getString();

    JsonDocument doc;

    DeserializationError error =
      deserializeJson(doc, payload);

    if (!error) {

      JsonObject current = doc["current"];

      if (!current.isNull()) {

        temperature =
          current["temperature_2m"] | 0.0;

        humidity =
          current["relative_humidity_2m"] | 0.0;

        windSpeed =
          current["wind_speed_10m"] | 0.0;

        pressure =
          current["pressure_msl"] | 0.0;

        weatherCode =
          current["weather_code"] | -1;

        weatherAvailable = true;

        strcpy(weatherStatus, "OK");

        Serial.println("Wetterdaten aktualisiert.");

      } else {

        strcpy(weatherStatus, "Keine Daten");
      }

    } else {

      Serial.print("JSON Fehler: ");
      Serial.println(error.c_str());

      strcpy(weatherStatus, "Datenfehler");
    }

  } else {

    Serial.print("HTTP Fehler: ");
    Serial.println(httpCode);

    strcpy(weatherStatus, "API-Fehler");
  }

  http.end();

  updateOLED();
}

// =====================================
// TM1637 UHR
// =====================================

void updateClock() {

  struct tm timeinfo;

  if (getLocalTime(&timeinfo, 10)) {

    int timeValue =
      timeinfo.tm_hour * 100 +
      timeinfo.tm_min;

    clockDisplay.showNumberDecEx(
      timeValue,
      0b01000000,
      true
    );

  } else {

    clockDisplay.showNumberDec(0, true);
  }
}

// =====================================
// WEBSERVER
// =====================================

void setupWebServer() {

  server.on("/", HTTP_GET, []() {
    server.send(200, "text/plain", "ESP32 Bedside Station");
  });

  server.on("/power", HTTP_GET, []() {
    sendIR(0x1E, 0xE1);
    server.send(200, "text/plain", "Power");
  });

  server.on("/led_power", HTTP_GET, []() {
    sendIR(0x25, 0xDA);
    server.send(200, "text/plain", "LED Power");
  });

  server.on("/brighter", HTTP_GET, []() {
    sendIR(0x00, 0xFF);
    server.send(200, "text/plain", "Brighter");
  });

  server.on("/darker", HTTP_GET, []() {
    sendIR(0x01, 0xFE);
    server.send(200, "text/plain", "Darker");
  });

  server.on("/warmer", HTTP_GET, []() {
    sendIR(0x20, 0xDF);
    server.send(200, "text/plain", "Warmer");
  });

  server.on("/colder", HTTP_GET, []() {
    sendIR(0x21, 0xDE);
    server.send(200, "text/plain", "Colder");
  });

  server.on("/slower", HTTP_GET, []() {
    sendIR(0x10, 0xEF);
    server.send(200, "text/plain", "Slower");
  });

  server.on("/faster", HTTP_GET, []() {
    sendIR(0x0B, 0xF4);
    server.send(200, "text/plain", "Faster");
  });

  server.on("/next_effect", HTTP_GET, []() {
    sendIR(0x05, 0xFA);
    server.send(200, "text/plain", "Next effect");
  });

  server.on("/pause", HTTP_GET, []() {
    sendIR(0x11, 0xEE);
    server.send(200, "text/plain", "Pause");
  });

  server.begin();

  Serial.println("Webserver gestartet.");
}

// =====================================
// SETUP
// =====================================

void setup() {

  Serial.begin(115200);
  randomSeed(micros());

  pinMode(BUTTON_PIN, INPUT_PULLUP);

  // Snake-Taster
  pinMode(SNAKE_UP_PIN, INPUT_PULLUP);
  pinMode(SNAKE_DOWN_PIN, INPUT_PULLUP);
  pinMode(SNAKE_LEFT_PIN, INPUT_PULLUP);
  pinMode(SNAKE_RIGHT_PIN, INPUT_PULLUP);

  IrSender.begin(IR_SEND_PIN);

  clockDisplay.setBrightness(7);
  clockDisplay.clear();

  Wire.begin(OLED_SDA, OLED_SCL);

  if (oled.begin(
        SSD1306_SWITCHCAPVCC,
        OLED_ADDRESS
      )) {

    oledAvailable = true;

    // Anschlusspins links
    oled.setRotation(1);

    oled.clearDisplay();
    oled.setTextColor(SSD1306_WHITE);
    oled.setTextSize(1);
    oled.setCursor(0, 0);
    oled.println("ESP32 startet...");
    oled.display();

  } else {

    Serial.println("OLED nicht gefunden!");
  }

  // WLAN
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);

  Serial.print("Verbinde mit WLAN");

  while (WiFi.status() != WL_CONNECTED) {

    delay(500);
    Serial.print(".");
  }

  Serial.println();
  Serial.println("WLAN verbunden.");

  Serial.print("IP-Adresse: ");
  Serial.println(WiFi.localIP());

  // FESTE IP PRUEFUNG

  if (WiFi.localIP() != expectedIP) {

    Serial.println("FALSCHE IP-ADRESSE!");
    Serial.println("Neustart...");

    delay(3000);
    ESP.restart();
  }

  Serial.println("IP-Adresse korrekt.");

  configTzTime(
    timezoneInfo,
    "pool.ntp.org",
    "time.google.com",
    "time.nist.gov"
  );

  setupWebServer();

  currentMenu = 0;
  updateOLED();

  updateClock();

  lastWeatherUpdate = millis() - weatherInterval;

  Serial.println("Bedside Station bereit.");
}

// =====================================
// LOOP
// =====================================

void loop() {

  server.handleClient();

  handleButton();

  // TM1637 jede Sekunde
  static unsigned long lastClockUpdate = 0;

  if (millis() - lastClockUpdate >= 1000) {

    lastClockUpdate = millis();

    updateClock();

    if (currentMenu == 1 || currentMenu == 3) {
      updateOLED();
    }
  }

  // Animation
  if (
    currentMenu == 4 &&
    millis() - lastAnimationFrame >= animationInterval
  ) {

    lastAnimationFrame = millis();

    drawAnimationMenu();
  }

  // Snake-Steuerung und Bewegung
  if (currentMenu == 5) {

    handleSnakeButtons();

    updateSnake();

    static unsigned long lastSnakeDraw = 0;

    if (
      millis() - lastSnakeDraw >= 35
    ) {

      lastSnakeDraw = millis();

      drawSnakeMenu();
    }
  }

  // Stoppuhr
  if (currentMenu == 6) {
    handleStopwatchButtons();
    static unsigned long lastStopwatchDraw = 0;
    if (millis() - lastStopwatchDraw >= 50) {
      lastStopwatchDraw = millis();
      drawStopwatchMenu();
    }
  }

  // Timer
  if (currentMenu == 7) {
    handleTimerButtons();
    updateTimer();
    static unsigned long lastTimerDraw = 0;
    if (millis() - lastTimerDraw >= 100) {
      lastTimerDraw = millis();
      drawTimerMenu();
    }
  }

  // Flappy Bird
  if (currentMenu == 8) {
    handleFlappyButtons();
    updateFlappyBird();
    if (millis() - flappyLastDraw >= 35) {
      flappyLastDraw = millis();
      drawFlappyBirdMenu();
    }
  }

  // Wetter alle 10 Minuten
  if (
    millis() - lastWeatherUpdate >= weatherInterval
  ) {

    lastWeatherUpdate = millis();

    updateWeather();
  }
}
