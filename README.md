# Smart City ML Dashboard

A standalone, offline-capable Smart City Machine Learning backend and monitoring dashboard. This project connects to an ESP32 hardware node via WebSockets to ingest real-time sensor data, processes it through multiple trained machine learning models, and serves a live web dashboard to visualize the insights.

## 🌟 Features

- **Real-Time Hardware Integration:** Connects to an ESP32 device over WebSockets to collect sensor data (temperature, humidity, soil moisture, fire detection, parking slots).
- **Machine Learning Inference Engine:** Features three distinct ML pipelines running continuously on incoming data:
  1. **Anomaly & Error Detection:** Uses an Isolation Forest model to detect unusual sensor patterns or potential hardware malfunctions.
  2. **Traffic Classification:** Predicts traffic levels based on parking slot availability, time of day, and estimated entry/exit rates.
  3. **Plant Care Predictor:** Predicts the remaining hours until plants need watering based on environmental conditions and soil moisture.
- **Resilient Demo Mode:** If the ESP32 connection drops or hardware isn't available, the system automatically falls back to generating realistic synthetic sensor data, ensuring the dashboard remains active for demonstration and testing.
- **Live Web Dashboard:** Serves a responsive web interface via Flask and uses Flask-SocketIO to broadcast ML predictions and sensor updates in real-time.
- **RESTful API:** Exposes endpoints to retrieve the latest data snapshot, historical data, and system status.

## 📂 Project Structure

```text
smart_city_ml/
├── app.py                 # Main Flask backend and WebSocket server
├── requirements.txt       # Python dependencies
├── data/                  # Datasets used for training the ML models
├── ml/                    # Machine Learning training scripts
│   ├── generate_sample_data.py
│   ├── train_error_detector.py
│   ├── train_pipeline.py
│   ├── train_plant_predictor.py
│   └── train_traffic_classifier.py
└── models/                # Serialized model artifacts (.pkl files)
```

## 🚀 Getting Started

### Prerequisites

- Python 3.8+
- (Optional but recommended) Virtual Environment

### Installation

1. Clone this repository or download the source code.
2. Navigate to the project directory:
   ```bash
   cd smart_city_ml
   ```
3. Install the required Python dependencies:
   ```bash
   pip install -r requirements.txt
   ```

### Training the Models

Before running the application, you need to ensure the ML models are generated and present in the `models/` directory. If they are missing, you can generate the data and train the models using the scripts provided in the `ml/` folder:

```bash
# Generate sample datasets
python ml/generate_sample_data.py

# Train all models via the pipeline script (or run individual train scripts)
python ml/train_pipeline.py
```

### Running the Application

Start the Flask server and the background WebSocket tasks by running:

```bash
python app.py
```

Once the application is running:
- Open your browser and navigate to `http://localhost:5000` to view the live dashboard.
- The system will continuously attempt to connect to the ESP32 at `ws://192.168.4.1:81`.
- If the connection cannot be established, the system will seamlessly switch to **Demo Mode**, emitting fake sensor data every 2 seconds.

## 🔌 API Endpoints

- `GET /` - Serves the main dashboard UI.
- `GET /api/latest` - Returns the most recent sensor reading and ML inference result in JSON format.
- `GET /api/history` - Returns the last 100 history snapshots.
- `GET /api/status` - Returns the current system status (ESP32 connection state, history count, etc.).

## 🛠 Built With

- **Backend:** [Flask](https://flask.palletsprojects.com/)
- **Real-Time Comm:** [Flask-SocketIO](https://flask-socketio.readthedocs.io/), [websockets](https://websockets.readthedocs.io/)
- **Machine Learning:** [scikit-learn](https://scikit-learn.org/), [NumPy](https://numpy.org/), [pandas](https://pandas.pydata.org/)
