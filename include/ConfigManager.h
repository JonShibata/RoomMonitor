#ifndef CONFIG_MANAGER_H
#define CONFIG_MANAGER_H
 
#include <Arduino.h>
#include <ArduinoJson.h>
#include "WifiConfig.h"
 
class ConfigManager {
public:
    struct Settings {
        bool beepEnabled = true;
        bool doorOpenDir = 
        #if defined(basement)
            true;
        #else
            false;
        #endif
        int lightOnThresh = 70;
        int wifiRetryAbort = 10;
        int doorOpenAlertDelay = 300;
        int doorOpenBeepDelay = 20;
        int lightAlertThresh = 600;
        int lightRead = 700;
        int motionDelay = 600;
        int postInterval = 3600; 
        float latitude = 40.7128;
        float longitude = -74.0060;
        int timezone = -5;
        const char* mqtt_broker = "192.168.6.53";
        String mqtt_user = "";
        String mqtt_pass = "";
    } settings;


    bool loadFromJson(String json) {
        StaticJsonDocument<1024> doc;
        DeserializationError error = deserializeJson(doc, json);
        if (error) return false;

        if (doc.containsKey("bBeepEnabled")) settings.beepEnabled = doc["bBeepEnabled"];
        if (doc.containsKey("bDoorOpenDir")) settings.doorOpenDir = doc["bDoorOpenDir"];
        if (doc.containsKey("CntLightOnThresh")) settings.lightOnThresh = doc["CntLightOnThresh"];
        if (doc.containsKey("CntWifiRetryAbort")) settings.wifiRetryAbort = doc["CntWifiRetryAbort"];
        if (doc.containsKey("tDoorOpenAlertDelay")) settings.doorOpenAlertDelay = doc["tDoorOpenAlertDelay"];
        if (doc.containsKey("tDoorOpenBeepDelay")) settings.doorOpenBeepDelay = doc["tDoorOpenBeepDelay"];
        if (doc.containsKey("tLightAlertThresh")) settings.lightAlertThresh = doc["tLightAlertThresh"];
        if (doc.containsKey("tLightRead")) settings.lightRead = doc["tLightRead"];
        if (doc.containsKey("tMotionDelay")) settings.motionDelay = doc["tMotionDelay"];
        if (doc.containsKey("tPost")) settings.postInterval = doc["tPost"];
        if (doc.containsKey("latitude")) settings.latitude = doc["latitude"];
        if (doc.containsKey("longitude")) settings.longitude = doc["longitude"];
        if (doc.containsKey("timezone")) settings.timezone = doc["timezone"];
        if (doc.containsKey("mqtt_user")) settings.mqtt_user = doc["mqtt_user"].as<String>();
        if (doc.containsKey("mqtt_pass")) settings.mqtt_pass = doc["mqtt_pass"].as<String>();
 
        return true;
    }


    void updateSetting(const String& key, const String& value) {
        int rawInt = value.toInt();
        float rawFloat = value.toFloat();
        if (key == "bBeepEnabled") {
            settings.beepEnabled = (value == "on");
            Serial.printf("DEBUG: ConfigManager updated bBeepEnabled to %s\n", settings.beepEnabled ? "true" : "false");
        } else if (key == "bDoorOpenDir") {
            settings.doorOpenDir = (value == "on");
            Serial.printf("DEBUG: ConfigManager updated bDoorOpenDir to %s\n", settings.doorOpenDir ? "true" : "false");
        } else if (key == "CntLightOnThresh") {
            int v = constrain(rawInt, 0, 4095);
            if (v != rawInt) Serial.printf("DEBUG: Clamped CntLightOnThresh %d -> %d\n", rawInt, v);
            settings.lightOnThresh = v;
        } else if (key == "CntWifiRetryAbort") {
            int v = constrain(rawInt, 1, 100);
            if (v != rawInt) Serial.printf("DEBUG: Clamped CntWifiRetryAbort %d -> %d\n", rawInt, v);
            settings.wifiRetryAbort = v;
        } else if (key == "tDoorOpenAlertDelay") {
            int v = constrain(rawInt, 0, 3600);
            if (v != rawInt) Serial.printf("DEBUG: Clamped tDoorOpenAlertDelay %d -> %d\n", rawInt, v);
            settings.doorOpenAlertDelay = v;
        } else if (key == "tDoorOpenBeepDelay") {
            int v = constrain(rawInt, 0, 3600);
            if (v != rawInt) Serial.printf("DEBUG: Clamped tDoorOpenBeepDelay %d -> %d\n", rawInt, v);
            settings.doorOpenBeepDelay = v;
        } else if (key == "tLightAlertThresh") {
            int v = constrain(rawInt, 0, 4095);
            if (v != rawInt) Serial.printf("DEBUG: Clamped tLightAlertThresh %d -> %d\n", rawInt, v);
            settings.lightAlertThresh = v;
        } else if (key == "tLightRead") {
            int v = constrain(rawInt, 100, 10000);
            if (v != rawInt) Serial.printf("DEBUG: Clamped tLightRead %d -> %d\n", rawInt, v);
            settings.lightRead = v;
        } else if (key == "tMotionDelay") {
            int v = constrain(rawInt, 0, 3600);
            if (v != rawInt) Serial.printf("DEBUG: Clamped tMotionDelay %d -> %d\n", rawInt, v);
            settings.motionDelay = v;
        } else if (key == "tPost") {
            int v = constrain(rawInt, 60, 86400);
            if (v != rawInt) Serial.printf("DEBUG: Clamped tPost %d -> %d\n", rawInt, v);
            settings.postInterval = v;
        } else if (key == "latitude") {
            float v = constrain(rawFloat, -90.0f, 90.0f);
            if (v != rawFloat) Serial.printf("DEBUG: Clamped latitude %.4f -> %.4f\n", rawFloat, v);
            settings.latitude = v;
        } else if (key == "longitude") {
            float v = constrain(rawFloat, -180.0f, 180.0f);
            if (v != rawFloat) Serial.printf("DEBUG: Clamped longitude %.4f -> %.4f\n", rawFloat, v);
            settings.longitude = v;
        } else if (key == "timezone") {
            int v = constrain(rawInt, -12, 14);
            if (v != rawInt) Serial.printf("DEBUG: Clamped timezone %d -> %d\n", rawInt, v);
            settings.timezone = v;
        } else if (key == "mqtt_user") {
            settings.mqtt_user = value;
        } else if (key == "mqtt_pass") {
            settings.mqtt_pass = value;
        }
    }
 
    void saveToJson() {
        StaticJsonDocument<1024> doc;
        doc["bBeepEnabled"] = settings.beepEnabled;
        doc["bDoorOpenDir"] = settings.doorOpenDir;
        doc["CntLightOnThresh"] = settings.lightOnThresh;
        doc["CntWifiRetryAbort"] = settings.wifiRetryAbort;
        doc["tDoorOpenAlertDelay"] = settings.doorOpenAlertDelay;
        doc["tDoorOpenBeepDelay"] = settings.doorOpenBeepDelay;
        doc["tLightAlertThresh"] = settings.lightAlertThresh;
        doc["tLightRead"] = settings.lightRead;
        doc["tMotionDelay"] = settings.motionDelay;
        doc["tPost"] = settings.postInterval;
        doc["latitude"] = settings.latitude;
        doc["longitude"] = settings.longitude;
        doc["timezone"] = settings.timezone;
        doc["mqtt_user"] = settings.mqtt_user;
        doc["mqtt_pass"] = settings.mqtt_pass;
 
        File configFile = LittleFS.open("/config.json", "w");
        if (!configFile) {
            Serial.println("Failed to open config file for writing");
            return;
        }
        serializeJson(doc, configFile);
        configFile.close();
        Serial.println("Config saved to LittleFS");
    }
};

#endif
