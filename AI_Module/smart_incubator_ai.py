"""
Smart Infant Incubator - AI Module
----------------------------------
One-file module that:
1. Creates a mock training dataset for the exact ThingSpeak fields.
2. Trains a Random Forest classifier.
3. Downloads the latest real sensor values from ThingSpeak.
4. Predicts NORMAL / WARNING / CRITICAL risk.
5. Exposes the prediction through a small Flask API for Node-RED.
6. Exposes basic data-analysis statistics and feature importance.

IMPORTANT:
- This is a university prototype/demo, NOT a medical diagnostic system.
- The synthetic labels are engineering/demo labels, not clinical thresholds.
"""

import os
import random
import threading
import time

import numpy as np
import pandas as pd
import requests
from flask import Flask, jsonify
from sklearn.ensemble import RandomForestClassifier
from sklearn.metrics import accuracy_score, classification_report, confusion_matrix
from sklearn.model_selection import train_test_split


# ============================================================
# 1) THINGSPEAK CONFIG
# ============================================================

CHANNEL_ID = "3448640"

# Use your ThingSpeak READ key here, or set it as an environment variable:
# Windows CMD:
#   set THINGSPEAK_READ_KEY=YOUR_READ_KEY
READ_API_KEY = os.getenv("THINGSPEAK_READ_KEY", "8BFC7412X9DQXHYM")

THINGSPEAK_LAST_URL = (
    f"https://api.thingspeak.com/channels/{CHANNEL_ID}/feeds/last.json"
)

THINGSPEAK_FEEDS_URL = (
    f"https://api.thingspeak.com/channels/{CHANNEL_ID}/feeds.json"
)


# ============================================================
# 2) EXACT FIELDS USED BY YOUR NODE-RED CODE
# ============================================================

FEATURES = [
    "temperature",
    "humidity",
    "heartRate",
    "spo2",
    "mq135",
    "door",
    "presence",
]

TARGET = "status"


# ============================================================
# 3) CONVERT DOOR/PRESENCE TO NUMERIC VALUES
# ============================================================

def door_to_number(value):
    """
    CLOSED = 0
    OPEN   = 1

    Also accepts 0/1 and common True/False strings.
    """
    if value is None:
        return 0

    text = str(value).strip().lower()

    if text in ["open", "opened", "1", "true", "yes"]:
        return 1

    return 0


def presence_to_number(value):
    """
    Object/baby detected = 1
    No object/no baby    = 0
    """
    if value is None:
        return 0

    text = str(value).strip().lower()

    if text in [
        "1",
        "true",
        "yes",
        "detected",
        "object detected",
        "present",
        "presence",
    ]:
        return 1

    return 0


# ============================================================
# 4) MOCK LABEL GENERATOR
# ============================================================

def make_demo_risk(row):
    """
    Demo/engineering labeling logic.

    0 = NORMAL
    1 = WARNING
    2 = CRITICAL

    These ranges are ONLY for the university prototype.
    They are not clinical limits.
    """

    score = 0

    temp = row["temperature"]
    humidity = row["humidity"]
    hr = row["heartRate"]
    spo2 = row["spo2"]
    mq135 = row["mq135"]
    door = row["door"]
    presence = row["presence"]

    # Temperature
    if temp < 35.5 or temp > 38.0:
        score += 2
    elif temp < 36.0 or temp > 37.5:
        score += 1

    # Humidity
    if humidity < 35 or humidity > 75:
        score += 2
    elif humidity < 40 or humidity > 70:
        score += 1

    # Heart rate - prototype/demo range
    if hr < 90 or hr > 180:
        score += 2
    elif hr < 110 or hr > 165:
        score += 1

    # SpO2 - prototype/demo range
    if spo2 < 92:
        score += 3
    elif spo2 < 95:
        score += 1

    # Air quality / MQ135 raw value
    if mq135 >= 3500:
        score += 3
    elif mq135 >= 2500:
        score += 1

    # Door
    if door == 1:
        score += 1

    # Presence
    # No presence is not automatically dangerous.
    # We keep it as a model feature, but don't force a critical label.

    if score >= 6:
        return "CRITICAL"
    elif score >= 2:
        return "WARNING"
    else:
        return "NORMAL"


# ============================================================
# 5) CREATE MOCK DATASET
# ============================================================

def create_mock_dataset(n=5000, seed=42):
    random.seed(seed)
    np.random.seed(seed)

    rows = []

    for _ in range(n):
        row = {
            "temperature": round(np.random.normal(36.7, 0.9), 2),
            "humidity": round(np.random.normal(55, 10), 2),
            "heartRate": int(np.random.normal(140, 25)),
            "spo2": round(np.random.normal(97, 3), 1),
            "mq135": int(np.random.normal(1200, 700)),
            "door": random.choice([0, 0, 0, 0, 1]),
            "presence": random.choice([0, 1, 1, 1]),
        }

        # Keep generated values physically reasonable for the demo.
        row["temperature"] = float(np.clip(row["temperature"], 33, 41))
        row["humidity"] = float(np.clip(row["humidity"], 20, 90))
        row["heartRate"] = int(np.clip(row["heartRate"], 50, 220))
        row["spo2"] = float(np.clip(row["spo2"], 80, 100))
        row["mq135"] = int(np.clip(row["mq135"], 100, 5000))

        row[TARGET] = make_demo_risk(row)
        rows.append(row)

    return pd.DataFrame(rows)


# ============================================================
# 6) LOAD REAL DATA FROM THINGSPEAK
# ============================================================

def load_thingspeak_data(results=8000):
    """
    Downloads historical ThingSpeak data.

    If your channel doesn't contain enough data yet, this function
    returns whatever is available. Training will still use mock data.
    """

    params = {
        "api_key": READ_API_KEY,
        "results": results,
    }

    response = requests.get(
        THINGSPEAK_FEEDS_URL,
        params=params,
        timeout=10,
    )

    response.raise_for_status()

    data = response.json()

    feeds = data.get("feeds", [])

    if not feeds:
        return pd.DataFrame()

    rows = []

    for feed in feeds:
        row = {
            "created_at": feed.get("created_at"),
            "temperature": feed.get("field1"),
            "humidity": feed.get("field2"),
            "heartRate": feed.get("field3"),
            "spo2": feed.get("field4"),
            "mq135": feed.get("field5"),
            "door": feed.get("field6"),
            "presence": feed.get("field7"),
            "status": feed.get("field8"),
        }

        rows.append(row)

    df = pd.DataFrame(rows)

    return clean_sensor_dataframe(df)


# ============================================================
# 7) CLEAN SENSOR DATA
# ============================================================

def clean_sensor_dataframe(df):
    if df.empty:
        return df

    df = df.copy()

    numeric_columns = [
        "temperature",
        "humidity",
        "heartRate",
        "spo2",
        "mq135",
        "presence",
    ]

    for col in numeric_columns:
        if col in df.columns:
            df[col] = pd.to_numeric(df[col], errors="coerce")

    if "door" in df.columns:
        df["door"] = df["door"].apply(door_to_number)

    if "presence" in df.columns:
        df["presence"] = df["presence"].fillna(0)

    # Drop records where essential sensor values are missing.
    required = [
        "temperature",
        "humidity",
        "heartRate",
        "spo2",
        "mq135",
        "door",
        "presence",
    ]

    df = df.dropna(subset=required)

    return df


# ============================================================
# 8) TRAIN RANDOM FOREST
# ============================================================

def train_model():
    print("\n==========================================")
    print("CREATING MOCK TRAINING DATA")
    print("==========================================")

    df = create_mock_dataset(n=5000)

    print("Mock dataset shape:", df.shape)
    print("\nClass distribution:")
    print(df[TARGET].value_counts())

    X = df[FEATURES]
    y = df[TARGET]

    X_train, X_test, y_train, y_test = train_test_split(
        X,
        y,
        test_size=0.20,
        random_state=42,
        stratify=y,
    )

    model = RandomForestClassifier(
        n_estimators=300,
        max_depth=12,
        random_state=42,
        class_weight="balanced",
        n_jobs=-1,
    )

    model.fit(X_train, y_train)

    predictions = model.predict(X_test)

    accuracy = accuracy_score(y_test, predictions)

    print("\n==========================================")
    print("MODEL RESULTS")
    print("==========================================")

    print(f"Accuracy: {accuracy * 100:.2f}%")

    print("\nClassification Report:")
    print(
        classification_report(
            y_test,
            predictions,
            zero_division=0,
        )
    )

    print("Confusion Matrix:")
    print(confusion_matrix(y_test, predictions))

    importance = pd.DataFrame({
        "feature": FEATURES,
        "importance": model.feature_importances_,
    }).sort_values("importance", ascending=False)

    print("\nFeature Importance:")
    print(importance.to_string(index=False))

    return model, df, accuracy, importance


# ============================================================
# 9) GLOBAL MODEL
# ============================================================

MODEL, MOCK_DATA, MODEL_ACCURACY, FEATURE_IMPORTANCE = train_model()


# ============================================================
# 10) GET LATEST SENSOR DATA
# ============================================================

def get_latest_sensor_data():
    params = {
        "api_key": READ_API_KEY,
    }

    response = requests.get(
        THINGSPEAK_LAST_URL,
        params=params,
        timeout=10,
    )

    response.raise_for_status()

    feed = response.json()

    if not feed:
        raise RuntimeError("ThingSpeak returned no latest data.")

    row = {
        "temperature": feed.get("field1"),
        "humidity": feed.get("field2"),
        "heartRate": feed.get("field3"),
        "spo2": feed.get("field4"),
        "mq135": feed.get("field5"),
        "door": feed.get("field6"),
        "presence": feed.get("field7"),
        "status_from_thingspeak": feed.get("field8"),
        "created_at": feed.get("created_at"),
        "entry_id": feed.get("entry_id"),
    }

    row["temperature"] = float(row["temperature"])
    row["humidity"] = float(row["humidity"])
    row["heartRate"] = float(row["heartRate"])
    row["spo2"] = float(row["spo2"])
    row["mq135"] = float(row["mq135"])
    row["door"] = door_to_number(row["door"])
    row["presence"] = presence_to_number(row["presence"])

    return row


# ============================================================
# 11) PREDICT RISK
# ============================================================

def predict_latest():
    sensor = get_latest_sensor_data()

    input_df = pd.DataFrame([{
        "temperature": sensor["temperature"],
        "humidity": sensor["humidity"],
        "heartRate": sensor["heartRate"],
        "spo2": sensor["spo2"],
        "mq135": sensor["mq135"],
        "door": sensor["door"],
        "presence": sensor["presence"],
    }])

    prediction = MODEL.predict(input_df)[0]

    probabilities = MODEL.predict_proba(input_df)[0]

    class_probabilities = {
        str(cls): round(float(prob) * 100, 2)
        for cls, prob in zip(MODEL.classes_, probabilities)
    }

    confidence = float(max(probabilities) * 100)

    result = {
        "prediction": str(prediction),
        "confidence": round(confidence, 2),
        "probabilities": class_probabilities,
        "model_accuracy": round(MODEL_ACCURACY * 100, 2),
        "timestamp": sensor["created_at"],
        "entry_id": sensor["entry_id"],
        "sensors": sensor,
    }

    return result


# ============================================================
# 12) DATA ANALYSIS
# ============================================================

def get_analysis():
    """
    Pulls recent ThingSpeak data and returns descriptive statistics.
    """

    try:
        df = load_thingspeak_data(results=500)

        if df.empty:
            return {
                "available": False,
                "message": "No ThingSpeak data available yet.",
            }

        stats_columns = [
            "temperature",
            "humidity",
            "heartRate",
            "spo2",
            "mq135",
            "presence",
        ]

        stats = df[stats_columns].describe().round(2).to_dict()

        return {
            "available": True,
            "records": int(len(df)),
            "statistics": stats,
        }

    except Exception as e:
        return {
            "available": False,
            "error": str(e),
        }


# ============================================================
# 13) FLASK API FOR NODE-RED
# ============================================================

app = Flask(__name__)


@app.route("/", methods=["GET"])
def home():
    return jsonify({
        "service": "Smart Incubator AI",
        "status": "running",
        "endpoints": [
            "/predict",
            "/analysis",
            "/model",
        ],
    })


@app.route("/predict", methods=["GET"])
def predict_endpoint():
    try:
        result = predict_latest()
        return jsonify(result)

    except Exception as e:
        return jsonify({
            "error": str(e)
        }), 500


@app.route("/analysis", methods=["GET"])
def analysis_endpoint():
    return jsonify(get_analysis())


@app.route("/model", methods=["GET"])
def model_endpoint():
    return jsonify({
        "model": "RandomForestClassifier",
        "training_type": "Synthetic/mock demo dataset",
        "training_records": int(len(MOCK_DATA)),
        "accuracy_percent": round(MODEL_ACCURACY * 100, 2),
        "features": FEATURES,
        "target": TARGET,
        "feature_importance": [
            {
                "feature": row["feature"],
                "importance": round(float(row["importance"]), 4),
            }
            for _, row in FEATURE_IMPORTANCE.iterrows()
        ],
    })


# ============================================================
# 14) AUTOMATIC CONSOLE PREDICTION
# ============================================================

def background_prediction():
    """
    Prints a new prediction every 30 seconds.
    Node-RED can independently call /predict whenever needed.
    """

    while True:
        try:
            result = predict_latest()

            print("\n==========================================")
            print("LIVE AI PREDICTION")
            print("==========================================")

            print("Risk:", result["prediction"])
            print("Confidence:", result["confidence"], "%")
            print("Temperature:", result["sensors"]["temperature"])
            print("Humidity:", result["sensors"]["humidity"])
            print("Heart Rate:", result["sensors"]["heartRate"])
            print("SpO2:", result["sensors"]["spo2"])
            print("MQ135:", result["sensors"]["mq135"])
            print("Door:", result["sensors"]["door"])
            print("Presence:", result["sensors"]["presence"])

        except Exception as e:
            print("\nAI prediction error:", e)

        time.sleep(30)


# ============================================================
# 15) START
# ============================================================

if __name__ == "__main__":
    print("\n==========================================")
    print("SMART INCUBATOR AI MODULE")
    print("==========================================")
    print("Node-RED prediction URL:")
    print("http://127.0.0.1:5000/predict")
    print("\nNode-RED analysis URL:")
    print("http://127.0.0.1:5000/analysis")
    print("\nNode-RED model information:")
    print("http://127.0.0.1:5000/model")
    print("\nPress CTRL+C to stop.\n")

    thread = threading.Thread(
        target=background_prediction,
        daemon=True,
    )

    thread.start()

    app.run(
        host="0.0.0.0",
        port=5000,
        debug=False,
        use_reloader=False,
    )
