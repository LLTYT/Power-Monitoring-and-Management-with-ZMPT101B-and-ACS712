Automated Power Monitoring and Management System

This project implements a real-time power monitoring and management system using an ESP32 microcontroller. It integrates voltage and current sensing, an LCD display, a keypad interface, and a web-based dashboard for monitoring and controlling power consumption. The system supports prepaid energy management with low-balance alerts and interactive web controls.

Overview

This system monitors voltage and current in real-time using ZMPT101B and ACS712 sensors. It calculates instantaneous power, tracks energy consumption, and manages a prepaid balance. Users can interact with the system through a 4x4 keypad, an LCD display, and a web-based dashboard hosted directly on the ESP32. The system also provides audible alerts via a buzzer.

Features

Measures AC voltage and load current.

Computes instantaneous power and energy consumption.

Supports prepaid energy management with recharge codes.

Sends low-balance alerts on LCD, buzzer, and web interface.

Interactive 4x4 keypad for entering recharge codes and controlling the system.

Real-time LCD display showing voltage, current, power, and balance.

Wi-Fi Access Point hosting a web dashboard for monitoring and control.

Web-based Start/Stop system control, recharge, and refresh.

Alerts for system status and low balance.

Hardware Components

ESP32 Development Board

ZMPT101B Voltage Sensor Module

ACS712 Current Sensor Module

16x2 or 20x4 I2C LCD (LiquidCrystal_I2C)

4x4 Keypad Matrix

Buzzer

LED indicators (optional)

Connecting wires and breadboard

Circuit Connections
ESP32 to Sensors and LCD:
Component	ESP32 Pin
ZMPT101B Voltage	A0 (GPIO 34)
ACS712 Current	A1 (GPIO 35)
LCD SDA	GPIO 21
LCD SCL	GPIO 22
Buzzer	GPIO 15
Success LED (D4)	GPIO 23
Keypad Matrix:

| Row Pins | GPIO 13, 12, 14, 27 |
| Col Pins | GPIO 26, 25, 33, 32 |

Software Requirements

Arduino IDE (latest version)

ESP32 board package installed

Libraries:

Wire.h

LiquidCrystal_I2C.h

ZMPT101B.h

ACS712.h

WiFi.h

WebServer.h

Setup Instructions

Clone this repository to your local machine.

Open the PowerMonitoring.ino file in Arduino IDE.

Install all required libraries via Library Manager.

Connect the hardware components to ESP32 as per circuit diagram.

Upload the sketch to the ESP32 board.

Open the Serial Monitor to see initialization messages and IP address of the Wi-Fi AP.

Web Interface

Once the ESP32 starts as a Wi-Fi AP:

Connect to the Wi-Fi network ESP32_Power_Monitor with password power1234.

Open a browser and go to the IP address displayed on the LCD (usually 192.168.4.1).

Features available on the web dashboard:

Live voltage, current, power, and balance monitoring

Start/Stop system

Recharge via web

Low-balance alerts

Refresh data

Operation

On power-up, the system displays initialization messages on the LCD.

User enters a recharge code using the keypad (e.g., 1234) to activate the system.

The system calculates power consumption continuously and updates the user balance.

If balance falls below 5 units, a low-balance alert is triggered via LCD, buzzer, and web dashboard.

Users can manually start, stop, or recharge the system via keypad or web interface.

Recharge Codes
Code	Value (Units)
1234	10
5678	20
9999	50
1111	5
8888	100
Notes

Ensure sensors are calibrated correctly using the constants in the code (VOLTAGE_CALIBRATION_FACTOR, VOLTAGE_OFFSET, calibration_offset, calibration_gain).

The system updates energy consumption every second. Adjust UPDATE_INTERVAL and BALANCE_UPDATE_INTERVAL if necessary.

Web interface uses AJAX polling every second for live updates.

License

This project is licensed under the MIT License - see the LICENSE
 file for details.
