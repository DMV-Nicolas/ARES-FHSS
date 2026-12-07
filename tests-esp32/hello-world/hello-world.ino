void setup() {
    Serial.begin(115200);

    delay(1000);

    Serial.println("Hello World!");
}

void loop() {
    Serial.println("ESP32 funcionando!");
}