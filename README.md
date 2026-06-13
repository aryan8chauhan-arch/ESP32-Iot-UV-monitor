# IoT UV Monitoring Node ☀️

An ESP32-based environmental monitoring system that tracks real-time Ultraviolet (UV) radiation levels, provides local OLED UI feedback, and logs geospatial telemetry data to the cloud.

## 🚀 Features
* **Real-Time UV Sensing:** Reads analog voltage from an ML8511 sensor and maps it to the standard UV Index.
* **Geospatial Tracking:** Uses an IP-geolocation API to automatically determine the device's current city, country, latitude, and longitude.
* **Dual Cloud Logging:** Securely pushes timestamped sensor data to both a Firebase Realtime Database and Google Sheets via Google Apps Script.
* **Local UI & Alerts:** Displays connection status, location data, and UV intensity on a 0.96" I2C OLED display. Triggers an active buzzer when UV levels reach "HIGH" (> 7.0 UVI).

## 📂 Repository Structure

    IoT-UV-Monitoring/
    │
    ├── ESP32_config/           # Main Arduino codebase
    │   ├── ESP32_config.ino    # Core logic and cloud integration
    │   └── secrets_template.h  # Template for WiFi and API credentials
    │
    ├── hardware/               # Circuit schematics and wiring guides
    │   └── Hardware_schematic_diagram.png
    │
    ├── docs/                   # Component datasheets
    │   ├── esp32-c5-wroom-1_wroom-1u_datasheet.pdf
    │   ├── ML8511-00FC.pdf
    │   └── SSD1306.pdf
    │
    └── images/                 # Proof of work and database structure
        ├── prototype_image.jpg
        ├── wiring_image.jpg
        ├── google_sheets_image.jpg
        └── firebase_database_image.png

## 🛠️ Hardware & Pin Mapping

**Bill of Materials (BOM):**
* ESP32-C5 Development Board
* ML8511 UV Sensor Breakout
* 0.96" SSD1306 OLED Display (I2C)
* Active Buzzer

| Component | Component Pin | ESP32 GPIO Pin | Notes |
| :--- | :--- | :--- | :--- |
| **ML8511** | OUT | GPIO 2 | Analog UV voltage read |
| | EN | 3.3V | Requires HIGH signal to enable |
| | VIN | 3.3V | Power |
| | GND | GND | Shared System Ground |
| **OLED** | SDA | GPIO 6 | I2C Data |
| | SCL | GPIO 7 | I2C Clock |
| | VCC | 3.3V | Power |
| | GND | GND | Shared System Ground |
| **Buzzer** | Positive (+) | GPIO 9 | Triggered on High UV |
| | Negative (-) | GND | Shared System Ground |

*(See the `hardware/` folder for the complete schematic diagram).*

## ☁️ Cloud Integration & Data Architecture

When the sensor is triggered, the ESP32 generates a JSON payload containing the telemetry data and POSTs it securely to two separate cloud endpoints.

**Standard JSON Payload:**
    {
      "timestamp": "2026-02-14 14:30:00",
      "country": "India",
      "city": "Delhi",
      "lat": 28.65,
      "lon": 77.23,
      "uvVoltage": 1.25,
      "uvIndex": 6.64,
      "uvLevel": "HIGH"
    }

### 1. Firebase Realtime Database
The system creates a new unique push ID under the main `uv_readings` node for every event.
* **Setup:** Create a Firebase project, initialize a Realtime Database, and set your read/write rules. 
* **Integration:** Paste your database URL (e.g., `https://<your-project>.firebaseio.com`) into the `secrets.h` file.

### 2. Google Sheets via Apps Script
Data is appended to a Google Sheet for long-term historical logging and easy CSV export.
* **Setup:** Create a new Google Sheet with columns matching the JSON payload keys. Go to `Extensions > Apps Script` and deploy a script using the `doPost(e)` function to parse incoming JSON and append it to the active sheet. Deploy it as a "Web App" accessible by "Anyone".
* **Integration:** Paste the resulting deployment URL (`https://script.google.com/macros/...`) into the `secrets.h` file.

## 💻 Software Setup & Installation

**1. Required Libraries:**
Ensure you have the following installed in your Arduino IDE:
* `ArduinoJson` (by Benoit Blanchon)
* `Adafruit GFX Library`
* `Adafruit SSD1306`

**2. Credential Management:**
To keep API keys secure, this project uses a separate header file. 
1. Navigate to the `ESP32_config` folder.
2. Duplicate `secrets_template.h` and rename it to `secrets.h`.
3. Fill in your specific WiFi credentials, Google Sheets Web App URL, and Firebase Database URL inside `secrets.h`. 
*(Note: `secrets.h` is included in the `.gitignore` and will not be pushed to the repository).*

**3. Flashing the Board:**
Compile and upload `ESP32_config.ino` to your ESP32 board. Open the Serial Monitor at `115200` baud to view the connection sequence and real-time telemetry output.
