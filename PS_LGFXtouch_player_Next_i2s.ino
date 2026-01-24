#include <WiFi.h>
#include <NTPClient.h>
#include <WiFiUdp.h>

#include "AudioTools.h"
#include "AudioTools/Disk/AudioSourceSDMMC.h"
#include "AudioTools/AudioCodecs/CodecMP3Helix.h"
//#include "AudioTools/AudioLibs/SDIndex.h"
#include <LovyanGFX.hpp>
#include <Preferences.h>    // Library for saving preferences
#include <Arduino.h>
#include <SD_MMC.h>
static LGFX tft;
static LGFX_Sprite canvas(&tft);        // オフスクリーン描画用バッファ
static LGFX_Sprite clockbase(&canvas);  // 時計の文字盤パーツ
static LGFX_Sprite needle1(&canvas);    // 長針・短針パーツ
static LGFX_Sprite shadow1(&canvas);    // 長針・短針の影パーツ
static LGFX_Sprite needle2(&canvas);    // 秒針パーツ
static LGFX_Sprite shadow2(&canvas);    // 秒針の影パーツ


//static uint64_t count = rand() % oneday;      // 現在時刻 (ミリ秒カウンタ)
static int32_t width = 239;             // 時計の縦横画像サイズ
static int32_t halfwidth = width >> 1;  // 時計盤の中心座標
static auto transpalette = 0;           // 透過色パレット番号
static float zoom;                      // 表示倍率

#ifdef min
#undef min
#endif

const char* ssid = "XXX";
const char* password = "XXX";

int clk = 12;
int cmd = 11;
int d0 = 13;
int d1 = 13;
int d2 = 11;
int d3 = 12;               // GPIO 34 is not broken-out on ESP32-S3-DevKitC-1 v1.1
const int volumePin = 18;  // Volume control pin (could be a button or potentiometer)
float vol = 3.0;           // Default volume level
File audioFile;
unsigned long lastPress = 0;        // To store the last button press time
unsigned long debounceDelay = 300;  // Debounce time in milliseconds
// NTP setup
WiFiUDP udp;
NTPClient timeClient(udp, "pool.ntp.org", 0, 60000);  // 60000 ms = 1-minute update interval
unsigned long previousMillis = 0;                     // For tracking time
unsigned long interval = 1000;                        // 1 second interval for the clock update
unsigned long currentMillis = 0;                      // To store current millis
unsigned long count = 0;
const unsigned long oneday = 86400000;  // 24 hours in milliseconds
unsigned long epochTime = 0;            // To store the epoch time from NTP
unsigned long millisAtSync = 0;         // Store millis at the time of NTP sync
// Time zone offset for India Standard Time (IST), UTC +5:30
const long timeZoneOffset = 11 * 3600 + 13 * 60;  // 5 hours 30 minutes in seconds

#define SAMPLE_RATE 44100
#define CHANNEL_COUNT 1
#define BITS_PER_SAMPLE 16
const char* startFilePath = "/Music/";
const char* ext = "mp3";
AudioInfo finalAudoPropsInfo(SAMPLE_RATE, CHANNEL_COUNT, BITS_PER_SAMPLE);
AudioSourceSDMMC source(startFilePath, ext);
I2SStream i2s;
MP3DecoderHelix decoder;
MetaDataFilter filter(decoder);
AudioPlayer player(source, i2s, decoder);
void touch_calibration();
// Declare btns struct and cur_btn variable above their use
struct _btns {
  uint16_t x;
  uint16_t y;
  uint16_t w;
  uint16_t h;
  uint8_t a;
  uint8_t s;
  uint16_t color;  // Store the current button color
};
typedef _btns btns;
uint8_t idx = 0;
int cur_btn;  // Declare cur_btn to keep track of the current button index

void SetSD_MMC() {
  if (!SD_MMC.setPins(clk, cmd, d0, d1, d2, d3)) {
    Serial.println("Pin change failed!");
    return;
  }
  bool rlst = SD_MMC.begin("/sdcard", true);
  if (!rlst) {
    Serial.println("SD init failed");
    //tft.fillScreen(TFT_PINK);
    tft.setTextColor(TFT_GOLD);
    tft.setTextSize(2);
    tft.setCursor(8, 10);
    tft.print(F("SD init failed"));
  } else {
    Serial.println("SD init success");
    Serial.printf("Detected SdCard insert: %.2f GB\r\n", SD_MMC.cardSize() / 1024.0 / 1024.0 / 1024.0);
    // tft.fillScreen(TFT_BLUE);
    tft.setTextColor(TFT_GOLD);
    tft.setTextSize(3);
    tft.setCursor(8, 20);
    tft.print(F("SDMMC_Player"));
  }
}

Preferences pref;        // Preferences for storing volume settings
unsigned long last = 0;  // Debounce variable

enum action {
  VOLUME_UP = 0,
  VOLUME_DOWN = 1,
  STATION_UP = 2,
  STATION_DOWN = 3,
  PLAY = 4,
  PREVIOUS = 5,
  NEXT = 6
};

enum status {
  RELEASED = 0,
  PRESSED = 1
};

btns btn[7];  // Define the button array

// Function to generate a random color
uint16_t randomColor() {
  uint8_t r = random(0, 255);    // Red component
  uint8_t g = random(0, 255);    // Green component
  uint8_t b = random(0, 255);    // Blue component
  return tft.color565(r, g, b);  // Convert to 16-bit color
}

void draw_button(btns b) {
  uint16_t color = b.color;  // Use the button's stored color

  uint8_t r = 4, o = r * 3;

  // Button shapes and colors
  switch (b.a) {
    case VOLUME_UP:
      tft.fillTriangle(b.x + b.w / 2, b.y + o, b.x + o, b.y + b.h - o, b.x + b.w - o, b.y + b.h - o, color);
      break;
    case VOLUME_DOWN:
      tft.fillTriangle(b.x + o, b.y + o, b.x + b.w / 2, b.y + b.h - o, b.x + b.w - o, b.y + o, color);
      break;
    case PLAY:
      tft.fillRect(b.x, b.y, b.w, b.h, color);  // Play button as rectangle
      tft.setTextColor(randomColor());
      tft.setTextSize(2);
      tft.setCursor(b.x + 5, b.y + b.h / 3 - 8);
      tft.print("PLAY");
      tft.setTextColor(randomColor());
      tft.setCursor(b.x + 5, b.y + 2 * b.h / 3 - 2);
      tft.print("STOP");
      // tft.drawString("STOP", b.x, b.y + b.h / 2 - 10, 0.1);
      break;
    case NEXT:
      tft.fillTriangle(b.x + b.w / 2, b.y + o, b.x + o, b.y + b.h - o, b.x + b.w - o, b.y + b.h - o, color);
      //  tft.fillTriangle(b.x, b.y + b.h / 2, b.x + b.w, b.y + b.h / 2, b.x + b.w / 2, b.y, color);  // Horizontal triangle for prvious button(earlier stop)
      break;
    case PREVIOUS:
      //  tft.fillRect(b.x, b.y, b.w, b.h, color);  // Rectangle for next button
      // tft.fillTriangle(b.x+o, b.y + b.h / 2, b.x + b.w+o, b.y + b.h / 2, b.x + b.w / 2, b.y+o, color);  // Horizontal triangle for next button
      tft.fillTriangle(b.x + o, b.y + o, b.x + b.w / 2, b.y + b.h - o, b.x + b.w - o, b.y + o, color);
      break;
  }
}

void write_volume(float vol) {
  tft.fillRect(40, 255, 20, 15, tft.color565(0, 0, 0));  // Gold background for volume
  String svol = String(vol * 10);                        // Convert volume to integer for display
  if (svol.length() < 1) svol = "0" + svol;
  tft.setCursor(20, 255);
  tft.setTextColor(randomColor(), TFT_BLACK);  // Black text for volume
  tft.setTextSize(2);
  tft.print(svol.toInt());
}
uint16_t calData[8];  //nullptr; //You need 6 values, right?
void spriteclock();
void setup() {
  Serial.begin(115200);
  pinMode(volumePin, INPUT_PULLUP);
  tft.init();  // Initialize the display

  //touch_calibration();
  uint16_t calData[] = { 366, 201, 322, 3694, 3783, 225, 3780, 3620 };  //You need 8 values, right?
  tft.setTouchCalibrate(calData);

  SetSD_MMC();
  //AudioLogger::instance().begin(Serial, AudioLogger::Info);

  // Initialize buttons for volume control and playback
  // Volume Down button
  btn[0].x = 5;          // Position on the left side
  btn[0].y = 150 + 120;  // Space for top button
  btn[0].w = 60;
  btn[0].h = 60;
  btn[0].a = VOLUME_DOWN;
  btn[0].s = RELEASED;
  btn[0].color = randomColor();  // Set initial random color

  // Volume Up button
  btn[1].x = 5;  // Positioned directly below Volume Down button
  btn[1].y = 75 + 120;
  btn[1].w = 60;
  btn[1].h = 60;
  btn[1].a = VOLUME_UP;
  btn[1].s = RELEASED;
  btn[1].color = randomColor();  // Set initial random color

  // Play button (center)
  btn[2].x = 90;         // Positioned in the center horizontally
  btn[2].y = 120 + 120;  // Middle of the screen vertically
  btn[2].w = 60;
  btn[2].h = 40;
  btn[2].a = PLAY;
  btn[2].s = RELEASED;
  btn[2].color = randomColor();  // Set initial random color

  // Stop button positioned right of Play
  btn[3].x = 170;  // Right of Play button
  btn[3].y = 150 + 120;
  btn[3].w = 60;
  btn[3].h = 60;
  btn[3].a = PREVIOUS;
  btn[3].s = RELEASED;
  btn[3].color = randomColor();  // Set initial random color

  // Next button positioned below Stop
  btn[4].x = 170;  // Right of Play button
  btn[4].y = 75 + 120;
  btn[4].w = 60;
  btn[4].h = 60;
  btn[4].a = NEXT;
  btn[4].s = RELEASED;
  btn[4].color = randomColor();  // Set initial random color
 // Redraw all buttons 
  for (int i = 0; i < 5; i++) {  // Update to 5 buttons
    draw_button(btn[i]);
  }
  pref.begin("settings", false);
  vol = pref.getFloat("volume", 3.0);  // Retrieve saved volume
  write_volume(vol);                   // Display the volume on the screen

  auto config = i2s.defaultConfig(TX_MODE);
  config.pin_bck = 15;
  config.pin_ws = 16;
  config.pin_data = 17;
  config.copyFrom(finalAudoPropsInfo);
  config.i2s_format = I2S_STD_FORMAT;
  config.buffer_size = 1024;
  config.buffer_count = 2;
  config.is_master = true;
  i2s.begin(config);
  player.begin(idx, false);
  player.setVolume(vol);  // Set the volume level
  
   WiFi.begin(ssid, password);
    spriteclock();
}

void updateVolume() {
  if (digitalRead(volumePin) == LOW) {
    unsigned long currentMillis = millis();
    if (currentMillis - lastPress > debounceDelay) {
      lastPress = currentMillis;
      vol++;
      if (vol <= 10) {
        player.setVolume(vol / 10.0);
        //write_volume(vol);
      } else {
        vol = 0;
        player.setVolume(vol);  // Reset volume to 0
       // write_volume(vol);
      }
    }
  }
}
void update7Seg(int32_t hour, int32_t min) {  // 時計盤のデジタル表示部の描画
  int x = clockbase.getPivotX() - 69;
  int y = clockbase.getPivotY();
  clockbase.setCursor(x, y);
  clockbase.setTextColor(5);  // 消去色で 88:88 を描画する
  clockbase.print("88:88");
  clockbase.setCursor(x, y);
  clockbase.setTextColor(12);  // 表示色で時:分を描画する
  clockbase.printf("%02d:%02d", hour, min);
}

void drawDot(int pos, int palette) {
  bool flg = 0 == (pos % 5);            // ５目盛り毎フラグ
  float rad = pos * 6 * -0.0174532925;  // 時計盤外周の目盛り座標を求める
  float cosy = -cos(rad) * (halfwidth * 10 / 11);
  float sinx = -sin(rad) * (halfwidth * 10 / 11);
  canvas.fillCircle(halfwidth + sinx, halfwidth + cosy, flg * 3 + 1, palette);
}

void drawClock(uint64_t time) {  // 時計の描画
  static int32_t p_min = -1;
  int32_t sec = time / 1000;
  int32_t min = sec / 60;
  if (p_min != min) {  // 分の値が変化していれば時計盤のデジタル表示部分を更新
    p_min = min;
    update7Seg(min / 60, min % 60);
  }
  clockbase.pushSprite(0, 0);  // 描画用バッファに時計盤の画像を上書き

  drawDot(sec % 60, 14);
  drawDot(min % 60, 15);
  drawDot(((min / 60) * 5) % 60, 15);

  float fhour = (float)time / 120000;   // 短針の角度
  float fmin = (float)time / 10000;     // 長針の角度
  float fsec = (float)time * 6 / 1000;  // 秒針の角度
  int px = canvas.getPivotX();
  int py = canvas.getPivotY();
  shadow1.pushRotateZoom(px + 2, py + 2, fhour, 1.0, 0.7, transpalette);  // 針の影を右下方向にずらして描画する
  shadow1.pushRotateZoom(px + 3, py + 3, fmin, 1.0, 1.0, transpalette);
  shadow2.pushRotateZoom(px + 4, py + 4, fsec, 1.0, 1.0, transpalette);
  needle1.pushRotateZoom(fhour, 1.0, 0.7, transpalette);  // 針を描画する
  needle1.pushRotateZoom(fmin, 1.0, 1.0, transpalette);
  needle2.pushRotateZoom(fsec, 1.0, 1.0, transpalette);

  canvas.pushRotateZoom(0, zoom, zoom, transpalette);  // 完了した時計盤をtftに描画する
  tft.display();
}

void loop() {

  currentMillis = millis();  // Get the current time (milliseconds since program start)

  // Calculate the time elapsed since NTP sync and add it to the epoch time
  unsigned long elapsedMillis = currentMillis - millisAtSync;
  unsigned long currentEpochTime = epochTime + (elapsedMillis / 1000);  // Convert to seconds

  // Adjust the epoch time to account for the time zone offset (UTC +5:30)
  unsigned long localTime = currentEpochTime + timeZoneOffset;

  // Check if it's time to update (every 1 second)
  if (currentMillis - previousMillis >= interval) {
    previousMillis = currentMillis;  // Save the last update time

    // Convert local time to milliseconds and adjust for timezone (5 hours 30 minutes offset)
    uint64_t actualTime = (localTime * 1000);  // Convert to milliseconds
    count = actualTime % oneday;               // Ensure count resets after 24 hours

    // Adjust color for the second hand dynamically
    int32_t tmp = (count % 1000) >> 3;
    canvas.setPaletteColor(8, 255 - (tmp >> 1), 255 - (tmp >> 1), 200 - tmp);  // Adjust second hand color dynamically

    drawClock(count);  // Function to draw the clock based on updated time
  }
  /*
   static uint32_t p_milli = 0;
  uint32_t milli = lgfx::millis() % 1000;
  if (p_milli > milli) count += 1000 + (milli - p_milli);
  else                 count +=        (milli - p_milli);
  p_milli = milli;

  int32_t tmp = (count % 1000) >> 3;
  canvas.setPaletteColor(8,randomColor());//(8, 255 - (tmp>>1), 255 - (tmp>>1), 200 - tmp); // 秒針の描画色を変化させる
//count += 60000;
  if ( count > oneday ) { count -= oneday; }
  drawClock(count);*/
  //updateVolume();  // Check if the volume pin is triggered
  player.copy();
  /*
  if (player.isActive() != true) {
    tft.setTextColor(TFT_RED);
    tft.setTextSize(2);
    tft.setCursor(8, 180);
    tft.print(F("Player not active"));
    delay(1000);
    AudioSourceSDMMC source(startFilePath, ext);
    player.setVolume(0.3);
    if (player.begin()) {
      tft.setTextColor(TFT_GREEN);
      tft.setTextSize(2);
      tft.setCursor(8, 100);
      tft.print(F("Player SD custom"));
    }
  }*/

  uint16_t x, y;
  if (millis() - last > 200) {
    if (tft.touch()) {
      last = millis();
      if (tft.getTouch(&x, &y)) {
        Serial.print("x :");
        Serial.println(x);
        Serial.print("y :");
        Serial.println(y);
        for (uint8_t i = 0; i < 5; i++) {  // Update to 5 buttons (Volume + Play + Stop + Next)
          if (x >= btn[i].x && x <= (btn[i].x + btn[i].w) && y >= btn[i].y && y <= (btn[i].y + btn[i].h)) {
            cur_btn = i;  // Track the selected button
            btn[cur_btn].s = PRESSED;
            btn[cur_btn].color = randomColor();  // Change the button color to random
            draw_button(btn[cur_btn]);           // Draw pressed button

            switch (btn[cur_btn].a) {

              case VOLUME_UP:
                if (player.isActive()) {
                  if (vol < 10) {
                    vol++;
                    pref.putFloat("volume", vol);  // Save volume
                    write_volume(vol);             // Display volume
                                                   /* tft.setTextColor(TFT_GREEN, TFT_BLACK);
                  tft.setTextSize(2);
                  tft.setCursor(0, 50);
                  tft.print(F("Volume"));
                  tft.setCursor(90, 50);
                  tft.print(vol*10);*/
                    // tft.drawString(String(vol), 30, 120, 3);
                    player.setVolume(vol / 10.0);  // Update volume
                  }
                }
                break;
              case VOLUME_DOWN:
                if (player.isActive()) {
                  if (vol > 0) {
                    vol--;
                    pref.putFloat("volume", vol);  // Save volume
                    write_volume(vol);             // Display volume
                    player.setVolume(vol / 10.0);  // Update volume
                                                   /* tft.setTextColor(TFT_GREEN, TFT_BLACK);
                  tft.setTextSize(2);
                  tft.setCursor(0, 50);
                  tft.print(F("Volume"));
                  tft.setCursor(90, 50);
                  tft.print(vol*10);*/
                    //  tft.drawString(String(vol), 30, 120, 3);
                    player.setVolume(vol / 10.0);  // Update volume
                  }
                }
                break;
              case PLAY:
                if (!player.isActive() || player.next() == 0 || player.previous() == 0) {
                  player.play();
                  tft.setTextColor(randomColor(), TFT_BLACK);
                  // tft.print(vol);
                  tft.drawString("Playing", 60, 300, 3);
                  tft.drawString(String(idx), 150, 300, 0.5);

                } else {
                  player.stop();
                  tft.setTextColor(randomColor(), TFT_BLACK);
                  // tft.print(vol);
                  tft.fillRect(105, 300, 50, 15, tft.color565(0, 0, 0));
                  tft.drawString("Stoped", 60, 300, 3);

                }  // Start playing




                break;
              case PREVIOUS:
                if (player.isActive()) {

                  if (player.previous() <= 0) {
                    idx = 0;
                    player.setIndex(idx);
                    tft.setTextColor(randomColor(), TFT_BLACK);
                    tft.drawString(startFilePath, 0, 50, 1);
                    tft.drawString(String(idx), 150, 300, 0.5);
                  } else {
                    //player.previous();
                    idx--;
                    player.setIndex(idx);
                    tft.setTextColor(randomColor(), TFT_BLACK);
                    tft.drawString(startFilePath, 0, 50, 1);
                    tft.drawString(String(idx), 150, 300, 0.5);
                  }  //  Move to  previous  track

                  tft.setTextColor(randomColor(), TFT_BLACK);
                  // tft.print(vol);
                  tft.fillRect(170, 248, 80, 15, tft.color565(0, 0, 0));  //erase  next
                  tft.drawString("Previous", 152, 265, 0.5);
                }
                break;
              case NEXT:
                if (player.isActive() || player.next() == 0) {
                  if (player.next() == 0) {
                    idx = 0;
                    player.setIndex(idx);
                    tft.setTextColor(randomColor(), TFT_BLACK);
                    tft.drawString(String(idx), 150, 300, 0.5);
                  } else {
                    //player.next();
                    idx++;
                    player.setIndex(idx);
                    tft.setTextColor(randomColor(), TFT_BLACK);
                    tft.drawString(String(idx), 150, 300, 0.5);
                  }
                  // Move to next track
                  tft.setTextColor(randomColor(), TFT_BLACK);
                  // tft.print(vol);
                  tft.fillRect(152, 265, 100, 15, tft.color565(0, 0, 0));  // erase  previous

                  tft.drawString("Next", 170, 248, 0.5);
                  tft.setTextColor(randomColor(), TFT_BLACK);
                  tft.drawString(startFilePath, 0, 50, 1);
                  //tft.drawString(String(player.next()), 90, 120, 3); // not  working
                  player.setVolume(vol / 10.0);  // Update volume
                }
                break;
            }
            delay(200);  // Debounce delay
          }
        }
      }
    }
  }

  // Redraw all buttons periodically
  for (int i = 0; i < 5; i++) {  // Update to 5 buttons
    draw_button(btn[i]);
  }
}

void spriteclock() {
  while (WiFi.status() != WL_CONNECTED) {
    delay(1000);
    Serial.println("Connecting to WiFi...");
  }
  Serial.println("WiFi Connected");
  tft.setTextColor(TFT_GREEN, TFT_BLACK);
  tft.setTextSize(2);
  tft.setCursor(20, 2);
  tft.print(F("WiFi Connected"));

  // Initialize NTP client
  timeClient.begin();
  timeClient.update();  // Update once to get the time

  // Save the epoch time from the NTP client and the millis() at this moment
  epochTime = timeClient.getEpochTime();
  millisAtSync = millis();

  // Disconnect Wi-Fi after obtaining the time
  WiFi.disconnect();
  Serial.println("WiFi disconnected");
  tft.setTextColor(TFT_RED, TFT_BLACK);
  tft.setTextSize(2);
  tft.setCursor(20, 2);
  tft.print(F("WiFi disConnected"));
  // Continue with the clock functionality
  previousMillis = millis();                                            // Initialize the time for the clock
  zoom = (float)(std::min(tft.width(), tft.height())) / (1.5 * width);  // 表示が画面にフィットするよう倍率を調整

  tft.setPivot(tft.width() >> 1, tft.height() >> 1);  // 時計描画時の中心を画面中心に合わせる

  canvas.setColorDepth(lgfx::palette_4bit);  // 各部品を４ビットパレットモードで準備する
  clockbase.setColorDepth(lgfx::palette_4bit);
  needle1.setColorDepth(lgfx::palette_4bit);
  shadow1.setColorDepth(lgfx::palette_4bit);
  needle2.setColorDepth(lgfx::palette_4bit);
  shadow2.setColorDepth(lgfx::palette_4bit);
  // パレットの初期色はグレースケールのグラデーションとなっており、
  // 0番が黒(0,0,0)、15番が白(255,255,255)
  // 1番～14番は黒から白へ段階的に明るさが変化している
  //
  // パレットを使う場合、描画関数は色の代わりに0～15のパレット番号を指定する

  canvas.createSprite(width, width);  // メモリ確保
  clockbase.createSprite(width, width);
  needle1.createSprite(9, 119);
  shadow1.createSprite(9, 119);
  needle2.createSprite(3, 119);
  shadow2.createSprite(3, 119);

  canvas.fillScreen(transpalette);  // 透過色で背景を塗り潰す (create直後は0埋めされているので省略可能)
  clockbase.fillScreen(transpalette);
  needle1.fillScreen(transpalette);
  shadow1.fillScreen(transpalette);

  clockbase.setTextFont(4);  // フォント種類を変更(時計盤の文字用)
  clockbase.setTextDatum(lgfx::middle_center);
  clockbase.fillCircle(halfwidth, halfwidth, halfwidth, 6);  // 時計盤の背景の円を塗る
  clockbase.drawCircle(halfwidth, halfwidth, halfwidth - 1, 15);
  for (int i = 1; i <= 60; ++i) {
    float rad = i * 6 * -0.0174532925;  // 時計盤外周の目盛り座標を求める
    float cosy = -cos(rad) * (halfwidth * 10 / 11);
    float sinx = -sin(rad) * (halfwidth * 10 / 11);
    bool flg = 0 == (i % 5);                                                           // ５目盛り毎フラグ
    clockbase.fillCircle(halfwidth + sinx + 1, halfwidth + cosy + 1, flg * 3 + 1, 4);  // 目盛りを描画
    clockbase.fillCircle(halfwidth + sinx, halfwidth + cosy, flg * 3 + 1, 12);
    if (flg) {  // 文字描画
      cosy = -cos(rad) * (halfwidth * 10 / 13);
      sinx = -sin(rad) * (halfwidth * 10 / 13);
      clockbase.setTextColor(1);
      clockbase.drawNumber(i / 5, halfwidth + sinx + 1, halfwidth + cosy + 4);
      clockbase.setTextColor(15);
      clockbase.drawNumber(i / 5, halfwidth + sinx, halfwidth + cosy + 3);
    }
  }
  clockbase.setTextFont(7);

  needle1.setPivot(4, 100);  // 針パーツの回転中心座標を設定する
  shadow1.setPivot(4, 100);
  needle2.setPivot(1, 100);
  shadow2.setPivot(1, 100);

  for (int i = 6; i >= 0; --i) {  // 針パーツの画像を作成する
    needle1.fillTriangle(4, -16 - (i << 1), 8, needle1.height() - (i << 1), 0, needle1.height() - (i << 1), 15 - i);
    shadow1.fillTriangle(4, -16 - (i << 1), 8, shadow1.height() - (i << 1), 0, shadow1.height() - (i << 1), 1 + i);
  }
  for (int i = 0; i < 7; ++i) {
    needle1.fillTriangle(4, 16 + (i << 1), 8, needle1.height() + 32 + (i << 1), 0, needle1.height() + 32 + (i << 1), 15 - i);
    shadow1.fillTriangle(4, 16 + (i << 1), 8, shadow1.height() + 32 + (i << 1), 0, shadow1.height() + 32 + (i << 1), 1 + i);
  }
  needle1.fillTriangle(4, 32, 8, needle1.height() + 64, 0, needle1.height() + 64, 0);
  shadow1.fillTriangle(4, 32, 8, shadow1.height() + 64, 0, shadow1.height() + 64, 0);
  needle1.fillRect(0, 117, 9, 2, 15);
  shadow1.fillRect(0, 117, 9, 2, 1);
  needle1.drawFastHLine(1, 117, 7, 12);
  shadow1.drawFastHLine(1, 117, 7, 4);

  needle1.fillCircle(4, 100, 4, 15);
  shadow1.fillCircle(4, 100, 4, 1);
  needle1.drawCircle(4, 100, 4, 14);

  needle2.fillScreen(9);
  shadow2.fillScreen(3);
  needle2.drawFastVLine(1, 0, 119, 8);
  shadow2.drawFastVLine(1, 0, 119, 1);
  needle2.fillRect(0, 99, 3, 3, 8);

  tft.startWrite();

  //  shadow1.pushSprite(&tft,  0, 0); // デバッグ用、パーツを直接tftに描画する
  //  needle1.pushSprite(&tft, 10, 0);
  //  shadow2.pushSprite(&tft, 20, 0);
  //  needle2.pushSprite(&tft, 25, 0);
}



void touch_calibration() {

  if (tft.touch()) {
    if (tft.width() < tft.height()) tft.setRotation(tft.getRotation() ^ 1);

    // 画面に案内文章を描画します。
    tft.setTextDatum(textdatum_t::middle_center);
    tft.drawString("touch the arrow marker.", tft.width() >> 1, tft.height() >> 1);
    tft.setTextDatum(textdatum_t::top_left);

    // タッチを使用する場合、キャリブレーションを行います。画面の四隅に表示される矢印の先端を順にタッチしてください。
    uint16_t fg = TFT_WHITE;
    uint16_t bg = TFT_BLACK;
    if (tft.isEPD()) std::swap(fg, bg);
    tft.calibrateTouch(calData, fg, bg, std::max(tft.width(), tft.height()) >> 3);
    for (int i = 0; i <= 7; i++) {
      Serial.print(calData[i]);
      Serial.print(" ,");
    }
  }

  tft.fillScreen(TFT_BLACK);
  tft.setRotation(0);
}
