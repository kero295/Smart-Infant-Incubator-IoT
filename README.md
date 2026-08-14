
# Smart Infant Incubator (IoT & AI)

## 📌 Project Overview
An IoT-enabled smart infant incubator system designed to monitor vital signs and environmental factors in real-time. The system utilizes an ESP32 microcontroller, MQTT communication, a Node-RED dashboard, and a Machine Learning module to predict critical risk levels.

## 🛠️ System Architecture
* **Hardware:** ESP32, MAX30102 (SpO2/Heart Rate), DHT11 (Temp/Humidity), MQ135 (Air Quality), LDR, IR Sensor, and hardware actuators (Heater, Fan, Humidifier, UV LED).
* **Firmware:** Bare-metal C++ utilizing FreeRTOS concepts for sensor polling and MQTT publishing.
* **Backend & Dashboard:** Node-RED interface for real-time telemetry visualization and manual actuator control.
* **AI Module:** Python (Flask) API running a Random Forest Classifier trained on sensor data to predict Normal, Warning, or Critical risk states.

## 📁 Repository Structure
* `/Firmware`: Contains the Arduino/C++ source code (`SmartIncubator.ino`) for the ESP32.
* `/AI_Module`: Contains the `smart_incubator_ai.py` script for data generation, model training, and the Flask API.
* `/Dashboard`: Contains visual references and the Node-RED flow configuration.

## 🚀 Features
* Real-time vital sign monitoring (SpO2, Heart Rate).
* Environmental regulation (automated temperature, humidity, and light control).
* Predictive AI risk analysis using scikit-learn.
* Emergency state handling with visual (RGB) and auditory (Buzzer) alerts.
