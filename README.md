ESP8266 AP + WebForm + EEPROM Storage + RGB LED + Long-Press Reset

This project sets up an ESP8266 as a self-contained Wi-Fi access point that serves a configuration web form.
User input (such as vehicle number and RTMP stream links) is stored in EEPROM, allowing persistent configuration even after power cycles.
An RGB LED indicates system states, and a long button press resets the configuration to factory defaults.

✨ Features

🛰️ Wi-Fi Access Point Mode

SSID: PILAB-GPS

Password: pilab@123

🌐 Web Configuration Page

Access via browser at: http://192.168.4.1/

Form fields:

Vehicle Number (required)

RTMP Link 1 (required)

RTMP Link 2–4 (optional)

Data is stored in EEPROM as JSON.

💾 EEPROM Configuration Storage

Configuration is saved persistently (max 512 bytes).

JSON stored with validation magic bytes to ensure integrity.

💡 RGB LED Status Indicators

Color	Meaning
🔴 Red (solid)	AP mode (no configuration)
🔵 Blue (blinking)	Normal mode (config found)
⚫ Off	Idle/blink cycle off state

🔘 Button Functionality (GPIO12)

Short press: No action

Long press (3 seconds): Factory reset (clears EEPROM + restarts)

🧩 Hardware Setup
Component	ESP8266 Pin	Description
Red LED	D1 (GPIO5)	RGB LED - Red
Green LED	D0 (GPIO16)	RGB LED - Green
Blue LED	D2 (GPIO4)	RGB LED - Blue
Push Button	D6 (GPIO12)	Factory Reset Button

Note: Use a common cathode RGB LED and appropriate current-limiting resistors.

⚙️ How It Works

On startup, the ESP8266 checks for saved configuration in EEPROM.

If configuration exists, the LED blinks blue and the web server runs using stored data.

If no configuration, the ESP starts in Access Point (AP) mode:

Wi-Fi SSID: PILAB-GPS

Password: pilab@123

Open http://192.168.4.1 to configure.

When the form is submitted, data is saved to EEPROM, and the device automatically restarts.

Hold the button for 3 seconds to clear configuration and reboot into AP mode again.

🧠 EEPROM Layout
Address	Purpose	Size
0–3	Magic number (0xA5A55A5A)	4 bytes
4–5	Config length	2 bytes
6–511	JSON data	up to 506 bytes
🛠️ Dependencies

ESP8266 Core for Arduino

ESP8266WiFi.h

ESP8266WebServer.h

EEPROM.h

Install the ESP8266 board support via Arduino IDE → Boards Manager → esp8266.

🚀 Usage

Flash the code to your ESP8266.

Power up the board — the LED should turn red (AP mode).

Connect to Wi-Fi:

SSID: PILAB-GPS
PASS: pilab@123


Open browser and go to http://192.168.4.1/.

Fill out the form and click Submit & Restart.

After restart, the LED will blink blue indicating normal operation.

🔄 Factory Reset

Hold the button (GPIO12) for 3 seconds.

The LED will go off, and the ESP will restart into AP mode with a clean EEPROM.

📜 License

This project is released under the MIT License.
Feel free to modify, distribute, and use it in your own projects.

👨‍💻 Author

Developed by sumit patel
Contact: +919328924042
