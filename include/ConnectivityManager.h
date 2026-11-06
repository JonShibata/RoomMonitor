#ifndef CONNECTIVITY_MANAGER_H
#define CONNECTIVITY_MANAGER_H

#include <Arduino.h>
#include <ESP8266WiFi.h>
#include "WifiConfig.h"

class ConnectivityManager {
private:
    int wifiFailCount = 0;
    int retryLimit;
    bool connecting = false;
    unsigned long connectStartTime = 0;
    // Max time (ms) to wait for a single connection attempt before treating it as failed.
    // We never block loop() waiting for WiFi; the ESP8266 connects in the background.
    static const unsigned long CONNECT_TIMEOUT_MS = 15000;

public:
    ConnectivityManager(int limit) : retryLimit(limit) {}

    void connect(const char* ssid, const char* password, const char* hostname) {
        if (WiFi.status() == WL_CONNECTED) {
            wifiFailCount = 0;
            connecting = false;
            return;
        }

        unsigned long now = millis();

        if (!connecting) {
            // Start a fresh, non-blocking connection attempt
            WiFi.mode(WIFI_STA);
            WiFi.hostname(hostname);
            WiFi.begin(ssid, password);
            connecting = true;
            connectStartTime = now;
            Serial.println("WiFi connection attempt started.");
            return;
        }

        // An attempt is already in flight
        if (WiFi.status() == WL_CONNECTED) {
            wifiFailCount = 0;
            connecting = false;
            Serial.println("WiFi connected.");
            return;
        }

        // Attempt timed out without blocking loop() — count it and let the next call retry
        if (now - connectStartTime >= CONNECT_TIMEOUT_MS) {
            wifiFailCount++;
            connecting = false;
            Serial.printf("WiFi attempt timed out (fail #%d)\n", wifiFailCount);
        }
    }

    bool isConnected() const {
        return WiFi.status() == WL_CONNECTED;
    }

    int getFailCount() const {
        return wifiFailCount;
    }

    void incrementFail() {
        wifiFailCount++;
    }

    bool shouldRestart() const {
        return wifiFailCount > retryLimit;
    }
};

#endif
