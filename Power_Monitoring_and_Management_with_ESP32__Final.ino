#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <ZMPT101B.h>
#include "ACS712.h"
#include <WiFi.h>
#include <WebServer.h>

// WiFi Configuration
const char* ssid = "ESP32_Power_Monitor";
const char* password = "power1234";

WebServer server(80);

// Initialize LCD
LiquidCrystal_I2C lcd(0x3f, 20, 4);

// ZMPT101B Voltage Sensor
#define SENSITIVITY 500.0f
ZMPT101B voltageSensor(34, 50.0);

// ACS712 Current Sensor
ACS712 ACS(35, 3.3, 4095, 125);

// Buzzer
#define BUZZER_PIN 15

// D4 Pin for success indicator
#define SUCCESS_PIN 23

// Current Sensor Calibration Variables
int calibration_offset = 233;
float calibration_gain = 1.0;

// Correct calibration factor for 230V AC
#define VOLTAGE_CALIBRATION_FACTOR 1.436
#define VOLTAGE_OFFSET -12.123

// Define keyboard matrix (4x4)
const int rowPins[] = {13, 12, 14, 27};
const int colPins[] = {26, 25, 33, 32};
const int numRows = 4;
const int numCols = 4;

// Define key characters
char keyMap[4][4] = {
  {'1', '4', '7', '*'},
  {'2', '5', '8', '0'},
  {'3', '6', '9', '#'},
  {'A', 'B', 'C', 'D'}
};

// Power Management System Variables
String displayText = "";
bool keyPressed = false;
unsigned long lastKeyTime = 0;
unsigned long lastUpdate = 0;
unsigned long lastBalanceUpdate = 0;
const unsigned long UPDATE_INTERVAL = 1000;
const unsigned long BALANCE_UPDATE_INTERVAL = 1000;

float userBalance = 0.0;
float powerConsumed = 0.0;
float energyRate = 0.1;

bool systemActive = false;
bool systemInitialized = false;
bool lowBalanceAlert = false;

// Recharge codes and their values
struct RechargeCode {
  String code;
  float value;
};

RechargeCode rechargeCodes[] = {
  {"1234", 10.0},
  {"5678", 20.0},
  {"9999", 50.0},
  {"1111", 5.0},
  {"8888", 100.0}
};
const int numRechargeCodes = 5;

#define MIN_CURRENT_THRESHOLD 10.0

// Global variables for web data
float webVoltage = 0.0;
float webCurrent = 0.0;
float webPower = 0.0;
float webBalance = 0.0;
bool webSystemActive = false;
bool webLowBalance = false;

void setup() {
  Serial.begin(115200);

  // Initialize I2C with ESP32 pins
  Wire.begin(21, 22);

  // Initialize I2C LCD
  lcd.init();
  lcd.backlight();
  lcd.clear();

  // Initialize buzzer
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);

  // Initialize success pin D4
  pinMode(SUCCESS_PIN, OUTPUT);
  digitalWrite(SUCCESS_PIN, LOW);

  // Display initialization message word by word
  displayInitializationMessage();

  // Initialize voltage sensor
  voltageSensor.setSensitivity(SENSITIVITY);

  // Initialize keyboard matrix
  for (int i = 0; i < numRows; i++) {
    pinMode(rowPins[i], INPUT_PULLUP);
  }

  for (int i = 0; i < numCols; i++) {
    pinMode(colPins[i], OUTPUT);
    digitalWrite(colPins[i], HIGH);
  }

  // Quick sensor stabilization
  Serial.println("Calibrating sensors...");
  for(int i = 0; i < 20; i++) {
    voltageSensor.getRmsVoltage();
    ACS.mA_AC();
    delay(5);
  }

  // Start WiFi Access Point
  WiFi.mode(WIFI_AP);
  bool apStarted = WiFi.softAP(ssid, password);
  IPAddress apIP = WiFi.softAPIP();

  // Display WiFi info on LCD
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("WiFi AP Started");
  lcd.setCursor(0, 1);
  lcd.print("SSID: ");
  lcd.print(ssid);
  lcd.setCursor(0, 2);
  lcd.print("IP: ");
  lcd.print(apIP);
  lcd.setCursor(0, 3);
  lcd.print("Connect & Browse");
  delay(3000);

  // Setup web server routes
  server.on("/", HTTP_GET, handleRoot);
  server.on("/data", HTTP_GET, handleData);
  server.on("/control", HTTP_POST, handleControl);
  server.begin();

  Serial.println("HTTP server started");
  Serial.print("AP IP address: ");
  Serial.println(apIP);

  // Show recharge prompt
  showRechargePrompt();

  Serial.println("AC Power Monitor Ready!");
}

void loop() {
  server.handleClient();
  
  char key = getKey();

  if (key != 0 && !keyPressed && (millis() - lastKeyTime > 200)) {
    playKeyTone();
    processKey(key);
    updateKeyboardDisplay();
    keyPressed = true;
    lastKeyTime = millis();
  }

  if (getKey() == 0) {
    keyPressed = false;
  }

  if (systemInitialized && millis() - lastUpdate >= UPDATE_INTERVAL) {
    updatePowerDisplay();
    lastUpdate = millis();
  }

  if (systemInitialized && millis() - lastBalanceUpdate >= BALANCE_UPDATE_INTERVAL && systemActive && userBalance > 0) {
    updateBalance();
    lastBalanceUpdate = millis();
  }

  checkLowBalance();
  updateWebData();

  delay(10);
}

void updateWebData() {
  webVoltage = getVoltage();
  webCurrent = readCurrent();
  webPower = webVoltage * (webCurrent / 1000.0);
  webBalance = userBalance;
  webSystemActive = systemActive;
  webLowBalance = lowBalanceAlert;
}

float getVoltage() {
  float rawVoltage = voltageSensor.getRmsVoltage();
  float calibratedVoltage = (rawVoltage * VOLTAGE_CALIBRATION_FACTOR) + VOLTAGE_OFFSET;
  if (calibratedVoltage >= -15.0 && calibratedVoltage <= 15.0) {
    calibratedVoltage = 0.0;
  }
  return calibratedVoltage;
}

void handleRoot() {
  String html = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>Power Management System</title>
    <style>
        * {
            margin: 0;
            padding: 0;
            box-sizing: border-box;
        }

        body {
            font-family: 'Segoe UI', Tahoma, Geneva, Verdana, sans-serif;
            background: linear-gradient(135deg, #667eea 0%, #764ba2 100%);
            min-height: 100vh;
            display: flex;
            color: #333;
        }

        .sidebar {
            width: 280px;
            background: rgba(255, 255, 255, 0.95);
            backdrop-filter: blur(10px);
            padding: 30px 20px;
            box-shadow: 5px 0 25px rgba(0, 0, 0, 0.1);
            position: fixed;
            height: 100vh;
            overflow-y: auto;
            transition: all 0.3s ease;
            border-right: 1px solid rgba(255, 255, 255, 0.2);
        }

        .sidebar-header {
            text-align: center;
            margin-bottom: 40px;
            padding-bottom: 20px;
            border-bottom: 2px solid #667eea;
        }

        .sidebar-header h1 {
            color: #2c3e50;
            font-size: 1.5rem;
            margin-bottom: 5px;
            font-weight: 700;
        }

        .sidebar-header p {
            color: #7f8c8d;
            font-size: 0.9rem;
        }

        .nav-section {
            margin-bottom: 30px;
        }

        .nav-title {
            color: #2c3e50;
            font-size: 0.9rem;
            font-weight: 600;
            margin-bottom: 15px;
            text-transform: uppercase;
            letter-spacing: 1px;
        }

        .nav-item {
            display: flex;
            align-items: center;
            padding: 12px 15px;
            margin-bottom: 8px;
            border-radius: 8px;
            color: #5d6d7e;
            text-decoration: none;
            transition: all 0.3s ease;
            cursor: pointer;
            border-left: 3px solid transparent;
        }

        .nav-item:hover {
            background: linear-gradient(135deg, #667eea, #764ba2);
            color: white;
            transform: translateX(5px);
            border-left: 3px solid #e74c3c;
        }

        .nav-item.active {
            background: linear-gradient(135deg, #667eea, #764ba2);
            color: white;
            border-left: 3px solid #e74c3c;
            box-shadow: 0 4px 15px rgba(102, 126, 234, 0.4);
        }

        .nav-icon {
            margin-right: 12px;
            font-size: 1.1rem;
        }

        .main-content {
            flex: 1;
            margin-left: 280px;
            padding: 40px;
        }

        .header {
            background: rgba(255, 255, 255, 0.95);
            backdrop-filter: blur(10px);
            padding: 25px;
            border-radius: 15px;
            box-shadow: 0 8px 25px rgba(0, 0, 0, 0.1);
            margin-bottom: 30px;
            animation: slideDown 0.6s ease;
        }

        .header h2 {
            color: #2c3e50;
            font-size: 1.8rem;
            margin-bottom: 10px;
        }

        .header p {
            color: #7f8c8d;
            font-size: 1rem;
        }

        .metrics-grid {
            display: grid;
            grid-template-columns: repeat(auto-fit, minmax(280px, 1fr));
            gap: 25px;
            margin-bottom: 30px;
        }

        .metric-card {
            background: rgba(255, 255, 255, 0.95);
            backdrop-filter: blur(10px);
            padding: 25px;
            border-radius: 15px;
            box-shadow: 0 8px 25px rgba(0, 0, 0, 0.1);
            transition: all 0.3s ease;
            border-left: 4px solid #667eea;
            animation: fadeInUp 0.6s ease;
        }

        .metric-card:hover {
            transform: translateY(-5px);
            box-shadow: 0 15px 35px rgba(0, 0, 0, 0.15);
        }

        .metric-card.alert {
            border-left: 4px solid #e74c3c;
            animation: pulse 2s infinite;
        }

        .metric-title {
            font-size: 0.9rem;
            color: #7f8c8d;
            margin-bottom: 10px;
            text-transform: uppercase;
            letter-spacing: 1px;
            font-weight: 600;
        }

        .metric-value {
            font-size: 2.2rem;
            font-weight: 700;
            color: #2c3e50;
            margin-bottom: 5px;
        }

        .metric-unit {
            font-size: 1rem;
            color: #95a5a6;
            margin-left: 5px;
        }

        .metric-subtitle {
            font-size: 0.85rem;
            color: #bdc3c7;
        }

        .control-panel {
            background: rgba(255, 255, 255, 0.95);
            backdrop-filter: blur(10px);
            padding: 30px;
            border-radius: 15px;
            box-shadow: 0 8px 25px rgba(0, 0, 0, 0.1);
            animation: fadeIn 0.8s ease;
        }

        .control-title {
            font-size: 1.2rem;
            color: #2c3e50;
            margin-bottom: 20px;
            font-weight: 600;
        }

        .control-buttons {
            display: flex;
            gap: 15px;
            flex-wrap: wrap;
        }

        .btn {
            padding: 12px 25px;
            border: none;
            border-radius: 8px;
            font-size: 0.9rem;
            font-weight: 600;
            cursor: pointer;
            transition: all 0.3s ease;
            text-transform: uppercase;
            letter-spacing: 1px;
        }

        .btn-primary {
            background: linear-gradient(135deg, #667eea, #764ba2);
            color: white;
        }

        .btn-success {
            background: linear-gradient(135deg, #27ae60, #2ecc71);
            color: white;
        }

        .btn-danger {
            background: linear-gradient(135deg, #e74c3c, #c0392b);
            color: white;
        }

        .btn-warning {
            background: linear-gradient(135deg, #f39c12, #e67e22);
            color: white;
        }

        .btn:hover {
            transform: translateY(-2px);
            box-shadow: 0 5px 15px rgba(0, 0, 0, 0.2);
        }

        .status-indicator {
            display: inline-block;
            width: 12px;
            height: 12px;
            border-radius: 50%;
            margin-right: 8px;
            animation: blink 2s infinite;
        }

        .status-active {
            background: #27ae60;
        }

        .status-inactive {
            background: #e74c3c;
        }

        .status-warning {
            background: #f39c12;
        }

        @keyframes fadeInUp {
            from {
                opacity: 0;
                transform: translateY(30px);
            }
            to {
                opacity: 1;
                transform: translateY(0);
            }
        }

        @keyframes slideDown {
            from {
                opacity: 0;
                transform: translateY(-20px);
            }
            to {
                opacity: 1;
                transform: translateY(0);
            }
        }

        @keyframes fadeIn {
            from { opacity: 0; }
            to { opacity: 1; }
        }

        @keyframes pulse {
            0% { box-shadow: 0 0 0 0 rgba(231, 76, 60, 0.4); }
            70% { box-shadow: 0 0 0 10px rgba(231, 76, 60, 0); }
            100% { box-shadow: 0 0 0 0 rgba(231, 76, 60, 0); }
        }

        @keyframes blink {
            0%, 50% { opacity: 1; }
            51%, 100% { opacity: 0.3; }
        }

        .connection-info {
            background: rgba(255, 255, 255, 0.1);
            padding: 15px;
            border-radius: 10px;
            margin-top: 20px;
            color: white;
            font-size: 0.85rem;
        }

        .last-update {
            text-align: right;
            font-size: 0.8rem;
            color: #7f8c8d;
            margin-top: 10px;
        }
    </style>
</head>
<body>
    <div class="sidebar">
        <div class="sidebar-header">
            <h1>Power Monitor</h1>
            <p>Real-time Energy Management</p>
        </div>
        
        <div class="nav-section">
            <div class="nav-title">Monitoring</div>
            <div class="nav-item active" onclick="showSection('dashboard')">
                <span class="nav-icon">📊</span>
                Live Dashboard
            </div>
            <div class="nav-item" onclick="showSection('analytics')">
                <span class="nav-icon">📈</span>
                Power Analytics
            </div>
            <div class="nav-item" onclick="showSection('history')">
                <span class="nav-icon">🕒</span>
                Usage History
            </div>
        </div>

        <div class="nav-section">
            <div class="nav-title">Controls</div>
            <div class="nav-item" onclick="showSection('management')">
                <span class="nav-icon">⚡</span>
                Power Management
            </div>
            <div class="nav-item" onclick="showSection('settings')">
                <span class="nav-icon">⚙</span>
                System Settings
            </div>
        </div>

        <div class="nav-section">
            <div class="nav-title">Information</div>
            <div class="nav-item" onclick="showSection('about')">
                <span class="nav-icon">ℹ</span>
                About System
            </div>
            <div class="nav-item" onclick="showSection('help')">
                <span class="nav-icon">❓</span>
                Help & Support
            </div>
        </div>

        <div class="connection-info">
            <strong>Device Connected</strong><br>
            <span id="connectionStatus">Online</span><br>
            <span id="lastDataUpdate">Updating...</span>
        </div>
    </div>

    <div class="main-content">
        <div class="header">
            <h2>Live Power Dashboard</h2>
            <p>Real-time monitoring of electrical parameters and system status</p>
        </div>

        <div class="metrics-grid">
            <div class="metric-card" id="voltageCard">
                <div class="metric-title">Voltage</div>
                <div class="metric-value"><span id="voltageValue">--</span><span class="metric-unit">V</span></div>
                <div class="metric-subtitle">AC Mains Voltage</div>
            </div>

            <div class="metric-card" id="currentCard">
                <div class="metric-title">Current</div>
                <div class="metric-value"><span id="currentValue">--</span><span class="metric-unit">mA</span></div>
                <div class="metric-subtitle">Load Current</div>
            </div>

            <div class="metric-card" id="powerCard">
                <div class="metric-title">Power</div>
                <div class="metric-value"><span id="powerValue">--</span><span class="metric-unit">W</span></div>
                <div class="metric-subtitle">Instant Power</div>
            </div>

            <div class="metric-card" id="balanceCard">
                <div class="metric-title">Balance</div>
                <div class="metric-value"><span id="balanceValue">--</span><span class="metric-unit">units</span></div>
                <div class="metric-subtitle">Available Credit</div>
            </div>
        </div>

        <div class="control-panel">
            <div class="control-title">System Controls</div>
            <div class="control-buttons">
                <button class="btn btn-success" onclick="sendControl('start')">
                    <span class="status-indicator status-active"></span>
                    Start System
                </button>
                <button class="btn btn-danger" onclick="sendControl('stop')">
                    <span class="status-indicator status-inactive"></span>
                    Stop System
                </button>
                <button class="btn btn-warning" onclick="sendControl('recharge')">
                    💰 Recharge
                </button>
                <button class="btn btn-primary" onclick="sendControl('refresh')">
                    🔄 Refresh
                </button>
            </div>
            
            <div style="margin-top: 20px; padding: 15px; background: #f8f9fa; border-radius: 8px;">
                <strong>System Status:</strong> 
                <span id="systemStatusText">Loading...</span>
                <span id="balanceStatus" style="margin-left: 15px;"></span>
            </div>
        </div>

        <div class="last-update">
            Last updated: <span id="updateTime">--</span>
        </div>
    </div>

    <script>
        let currentSection = 'dashboard';

        function showSection(section) {
            currentSection = section;
            // Update active nav item
            document.querySelectorAll('.nav-item').forEach(item => {
                item.classList.remove('active');
            });
            event.currentTarget.classList.add('active');
            
            // Here you can add logic to show different sections
            console.log('Showing section:', section);
        }

        function sendControl(action) {
            fetch('/control', {
                method: 'POST',
                headers: {
                    'Content-Type': 'application/x-www-form-urlencoded',
                },
                body: 'action=' + action
            })
            .then(response => response.text())
            .then(data => {
                console.log('Control action result:', data);
                alert('Action sent: ' + action);
            })
            .catch(error => {
                console.error('Error sending control:', error);
            });
        }

        function updateDisplay(data) {
            // Update voltage
            document.getElementById('voltageValue').textContent = data.voltage.toFixed(1);
            
            // Update current
            document.getElementById('currentValue').textContent = data.current.toFixed(1);
            
            // Update power
            document.getElementById('powerValue').textContent = data.power.toFixed(1);
            
            // Update balance
            document.getElementById('balanceValue').textContent = data.balance.toFixed(2);
            
            // Update system status
            const statusElement = document.getElementById('systemStatusText');
            const balanceElement = document.getElementById('balanceStatus');
            
            if (data.system_active) {
                statusElement.innerHTML = '<span style="color: #27ae60;">● ACTIVE - Power consumption enabled</span>';
            } else {
                statusElement.innerHTML = '<span style="color: #e74c3c;">● INACTIVE - System stopped</span>';
            }
            
            if (data.low_balance) {
                balanceElement.innerHTML = '<span style="color: #e74c3c; font-weight: bold;">⚠ LOW BALANCE ALERT</span>';
                document.getElementById('balanceCard').classList.add('alert');
            } else {
                balanceElement.innerHTML = '<span style="color: #27ae60;">✓ Balance sufficient</span>';
                document.getElementById('balanceCard').classList.remove('alert');
            }
            
            // Update connection info
            document.getElementById('lastDataUpdate').textContent = 'Data updated just now';
            document.getElementById('updateTime').textContent = new Date().toLocaleTimeString();
        }

        async function fetchData() {
            try {
                const response = await fetch('/data');
                if (!response.ok) throw new Error('Network response not ok');
                
                const data = await response.json();
                updateDisplay(data);
                
            } catch (error) {
                console.error('Error fetching data:', error);
                document.getElementById('connectionStatus').textContent = 'Connection Error';
                document.getElementById('connectionStatus').style.color = '#e74c3c';
            }
        }

        // Update data every second
        setInterval(fetchData, 1000);
        
        // Initial load
        fetchData();
        
        // Update time every second
        setInterval(() => {
            document.getElementById('updateTime').textContent = new Date().toLocaleTimeString();
        }, 1000);
    </script>
</body>
</html>
)rawliteral";

  server.send(200, "text/html", html);
}

void handleData() {
  String json = "{";
  json += "\"voltage\": " + String(webVoltage, 1) + ",";
  json += "\"current\": " + String(webCurrent, 1) + ",";
  json += "\"power\": " + String(webPower, 1) + ",";
  json += "\"balance\": " + String(webBalance, 2) + ",";
  json += "\"system_active\": " + String(webSystemActive ? "true" : "false") + ",";
  json += "\"low_balance\": " + String(webLowBalance ? "true" : "false");
  json += "}";
  server.send(200, "application/json", json);
}

void handleControl() {
  if (server.hasArg("action")) {
    String action = server.arg("action");
    Serial.println("Control action received: " + action);
    
    if (action == "start") {
      activateSystem();
    } else if (action == "stop") {
      deactivateSystem();
    } else if (action == "recharge") {
      // You can implement recharge via web interface here
    }
    
    server.send(200, "text/plain", "Action processed: " + action);
  } else {
    server.send(400, "text/plain", "No action specified");
  }
}

// Keep all your existing functions (displayInitializationMessage, showRechargePrompt, getKey, processKey, etc.)
// They remain exactly the same as in your original code...

void displayInitializationMessage() {
  lcd.setCursor(0, 0);
  lcd.print("Initializing");
  delay(1000);

  lcd.setCursor(0, 1);
  lcd.print("Power");
  delay(800);

  lcd.setCursor(0, 2);
  lcd.print("Management");
  delay(800);

  lcd.setCursor(0, 3);
  lcd.print("System");
  delay(1000);
}

void showRechargePrompt() {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Enter Recharge");
  lcd.setCursor(0, 1);
  lcd.print("Code to Start");
  lcd.setCursor(0, 2);
  lcd.print("Press A to enter");
}

char getKey() {
  for (int col = 0; col < numCols; col++) {
    digitalWrite(colPins[col], LOW);

    for (int row = 0; row < numRows; row++) {
      if (digitalRead(rowPins[row]) == LOW) {
        delay(10);
        if (digitalRead(rowPins[row]) == LOW) {
          digitalWrite(colPins[col], HIGH);
          return keyMap[row][col];
        }
      }
    }

    digitalWrite(colPins[col], HIGH);
  }

  return 0;
}

void processKey(char key) {
  switch(key) {
    case '*':
      displayText = "";
      updateKeyboardDisplay();
      break;
    case '#':
      if (displayText.length() > 0) {
        displayText.remove(displayText.length() - 1);
        updateKeyboardDisplay();
      }
      break;
    case 'A':
      processRechargeCode();
      displayText = "";
      break;
    case 'B':
      if (systemInitialized) {
        activateSystem();
      } else {
        showRechargePrompt();
      }
      displayText = "";
      break;
    case 'C':
      if (systemInitialized) {
        deactivateSystem();
      } else {
        showRechargePrompt();
      }
      displayText = "";
      break;
    case 'D':
      if (systemInitialized) {
        showBalanceInfo();
      } else {
        showRechargePrompt();
      }
      displayText = "";
      break;
    default:
      if (displayText.length() < 16) {
        displayText += key;
      } else {
        displayText = displayText.substring(1) + key;
      }
      updateKeyboardDisplay();
      break;
  }
}

void updateKeyboardDisplay() {
  lcd.setCursor(0, 3);
  lcd.print("                ");
  lcd.setCursor(0, 3);

  if (systemInitialized) {
    lcd.print("Input: ");
    lcd.print(displayText);
  } else {
    lcd.print("Code: ");
    lcd.print(displayText);
  }
}

void processRechargeCode() {
  if (displayText.length() == 0) {
    lcd.setCursor(0, 3);
    lcd.print("Enter code first!");
    delay(2000);
    showRechargePrompt();
    return;
  }

  for (int i = 0; i < numRechargeCodes; i++) {
    if (displayText == rechargeCodes[i].code) {
      userBalance += rechargeCodes[i].value;
      systemInitialized = true;
      systemActive = true;

      digitalWrite(SUCCESS_PIN, HIGH);
      
      #define D4_PIN 4
      pinMode(D4_PIN, OUTPUT);
      digitalWrite(D4_PIN, LOW);

      lcd.clear();
      lcd.setCursor(0, 0);
      lcd.print("Recharge Success!");
      lcd.setCursor(0, 1);
      lcd.print("Added: ");
      lcd.print(rechargeCodes[i].value);
      lcd.print(" units");
      lcd.setCursor(0, 2);
      lcd.print("New Balance: ");
      lcd.print(userBalance, 6);
      lcd.setCursor(0, 3);
      lcd.print("System STARTED!");

      playSuccessTone();
      delay(3000);
      lcd.clear();
      
      lowBalanceAlert = false;
      return;
    }
  }

  playErrorTone();
  lcd.setCursor(0, 3);
  lcd.print("Invalid code!    ");
  delay(2000);
  showRechargePrompt();
}

void activateSystem() {
  if (userBalance > 0) {
    systemActive = true;
    lcd.setCursor(0, 3);
    lcd.print("System STARTED!  ");
  } else {
    lcd.setCursor(0, 3);
    lcd.print("No balance!      ");
  }
  delay(2000);
  updateBalanceDisplay();
}

void deactivateSystem() {
  systemActive = false;
  lcd.setCursor(0, 3);
  lcd.print("System STOPPED!  ");
  delay(2000);
  updateBalanceDisplay();
}

void showBalanceInfo() {
  lcd.setCursor(0, 3);
  lcd.print("Bal: ");
  lcd.print(userBalance, 6);
  lcd.print(" units  ");
  delay(3000);
  updateBalanceDisplay();
}

void updateBalanceDisplay() {
  lcd.setCursor(0, 3);
  lcd.print("Bal: ");

  if (userBalance < 10) {
    lcd.print(userBalance, 6);
  } else {
    lcd.print(userBalance, 2);
  }

  lcd.print(" ");
  if (systemActive && userBalance <= 0) {
    lcd.print("LOW BAL");
  } else {
    lcd.print("       ");
  }
}

void updateBalance() {
  float calibratedVoltage = getVoltage();
  float current = readCurrent();
  
  if (current < MIN_CURRENT_THRESHOLD) {
    return;
  }

  float power = calibratedVoltage * (current / 1000.0);
  float energyConsumed = power * (1.0 / 3600.0);
  float cost = energyConsumed * energyRate;

  if (userBalance >= cost) {
    userBalance -= cost;
    powerConsumed += energyConsumed;

    if (userBalance < 5.0 && !lowBalanceAlert) {
      checkLowBalance();
    }
  } else {
    userBalance = 0;
    systemActive = false;
    lcd.setCursor(0, 3);
    lcd.print("BALANCE EMPTY!   ");
    checkLowBalance();
    delay(2000);
  }
}

void updatePowerDisplay() {
  if (!systemInitialized) {
    return;
  }

  float calibratedVoltage = getVoltage();
  float current = readCurrent();
  float power = calibratedVoltage * (current / 1000.0);

  lcd.setCursor(0, 0);
  lcd.print("Voltage: ");
  lcd.print(calibratedVoltage, 1);
  lcd.print(" V  ");

  lcd.setCursor(0, 1);
  lcd.print("Current: ");
  lcd.print(current, 1);
  lcd.print(" mA ");

  lcd.setCursor(0, 2);
  lcd.print("Power: ");
  lcd.print(power, 1);
  lcd.print(" W  ");

  updateBalanceDisplay();
}

float readCurrent() {
  float average = 0;
  for (int i = 0; i < 50; i++) {
    average += ACS.mA_AC();
    delay(1);
  }
  float mA = (abs(average / 50.0) - calibration_offset) * calibration_gain;
  if (mA <= 5) mA = 0;
  return mA;
}

void checkLowBalance() {
  if (systemInitialized && userBalance < 5.0) {
    if (!lowBalanceAlert) {
      lowBalanceAlert = true;
      digitalWrite(SUCCESS_PIN, LOW);
      #define D4_PIN 4
      pinMode(D4_PIN, OUTPUT);
      digitalWrite(D4_PIN, HIGH);
      
      lcd.setCursor(0, 3);
      lcd.print("LOW BALANCE!     ");
      playErrorTone();
    }
  } else if (lowBalanceAlert && userBalance >= 5.0) {
    lowBalanceAlert = false;
    digitalWrite(SUCCESS_PIN, HIGH);
    #define D4_PIN 4
    digitalWrite(D4_PIN, LOW);
    updateBalanceDisplay();
  }
}

void playKeyTone() {
  tone(BUZZER_PIN, 1000, 50);
}

void playSuccessTone() {
  tone(BUZZER_PIN, 1500, 200);
  delay(100);
  tone(BUZZER_PIN, 2000, 300);
}

void playErrorTone() {
  tone(BUZZER_PIN, 300, 500);
}
