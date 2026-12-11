// TV gone - ESP32-S3 Super Mini
// Thu / phat tia hong ngoai, luu vao the nho SD
//
// Thu vien can cai (Library Manager):
//   - Adafruit SSD1306
//   - Adafruit GFX Library
//   - IRremoteESP8266
//
// SD CS=11 MOSI=10 CLK=9 MISO=8 | OLED SDA=12 SCL=13
// Up=1 Down=2 OK=6 | IR OUT(thu)=5 DAT(phat)=4

#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <IRremoteESP8266.h>
#include <IRrecv.h>
#include <IRsend.h>
#include <IRutils.h>

// ---------- Chan ----------
#define PIN_SD_CS    11
#define PIN_SD_MOSI  10
#define PIN_SD_CLK    9
#define PIN_SD_MISO   8

#define PIN_UP        1
#define PIN_DOWN      2
#define PIN_OK        6

#define PIN_SDA      12
#define PIN_SCL      13

#define PIN_IR_OUT    5   // chan OUT cua module: thu
#define PIN_IR_DAT    4   // chan DAT cua module: phat

// ---------- Hang so ----------
#define MAX_RAW       1024
#define IR_FREQ_KHZ   38
#define SAVE_DIR      "/tvgone"
#define MAX_FILES     40
#define REPEAT_MS     120

Adafruit_SSD1306 oled(128, 64, &Wire, -1);
IRrecv irrecv(PIN_IR_OUT, MAX_RAW, 15, true);
IRsend irsend(PIN_IR_DAT);
decode_results results;

bool oledOk = false;
bool sdOk = false;

// tin hieu dang giu trong RAM
uint16_t sigBuf[MAX_RAW];
uint16_t sigLen = 0;

// ---------- Trang thai ----------
enum Screen { S_MAIN, S_RX, S_LIST };
enum RxPhase { RX_IDLE, RX_LISTEN, RX_HAVE };

Screen screen = S_MAIN;
RxPhase rxPhase = RX_IDLE;
int mainSel = 0;

String files[MAX_FILES];
int fileCount = 0;
int listSel = 0;          // 0 = "< Quay lai", 1.. = file
String toast = "";
unsigned long toastUntil = 0;
unsigned long lastRepeat = 0;

// ---------- Nut ----------
struct Btn {
  uint8_t pin;
  bool last;
  unsigned long t;
};
Btn bUp   = {PIN_UP,   HIGH, 0};
Btn bDown = {PIN_DOWN, HIGH, 0};
Btn bOk   = {PIN_OK,   HIGH, 0};

// tra ve true khi vua nhan (canh xuong), co chong rung
bool pressed(Btn &b) {
  bool now = digitalRead(b.pin);
  bool hit = false;
  if (now != b.last && millis() - b.t > 40) {
    b.t = millis();
    if (now == LOW) hit = true;
    b.last = now;
  }
  return hit;
}

void showToast(const String &s) {
  toast = s;
  toastUntil = millis() + 1500;
}

// ---------- SD ----------
void loadFileList() {
  fileCount = 0;
  if (!sdOk) return;
  File dir = SD.open(SAVE_DIR);
  if (!dir) return;
  File f = dir.openNextFile();
  while (f && fileCount < MAX_FILES) {
    if (!f.isDirectory()) {
      String n = String(f.name());
      int slash = n.lastIndexOf('/');
      if (slash >= 0) n = n.substring(slash + 1);
      files[fileCount++] = n;
    }
    f.close();
    f = dir.openNextFile();
  }
  dir.close();
}

bool saveSignal() {
  if (!sdOk || sigLen == 0) return false;
  if (!SD.exists(SAVE_DIR)) SD.mkdir(SAVE_DIR);
  char path[40];
  int n = 1;
  while (n < 1000) {
    snprintf(path, sizeof(path), "%s/sig_%03d.bin", SAVE_DIR, n);
    if (!SD.exists(path)) break;
    n++;
  }
  File f = SD.open(path, FILE_WRITE);
  if (!f) return false;
  f.write((uint8_t *)&sigLen, sizeof(sigLen));
  f.write((uint8_t *)sigBuf, sigLen * sizeof(uint16_t));
  f.close();
  return true;
}

bool loadSignal(const String &name) {
  if (!sdOk) return false;
  String path = String(SAVE_DIR) + "/" + name;
  File f = SD.open(path.c_str(), FILE_READ);
  if (!f) return false;
  uint16_t len = 0;
  if (f.read((uint8_t *)&len, sizeof(len)) != sizeof(len) || len == 0 || len > MAX_RAW) {
    f.close();
    return false;
  }
  int got = f.read((uint8_t *)sigBuf, len * sizeof(uint16_t));
  f.close();
  if (got != (int)(len * sizeof(uint16_t))) return false;
  sigLen = len;
  return true;
}

// ---------- IR ----------
void sendSignal() {
  if (sigLen == 0) return;
  irsend.sendRaw(sigBuf, sigLen, IR_FREQ_KHZ);
}

// Bo thu luon bat tu setup(). Khong goi disableIRIn()/enableIRIn() nua
// vi tren ESP32-S3 de gay reset khi vua thu xong.
void startListen() {
  irrecv.resume();
  rxPhase = RX_LISTEN;
}

void stopListen() {
  // khong lam gi
}

// ---------- Ve man hinh ----------
void header(const char *t) {
  oled.setTextSize(1);
  oled.setTextColor(SSD1306_WHITE);
  oled.setCursor(0, 0);
  oled.print(t);
  oled.drawLine(0, 10, 127, 10, SSD1306_WHITE);
}

void drawItem(int y, const String &s, bool sel) {
  if (sel) {
    oled.fillRect(0, y - 1, 128, 10, SSD1306_WHITE);
    oled.setTextColor(SSD1306_BLACK);
  } else {
    oled.setTextColor(SSD1306_WHITE);
  }
  oled.setCursor(3, y);
  oled.print(s);
  oled.setTextColor(SSD1306_WHITE);
}

void draw() {
  if (!oledOk) return;
  oled.clearDisplay();

  if (screen == S_MAIN) {
    header("TV gone");
    drawItem(18, "Receiving", mainSel == 0);
    drawItem(32, "Save list", mainSel == 1);
    oled.setCursor(0, 54);
    oled.print(sdOk ? "SD: OK" : "SD: loi/khong co");

  } else if (screen == S_RX) {
    header("Receiving");
    oled.setCursor(0, 16);
    if (rxPhase == RX_IDLE) {
      oled.println("OK: bat dau thu");
      oled.println("Down: quay lai");
    } else if (rxPhase == RX_LISTEN) {
      oled.println("Dang cho tin hieu...");
      oled.println("Huong remote vao");
      oled.println("module roi bam nut");
      oled.println();
      oled.println("OK: dung");
    } else {
      oled.print("Da thu: ");
      oled.print(sigLen);
      oled.println(" xung");
      oled.println();
      oled.println("OK:   phat lai");
      oled.println("Up:   luu vao SD");
      oled.println("Down: quay lai");
    }

  } else {  // S_LIST
    header("Save list");
    int total = fileCount + 1;
    int first = listSel - 2;
    if (first < 0) first = 0;
    for (int row = 0; row < 5; row++) {
      int idx = first + row;
      if (idx >= total) break;
      String label = (idx == 0) ? String("< Quay lai") : files[idx - 1];
      drawItem(14 + row * 10, label, idx == listSel);
    }
  }

  if (millis() < toastUntil) {
    oled.fillRect(0, 52, 128, 12, SSD1306_WHITE);
    oled.setTextColor(SSD1306_BLACK);
    oled.setCursor(3, 54);
    oled.print(toast);
    oled.setTextColor(SSD1306_WHITE);
  }
  oled.display();
}

// ---------- Xu ly ----------
void handleMain() {
  if (pressed(bUp))   mainSel = (mainSel + 1) % 2;
  if (pressed(bDown)) mainSel = (mainSel + 1) % 2;
  if (pressed(bOk)) {
    if (mainSel == 0) {
      screen = S_RX;
      rxPhase = RX_IDLE;
    } else {
      loadFileList();
      listSel = 0;
      screen = S_LIST;
    }
  }
}

void pollIr() {
  if (!irrecv.decode(&results)) return;
  if (screen == S_RX && rxPhase == RX_LISTEN && !results.overflow) {
    uint16_t len = results.rawlen;
    if (len > 1) {
      len = len - 1;                       // bo phan tu dau (khoang trong)
      if (len > MAX_RAW) len = MAX_RAW;
      for (uint16_t i = 0; i < len; i++) {
        uint32_t us = (uint32_t)results.rawbuf[i + 1] * kRawTick;
        sigBuf[i] = us > 65535 ? 65535 : (uint16_t)us;
      }
      sigLen = len;
      rxPhase = RX_HAVE;
    }
  }
  irrecv.resume();
}

void handleRx() {
  if (pressed(bDown)) {
    stopListen();
    rxPhase = RX_IDLE;
    screen = S_MAIN;
    return;
  }

  if (pressed(bOk)) {
    if (rxPhase == RX_IDLE) {
      startListen();
    } else if (rxPhase == RX_LISTEN) {
      stopListen();
      rxPhase = (sigLen > 0) ? RX_HAVE : RX_IDLE;
    } else if (rxPhase == RX_HAVE) {
      sendSignal();
      showToast("Da phat");
    }
  }

  if (pressed(bUp) && rxPhase == RX_HAVE) {
    showToast(saveSignal() ? "Da luu vao SD" : "Luu that bai");
  }
}

void handleList() {
  int total = fileCount + 1;

  if (pressed(bUp))   listSel = (listSel + total - 1) % total;
  if (pressed(bDown)) listSel = (listSel + 1) % total;

  if (pressed(bOk)) {
    if (listSel == 0) {
      screen = S_MAIN;
      return;
    }
    if (loadSignal(files[listSel - 1])) {
      sendSignal();
      lastRepeat = millis();
    } else {
      showToast("Doc file loi");
    }
  }

  // giu OK de phat lien tuc, nha OK thi dung
  if (listSel > 0 && digitalRead(PIN_OK) == LOW && millis() - lastRepeat > REPEAT_MS) {
    if (sigLen > 0) sendSignal();
    lastRepeat = millis();
  }
}

// ---------- setup / loop ----------
void setup() {
  pinMode(PIN_UP, INPUT_PULLUP);
  pinMode(PIN_DOWN, INPUT_PULLUP);
  pinMode(PIN_OK, INPUT_PULLUP);

  Serial.begin(115200);  // khong cho Serial, tranh bi treo khi khong cam USB
  Serial.printf("Reset reason: %d\n", (int)esp_reset_reason());

  // OLED
  Wire.begin(PIN_SDA, PIN_SCL);
  Wire.setClock(400000);
  oledOk = oled.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  if (!oledOk) oledOk = oled.begin(SSD1306_SWITCHCAPVCC, 0x3D);
  if (oledOk) {
    oled.clearDisplay();
    oled.setTextSize(2);
    oled.setTextColor(SSD1306_WHITE);
    oled.setCursor(10, 24);
    oled.print("TV gone");
    oled.display();
  }

  // SD (loi cung khong lam treo may)
  SPI.begin(PIN_SD_CLK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
  sdOk = SD.begin(PIN_SD_CS, SPI, 4000000);
  if (sdOk && !SD.exists(SAVE_DIR)) SD.mkdir(SAVE_DIR);

  // IR
  irsend.begin();
  irrecv.enableIRIn();   // bat bo thu mot lan duy nhat
  delay(800);
}

unsigned long lastDraw = 0;

void loop() {
  pollIr();
  switch (screen) {
    case S_MAIN: handleMain(); break;
    case S_RX:   handleRx();   break;
    case S_LIST: handleList(); break;
  }
  if (millis() - lastDraw > 100) {
    draw();
    lastDraw = millis();
  }
  delay(2);
}
