#include <Wire.h>
#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>
#include <WiFiUdp.h>
#include <ArduinoOTA.h>
#include <LittleFS.h>

#include <ESP8266HTTPClient.h>
#include <ESPAsyncWebServer.h>
#include <ESPAsyncTCP.h>

#include <DebugMacros.h>

#include <Adafruit_Sensor.h>

#include <ScriptConfig.h>
#include <WifiConfig.h>
#include <SupabaseConfig.h>

#include <MqttClient.h>
#include <LightArbiter.h>

#include <TempHumiditySensor.h>
#include <MotionSensor.h>
#include <DoorSensor.h>
#include <RoomState.h>
#include <HardwareConfig.h>
#include <ConfigManager.h>
#include <AlertManager.h>
#include <DaylightManager.h>
#include <ConnectivityManager.h>

// Global Hardware/Config Instances
PinMap pins;
ConfigManager config;
bool otaSafeMode = false;

DaylightManager daylightManager(config.settings.latitude,
                                config.settings.longitude,
                                config.settings.timezone);
ConnectivityManager connectivityManager(config.settings.wifiRetryAbort);
 
MqttClient mqttClient;
 
AsyncWebServer server(80);

AsyncEventSource source("/event");

unsigned long lastHeartbeat = 0;
const unsigned long heartbeatInterval = 600000; // 10 minutes

LightArbiter lightArbiter;
TempHumiditySensor tempHumSensor(pins.htPin);
MotionSensor motionSensor(pins.motionPin, pins.ledMotionPin, config.settings.motionDelay);
DoorSensor doorSensor(pins.doorPin,
                      pins.ledDoorPin,
                      config.settings.doorOpenAlertDelay,
                      config.settings.doorOpenDir);

RoomState roomState(&tempHumSensor, &motionSensor, &doorSensor, &lightArbiter);
AlertManager alertManager;

void syncConfig() {
    lightArbiter.setMeasurementDelay(config.settings.lightRead);
    doorSensor.setAlertDelay(config.settings.doorOpenAlertDelay);
    motionSensor.setMotionDelay(config.settings.motionDelay);
}

void pushUpdate() {
    Serial.println("Pushing update to SSE...");
    StaticJsonDocument<256> doc;
    doc["temperature"] = roomState.temperature.getValue();
    doc["humidity"] = roomState.humidity.getValue();
    doc["door_open"] = roomState.doorOpen.getValue();
    doc["motion"] = roomState.motion.getValue();
    doc["light1"] = roomState.lightArbiter->getValue(0);
    doc["light2"] = roomState.lightArbiter->getValue(1);

    String payload;
    serializeJson(doc, payload);
    source.send(payload.c_str(), "update", millis());
}

void UpdateSupabase() {
    Serial.println("DEBUG: UpdateSupabase() called");
    String url = String(supabase_url) + "/rest/v1/" + String(room_name);
    WiFiClientSecure client_secure;
    client_secure.setInsecure();
    HTTPClient http;
    if (http.begin(client_secure, url)) {
        http.setTimeout(1000);
        Serial.println("DEBUG: HTTP begin success");
        http.addHeader("apikey", supabase_anon_key);
        http.addHeader("Authorization", "Bearer " + String(supabase_anon_key));
        http.addHeader("Content-Type", "application/json");
        http.addHeader("Prefer", "return=minimal");
        
        StaticJsonDocument<512> doc;
        doc["Temperature"] = roomState.temperature.getValue();
        doc["Humidity"] = roomState.humidity.getValue();
        doc["Daylight"] = roomState.isDaylight;

        #ifdef USE_DOOR_SENSOR
        doc["Door"] = roomState.doorOpen.getValue();
        doc["DoorAlert"] = alertManager.isDoorAlert();
        #endif

        #ifdef USE_MOTION_SENSOR
        doc["Motion"] = roomState.motion.getValue();
        #endif

        #ifdef USE_LIGHT_SENSORS
        doc["Light1"] = roomState.lightArbiter->getValue(0);
        doc["Light2"] = roomState.lightArbiter->getValue(1);
        doc["LightAlert"] = alertManager.isLightAlert();
        #endif
        
        String payload;
        serializeJson(doc, payload);
        Serial.printf("DEBUG: Posting payload: %s\n", payload.c_str());
        int httpCode = http.POST(payload);
        Serial.printf("DEBUG: HTTP POST response code: %d\n", httpCode);
        if (httpCode > 0) {
            String response = http.getString();
            Serial.printf("DEBUG: Response: %s\n", response.c_str());
        } else {
            Serial.printf("DEBUG: HTTP POST failed, error: %s\n", http.errorToString(httpCode).c_str());
        }
        http.end();
    } else {
        Serial.println("DEBUG: HTTP begin failed");
    }
}

String rootProcessor(const String& var) {
    if (var == "ROOM_NAME") return String(room_name);
    return String();
}

void removeSection(String &html, const String &sectionName) {
    String startTag = "<!-- " + sectionName + "_SECTION -->";
    String endTag = "<!-- END_" + sectionName + "_SECTION -->";
    int startIdx = html.indexOf(startTag);
    int endIdx = html.indexOf(endTag);
    if (startIdx != -1 && endIdx != -1) {
        int endTagPos = html.indexOf("-->", endIdx) + 3;
        html.remove(startIdx, endTagPos - startIdx);
    }
}

void handleRoot(AsyncWebServerRequest *request) {
    Serial.println("DEBUG: Web request received: /root");
    roomState.triggerAll();
    if (!LittleFS.exists("/index.html")) {
        request->send(500, "text/plain", "Index file not found");
        return;
    }
    String html = LittleFS.open("/index.html", "r").readString();
    html.replace("{{ROOM_NAME}}", String(room_name));
    
    #ifndef USE_DOOR_SENSOR
        removeSection(html, "DOOR");
    #endif
    #ifndef USE_MOTION_SENSOR
        removeSection(html, "MOTION");
    #endif
    #ifndef USE_LIGHT_SENSORS
        removeSection(html, "LIGHT");
    #endif
    
    request->send(200, "text/html", html);
}

void handleJSON(AsyncWebServerRequest *request) {
    Serial.printf("DEBUG: Web request received: /json IP: %s\n",
                   request->client()->remoteIP().toString().c_str());
    roomState.triggerAll();
    StaticJsonDocument<256> doc;
    doc["temperature"] = roomState.temperature.getValue();
    doc["humidity"] = roomState.humidity.getValue();
    doc["door_open"] = roomState.doorOpen.getValue();
    doc["motion"] = roomState.motion.getValue();
    doc["light1"] = roomState.lightArbiter->getValue(0);
    doc["light2"] = roomState.lightArbiter->getValue(1);

    String payload;
    serializeJson(doc, payload);
    request->send(200, "application/json", payload);
}

String processor(const String& var) {
    if (var == "ROOM_NAME") return String(room_name);
    if (var == "bBeepEnabled") return config.settings.beepEnabled ? "on" : "off";
    if (var == "bDoorOpenDir") return config.settings.doorOpenDir ? "on" : "off";
    if (var == "CntLightOnThresh") return String(config.settings.lightOnThresh);
    if (var == "CntWifiRetryAbort") return String(config.settings.wifiRetryAbort);
    if (var == "tDoorOpenAlertDelay") return String(config.settings.doorOpenAlertDelay);
    if (var == "tDoorOpenBeepDelay") return String(config.settings.doorOpenBeepDelay);
    if (var == "tLightAlertThresh") return String(config.settings.lightAlertThresh);
    if (var == "tLightRead") return String(config.settings.lightRead);
    if (var == "tMotionDelay") return String(config.settings.motionDelay);
    if (var == "tPost") return String(config.settings.postInterval);
    if (var == "latitude") return String(config.settings.latitude, 4);
    if (var == "longitude") return String(config.settings.longitude, 4);
    if (var == "timezone") return String(config.settings.timezone);
    return String();
}

void handleConfig(AsyncWebServerRequest *request) {
    if (!LittleFS.exists("/config.html")) {
        request->send(500, "text/plain", "Config file not found");
        return;
    }
    String html = LittleFS.open("/config.html", "r").readString();
    
    html.replace("{{ROOM_NAME}}", String(room_name));
    html.replace("{{BEEP_CHECKED}}", config.settings.beepEnabled ? "checked" : "");
    html.replace("{{T_DOOR_ALERT}}", String(config.settings.doorOpenAlertDelay));
    html.replace("{{T_DOOR_BEEP}}", String(config.settings.doorOpenBeepDelay));
    html.replace("{{CNT_LIGHT_ON}}", String(config.settings.lightOnThresh));
    html.replace("{{T_LIGHT_ALERT}}", String(config.settings.lightAlertThresh));
    html.replace("{{T_LIGHT_READ}}", String(config.settings.lightRead));
    html.replace("{{T_MOTION_DELAY}}", String(config.settings.motionDelay));
    html.replace("{{CNT_WIFI_ABORT}}", String(config.settings.wifiRetryAbort));
    html.replace("{{T_POST}}", String(config.settings.postInterval));

    #ifndef USE_DOOR_SENSOR
        int startDoor = html.indexOf("<!-- DOOR_SECTION -->");
        int endDoor = html.indexOf("<!-- END_DOOR_SECTION -->");
        if (startDoor != -1 && endDoor != -1) html.remove(startDoor, endDoor - startDoor + 25);
    #endif
    #ifndef USE_MOTION_SENSOR
        int startMotion = html.indexOf("<!-- MOTION_SECTION -->");
        int endMotion = html.indexOf("<!-- END_MOTION_SECTION -->");
        if (startMotion != -1 && endMotion != -1) html.remove(startMotion, endMotion - startMotion + 27);
    #endif
    #ifndef USE_LIGHT_SENSORS
        int startLight = html.indexOf("<!-- LIGHT_SECTION -->");
        int endLight = html.indexOf("<!-- END_LIGHT_SECTION -->");
        if (startLight != -1 && endLight != -1) html.remove(startLight, endLight - startLight + 25);
    #endif

    request->send(200, "text/html", html);
}

void handleSave(AsyncWebServerRequest *request) {
    int count = 0;
    bool beepEnabledSeen = false;
    bool doorOpenDirSeen = false;

    for (size_t i = 0; i < request->params(); i++) {
        AsyncWebParameter* p = request->getParam(i);
        if (p) {
            Serial.printf("DEBUG: Saving param %s = %s\n", p->name().c_str(), p->value().c_str());
            if (p->name() == "bBeepEnabled") beepEnabledSeen = true;
            if (p->name() == "bDoorOpenDir") doorOpenDirSeen = true;
            config.updateSetting(p->name(), p->value());
            count++;
        }
    }
    
    if (!beepEnabledSeen) {
        Serial.println("DEBUG: bBeepEnabled missing from request, setting to off");
        config.updateSetting("bBeepEnabled", "off");
    }
    if (!doorOpenDirSeen) {
        Serial.println("DEBUG: bDoorOpenDir missing from request, setting to off");
        config.updateSetting("bDoorOpenDir", "off");
    }
    
    Serial.printf("Saved %d settings\n", count);
    syncConfig();
    config.saveToJson();
    mqttClient.publish("beep", config.settings.beepEnabled ? "on" : "off");
    request->redirect("/");
}

void recoverI2CBus() {
    Serial.println("DEBUG: Attempting I2C Bus Recovery...");
    
    pinMode(pins.sclPin, OUTPUT);
    pinMode(pins.sdaPin, INPUT_PULLUP);
    
    for (int i = 0; i < 9; i++) {
        digitalWrite(pins.sclPin, LOW);
        delayMicroseconds(5);
        digitalWrite(pins.sclPin, HIGH);
        delayMicroseconds(5);
    }
    
    Serial.println("DEBUG: I2C Bus Recovery complete.");
}

void setup() {
    Serial.begin(115200);
    delay(500);
    Serial.println("\n--- RoomMonitor Booting ---");

    ArduinoOTA.begin();
    
    #ifdef USE_AHT_SENSOR
    recoverI2CBus();
    Wire.begin(pins.sdaPin, pins.sclPin);
    #endif

    if (!LittleFS.begin()) Serial.println("LittleFS Mount Failed");
    else {
        if (LittleFS.exists("/config.json")) {
            Serial.println("Loading config from LittleFS...");
            File configFile = LittleFS.open("/config.json", "r");
            if (configFile) {
                String json = configFile.readString();
                if (config.loadFromJson(json)) {
                    Serial.println("Config loaded successfully");
                } else {
                    Serial.println("Failed to parse config JSON");
                }
                configFile.close();
            }
        } else {
            Serial.println("No config.json found, using defaults");
        }
    }
    
    Serial.println("Initializing Light Sensors...");
    
    // Sync ConfigManager with ScriptConfig.h defaults on boot
    // Defaults are now handled inside ConfigManager.h
    
    int lightPins[] = {pins.lightD1Pin, pins.lightD2Pin};

    lightArbiter.init(lightPins, pins.analogPin, 2);
    syncConfig();
    
    Serial.println("Initializing Temp/Hum Sensor...");
    tempHumSensor.begin();
    
    Serial.println("Initializing Motion Sensor...");
    motionSensor.begin();
    
    Serial.println("Initializing Door Sensor...");
    doorSensor.begin();
    
    pinMode(pins.beepPin, OUTPUT);
    
    roomState.triggerAll();
    lightArbiter.requestReading();
    Serial.println("Triggering all sensors...");
    roomState.lastPostMillis = 0; // Force immediate cloud push on boot
    
    mqttClient.setup(config);
    
    Serial.println("Connecting to WiFi...");

    connectivityManager.connect(ssid, password, room_name);
    Serial.println("WiFi connect call returned.");

    if (connectivityManager.isConnected()) {
        configTime("EST5EDT,M3.2.0,M11.1.0", "pool.ntp.org", "time.nist.gov");
        // UpdateSupabase removed from here to let loop() handle it after sensors are ready
    }
    
    server.on("/", handleRoot);
    server.on("/json", handleJSON);
    server.on("/config.html", handleConfig);
    server.on("/save", handleSave);
    server.on("/ota-status", HTTP_GET, [](AsyncWebServerRequest *request){
        request->send(200, "text/plain", "Device is responsive");
    });
    server.on("/ota-safe", HTTP_GET, [](AsyncWebServerRequest *request){
        otaSafeMode = true;
        Serial.println("OTA Safe Mode ENABLED: Cloud posts disabled for 5 mins");
        request->send(200, "text/plain", "OTA Safe Mode enabled for five minutes");
    });
    server.on("/debug/daylight", HTTP_GET, [](AsyncWebServerRequest *request){
        StaticJsonDocument<256> doc;
        doc["is_daylight"] = daylightManager.isDaylight();
        doc["lat"] = config.settings.latitude;
        doc["lon"] = config.settings.longitude;
        doc["tz"] = config.settings.timezone;
        
        time_t now = time(nullptr);
        char timeStr[20];
        strftime(timeStr, sizeof(timeStr), "%Y-%m-%d %H:%M:%S", localtime(&now));
        doc["current_time"] = timeStr;

        String payload;
        serializeJson(doc, payload);
        request->send(200, "application/json", payload);
    });
    server.on("/debug/door", HTTP_GET, [](AsyncWebServerRequest *request){
        StaticJsonDocument<512> doc;
        doc["door_open"] = roomState.doorOpen.getValue();
        doc["open_duration_sec"] = doorSensor.getOpenDuration();
        doc["alert_delay"] = config.settings.doorOpenAlertDelay;
        doc["door_alert_active"] = alertManager.isDoorAlert();
        doc["beep_state"] = alertManager.getBeepState();
        doc["beep_enabled"] = config.settings.beepEnabled;
        doc["door_open_dir"] = config.settings.doorOpenDir;
        
        String payload;
        serializeJson(doc, payload);
        request->send(200, "application/json", payload);
    });
    server.on("/debug/mqtt", HTTP_GET, [](AsyncWebServerRequest *request){
        StaticJsonDocument<512> doc;
        doc["connected"] = mqttClient.isConnected();
        doc["broker"] = config.settings.mqtt_broker;
        doc["user"] = config.settings.mqtt_user;
        doc["pass_set"] = config.settings.mqtt_pass.length() > 0;
        doc["room"] = room_name;
        
        String payload;
        serializeJson(doc, payload);
        request->send(200, "application/json", payload);
    });
    server.on("/style.css", [](AsyncWebServerRequest *request){ request->send(LittleFS, "/style.css", "text/css"); });

    server.on("/events", [](AsyncWebServerRequest *request) {
        request->send(new AsyncEventSourceResponse(&source));
    });
    server.begin();
}

void loop() {
    static unsigned long lastUIUpdateMillis = 0;
    static unsigned long safeModeStartTime = 0;
    
    if (otaSafeMode && (millis() - safeModeStartTime > 300000)) {
        otaSafeMode = false;
        Serial.println("OTA Safe Mode disabled");
    }
    if (otaSafeMode && safeModeStartTime == 0) safeModeStartTime = millis();

    if (!connectivityManager.isConnected()) {
        connectivityManager.connect(ssid, password, room_name);
    }
    ArduinoOTA.handle();
    
    mqttClient.loop(config);
    
    if (otaSafeMode) return;

    if (millis() - lastHeartbeat >= heartbeatInterval) {
        lastHeartbeat = millis();
        Serial.println("DEBUG: Performing periodic reconciliation heartbeat...");
        #ifdef USE_MOTION_SENSOR
        mqttClient.publish("motion", roomState.motion.getValue() ? "on" : "off");
        #endif
        #ifdef USE_DOOR_SENSOR
        mqttClient.publish("door", roomState.doorOpen.getValue() ? "on" : "off");
        #endif
    }

    unsigned long loopStart = millis();
    roomState.updateAll();
    lightArbiter.update();
    roomState.isDaylight = daylightManager.isDaylight();

    alertManager.evaluate(roomState, roomState.isDaylight, config.settings.lightOnThresh);
    alertManager.updateBeepState(roomState.doorOpen.getValue(), doorSensor.getOpenDuration(), config.settings.doorOpenBeepDelay);
    alertManager.updateHardware(pins.beepPin);
    
    bool bPushNeeded = (alertManager.hasNewTrigger() || roomState.lastPostMillis == 0 || (millis() - roomState.lastPostMillis >= (unsigned long)config.settings.postInterval * 1000UL));
    
    if (bPushNeeded || alertManager.isLightAlert()) {
        if (roomState.lastTriggerAllMillis == 0 || millis() - roomState.lastTriggerAllMillis > 5000) {
            Serial.printf("DEBUG: Refresh triggered. bPushNeeded: %s, LightAlert: %s\n", 
                          bPushNeeded ? "YES" : "NO", 
                          alertManager.isLightAlert() ? "YES" : "NO");
            roomState.triggerAll();
        }
    }
    
    // 1. Cloud Updates: Only on bPushNeeded (Alerts or 1-hour interval)
    if (bPushNeeded && connectivityManager.isConnected()) {
        bool forcePush = (millis() - roomState.lastTriggerAllMillis >= 10000);
        bool shouldPush = false;

        if (roomState.allReady()) {
            Serial.printf(">>> CLOUD PUSH: All sensors ready. T=%.1f H=%.1f Daylight=%s\n",
                           roomState.temperature.getValue(),
                           roomState.humidity.getValue(),
                           roomState.isDaylight ? "YES" : "NO");
            shouldPush = true;
        } else if (forcePush) {
            Serial.println(">>> CLOUD FORCE PUSH: Timeout waiting for sensors, pushing latest values.");
            shouldPush = true;
        } else {
            Serial.print(">>> CLOUD PENDING: Waiting for sensors. Ready status: ");
            Serial.print(roomState.temperature.isReady() ? "T:" : "T!");
            Serial.print(roomState.humidity.isReady() ? "H:" : "H!");
            Serial.print(roomState.motion.isReady() ? "M:" : "M!");
            Serial.print(roomState.doorOpen.isReady() ? "D:" : "D!");
            Serial.print(roomState.lightArbiter->isReadingReady() ? "L:" : "L!");
            Serial.println();
        }

        if (shouldPush) {
            UpdateSupabase();

            float tempF = (roomState.temperature.getValue() * 9.0 / 5.0) + 32.0;
            mqttClient.publish("temperature", String(tempF, 1).c_str());
            pushUpdate();

            alertManager.updateSyncState();

            roomState.lastPostMillis = millis();
            roomState.clearAllChanges();
        }
    }

    // 2. UI-Only Updates: Push to SSE if sensors have changes.
    if (roomState.anyChanges() && (millis() - lastUIUpdateMillis >= 500)) {
        #ifdef USE_MOTION_SENSOR
        if (roomState.motion.hasChanges()) {
            mqttClient.publish("motion", roomState.motion.getValue() ? "on" : "off");
        }
        #endif
        #ifdef USE_DOOR_SENSOR
        if (roomState.doorOpen.hasChanges()) {
            mqttClient.publish("door", roomState.doorOpen.getValue() ? "on" : "off");
        }
        #endif
 
        Serial.print("UI PUSH TRIGGERED. Dirty: ");

        if (roomState.temperature.hasChanges()) Serial.print("T ");
        if (roomState.humidity.hasChanges()) Serial.print("H ");
        if (roomState.motion.hasChanges()) Serial.print("M ");
        if (roomState.doorOpen.hasChanges()) Serial.print("D ");
        Serial.println();
        
        Serial.printf("Values: T:%.1f H:%.1f M:%d D:%d L1:%d L2:%d\n", 
            roomState.temperature.getValue(), roomState.humidity.getValue(),
            roomState.motion.getValue(), roomState.doorOpen.getValue(),
            roomState.lightArbiter->getValue(0), roomState.lightArbiter->getValue(1));

        pushUpdate();
        roomState.clearAllChanges();
        lastUIUpdateMillis = millis();
    }
    
    if (connectivityManager.shouldRestart()) ESP.restart();
    
    unsigned long loopEnd = millis();
    if (loopEnd - loopStart > 200) {
        Serial.printf("WARNING: Loop blocked for %lu ms\n", loopEnd - loopStart);
    }
}
