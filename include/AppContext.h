#ifndef APP_CONTEXT_H
#define APP_CONTEXT_H

#include <ESP8266WiFi.h>
#include <ESPAsyncWebServer.h>
#include <LittleFS.h>

#include "HardwareConfig.h"
#include "ConfigManager.h"
#include "ConnectivityManager.h"
#include "MqttClient.h"
#include "DaylightManager.h"
#include "TempHumiditySensor.h"
#include "MotionSensor.h"
#include "DoorSensor.h"
#include "LightArbiter.h"
#include "RoomState.h"
#include "AlertManager.h"

// Encapsulates all mutable runtime state (sensors, managers, web server, config)
// so that setup()/loop() are no longer backed by a dozen global variables.
// A single global instance (the composition root) is used by the Arduino
// entry points; everything else lives as members of this class.
class AppContext {
public:
    AppContext();
    ~AppContext();

    void setup();
    void loop();

private:
    PinMap pins;
    ConfigManager config;
    bool otaSafeMode = false;
    unsigned long safeModeStartTime = 0;

    DaylightManager daylightManager{0.0f, 0.0f, 0};
    ConnectivityManager connectivityManager{10};
    MqttClient mqttClient;

    AsyncWebServer server{80};
    AsyncEventSource source{"/event"};

    unsigned long lastHeartbeat = 0;
    static constexpr unsigned long heartbeatInterval = 600000; // 10 minutes

    LightArbiter lightArbiter;
    TempHumiditySensor tempHumSensor{pins.htPin};
    MotionSensor motionSensor{pins.motionPin, pins.ledMotionPin, 0};
    DoorSensor doorSensor{pins.doorPin, pins.ledDoorPin, 0, false};
    RoomState roomState{&tempHumSensor, &motionSensor, &doorSensor, &lightArbiter};
    AlertManager alertManager;

    void syncConfig();
    void pushUpdate();
    void updateSupabase();

    void handleRoot(AsyncWebServerRequest *request);
    void handleJSON(AsyncWebServerRequest *request);
    void handleConfig(AsyncWebServerRequest *request);
    void handleSave(AsyncWebServerRequest *request);
    void recoverI2CBus();
    void registerRoutes();
};

#endif
