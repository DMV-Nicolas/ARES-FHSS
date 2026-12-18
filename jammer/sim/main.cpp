// Versión para el simulador: sin WiFi ni HTTPS.
// SW1 en el montaje real es un interruptor permanente; aquí se prueba el pin.

#include <Arduino.h>

const uint8_t PINES[5] = {14, 15, 16, 17, 18};
const char *NOMBRES[5] = {"SW1", "B1", "B2", "B3", "B4"};
bool ultimo[5] = {HIGH, HIGH, HIGH, HIGH, HIGH};

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("Simulacion: 5 entradas en GPIO 14-18");
  for (int i = 0; i < 5; i++) {
    pinMode(PINES[i], INPUT_PULLUP);
  }
}

void loop() {
  for (int i = 0; i < 5; i++) {
    bool ahora = digitalRead(PINES[i]);
    if (ahora != ultimo[i]) {
      ultimo[i] = ahora;
      Serial.printf("%s %s (GPIO%d)\n", NOMBRES[i], ahora == LOW ? "pulsado" : "soltado", PINES[i]);
    }
  }
  delay(20);
}
