#ifndef MQTT_CLIENT_H
#define MQTT_CLIENT_H
 
#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#include "ConfigManager.h"

extern const char* room_name;
 
class MqttClient {
private:
    WiFiClient espClient;
    PubSubClient client;
    String room;
    unsigned long lastReconnectAttempt = 0;
    // Minimum time (ms) between MQTT reconnect attempts. We never block loop()
    // waiting for the broker; retry on a fixed interval instead.
    static const unsigned long RECONNECT_INTERVAL_MS = 5000;

public:
    MqttClient() : client(espClient), room(room_name) {}
 
    void setup(ConfigManager& configMgr) {
        client.setServer(configMgr.settings.mqtt_broker, 1883);
        client.setCallback([this, &configMgr](char* topic, byte* payload, unsigned int length) {
            String topicStr = String((char*)topic);
            String message = "";
            for (int i = 0; i < length; i++) message += (char)payload[i];
            
            if (topicStr == room + "/beep") {
                bool enabled = (message == "on" || message == "1" || message == "true");
                configMgr.settings.beepEnabled = enabled;
                configMgr.saveToJson();
                Serial.printf("MQTT: Beep enabled set to %s\n", enabled ? "ON" : "OFF");
            }
        });
    }
 
    void loop(ConfigManager& configMgr) {
        if (!client.connected()) {
            reconnect(configMgr);
        }
        client.loop();
    }

    void reconnect(ConfigManager& configMgr) {
        if (WiFi.status() != WL_CONNECTED) return;

        unsigned long now = millis();
        if (now - lastReconnectAttempt < RECONNECT_INTERVAL_MS) {
            return; // not yet time to retry; keep loop() unblocked
        }
        lastReconnectAttempt = now;

        Serial.print("Attempting MQTT connection...");
        if (client.connect(room.c_str(), configMgr.settings.mqtt_user.c_str(), configMgr.settings.mqtt_pass.c_str())) {
            Serial.println("connected");
            // Resubscribe to topics after connection
            client.subscribe((room + "/beep").c_str());
        } else {
            Serial.print("failed, rc=");
            Serial.print(client.state());
            Serial.println(" will retry in 5 seconds");
        }
    }
 
    bool isConnected() {
        return client.connected();
    }
 
    void publish(const String& sensor, const char* value) {
        if (!client.connected()) return;
        
        String topic = room + "/" + sensor;
        if (client.publish(topic.c_str(), value)) {
            Serial.printf("MQTT Published: %s -> %s\n", topic.c_str(), value);
        } else {
            Serial.printf("MQTT Publish failed: %s\n", topic.c_str());
        }
    }
};
 
#endif

