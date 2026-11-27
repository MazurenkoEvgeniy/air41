#include <WiFi.h>
#include <WebServer.h>
#include <esp_wifi.h>

const char *ssid = "AIR41-SETUP";
WebServer server(80);
void reportRadio() {
    int8_t power = 0;
    uint8_t channel = 0;
    wifi_second_chan_t secondary;
    esp_wifi_get_max_tx_power(&power);
    esp_wifi_get_channel(&channel, &secondary);
    Serial.printf("AP at %s, BSSID %s, channel %u, max TX %g dBm, clients %u\n",
                  WiFi.softAPIP().toString().c_str(), WiFi.softAPmacAddress().c_str(),
                  channel, power / 4.0, WiFi.softAPgetStationNum());
}
void setup() {
    Serial.begin(115200);
    delay(1800);
    WiFi.persistent(false);
    WiFi.mode(WIFI_AP);
    Serial.printf("softAP start: %d\n", WiFi.softAP(ssid, nullptr, 6));
    Serial.printf("set power: %s\n", esp_err_to_name(esp_wifi_set_max_tx_power(34)));
    server.on("/", [] { server.send(200, "text/plain", "AIR41 Wi-Fi probe"); });
    server.begin();
    reportRadio();
}
void loop() {
    server.handleClient();
    int cmd = Serial.read();
    if (cmd >= '1' && cmd <= '4') {
        constexpr int8_t levels[] = {20, 34, 52, 78};
        Serial.printf("set power: %s\n", esp_err_to_name(esp_wifi_set_max_tx_power(levels[cmd - '1'])));
        reportRadio();
    } else if (cmd == 's') {
        WiFi.mode(WIFI_AP_STA);
        int count = WiFi.scanNetworks(false, false);
        int strongest = -127;
        for (int i = 0; i < count; ++i) if (WiFi.RSSI(i) > strongest) strongest = WiFi.RSSI(i);
        Serial.printf("ESP32 scan: %d networks, strongest %d dBm\n", count, strongest);
        WiFi.scanDelete();
        WiFi.mode(WIFI_AP);
        reportRadio();
    } else if (cmd == 'a') reportRadio();
    delay(5);
}
