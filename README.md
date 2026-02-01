# IoT-Indoor-Occupancy-Estimation

Real-time indoor occupancy estimation using IoT sensors, LoRaWAN, and machine learning. Built as part of the **Geo Sensor Web and the Internet of Things** course at TU Munich (SoSe 2025).

## Overview

This project estimates room occupancy by fusing data from multiple IoT sensors — CO₂, temperature, humidity, Bluetooth (BLE), and ultrasonic door counters — transmitted over LoRaWAN and processed through a machine learning pipeline. The system was deployed and tested in the GIS Lab at TUM.

## Hardware Setup

| Component | Role |
|---|---|
| **Wio Tracker** | Microcontroller + LoRaWAN connectivity |
| **SCD41** | CO₂, temperature & relative humidity sensor |
| **SHT40** | Temperature & relative humidity sensor |
| **2× Ultrasonic Sensors** | Door crossing detection (entry/exit counting) |
| **BLE Scanner** | Bluetooth device count (phone scanning via name, MAC address, RSSI filtering at -53 dBm) |
| **Adafruit CO₂ Sensor** | Additional CO₂ readings |
| **LoRa Antenna** | Data uplink to network |

### Sensor Placement

Sensors were installed at the GIS Lab room entrance. The two ultrasonic sensors were tilted in opposing directions to avoid beam interference, mounted on the door frame to detect entry (sensor 1 → sensor 2) and exit (sensor 2 → sensor 1) sequences.

## Architecture

```
┌─────────────┐    ┌─────────────┐    ┌──────────┐    ┌───────────┐
│   Sensors   │───▶│   Cayenne   │───▶│   LoRa   │───▶│   FROST   │
│ SCD41, SHT40│    │   Encoder   │    │  Uplink  │    │  Server   │
│ BLE, US x2  │    └─────────────┘    └──────────┘    └─────┬─────┘
└─────────────┘                                             │
                                                            ▼
                                              ┌─────────────────────┐
                                              │  Data Processing &  │
                                              │  ML Pipeline        │
                                              │  (Random Forest)    │
                                              └─────────────────────┘
```

### Key Technical Decisions

- **Timer Process for Ultrasonics**: The ultrasonic sensors run as a separate subprocess at their own frequency, independent of the main loop. This prevents LoRa uplink blocking (70–3000 ms) from causing missed door crossings.
- **LoRa Reconnection**: Enforced reconnection every 5 minutes to handle device disconnection from LoRaWAN.
- **Cayenne LPP Encoding**: Sensor data is encoded using Cayenne Low Power Payload format before LoRa transmission.

## Data Pipeline

1. **Collection** — Continuous sensor readings + manually recorded ground truth occupancy
2. **Cleaning** — Deduplication, resampling, handling missing data (forward-fill & interpolation)
3. **Merging** — Aligning sensor data from FROST server with ground truth via timestamp rounding to a common interval
4. **Training** — Supervised ML models trained on labeled dataset
5. **Estimation** — Predict occupancy for unlabeled time periods

## Machine Learning

### Models

- **Linear Regression** — Baseline; checks for linear relationships between sensor readings and occupancy
- **Random Forest** — Handles non-linear relationships; more robust to noise and outliers

### Evaluation Strategies

- **Non-Time-Aware Split**: Random 80/20 shuffle → RF achieved R² = 0.92, RMSE = 0.77
- **Time-Aware Split**: Train on Day 1, test on Day 2 → Both models struggled to generalize across days

### Feature Importance

CO₂ concentration showed the strongest correlation with occupancy, followed by BLE device count. Temperature and humidity had moderate correlation. Door crossing count was relatively low due to inherent noise (lingering, propped doors, brief in/out movements).

### Alternative Approach

An alternative model was also explored using: BLE count, CO₂ level, CO₂ rate of change, time encoding, and crossing count as features for a Random Forest regressor.

## Repository Structure

```
├── arduino/
│   ├── main.ino                 # Main Arduino sketch
│   ├── sensors.h                # Sensor reading functions (SCD41, SHT40)
│   ├── ultrasonic.h             # Ultrasonic door counter logic + timer process
│   ├── ble_scan.h               # BLE device scanning and filtering
│   └── lora_config.h            # LoRaWAN configuration and Cayenne encoding
├── docs/
│   └── presentation.pdf         # Final project presentation
├── README.md
└── LICENSE
```

> **Note**: Update the structure above to match your actual file organization.

## Getting Started

### Prerequisites

- [Arduino IDE](https://www.arduino.cc/en/software) or PlatformIO
- Wio Tracker board support package
- Required libraries:
  - Seeed SCD41 / SHT40 drivers
  - LoRaWAN library for Wio Tracker
  - CayenneLPP
  - BLE libraries

### Upload

1. Clone this repository
2. Open the main sketch in Arduino IDE
3. Configure your LoRaWAN credentials (AppEUI, AppKey) in the config file
4. Select the correct board (Wio Tracker) and port
5. Upload to the device

## Author

**Mays Alsheikh** — Sensor setup, data collection, Arduino programming, data visualization, alternative ML approach

## Course

**Geo Sensor Web and the Internet of Things (IoT)** — Summer Semester 2025, Technical University of Munich

## References

- Kim J, et al. *Estimation of Occupancy Using IoT Sensors and a CO₂-Based Machine Learning Model.* Sensors, 2023.
- Yang S, et al. *A real-time occupancy detection system via sensor array and cloud platform.* Sensors and Actuators A, 2021.

## License

This project is licensed under the MIT License — see the [LICENSE](LICENSE) file for details.
