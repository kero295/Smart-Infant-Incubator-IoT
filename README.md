# Smart Infant Incubator IoT Project

> **An ESP32-based prototype for automated neonatal care featuring predictive AI, real-time telemetry, and safety-critical fail-safes.**

## 📌 Project Overview
The Smart Infant Incubator is a comprehensive 5-layer IoT framework designed to continuously monitor and autonomously respond to the environmental and vital needs of a neonate. Built on an ESP32 micro-controller, the system integrates real-time sensor polling, MQTT cloud telemetry, a Node-RED visualization dashboard, and a Python-based Machine Learning pipeline to assess risk levels. 

Crucially, the system features a **hard-coded safety-critical reflex architecture** that prioritizes local physical safety over remote cloud directives, ensuring infant well-being even during network disconnections or sensor failures.

---

## 🏗️ The 5-Layer IoT Architecture

1. **Visualization Layer:** Node-RED UI dashboard, ThingSpeak historical storage, and real-time AI analysis metrics.
2. **Communication Layer:** Wi-Fi and MQTT protocol via HiveMQ (Port: 1883) utilizing structured JSON payloads.
3. **Output Layer:** Hardware relays (Heater, Fan, Humidifier), localized alerts (Buzzer, UV, RGB LED), and local OLED SSD1306 telemetry.
4. **Control Layer:** ESP32 core logic handling sensor reading, scenario evaluation, execution priority, and emergency state overrides.
5. **Sensing Layer:** 
    * *Vitals:* MAX30102 (Heart Rate & SpO2)
    * *Environment:* DHT11 (Temp/Humidity), MQ135 (Air Quality), LDR (Light), Water Level Sensor
    * *Security:* Reed Switch (Door), IR Sensor (Presence)

---

## 🧠 Core System Logic & Execution Priority

The ESP32 firmware operates on a strict execution loop to ensure deterministic responsiveness:
1. Wi-Fi & MQTT Maintenance
2. Sensor Polling (HR/Temp/Air/Light)
3. Emergency State Evaluation
4. Climate Control Logic
5. OLED & Telemetry Publishing

### Operational Targets & Clinical Thresholds
* **Temperature:** Regulated to a target of 36.5 °C. (High: 37.5 °C, Critical: 38.0 °C)
* **Humidity:** Maintained at 55% (Min: 45%, Max: 70%).
* **Air Quality (MQ135):** Baseline at 2200. (Warning: 2860, Critical: 3520).
* **Vitals:** MAX30102 batches 100 samples utilizing the Maxim algorithm.

---

## 🛡️ Safety-Critical Fail-Safes & Cloud Command Filtering

A core principle of this project is that **local physical safety of the infant unconditionally overrides remote cloud directives.**

* **The Reflex (Local Override):** If a sensor disconnects or reads an invalid value (e.g., an SpO2 reading of `-1`), the ESP32 intercepts the error locally. It instantly forces the Fan ON, turns the Heater/Humidifier OFF, flashes RGB RED, and sounds the buzzer.
* **Cloud Command Blocking:** During an active emergency, incoming MQTT JSON commands (e.g., `{"device":"heater", "command":"ON"}`) are blocked by the ESP32 firewall logic to prevent unsafe remote operation.
* **Sticky Emergency State:** Manual emergency mode and critical fault states are "sticky." They cannot be cleared automatically and require a hard `RESET` command to resume normal operation.

---

## 🤖 Predictive AI Risk Pipeline

The project utilizes a Machine Learning "Brain" to assess clinical risk beyond basic thresholding:
1. **Telemetry Capture:** ESP32 publishes data to ThingSpeak via MQTT/Node-RED.
2. **Python Data Prep:** A Flask API cleans and prepares the data.
3. **RandomForest Engine:** A trained Scikit-Learn `RandomForestClassifier` analyzes the unified telemetry payload.
4. **Real-Time Integration:** The model outputs a Risk Status (Normal, Warning, Critical), Model Accuracy, and Confidence Metric back to the Node-RED dashboard via HTTP POST.

---

## 🚀 Future Roadmap: Academic Prototype to Medical-Grade

While V1 serves as an academic prototype relying on single sensor nodes and public MQTT brokers, the evolution matrix for production includes:
* **Hardware Redundancy:** Dual-sensors & independent hardware watchdogs.
* **True Calibration:** Calibrated gas concentration (ppm) and true lux metrics.
* **Electrical Safety:** Hardware electrical isolation & over-temperature protection.
* **Clinical AI:** Validated clinical datasets for RandomForest retraining.
* **Security:** Secure, encrypted local-first communication protocols.

---

## 👥 Team & Acknowledgements

**Engineered By:**
* Eissa Ali Ahmed Mohamed
* Kirellous Kamel Ibrahim Habib
* Mostafa Mohamed Abdelaziz
* Mohamed Ahmed Abdelhamid

*Presented to Eng. Rawan Abdelgawad, Pixels Team.*
