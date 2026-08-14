#include <Wire.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>

#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

#include "MAX30105.h"
#include "spo2_algorithm.h"
#include "DHT.h"



const char* WIFI_SSID = "A";
const char* WIFI_PASSWORD = "12345679";



const char* MQTT_SERVER = "broker.hivemq.com";
const int MQTT_PORT = 1883;

const char* MQTT_CLIENT_ID = "SmartIncubator_ESP32";

const char* MQTT_DATA_TOPIC =
  "incubator/data0987";

const char* MQTT_COMMAND_TOPIC =
  "incubator/commands0987";

const char* MQTT_STATUS_TOPIC =
  "incubator/status0987";



#define DHT_PIN 4
#define MQ135_PIN 35
#define LDR 34
#define REED_PIN 27
#define IR_PIN 26
#define WATER_LEVEL_PIN 36
#define DHT_TYPE DHT11



#define BUFFER_LENGTH 100

uint32_t irBuffer[BUFFER_LENGTH];
uint32_t redBuffer[BUFFER_LENGTH];

int32_t spo2;
int8_t validSPO2;

int32_t heartRate;
int8_t validHeartRate;

MAX30105 max_sensor;



#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64

Adafruit_SSD1306 display(
  SCREEN_WIDTH,
  SCREEN_HEIGHT,
  &Wire,
  -1
);



DHT dht(
  DHT_PIN,
  DHT_TYPE
);



#define RELAY_HEATER 25
#define RELAY_FAN 33
#define RELAY_HUMIDIFIER 23

#define BUZZER 13

#define UV_LED 32

#define RGB_RED   14
#define RGB_GREEN 16
#define RGB_BLUE  17



const int BASELINE = 2200;

const int WARNING_THRESHOLD =
  BASELINE * 1.30;

const int CRITICAL_THRESHOLD =
  BASELINE * 1.60;



float targetTemp = 36.5;

float maxTemp = 37.5;

float criticalTemp = 38.0;



float minHumidity = 40.0;

float targetHumidity = 55.0;

float maxHumidity = 70.0;

const int WATER_LOW_THRESHOLD = 1000;



const int LDR_BRIGHT_THRESHOLD = 2400;



String systemStatus = "NORMAL";

bool emergencyState = false;

bool doorOpen = false;

bool presenceDetected = false;

bool sensorError = false;

bool highAirQuality = false;


bool manualHeaterControl = false;
bool manualFanControl = false;
bool manualHumidifierControl = false;
bool manualUVControl = false;


float temperature = 0;

float humidity = 0;

float lux = 0;

int ldrRaw = 0;

int mq135Value = 0;

int presenceValue = 0;

int doorValue = 0;

int waterLevelRaw = 0;



WiFiClient espClient;

PubSubClient mqttClient(
  espClient
);



unsigned long lastPublish = 0;

const unsigned long publishInterval = 1000;

unsigned long lastWiFiCheck = 0;

unsigned long lastMQTTCheck = 0;



void setup() {

  Serial.begin(115200);

  delay(1000);

  Serial.println();
  Serial.println("================================");
  Serial.println(" SMART INFANT INCUBATOR");
  Serial.println("================================");


  Wire.begin(
    21,
    22
  );


  Serial.println(
    "Initializing MAX30102..."
  );

  if (
    !max_sensor.begin(
      Wire,
      I2C_SPEED_FAST
    )
  ) {

    Serial.println(
      "MAX30102 NOT FOUND!"
    );

    while (1);
  }

  byte ledBrightness = 60;

  byte sampleAverage = 4;

  byte ledMode = 2;

  byte sampleRate = 100;

  int pulseWidth = 411;

  int adcRange = 4096;

  max_sensor.setup(
    ledBrightness,
    sampleAverage,
    ledMode,
    sampleRate,
    pulseWidth,
    adcRange
  );


  dht.begin();


  pinMode(
    REED_PIN,
    INPUT_PULLUP
  );


  pinMode(
    IR_PIN,
    INPUT
  );

  analogReadResolution(12);


  pinMode(
    RELAY_HEATER,
    OUTPUT
  );

  pinMode(
    RELAY_FAN,
    OUTPUT
  );

  pinMode(
    RELAY_HUMIDIFIER,
    OUTPUT
  );

  pinMode(
    BUZZER,
    OUTPUT
  );

  pinMode(
    UV_LED,
    OUTPUT
  );

  pinMode(
    RGB_RED,
    OUTPUT
  );

  pinMode(
    RGB_GREEN,
    OUTPUT
  );

  pinMode(
    RGB_BLUE,
    OUTPUT
  );


  heaterOFF();

  fanOFF();

  humidifierOFF();

  buzzerOFF();

  uvOFF();

  rgbOFF();


  if (
    !display.begin(
      SSD1306_SWITCHCAPVCC,
      0x3C
    )
  ) {

    Serial.println(
      "OLED NOT FOUND!"
    );

    while (1);
  }

  display.clearDisplay();

  display.setTextSize(1);

  display.setTextColor(
    SSD1306_WHITE
  );

  display.setCursor(
    0,
    0
  );

  display.println(
    "SMART INCUBATOR"
  );

  display.setCursor(
    0,
    20
  );

  display.println(
    "System Starting..."
  );

  display.display();

  delay(2000);


  connectWiFi();


  mqttClient.setServer(
    MQTT_SERVER,
    MQTT_PORT
  );

  mqttClient.setCallback(
    mqttCallback
  );

  mqttClient.setBufferSize(1024);

  connectMQTT();

  Serial.println();
  Serial.println(
    "SYSTEM READY"
  );

  rgbGreen();
}


void loop() {


  if (
    WiFi.status() != WL_CONNECTED
  ) {

    if (
      millis() -
      lastWiFiCheck >=
      5000
    ) {

      lastWiFiCheck =
        millis();

      connectWiFi();
    }
  }


  if (
    WiFi.status() ==
    WL_CONNECTED
  ) {

    if (
      !mqttClient.connected()
    ) {

      if (
        millis() -
        lastMQTTCheck >=
        5000
      ) {

        lastMQTTCheck =
          millis();

        connectMQTT();
      }
    }

    else {

      mqttClient.loop();
    }
  }


  readMAX30102();


  readDHT();


  readMQ135();


  readLDR();


  readWaterLevel();


  readDoor();


  readIR();


  checkSensorError();


  checkAirQuality();


  checkEmergencyConditions();


  if (!emergencyState) {

    if (!manualHeaterControl) {
      controlTemperature();
    }

    if (!manualFanControl) {
      controlAirFlow();
    }

    if (!manualHumidifierControl) {
      controlHumidity();
    }
  

    controlLDR();
  }


  updateSystemStatus();


  updateVisualIndicators();


  updateOLED();


  printSystemData();


  if (
    mqttClient.connected() &&
    millis() -
    lastPublish >=
    publishInterval
  ) {

    lastPublish =
      millis();

    publishSensorData();
  }

  delay(1000);
}


void connectWiFi() {

  if (
    WiFi.status() ==
    WL_CONNECTED
  ) {

    return;
  }

  Serial.println();

  Serial.print(
    "Connecting to WiFi: "
  );

  Serial.println(
    WIFI_SSID
  );

  WiFi.begin(
    WIFI_SSID,
    WIFI_PASSWORD
  );

  unsigned long startTime =
    millis();

  while (
    WiFi.status() !=
    WL_CONNECTED &&
    millis() -
    startTime < 15000
  ) {

    delay(500);

    Serial.print(".");
  }

  Serial.println();

  if (
    WiFi.status() ==
    WL_CONNECTED
  ) {

    Serial.println(
      "WiFi Connected!"
    );

    Serial.print(
      "ESP32 IP: "
    );

    Serial.println(
      WiFi.localIP()
    );
  }

  else {

    Serial.println(
      "WiFi Connection Failed"
    );
  }
}


void connectMQTT() {

  if (
    WiFi.status() !=
    WL_CONNECTED
  ) {

    return;
  }

  if (
    mqttClient.connected()
  ) {

    return;
  }

  Serial.println(
    "Connecting to MQTT..."
  );

  String clientID =
    String(MQTT_CLIENT_ID) +
    "_" +
    String(
      (uint32_t)ESP.getEfuseMac(),
      HEX
    );

  if (
    mqttClient.connect(
      clientID.c_str()
    )
  ) {

    Serial.println(
      "MQTT Connected!"
    );

    mqttClient.subscribe(
      MQTT_COMMAND_TOPIC
    );

    publishStatus(
      "ONLINE"
    );
  }

  else {

    Serial.print(
      "MQTT Failed, State: "
    );

    Serial.println(
      mqttClient.state()
    );
  }
}


void mqttCallback(
  char* topic,
  byte* payload,
  unsigned int length
) {

  Serial.println();
  Serial.println(
    "========== MQTT COMMAND =========="
  );

  Serial.print(
    "Topic: "
  );

  Serial.println(
    topic
  );

  String message = "";

  for (
    unsigned int i = 0;
    i < length;
    i++
  ) {

    message +=
      (char)payload[i];
  }

  Serial.print(
    "Message: "
  );

  Serial.println(
    message
  );


  StaticJsonDocument<256> doc;

  DeserializationError error =
    deserializeJson(
      doc,
      message
    );

  if (error) {

    Serial.println(
      "ERROR: Invalid JSON"
    );

    publishCommandResult(
      "INVALID_JSON"
    );

    return;
  }

  String device =
    doc["device"] |
    "";

  String command =
    doc["command"] |
    "";

  device.toLowerCase();

  command.toUpperCase();


  if (
    device == "system" &&
    command == "EMERGENCY"
  ) {

    emergencyState = true;

    systemStatus =
      "MANUAL EMERGENCY";

    emergencyMode();

    publishCommandResult(
      "MANUAL_EMERGENCY"
    );

    return;
  }


  if (
    device == "system" &&
    command == "RESET"
  ) {

    emergencyState = false;


    manualHeaterControl = false;
    manualFanControl = false;
    manualHumidifierControl = false;
    manualUVControl = false;

    systemStatus =
      "NORMAL";

    heaterOFF();

    buzzerOFF();

    uvOFF();

    fanOFF();

    humidifierOFF();

    rgbGreen();

    publishCommandResult(
      "EMERGENCY_RESET"
    );

    Serial.println(
      "MANUAL EMERGENCY RESET"
    );

    return;
  }


  if (
    device ==
    "system"
  ) {

    if (
      command ==
      "AUTO"
    ) {


      manualHeaterControl = false;
      manualFanControl = false;
      manualHumidifierControl = false;
      manualUVControl = false;


      buzzerOFF();
      uvOFF();
      

      Serial.println(
        "AUTO MODE REQUESTED"
      );

      publishCommandResult(
        "AUTO_MODE"
      );

      return;
    }
  }


  if (
    emergencyState
  ) {

    if (
      device ==
      "heater" &&
      command ==
      "ON"
    ) {

      Serial.println(
        "BLOCKED: Heater ON"
      );

      publishCommandResult(
        "BLOCKED_EMERGENCY"
      );

      return;
    }

    if (
      device ==
      "fan" &&
      command ==
      "OFF"
    ) {

      Serial.println(
        "BLOCKED: Fan OFF"
      );

      publishCommandResult(
        "BLOCKED_EMERGENCY"
      );

      return;
    }


    if (
      device ==
      "buzzer" &&
      command ==
      "OFF"
    ) {

      Serial.println(
        "BLOCKED: Buzzer OFF"
      );

      publishCommandResult(
        "BLOCKED_EMERGENCY"
      );

      return;
    }

    if (
      device ==
      "humidifier" &&
      command ==
      "ON"
    ) {

      Serial.println(
        "BLOCKED: Humidifier ON"
      );

      publishCommandResult(
        "BLOCKED_EMERGENCY"
      );

      return;
    }
  }


  if (
    device ==
    "heater"
  ) {

    if (
      command ==
      "ON"
    ) {

      manualHeaterControl = true;

      if (
        !emergencyState &&
        temperature <
        criticalTemp
      ) {

        heaterON();

        Serial.println(
          "COMMAND: HEATER ON"
        );

        publishCommandResult(
          "HEATER_ON"
        );
      }

      else {

        heaterOFF();

        Serial.println(
          "BLOCKED: Heater unsafe"
        );

        publishCommandResult(
          "HEATER_BLOCKED"
        );
      }
    }

    else if (
      command ==
      "OFF"
    ) {

      manualHeaterControl = true;

      heaterOFF();

      Serial.println(
        "COMMAND: HEATER OFF"
      );

      publishCommandResult(
        "HEATER_OFF"
      );
    }

    return;
  }

  if (
    device ==
    "fan"
  ) {

    if (
      command ==
      "ON"
    ) {

      manualFanControl = true;

      fanON();

      Serial.println(
        "COMMAND: FAN ON"
      );

      publishCommandResult(
        "FAN_ON"
      );
    }

    else if (
      command ==
      "OFF"
    ) {

      manualFanControl = true;

      if (
        !emergencyState
      ) {

        fanOFF();

        Serial.println(
          "COMMAND: FAN OFF"
        );

        publishCommandResult(
          "FAN_OFF"
        );
      }
    }

    return;
  }


  if (
    device ==
    "humidifier"
  ) {

    if (
      command ==
      "ON"
    ) {

      manualHumidifierControl = true;

      if (
        waterLevelRaw >
        WATER_LOW_THRESHOLD &&
        !emergencyState
      ) {

        humidifierON();

        Serial.println(
          "COMMAND: HUMIDIFIER ON"
        );

        publishCommandResult(
          "HUMIDIFIER_ON"
        );
      }

      else {

        humidifierOFF();

        Serial.println(
          "BLOCKED: LOW WATER / EMERGENCY"
        );

        publishCommandResult(
          "HUMIDIFIER_BLOCKED_LOW_WATER"
        );
      }
    }

    else if (
      command ==
      "OFF"
    ) {

      manualHumidifierControl = true;

      humidifierOFF();

      Serial.println(
        "COMMAND: HUMIDIFIER OFF"
      );

      publishCommandResult(
        "HUMIDIFIER_OFF"
      );
    }

    return;
  }

  if (
    device ==
    "buzzer"
  ) {

    if (
      command ==
      "ON"
    ) {

      buzzerON();

      Serial.println(
        "COMMAND: BUZZER ON"
      );

      publishCommandResult(
        "BUZZER_ON"
      );
    }

    else if (
      command ==
      "OFF"
    ) {

      if (
        !emergencyState
      ) {

        buzzerOFF();

        Serial.println(
          "COMMAND: BUZZER OFF"
        );

        publishCommandResult(
          "BUZZER_OFF"
        );
      }
    }

    return;
  }


  if (
    device ==
    "uv"
  ) {

    if (
      command ==
      "ON"
    ) {

      manualUVControl = true;

      uvON();

      Serial.println(
        "COMMAND: UV LED ON"
      );

      publishCommandResult(
        "UV_ON"
      );
    }

    else if (
      command ==
      "OFF"
    ) {

      manualUVControl = true;

      uvOFF();

      Serial.println(
        "COMMAND: UV LED OFF"
      );

      publishCommandResult(
        "UV_OFF"
      );
    }

    return;
  }


  if (
    device ==
    "rgb"
  ) {

    Serial.println(
      "RGB LED is automatic."
    );

    publishCommandResult(
      "RGB_AUTOMATIC"
    );

    return;
  }

  Serial.println(
    "Unknown Device!"
  );

  publishCommandResult(
    "UNKNOWN_DEVICE"
  );
}

void publishSensorData() {

  if (
    !mqttClient.connected()
  ) {

    return;
  }

  StaticJsonDocument<1024> doc;

  doc["temperature"] =
    temperature;

  doc["humidity"] =
    humidity;

  doc["waterLevel"] =
    waterLevelRaw;

  doc["mq135"] =
    mq135Value;

  doc["ldr"] =
    ldrRaw;

  doc["lux"] =
    lux;

  if (
    waterLevelRaw <=
    WATER_LOW_THRESHOLD
  ) {

    doc["waterStatus"] =
      "LOW";
  }

  else {

    doc["waterStatus"] =
      "NORMAL";
  }


  if (
    ldrRaw >
    LDR_BRIGHT_THRESHOLD
  ) {

    doc["lightStatus"] =
      "HIGH";
  }

  else {

    doc["lightStatus"] =
      "NORMAL";
  }


  if (
    validHeartRate
  ) {

    doc["heartRate"] =
      heartRate;
  }

  else {

    doc["heartRate"] =
      -1;
  }

  if (
    validSPO2
  ) {

    doc["spo2"] =
      spo2;
  }

  else {

    doc["spo2"] =
      -1;
  }


  doc["door"] =
    doorOpen;

  doc["presence"] =
    presenceDetected;


  doc["status"] =
    systemStatus;

  doc["emergency"] =
    emergencyState;

  doc["sensorError"] =
    sensorError;


  doc["heater"] =
    isHeaterON();

  doc["fan"] =
    isFanON();

  doc["buzzer"] =
    isBuzzerON();

  doc["humidifier"] =
    isHumidifierON();

  doc["uvLed"] =
    isUVOn();


  if (
    emergencyState
  ) {

    doc["rgbStatus"] =
      "RED";
  }

  else if (
    ldrRaw >
    LDR_BRIGHT_THRESHOLD
  ) {

    doc["rgbStatus"] =
      "BLUE";
  }

  else {

    doc["rgbStatus"] =
      "GREEN";
  }


  doc["wifiRSSI"] =
    WiFi.RSSI();

  char buffer[1024];

  size_t n =
    serializeJson(
      doc,
      buffer
    );

  mqttClient.publish(
    MQTT_DATA_TOPIC,
    buffer,
    n
  );

  Serial.println();
  Serial.println(
    "MQTT DATA PUBLISHED:"
  );

  Serial.println(
    buffer
  );
}


void publishCommandResult(
  const char* result
) {

  if (
    !mqttClient.connected()
  ) {

    return;
  }

  StaticJsonDocument<128> doc;

  doc["result"] =
    result;

  doc["status"] =
    systemStatus;

  char buffer[128];

  size_t n =
    serializeJson(
      doc,
      buffer
    );

  mqttClient.publish(
    MQTT_STATUS_TOPIC,
    buffer,
    n
  );
}


void publishStatus(
  const char* status
) {

  if (
    !mqttClient.connected()
  ) {

    return;
  }

  StaticJsonDocument<128> doc;

  doc["device"] =
    "ESP32_INCUBATOR";

  doc["status"] =
    status;

  doc["ip"] =
    WiFi.localIP().toString();

  char buffer[128];

  size_t n =
    serializeJson(
      doc,
      buffer
    );

  mqttClient.publish(
    MQTT_STATUS_TOPIC,
    buffer,
    n
  );
}


void readMAX30102() {

  for (
    byte i = 0;
    i < BUFFER_LENGTH;
    i++
  ) {

    while (
      max_sensor.available()
      == false
    ) {

      max_sensor.check();
    }

    redBuffer[i] =
      max_sensor.getRed();

    irBuffer[i] =
      max_sensor.getIR();

    max_sensor.nextSample();
  }

  maxim_heart_rate_and_oxygen_saturation(

    irBuffer,

    BUFFER_LENGTH,

    redBuffer,

    &spo2,

    &validSPO2,

    &heartRate,

    &validHeartRate
  );

  if (
    validHeartRate &&
    validSPO2
  ) {

    Serial.print(
      "Heart Rate: "
    );

    Serial.print(
      heartRate
    );

    Serial.print(
      " BPM | SpO2: "
    );

    Serial.print(
      spo2
    );

    Serial.println(
      " %"
    );
  }

  else {

    Serial.println(
      "MAX30102: Calculating..."
    );
  }
}


void readDHT() {

  temperature =
    dht.readTemperature();

  humidity =
    dht.readHumidity();

  if (
    isnan(temperature) ||
    isnan(humidity)
  ) {

    sensorError =
      true;

    Serial.println(
      "ERROR: DHT SENSOR FAILURE"
    );

    return;
  }

  Serial.print(
    "Temperature: "
  );

  Serial.print(
    temperature
  );

  Serial.println(
    " C"
  );

  Serial.print(
    "Humidity: "
  );

  Serial.print(
    humidity
  );

  Serial.println(
    " %"
  );
}


void readMQ135() {

  mq135Value =
    analogRead(
      MQ135_PIN
    );

  Serial.print(
    "MQ135 Raw: "
  );

  Serial.println(
    mq135Value
  );

  if (
    mq135Value <
    WARNING_THRESHOLD
  ) {

    Serial.println(
      "Air Quality: NORMAL"
    );
  }

  else if (
    mq135Value <
    CRITICAL_THRESHOLD
  ) {

    Serial.println(
      "Air Quality: WARNING"
    );
  }

  else {

    Serial.println(
      "Air Quality: CRITICAL"
    );
  }
}


void readLDR() {

  ldrRaw =
    analogRead(
      LDR
    );

  Serial.print(
    "LDR Raw: "
  );

  Serial.println(
    ldrRaw
  );

  lux = 0;
}



void readWaterLevel() {

  waterLevelRaw =
    analogRead(
      WATER_LEVEL_PIN
    );

  waterLevelRaw =
    constrain(
      waterLevelRaw,
      0,
      4095
    );

  Serial.print(
    "Water Level Raw: "
  );

  Serial.println(
    waterLevelRaw
  );

  if (
    waterLevelRaw <=
    WATER_LOW_THRESHOLD
  ) {

    Serial.println(
      "!!! LOW WATER !!!"
    );
  }

  else {

    Serial.println(
      "Water Level: NORMAL"
    );
  }
}



void readDoor() {

  doorValue =
    digitalRead(
      REED_PIN
    );

  if (
    doorValue ==
    LOW
  ) {

    doorOpen =
      false;

    Serial.println(
      "Door: CLOSED"
    );
  }

  else {

    doorOpen =
      true;

    Serial.println(
      "Door: OPEN"
    );
  }
}


void readIR() {

  presenceValue =
    digitalRead(
      IR_PIN
    );

  if (
    presenceValue ==
    LOW
  ) {

    presenceDetected =
      true;

    Serial.println(
      "Presence: DETECTED"
    );
  }

  else {

    presenceDetected =
      false;

    Serial.println(
      "Presence: NOT DETECTED"
    );
  }
}


void checkSensorError() {

  if (
    isnan(temperature) ||
    isnan(humidity)
  ) {

    sensorError =
      true;
  }

  else {

    sensorError =
      false;
  }
}


void checkAirQuality() {

  if (
    mq135Value >=
    CRITICAL_THRESHOLD
  ) {

    highAirQuality =
      true;
  }

  else {

    highAirQuality =
      false;
  }
}


void checkEmergencyConditions() {


  if (emergencyState) {

    return;
  }


  if (
    sensorError
  ) {

    emergencyState =
      true;

    systemStatus =
      "SENSOR ERROR";

    emergencyMode();

    return;
  }



  if (
    waterLevelRaw <=
    WATER_LOW_THRESHOLD
  ) {

    emergencyState =
      true;

    systemStatus =
      "LOW WATER";

    emergencyMode();

    return;
  }


  if (
    waterLevelRaw <=
    WATER_LOW_THRESHOLD
  ) {

    systemStatus =
      "LOW WATER";

    return;
  }

  if (
    temperature >=
    criticalTemp
  ) {

    emergencyState =
      true;

    systemStatus =
      "CRITICAL TEMP";

    emergencyMode();

    return;
  }


  if (
    highAirQuality
  ) {

    emergencyState =
      true;

    systemStatus =
      "AIR CRITICAL";

    emergencyMode();

    return;
  }

}

void emergencyMode() {

  heaterOFF();

  humidifierOFF();

  fanON();

  buzzerON();

  uvON();

  rgbRed();

  Serial.println();
  Serial.println(
    "=============================="
  );

  Serial.println(
    "!!! EMERGENCY MODE !!!"
  );

  Serial.println(
    "Heater: OFF"
  );

  Serial.println(
    "Humidifier: OFF"
  );

  Serial.println(
    "Fan: ON"
  );

  Serial.println(
    "Buzzer: ON"
  );

  Serial.println(
    "UV LED: ON"
  );

  Serial.println(
    "RGB: RED"
  );

  Serial.println(
    "=============================="
  );
}


void controlTemperature() {

  if (
    temperature >=
    maxTemp
  ) {

    heaterOFF();

    fanON();

    systemStatus =
      "HIGH TEMP";

    Serial.println(
      "HIGH TEMP -> Heater OFF / Fan ON"
    );

    return;
  }

  if (
    temperature <
      targetTemp
  ) {

    heaterON();

    systemStatus =
      "HEATING";

    Serial.println(
      "LOW TEMP -> Heater ON"
    );

    return;
  }

  if (
    temperature >=
    targetTemp
  ) {

    heaterOFF();

    Serial.println(
      "TEMP TARGET REACHED -> Heater OFF"
    );
  }
}


void controlAirFlow() {

  if (
    temperature >=
    maxTemp
  ) {

    fanON();

    return;
  }

  if (
    mq135Value >=
    WARNING_THRESHOLD
  ) {

    fanON();

    return;
  }

  fanOFF();
}



void controlHumidity() {

  if (
    waterLevelRaw <=
    WATER_LOW_THRESHOLD
  ) {

    humidifierOFF();

    Serial.println(
      "LOW WATER -> Humidifier OFF"
    );

    return;
  }

  if (
    humidity <
    minHumidity
  ) {

    humidifierON();

    Serial.println(
      "LOW HUMIDITY -> Humidifier ON"
    );

    return;
  }

  if (
    humidity >=
    minHumidity
  ) {

    humidifierOFF();

    Serial.println(
      "HUMIDITY OK -> Humidifier OFF"
    );
  }
}



void controlLDR() {

  if (
    emergencyState
  ) {

    return;
  }

  if (
    ldrRaw >
    LDR_BRIGHT_THRESHOLD
  ) {

    rgbBlue();

    Serial.println(
      "LIGHT HIGH -> RGB BLUE"
    );
  }

  else {

    rgbGreen();

    Serial.println(
      "LIGHT NORMAL -> RGB GREEN"
    );
  }
}


void updateVisualIndicators() {

  if (
    emergencyState
  ) {

    uvON();

    rgbRed();

    return;
  }

  if (!manualUVControl) {
    uvOFF();
  }

  if (
    ldrRaw >
    LDR_BRIGHT_THRESHOLD
  ) {

    rgbBlue();
  }

  else {

    rgbGreen();
  }
}


void updateSystemStatus() {

  if (
    emergencyState
  ) {

    return;
  }

  if (
    sensorError
  ) {

    systemStatus =
      "SENSOR ERROR";

    return;
  }

  if (
    temperature >=
    criticalTemp
  ) {

    systemStatus =
      "EMERGENCY";

    return;
  }

  if (
    temperature >=
    maxTemp
  ) {

    systemStatus =
      "HIGH TEMP";

    return;
  }

  if (
    humidity <
    minHumidity
  ) {

    systemStatus =
      "LOW HUMIDITY";

    return;
  }

  if (
    humidity >=
    maxHumidity
  ) {

    systemStatus =
      "HIGH HUMIDITY";

    return;
  }

  if (
    mq135Value >=
    WARNING_THRESHOLD
  ) {

    systemStatus =
      "AIR WARNING";

    return;
  }

  if (
    doorOpen
  ) {

    systemStatus =
      "DOOR OPEN";

    return;
  }

  systemStatus =
    "NORMAL";
}


void updateOLED() {

  display.clearDisplay();

  display.setTextSize(1);

  display.setCursor(
    0,
    0
  );

  display.println(
    "SMART INCUBATOR"
  );

  display.setCursor(
    0,
    12
  );

  display.print(
    "T:"
  );

  display.print(
    temperature,
    1
  );

  display.print(
    "C "
  );

  display.print(
    "H:"
  );

  display.print(
    humidity,
    0
  );

  display.println(
    "%"
  );

  display.setCursor(
    0,
    24
  );

  display.print(
    "HR:"
  );

  if (
    validHeartRate
  ) {

    display.print(
      heartRate
    );
  }

  else {

    display.print(
      "--"
    );
  }

  display.print(
    " SpO2:"
  );

  if (
    validSPO2
  ) {

    display.print(
      spo2
    );
  }

  else {

    display.print(
      "--"
    );
  }

  display.println(
    "%"
  );

  display.setCursor(
    0,
    36
  );

  display.print(
    "Air:"
  );

  display.print(
    mq135Value
  );

  display.print(
    " L:"
  );

  display.print(
    ldrRaw
  );

  display.setCursor(
    0,
    48
  );

  display.print(
    "STATUS:"
  );

  display.println(
    systemStatus
  );

  display.display();
}

void printSystemData() {

  Serial.println();

  Serial.println(
    "=============================="
  );

  Serial.print(
    "Temperature: "
  );

  Serial.print(
    temperature
  );

  Serial.println(
    " C"
  );

  Serial.print(
    "Humidity: "
  );

  Serial.print(
    humidity
  );

  Serial.println(
    " %"
  );

  Serial.print(
    "MQ135: "
  );

  Serial.println(
    mq135Value
  );

  Serial.print(
    "LDR: "
  );

  Serial.println(
    ldrRaw
  );

  Serial.print(
    "Water Level: "
  );

  Serial.println(
    waterLevelRaw
  );

  Serial.print(
    "Water Status: "
  );

  Serial.println(
    waterLevelRaw <= WATER_LOW_THRESHOLD ?
    "LOW" :
    "NORMAL"
  );

  Serial.print(
    "Door: "
  );

  Serial.println(
    doorOpen ?
    "OPEN" :
    "CLOSED"
  );

  Serial.print(
    "Presence: "
  );

  Serial.println(
    presenceDetected ?
    "YES" :
    "NO"
  );

  Serial.print(
    "Heart Rate: "
  );

  if (
    validHeartRate
  ) {

    Serial.println(
      heartRate
    );
  }

  else {

    Serial.println(
      "--"
    );
  }

  Serial.print(
    "SpO2: "
  );

  if (
    validSPO2
  ) {

    Serial.println(
      spo2
    );
  }

  else {

    Serial.println(
      "--"
    );
  }

  Serial.print(
    "SYSTEM STATUS: "
  );

  Serial.println(
    systemStatus
  );

  Serial.print(
    "RGB: "
  );

  if (
    emergencyState
  ) {

    Serial.println(
      "RED"
    );
  }

  else if (
    ldrRaw >
    LDR_BRIGHT_THRESHOLD
  ) {

    Serial.println(
      "BLUE"
    );
  }

  else {

    Serial.println(
      "GREEN"
    );
  }

  Serial.print(
    "UV LED: "
  );

  Serial.println(
    isUVOn() ?
    "ON" :
    "OFF"
  );

  Serial.print(
    "Humidifier: "
  );

  Serial.println(
    isHumidifierON() ?
    "ON" :
    "OFF"
  );

  Serial.print(
    "MQTT: "
  );

  Serial.println(
    mqttClient.connected() ?
    "CONNECTED" :
    "DISCONNECTED"
  );

  Serial.println(
    "=============================="
  );
}

void heaterON() {

  digitalWrite(
    RELAY_HEATER,
    HIGH
  );
}

void heaterOFF() {

  digitalWrite(
    RELAY_HEATER,
    LOW
  );
}

bool isHeaterON() {

  return (
    digitalRead(
      RELAY_HEATER
    ) == HIGH
  );
}


void fanON() {

  digitalWrite(
    RELAY_FAN,
    HIGH
  );
}

void fanOFF() {

  digitalWrite(
    RELAY_FAN,
    LOW
  );
}

bool isFanON() {

  return (
    digitalRead(
      RELAY_FAN
    ) == HIGH
  );
}


void buzzerON() {

  digitalWrite(
    BUZZER,
    HIGH
  );
}

void buzzerOFF() {

  digitalWrite(
    BUZZER,
    LOW
  );
}

bool isBuzzerON() {

  return (
    digitalRead(
      BUZZER
    ) == HIGH
  );
}



void humidifierON() {

  digitalWrite(
    RELAY_HUMIDIFIER,
    HIGH
  );
}

void humidifierOFF() {

  digitalWrite(
    RELAY_HUMIDIFIER,
    LOW
  );
}

bool isHumidifierON() {

  return (
    digitalRead(
      RELAY_HUMIDIFIER
    ) == HIGH
  );
}



void uvON() {

  digitalWrite(
    UV_LED,
    HIGH
  );
}

void uvOFF() {

  digitalWrite(
    UV_LED,
    LOW
  );
}

bool isUVOn() {

  return (
    digitalRead(
      UV_LED
    ) == HIGH
  );
}


void rgbGreen() {

  digitalWrite(
    RGB_RED,
    LOW
  );

  digitalWrite(
    RGB_GREEN,
    HIGH
  );

  digitalWrite(
    RGB_BLUE,
    LOW
  );
}


void rgbBlue() {

  digitalWrite(
    RGB_RED,
    LOW
  );

  digitalWrite(
    RGB_GREEN,
    LOW
  );

  digitalWrite(
    RGB_BLUE,
    HIGH
  );
}


void rgbRed() {

  digitalWrite(
    RGB_RED,
    HIGH
  );

  digitalWrite(
    RGB_GREEN,
    LOW
  );

  digitalWrite(
    RGB_BLUE,
    LOW
  );
}


void rgbOFF() {

  digitalWrite(
    RGB_RED,
    LOW
  );

  digitalWrite(
    RGB_GREEN,
    LOW
  );

  digitalWrite(
    RGB_BLUE,
    LOW
  );
}