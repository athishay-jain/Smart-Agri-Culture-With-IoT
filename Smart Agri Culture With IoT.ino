#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <DHT.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// --- Pin Definitions ---
#define SOIL_PIN A0
#define DHTPIN 2       // D4 (GPIO2)
#define DHTTYPE DHT11
#define RELAY_PIN 14   // D5 (GPIO14)
#define GREEN_LED 0    // D3 (GPIO0)
#define RED_LED 13     // D7 (GPIO13)

// --- Object Initializations ---
DHT dht(DHTPIN, DHTTYPE);
LiquidCrystal_I2C lcd(0x27, 16, 2); // Check your LCD address, commonly 0x27 or 0x3F
ESP8266WebServer server(80);

// --- AP Credentials ---
const char* ssid = "SmartFarm";
const char* password = "12345678"; // Must be at least 8 chars

// --- System Variables ---
unsigned long previousMillis = 0;
const long interval = 2000; // Read sensors every 2 seconds

float t = 0.0;
float h = 0.0;
int soilPercent = 0;
int soilThreshold = 10; // Default threshold: 40%
bool autoMode = true;
bool pumpState = false;

// --- HTML/JS/CSS Web Page (Stored in Flash Memory) ---
const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>Smart Agri Dashboard</title>
    <style>
        body { font-family: 'Segoe UI', Tahoma, Geneva, Verdana, sans-serif; background-color: #f4f7f6; color: #333; margin: 0; padding: 20px; }
        .container { max-width: 600px; margin: auto; background: white; padding: 20px; border-radius: 12px; box-shadow: 0 4px 10px rgba(0,0,0,0.1); }
        h2 { text-align: center; color: #2c3e50; }
        .grid { display: grid; grid-template-columns: repeat(auto-fit, minmax(150px, 1fr)); gap: 15px; margin-bottom: 20px; }
        .card { background: #ecf0f1; padding: 15px; border-radius: 8px; text-align: center; }
        .card h3 { margin: 0; font-size: 1.2em; color: #7f8c8d; }
        .card p { margin: 10px 0 0; font-size: 1.5em; font-weight: bold; color: #27ae60; }
        .controls { display: flex; flex-direction: column; gap: 15px; }
        .btn { padding: 10px; border: none; border-radius: 6px; font-size: 1em; cursor: pointer; transition: 0.3s; color: white; }
        .btn-auto { background-color: #3498db; }
        .btn-pump { background-color: #e67e22; }
        .slider-container { background: #ecf0f1; padding: 15px; border-radius: 8px; text-align: center; }
        input[type=range] { width: 100%; }
    </style>
</head>
<body>
    <div class="container">
        <h2>🌱 Smart Agri Dashboard</h2>
        
        <div class="grid">
            <div class="card"><h3>Temperature</h3><p id="temp">-- &deg;C</p></div>
            <div class="card"><h3>Humidity</h3><p id="hum">-- %</p></div>
            <div class="card"><h3>Soil Moisture</h3><p id="soil">-- %</p></div>
            <div class="card"><h3>Pump Status</h3><p id="pump" style="color:#e74c3c;">OFF</p></div>
        </div>

        <div class="controls">
            <button class="btn btn-auto" id="btnMode" onclick="toggleMode()">Mode: AUTO</button>
            <button class="btn btn-pump" id="btnPump" onclick="togglePump()">Manual Pump: ON</button>
            
            <div class="slider-container">
                <label>Auto Trigger Threshold: <span id="threshVal">40</span>%</label>
                <input type="range" id="threshold" min="0" max="100" value="40" onchange="updateThreshold(this.value)">
            </div>
        </div>
    </div>

    <script>
        function updateData() {
            fetch('/data').then(response => response.json()).then(data => {
                document.getElementById('temp').innerHTML = data.temp + ' &deg;C';
                document.getElementById('hum').innerHTML = data.hum + ' %';
                document.getElementById('soil').innerHTML = data.soil + ' %';
                
                let pumpEl = document.getElementById('pump');
                if(data.pump) { pumpEl.innerHTML = 'ON'; pumpEl.style.color = '#27ae60'; } 
                else { pumpEl.innerHTML = 'OFF'; pumpEl.style.color = '#e74c3c'; }
                
                let btnMode = document.getElementById('btnMode');
                if(data.auto) { btnMode.innerHTML = 'Mode: AUTO'; btnMode.style.backgroundColor = '#3498db'; document.getElementById('btnPump').disabled = true;} 
                else { btnMode.innerHTML = 'Mode: MANUAL'; btnMode.style.backgroundColor = '#95a5a6'; document.getElementById('btnPump').disabled = false;}
                
                document.getElementById('threshVal').innerText = data.threshold;
                document.getElementById('threshold').value = data.threshold;
            });
        }

        function toggleMode() { fetch('/toggleMode'); }
        function togglePump() { fetch('/togglePump'); }
        function updateThreshold(val) { fetch('/setThreshold?val=' + val); }

        setInterval(updateData, 1000); // Fetch new data every second
    </script>
</body>
</html>
)rawliteral";

// --- Server Handlers ---
void handleRoot() {
  server.send(200, "text/html", index_html);
}

void handleData() {
  // Construct JSON response
  String json = "{";
  json += "\"temp\":" + String(t) + ",";
  json += "\"hum\":" + String(h) + ",";
  json += "\"soil\":" + String(soilPercent) + ",";
  json += "\"pump\":" + String(pumpState ? "true" : "false") + ",";
  json += "\"auto\":" + String(autoMode ? "true" : "false") + ",";
  json += "\"threshold\":" + String(soilThreshold);
  json += "}";
  server.send(200, "application/json", json);
}

void handleToggleMode() {
  autoMode = !autoMode;
  server.send(200, "text/plain", "OK");
}

void handleTogglePump() {
  if (!autoMode) {
    pumpState = !pumpState;
    updateRelay();
  }
  server.send(200, "text/plain", "OK");
}

void handleSetThreshold() {
  if (server.hasArg("val")) {
    soilThreshold = server.arg("val").toInt();
  }
  server.send(200, "text/plain", "OK");
}

// --- Hardware Control ---
void updateRelay() {
  digitalWrite(RELAY_PIN, pumpState ? HIGH : LOW); // Change to LOW if relay is active-low
  digitalWrite(GREEN_LED, pumpState ? HIGH : LOW); // Green LED mimics pump state
}

void setup() {
  Serial.begin(115200);
  
  pinMode(RELAY_PIN, OUTPUT);
  pinMode(GREEN_LED, OUTPUT);
  pinMode(RED_LED, OUTPUT);
  
  digitalWrite(RELAY_PIN, LOW);
  digitalWrite(GREEN_LED, LOW);
  digitalWrite(RED_LED, LOW);

  // Initialize Sensors & Display
  dht.begin();
  Wire.begin(4, 5); // SDA = D2(4), SCL = D1(5)
  lcd.begin(16,2); // Use lcd.init() if lcd.begin() throws an error based on your library version
  lcd.backlight();
  
  lcd.setCursor(0, 0);
  lcd.print("Smart Agri Node");
  lcd.setCursor(0, 1);
  lcd.print("Starting AP...");

  // Setup WiFi Access Point
  WiFi.softAP(ssid, password);
  IPAddress IP = WiFi.softAPIP();
  Serial.print("AP IP address: ");
  Serial.println(IP);

  // Setup Server Routes
  server.on("/", handleRoot);
  server.on("/data", handleData);
  server.on("/toggleMode", handleToggleMode);
  server.on("/togglePump", handleTogglePump);
  server.on("/setThreshold", handleSetThreshold);
  server.begin();
  
  delay(2000);
  lcd.clear();
}

void loop() {
  server.handleClient(); // Listen for web requests

  unsigned long currentMillis = millis();
  
  // Non-blocking sensor read
  if (currentMillis - previousMillis >= interval) {
    previousMillis = currentMillis;

    // Read DHT
    h = dht.readHumidity();
    t = dht.readTemperature();
    
    // Read Soil Moisture (Analog 0-1024)
    // Map raw value to percentage (adjust 1024 and 300 based on your specific dry/wet sensor readings)
    int rawSoil = analogRead(SOIL_PIN);
    soilPercent = map(rawSoil, 1024, 300, 0, 100);
    soilPercent = constrain(soilPercent, 0, 100);

    // Automation Logic
    if (autoMode) {
      if (soilPercent < soilThreshold) {
        pumpState = true;
      } else if (soilPercent >= (soilThreshold + 10)) { // 10% hysteresis to prevent relay chatter
        pumpState = false;
      }
      updateRelay();
    }

    // Alert Logic (Red LED)
    // Triggers if soil is critically dry (<10%) OR temp is too high (>35C)
    if (soilPercent < 10 || t > 35.0) {
      digitalWrite(RED_LED, HIGH); 
    } else {
      digitalWrite(RED_LED, LOW);
    }

    // Update LCD
    lcd.setCursor(0, 0);
    lcd.print("T:");
    lcd.print((int)t);
    lcd.print("C H:");
    lcd.print((int)h);
    lcd.print("% M:");
    lcd.print(soilPercent);
    lcd.print("%   "); // Padding to clear old chars

    lcd.setCursor(0, 1);
    lcd.print("Pmp:");
    lcd.print(pumpState ? "ON " : "OFF");
    lcd.print(autoMode ? " [AUTO]  " : " [MANUAL]");
  }
}
