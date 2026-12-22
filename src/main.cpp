#include <Arduino.h>
#include <atomic>
#include <soc/gpio_struct.h>
#include <WiFi.h>
#include <WebServer.h>
#include <NetworkClientSecure.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <esp_timer.h>
#include "roots.h"
#include "controls.h"
#include "display.h"
#include "ui.h"

namespace {
Display lcd;
Preferences prefs;
WebServer setupServer(80);
View view;
Snapshot data;
QueueHandle_t incoming;
std::atomic<ui::Link> connectionState{ui::Link::Joining};
int64_t receivedAt = 0;
String key;
bool configuring = false;
uint32_t setupStarted = 0;
constexpr const char* endpoint = "https://micleit.me/v1/tembed-usage";

void showSetup(const char* password) {
    lcd.rect(0,0,320,170,ui::bg);
    if (key.length() != 64) {
        ui::center(lcd,160,29,"Pair this viewer",ui::accent[0],fonts::heading);
        ui::center(lcd,160,76,"Run Install.command on your Mac",ui::ink,fonts::body);
        ui::center(lcd,160,106,"Keep USB connected",ui::muted,fonts::body);
    } else {
        ui::center(lcd,160,9,"Wi-Fi setup",ui::accent[0],fonts::heading);
        ui::center(lcd,160,44,"Join T-Embed Setup",ui::ink,fonts::label);
        String pass = String("Password  ") + password;
        ui::center(lcd,160,68,pass.c_str(),ui::ink,fonts::body);
        ui::center(lcd,160,101,"Open http://192.168.4.1",ui::accent[1],fonts::label);
        ui::center(lcd,160,142,"2.4 GHz only    /    Press dial to exit",ui::muted);
    }
    lcd.present();
    lcd.setBacklight(Display::Backlight::Full);
}

void beginSetup() {
    configuring = true;
    char password[14] = {};
    if (key.length() == 64) {
        snprintf(password,sizeof(password),"%08lx%04lx", (unsigned long)esp_random(),
                 (unsigned long)(esp_random() & 65535));
        WiFi.mode(WIFI_AP);
        WiFi.softAP("T-Embed Setup",password,1,0,1);
        setupServer.on("/", HTTP_GET, [] {
            setupServer.send(200,"text/html", R"HTML(<!doctype html>
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>T-Embed Wi-Fi</title><style>body{background:#091017;color:#effaff;font:17px system-ui;max-width:24em;margin:10vh auto;padding:1em}h1{color:#54ebc2}input,button{width:100%;padding:.8em;border:0;border-radius:8px;box-sizing:border-box;font:inherit;margin:.45em 0 1em}button{background:#54ebc2}</style>
<h1>T-Embed Wi-Fi</h1><p>Use a 2.4 GHz network or phone hotspot.</p>
<form method="post" action="/save"><label>Network name<input required name="ssid" maxlength="32" autocapitalize="none" spellcheck="false"></label>
<label>Password<input type="password" name="pass" maxlength="63"></label><button>Save and connect</button></form>)HTML");
        });
        setupServer.on("/save", HTTP_POST, [] {
            String ssid = setupServer.arg("ssid"), pass = setupServer.arg("pass");
            if (!ssid.length() || ssid.length()>32 || pass.length()>63 || (pass.length() && pass.length()<8)) {
                setupServer.send(400,"text/plain","Check the network name and password, then go back.");
                return;
            }
            prefs.putString("ssid",ssid);
            prefs.putString("pass",pass);
            setupServer.send(200,"text/plain","Saved. Reconnecting now. Hold the side button for 3 seconds to change Wi-Fi.");
            delay(500);
            ESP.restart();
        });
        setupServer.begin();
    }
    setupStarted = millis();
    showSetup(password);
}

// USB provisions only the read-only viewer key. Never echo it or return stored secrets.
void pairOverUsb() {
    static char line[80];
    static size_t pos = 0;
    while (Serial.available()) {
        int ch = Serial.read();
        if (ch == '\r') continue;
        if (ch != '\n') {
            if (pos < sizeof(line)-1) line[pos++] = ch;
            continue;
        }
        line[pos] = 0;
        if (!strcmp(line,"VIEWER?")) Serial.println("TEMBED-USAGE/1");
        if (pos == 68 && !strncmp(line,"KEY ",4) && strspn(line+4,"0123456789abcdef") == 64) {
            if (prefs.putString("key",line+4) && prefs.getString("key") == line+4) {
                Serial.println("PAIRED");
                delay(600);
                ESP.restart();
            }
        }
        pos = 0;
    }
}

ui::Link fetch() {
    NetworkClientSecure client;
    client.setCACert(roots);
    client.setHandshakeTimeout(12);
    HTTPClient http;
    http.setConnectTimeout(8000);
    http.setTimeout(8000);
    http.setReuse(false);
    if (!http.begin(client,endpoint)) return ui::Link::Error;
    http.addHeader("X-Viewer-Version", "2");
    http.addHeader("Authorization", "Bearer " + key);
    int code = http.GET();
    auto state = (code == 401 || code == 403) ? ui::Link::Denied : ui::Link::Error;
    if (code == 200 && http.getSize() <= 1024) {
        String line = http.getString();
        line.trim();
        Snapshot result;
        if (line.length() < 1024 && Reader{line.begin()}.parse(result)) {
            xQueueOverwrite(incoming, &result);
            state = ui::Link::Live;
        }
    }
    http.end();
    return state;
}

void worker(void*) {
    configTime(0, 0, "time.cloudflare.com", "pool.ntp.org", "time.google.com");
    uint32_t retry = millis();
    bool connected = false;
    for (;;) {
        if (!WiFi.isConnected()) {
            connected = false;
            if (millis()-retry > 15000) {
                connectionState = ui::Link::Offline;
                WiFi.reconnect();
                retry = millis();
            }
        } else if (time(nullptr) < 1700000000) {
            connectionState = ui::Link::Clock;
        } else if (!connected || millis()-retry >= 30000) {
            if (!connected) connectionState = ui::Link::Loading;
            connected = true;
            connectionState = fetch();
            retry = millis();
        }
        delay(500);
    }
}
} // namespace

void setup() {
    Serial.begin(115200);
    pinMode(4, INPUT_PULLUP);
    pinMode(5, INPUT_PULLUP);
    dialPosition = dialPins();
    attachInterrupt(4, readDial, CHANGE);
    attachInterrupt(5, readDial, CHANGE);
    pinMode(0, INPUT_PULLUP);
    pinMode(6, INPUT_PULLUP);
    lcd.begin();
    prefs.begin("quota",false);
    key = prefs.getString("key","");
    WiFi.persistent(false);
    bool changeNetwork = prefs.getBool("setup",false);
    if (changeNetwork) prefs.remove("setup");
    String ssid = prefs.getString("ssid","");
    if (key.length()!=64 || !ssid.length() || changeNetwork) {
        beginSetup();
        return;
    }
    incoming = xQueueCreate(1,sizeof(Snapshot));
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(ssid.c_str(),prefs.getString("pass","").c_str());
    if (!incoming || xTaskCreate(worker,"quota",14336,nullptr,1,nullptr) != pdPASS) {
        delay(1000);
        ESP.restart();
    }
}

void loop() {
    pairOverUsb();
    bool click = selectButton.pressed(), side = backButton.pressed();
    if (configuring) {
        if (key.length() == 64) {
            setupServer.handleClient();
            if (click || millis()-setupStarted > 300000) ESP.restart();
        }
        delay(2);
        return;
    }
    static uint32_t pressedAt = 0, lastDraw = 0, activeAt = 0;
    static ui::Link previous = ui::Link::Error;
    static bool first = true;
    if (side) pressedAt = millis();
    if (backButton.stable && millis()-pressedAt >= 3000) {
        prefs.putBool("setup",true);
        ESP.restart();
    }
    int steps = dialSteps.exchange(0);
    if (steps || side || click) activeAt = millis();
    bool fresh = xQueueReceive(incoming,&data,0) == pdTRUE;
    if (fresh) receivedAt = esp_timer_get_time();
    view.input(data, steps, click, side);
    auto state = connectionState.load();
    if (first || steps || side || click || fresh || previous != state || millis()-lastDraw >= 5000) {
        int64_t now = data.now + (esp_timer_get_time() - receivedAt)/1000000;
        ui::render(lcd,data,view,now,state);
        lcd.present();
        first = false;
        lastDraw = millis();
        previous = state;
    }
    lcd.setBacklight(millis()-activeAt > 300000 ? Display::Backlight::Dim : Display::Backlight::Full);
    delay(3);
}
