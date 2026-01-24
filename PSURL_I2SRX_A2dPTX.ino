#include "AudioTools.h"

#include "AudioTools/AudioLibs/A2DPStream.h"

I2SStream i2sStream_in;                                   // Access I2S as input stream
I2SStream i2sStream_out;                                  // I2S output stream
AudioInfo info(44100, 2, 16);                             // Audio info for 44.1kHz, stereo, 16-bit depth
A2DPStream a2dpStream;                                    // Bluetooth A2DP stream
ResampleStream resample(a2dpStream);                      // Resampling stream
StreamCopy a2dpcopier(resample, i2sStream_in, 2048 * 2);  // Copy from I2S input to A2DP
StreamCopy i2scopier(i2sStream_out, i2sStream_in);        // Copy from I2S input to I2S output
# define LED_BUILTIN 2
#define STATUS_PIN 27  // This pin goes HIGH when A2DP is connected
# define LED_POWER //  does  not  exist  hardcored  wire
esp_a2d_connection_state_t state;
int vol = 5;
// Variables to alternate between stream copying
unsigned long lastTime = 0;
const long interval = 50;          // Interval in milliseconds to switch between streams
const int nextButtonPin = 12;      // Pin connected to the 'Next' button
unsigned long previousMillis = 0;  // Variable for storing the last time the button was pressed
//const long debounceDelay = 200;    // Debounce delay time in milliseconds
bool buttonPressed = false;         // To track the button press state
unsigned long lastPress = 0;        // To store the last button press time
unsigned long debounceDelay = 300;  // Debounce time in milliseconds
bool checkButton() {
  // Read the current button state

  // Read the button press (assuming the button is pressed to LOW)
  if (digitalRead(nextButtonPin) == LOW) {
    unsigned long currentMillis = millis();
    // Only process the button press if enough time has passed (debouncing)
    if (currentMillis - lastPress > debounceDelay) {
      lastPress = currentMillis;  // Update last press time
      vol++;


      if (vol % 2 == 0) {
        return false;
      } else {
        return true;  // Reset volume if it exceeds the limit (optional)
      }
    }
  }
}
// Arduino Setup
void setup(void) {
  Serial.begin(115200);
  //while (!Serial)    ;  // Wait for serial to be ready
 pinMode(LED_BUILTIN, OUTPUT);
 digitalWrite(LED_BUILTIN, HIGH);
   pinMode(STATUS_PIN, OUTPUT);
  digitalWrite(STATUS_PIN, LOW); // Default: not connected
  //AudioLogger::instance().begin(Serial, AudioLogger::Warning);  // Start logging
  // Initialize A2DP

  // Setup I2S input stream
  auto cfg = i2sStream_in.defaultConfig(RX_MODE);
  cfg.pin_bck = 26;//14;                 // Bit clock pin  (NODEMCU 26,25,14)
  cfg.pin_ws = 25;//15;                  // Word select pin
  cfg.pin_data = 14;//22;                // Data pin
  cfg.port_no = 0;                  // I2S port number
  cfg.i2s_format = I2S_STD_FORMAT;  // Standard I2S format
  cfg.bits_per_sample = 16;
  cfg.buffer_size = 2048;           // Buffer size for I2S input
  cfg.buffer_count = 4;             // Number of buffers
  cfg.sample_rate = 44100;          // Sample rate
  cfg.is_master = false;            // I2S slave mode
  i2sStream_in.begin(cfg);          // Begin I2S input

  // Setup A2DP stream for Bluetooth
  auto cfgA2DP = a2dpStream.defaultConfig(TX_MODE);
  cfgA2DP.name = "ARTIS BT27";  // A2DP device name
                                //a2dpStream.tx_write_timeout_ms = 2000;  // A2DP device name
  cfgA2DP.tx_write_timeout_ms = 300;
  a2dpStream.setVolume(0.9);  // Set volume to max
  a2dpStream.begin(cfgA2DP);  // Begin A2DP streaming
  Serial.println("A2DP started...");
  if(a2dpStream.isConnected()){  Serial.println("✅ A2DP Connected");
  digitalWrite(STATUS_PIN, HIGH); }
  else {  
  Serial.println("❌ A2DP Disconnected");
  digitalWrite(STATUS_PIN, LOW);}

  delay(100); 
  // Setup I2S output stream
  auto config_out = i2sStream_out.defaultConfig(TX_MODE);
  config_out.copyFrom(info);               // Copy audio info (44.1kHz, 2 channels, 16-bit)
  config_out.i2s_format = I2S_STD_FORMAT;  // Standard I2S format
  config_out.is_master = true;             // I2S master mode for output
  config_out.port_no = 1;                  // I2S output port
  config_out.pin_bck = -1;//27;                 // Bit clock pin
  config_out.pin_ws = -1;//26;                  // Word select pin
  config_out.pin_data = -1;//25;                // Data pin
  config_out.buffer_size = 1024;           // Buffer size for I2S output
  config_out.buffer_count = 2;             // Number of buffers
  i2sStream_out.begin(config_out);         // Begin I2S output
  Serial.println("I2S started...");
  // Setup resampler (optional: depending on input/output rates)
  auto rsConfig = resample.defaultConfig();
  rsConfig.step_size = 44100.0 / 44100;  // Resample from 44.0kHz to 44.1kHz
  resample.begin(rsConfig);
}


// Arduino loop - alternate between stream copies
void loop() {

  static bool lastConnected = false;
bool connected = a2dpStream.isConnected();
if (connected != lastConnected) {
  lastConnected = connected;
  Serial.println(connected ? "✅ A2DP Connected" : "❌ A2DP Disconnected");
}


  if (/*checkButton()*/ a2dpStream.isConnected()) {
     digitalWrite(STATUS_PIN, HIGH); // Signal TFT board}
     a2dpcopier.copy();
      delay(1);  // give A2DP a chance to process
    //a2dpcopier.copyMs(1000, info);  // Copy data from I2S to A2DP with 1000ms interval
     digitalWrite(LED_BUILTIN, LOW);
  } else {
    digitalWrite(STATUS_PIN, LOW);
    //i2scopier.copy();
    digitalWrite(LED_BUILTIN, HIGH);
  }
   delay(2); // small non-blocking pause, keeps task scheduling stable
  /*
unsigned long currentMillis = millis();  // Initialize the current time

// First loop: Alternate between the two streams based on a time interval
unsigned long previousMillis = currentMillis;  // Store the initial currentMillis value
while (millis() - previousMillis < 0.5) {   // Execute for 3 second (1000ms)
    // lastTime = previousMillis;  // Optionally store the time when copying starts

    // Copy data from I2S input to another stream (e.g., audio)
    i2scopier.copy();
}

// Update currentMillis after first loop ends
previousMillis = millis();  // Store the time after the first loop finishes

// Second loop: Copy from I2S to A2DP every second
//a2dpcopier.copyMs(1000, info);  // Copy data from I2S to A2DP with 1000ms interval

// Third loop: Continuously copy from A2DP
unsigned long loopStartTime = millis();  // Start time for the next loop
while (millis() - loopStartTime < 1) {  // Run for 5 seconds (5000ms)
    a2dpcopier.copy();  // Continuously copy from A2DP stream
}*/
}
