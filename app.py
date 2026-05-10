
import os
import json
import time
import asyncio
import threading
import numpy as np
from datetime import datetime

import joblib
from flask import Flask, render_template, jsonify
from flask_socketio import SocketIO
import websockets

# ── Project Root ─────────────────────────────────────────
PROJECT_ROOT = r"C:\Users\AdminOS\Desktop\Smartcity\ML Code\MODELS"
MODELS_DIR   = os.path.join(PROJECT_ROOT, "models")
DASH_DIR     = os.path.join(PROJECT_ROOT, "dashboard")

# ── Flask App ─────────────────────────────────────────────
app = Flask(__name__,
            template_folder=DASH_DIR,
            static_folder=DASH_DIR,
            static_url_path='/static')
socketio = SocketIO(app, cors_allowed_origins="*", async_mode="threading")

# ── Load ML Models ────────────────────────────────────────
print("[ML] Loading models...")
try:
    error_model   = joblib.load(os.path.join(MODELS_DIR, "error_detector.pkl"))
    traffic_model = joblib.load(os.path.join(MODELS_DIR, "traffic_clf.pkl"))
    plant_model   = joblib.load(os.path.join(MODELS_DIR, "plant_predictor.pkl"))
    print("[ML] All 3 models loaded OK")
except FileNotFoundError as e:
    print(f"[ML] ERROR: {e}")
    print("[ML] Run the training scripts first, then restart app.py")
    raise

# ── In-memory data store ──────────────────────────────────
history  = []          # last 200 ML result snapshots
latest   = {}          # most recent result
esp_ok   = False       # ESP32 connection state

# ── ML Inference ─────────────────────────────────────────
def run_inference(data: dict) -> dict:
    now  = datetime.now()
    hour = now.hour

    slots    = int(data.get("slots", 6))
    temp     = float(data.get("temp",  25))
    hum      = float(data.get("hum",   60))
    soil     = float(data.get("soil",  400))
    fire_raw = float(data.get("fire",  0)) * 400   # fire=0/1 → crude ADC estimate

    # ── 1. Error / Anomaly Detection ─────────────────────
    err_feat = np.array([[temp, hum, soil, fire_raw, slots]])
    err_raw  = error_model.predict(err_feat)[0]
    err_score = float(
        error_model.named_steps["iso"].score_samples(
            error_model.named_steps["scaler"].transform(err_feat)
        )[0]
    )
    is_anomaly = bool(err_raw == -1)

    # ── 2. Traffic Classification ─────────────────────────
    occupied  = 6 - slots
    entry_est = int(max(0, occupied * 0.4 + np.random.poisson(0.5)))
    exit_est  = int(max(0, slots    * 0.3 + np.random.poisson(0.3)))
    tr_feat   = np.array([[slots, hour, entry_est, exit_est, now.weekday()]])
    traffic   = str(traffic_model.predict(tr_feat)[0])
    tr_proba  = dict(zip(
        traffic_model.classes_,
        [round(float(p), 3) for p in traffic_model.predict_proba(tr_feat)[0]]
    ))

    # ── 3. Plant Dry-Time Prediction ─────────────────────
    pl_feat  = np.array([[soil, temp, hum, hour]])
    dry_hrs  = float(np.clip(plant_model.predict(pl_feat)[0], 0, 48))

    if dry_hrs <= 0.2:  plant_status = "CRITICAL"
    elif dry_hrs <= 0.6: plant_status = "LOW"
    elif dry_hrs <= 1.0: plant_status = "MEDIUM"
    else:               plant_status = "OK"

    return {
        "timestamp": now.isoformat(),
        "sensor": data,
        "error": {
            "is_anomaly": is_anomaly,
            "score":      round(err_score, 4),
            "label":      "ANOMALY" if is_anomaly else "Normal",
        },
        "traffic": {
            "level":    traffic,
            "proba":    tr_proba,
            "slots":    slots,
            "occupied": occupied,
        },
        "plant": {
            "dry_hours": round(dry_hrs, 1),
            "soil_adc":  soil,
            "status":    plant_status,
        },
    }

# ── ESP32 WebSocket Listener ──────────────────────────────
def process_msg(raw: str):
    global latest
    try:
        data   = json.loads(raw)
        result = run_inference(data)
        history.append(result)
        if len(history) > 200:
            history.pop(0)
        latest = result
        socketio.emit("ml_update", result)
    except Exception as exc:
        print(f"[MSG] Error: {exc}")

async def _connect_esp32():
    global esp_ok
    uri = "ws://192.168.4.1:81"
    print(f"[ESP32] Connecting → {uri}")
    try:
        async with websockets.connect(uri, ping_interval=None, open_timeout=8) as ws:
            esp_ok = True
            socketio.emit("esp_status", {"connected": True})
            print("[ESP32] Connected!")
            async for msg in ws:
                process_msg(msg)
    except Exception as e:
        print(f"[ESP32] Lost connection: {e}")
    finally:
        esp_ok = False
        socketio.emit("esp_status", {"connected": False})

def esp32_thread():
    """Keeps trying to connect to the ESP32 forever."""
    while True:
        asyncio.run(_connect_esp32())
        print("[ESP32] Reconnecting in 5 s ...")
        time.sleep(5)

# ── Demo mode: simulated data when ESP32 is offline ───────
def demo_thread():
    """Sends synthetic sensor data every 2 s if ESP32 is not connected."""
    rng = np.random.default_rng()
    while True:
        time.sleep(2)
        if not esp_ok:
            fake = {
                "slots": int(rng.integers(0, 7)),
                "temp":  round(float(rng.uniform(22, 38)), 1),
                "hum":   round(float(rng.uniform(40, 80)), 0),
                "soil":  int(rng.integers(200, 850)),
                "fire":  0,
                "pump":  0,
                "uptime_ms": int(time.time() * 1000),
            }
            process_msg(json.dumps(fake))

# ── Routes ────────────────────────────────────────────────
@app.route("/")
def index():
    return render_template("index.html")

@app.route("/api/latest")
def api_latest():
    return jsonify(latest)

@app.route("/api/history")
def api_history():
    n = min(len(history), 100)
    return jsonify(history[-n:])

@app.route("/api/status")
def api_status():
    return jsonify({
        "esp32_connected": esp_ok,
        "history_count":   len(history),
        "models_loaded":   True,
    })

# ── SocketIO events ───────────────────────────────────────
@socketio.on("connect")
def on_connect():
    if latest:
        socketio.emit("ml_update", latest)
    socketio.emit("esp_status", {"connected": esp_ok})

# ── Main ──────────────────────────────────────────────────
if __name__ == "__main__":
    threading.Thread(target=esp32_thread, daemon=True).start()
    threading.Thread(target=demo_thread,  daemon=True).start()
    print("\n[APP] Dashboard running at http://localhost:5000")
    print("[APP] ESP32 not connected? Demo mode will generate fake data.\n")
    socketio.run(app, host="0.0.0.0", port=5000, debug=False, use_reloader=False)
