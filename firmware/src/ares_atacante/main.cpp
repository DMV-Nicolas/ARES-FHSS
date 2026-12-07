// Atacante ARES: dos modos para la demostracion, elegidos por el interruptor
// del GPIO 14. Palanca cerrada = portadora (ruido); abierta = inyeccion.
// Cableado del nRF24: SCK=12 MISO=13 MOSI=21 CSN=40 CE=39, VCC a 3V3 con
// 20 uF + 100 nF junto al modulo. Sin modulo conectado el sketch arranca
// igual y lo avisa por el puerto.

#include <Arduino.h>
#define RF24_SPI_SPEED 1000000   // cables largos: 1 MHz en vez de 10
#include <RF24.h>
#include <SPI.h>

static const uint8_t PIN_CE = 39, PIN_CSN = 40, PIN_MODO = 14;

RF24 radio(PIN_CE, PIN_CSN);
static const byte PIPE[6] = "ARES1";     // direccion acordada (5 bytes + nulo)
static const uint8_t CANALES[8] = {5, 15, 25, 35, 45, 55, 65, 75};

static uint8_t canalActual = 255;

static void portadora() {
  // Barrido por reloj: solo reconfigura al cambiar de canal, para no
  // encadenar startConstCarrier cada 2 ms
  uint8_t canal = CANALES[(millis() / 2) % 8];
  if (canal == canalActual) return;
  canalActual = canal;
  Serial.printf("portadora en canal %u\n", canal);
  radio.startConstCarrier(RF24_PA_MAX, canal);
}

static void inyectar() {
  static unsigned long ultimo = 0;
  if (millis() - ultimo < 20) return;
  ultimo = millis();
  // Canal derivado del reloj, igual que la defensa segun el protocolo
  radio.setChannel(CANALES[(millis() / 20) % 8]);
  const char *falso = "conejo";
  bool ok = radio.write(falso, strlen(falso) + 1);
  Serial.printf("inyecta en canal %u: %s\n", CANALES[(millis() / 20) % 8],
                ok ? "transmitido (sin confirmacion)" : "fallo de TX");
}

void setup() {
  Serial.begin(115200);
  delay(300);
  pinMode(PIN_MODO, INPUT_PULLUP);
  // Con pull-up interna: 1 = MISO libre (flotante), 0 = pegada a GND
  pinMode(13, INPUT_PULLUP);
  delay(2);
  Serial.printf("MISO en reposo: %d (1 = libre, 0 = a GND)\n", digitalRead(13));
  // RGB del devkit (WS2812 en 48 o 38): en bajo se queda apagado
  pinMode(48, OUTPUT); digitalWrite(48, LOW);
  pinMode(38, OUTPUT); digitalWrite(38, LOW);
  SPI.begin(12, 13, 21, 40);             // pines propios: 10 y 11 los usa el display
  delay(100);                           // el modulo necesita asentarse tras encender
  if (!radio.begin()) {
    Serial.println("nRF24 no responde: revisa SPI, CE y CSN");
    // Lectura cruda del registro STATUS: distingue cable de modulo muerto
    SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
    pinMode(PIN_CSN, OUTPUT);
    auto leer = [](uint8_t reg) {          // una transaccion por registro
      digitalWrite(PIN_CSN, LOW);
      SPI.transfer(reg & 0x1F);
      uint8_t v = SPI.transfer(0xFF);
      digitalWrite(PIN_CSN, HIGH);
      return v;
    };
    uint8_t st = leer(0x07), cfg = leer(0x00), rf = leer(0x06);
    SPI.endTransaction();
    Serial.printf("registros: STATUS=0x%02X CONFIG=0x%02X RF=0x%02X\n", st, cfg, rf);
    Serial.println("un nRF sano da STATUS=0x0E CONFIG=0x08 RF=0x0E");
    return;
  }
  radio.setAutoAck(false);
  radio.setDataRate(RF24_2MBPS);
  radio.setPALevel(RF24_PA_MAX);   // el modulo pelado consume poco: 20 uF bastan
  radio.openWritingPipe(PIPE);
  radio.stopListening();
  Serial.println("atacante listo: palanca cerrada = portadora, abierta = inyeccion");
}

void loop() {
  if (digitalRead(PIN_MODO) == LOW) {
    portadora();
  } else {
    if (canalActual != 255) {               // saliendo del ruido
      radio.stopConstCarrier();            // deja la radio apagada y sin CRC
      radio.powerUp();
      radio.setCRCLength(RF24_CRC_16);
      radio.setAutoAck(false);
      radio.setPALevel(RF24_PA_MAX);
      radio.openWritingPipe(PIPE);
      radio.stopListening();
      canalActual = 255;
      Serial.println("modo inyeccion rearmado");
    }
    inyectar();
  }
}
