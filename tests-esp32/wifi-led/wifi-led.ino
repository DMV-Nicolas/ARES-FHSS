#include <WiFi.h>
#include <WebServer.h>

const char* ssid = "";
const char* password = "";

const int ledPin = 2;

WebServer server(80);

void handleRoot() {
    String html = R"(
        <html>
        <body>
            <h1>ESP32 LED Controller</h1>
            <a href="/on"><button>Encender LED</button></a>
            <a href="/off"><button>Apagar LED</button></a>
        </body>
        </html>
    )";

    server.send(200, "text/html", html);
}

void setup() {
    Serial.begin(115200);

    pinMode(ledPin, OUTPUT);

    WiFi.begin(ssid, password);

    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.println("Connecting...");
    }

    Serial.println(WiFi.localIP());

    server.on("/", handleRoot);

    server.on("/on", []() {
        digitalWrite(ledPin, HIGH);
        server.sendHeader("Location", "/");
        server.send(303);
    });

    server.on("/off", []() {
        digitalWrite(ledPin, LOW);
        server.sendHeader("Location", "/");
        server.send(303);
    });

    server.begin();
}

void loop() {
    server.handleClient();
}