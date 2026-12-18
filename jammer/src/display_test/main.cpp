// Prueba de un display 5161AS (catodo comun) en el ESP32-S3.
// Cuenta 0-9 cada segundo. Cableado: a=4 b=5 c=6 d=7 e=8 f=9 g=10 dp=11,
// cada segmento con su resistencia de 220 ohmios, y COM a GND.

#include <Arduino.h>

#ifdef ANODO_COMUN
#define ANODO_COMUN_OFF HIGH          // 5161BS: apagado = nivel alto
#else
#define ANODO_COMUN_OFF LOW           // 5161AS: apagado = nivel bajo
#endif

static const uint8_t A = 4, B = 5, C = 6, D = 7, E = 8, F = 9, G = 10, DP = 11;
static const uint8_t SEGMENTOS[8] = {A, B, C, D, E, F, G, DP};

// Bit 1 = segmento encendido, en orden a b c d e f g dp (catodo comun)
static const uint8_t DIGITOS[10] = {
    0b11111100,  // 0
    0b01100000,  // 1
    0b11011010,  // 2
    0b11110010,  // 3
    0b01100110,  // 4
    0b10110110,  // 5
    0b10111110,  // 6
    0b11100000,  // 7
    0b11111110,  // 8
    0b11110110,  // 9
};

void mostrar(uint8_t n) {
  uint8_t bits = DIGITOS[n];
  for (uint8_t i = 0; i < 8; i++) {
    uint8_t encendido = (bits >> (7 - i)) & 1;
#ifdef ANODO_COMUN
    digitalWrite(SEGMENTOS[i], encendido ? LOW : HIGH);   // 5161BS
#else
    digitalWrite(SEGMENTOS[i], encendido);                // 5161AS
#endif
  }
}

// El RGB del devkit es un WS2812 en GPIO48 (v1.0) o GPIO38 (v1.1): con la
// linea en bajo no recibe datos y se queda apagado en vez de titilar por ruido.
static void apagar_led_rgb() {
  pinMode(48, OUTPUT);
  digitalWrite(48, LOW);
  pinMode(38, OUTPUT);
  digitalWrite(38, LOW);
}

void setup() {
  apagar_led_rgb();
  for (uint8_t pin : SEGMENTOS) pinMode(pin, OUTPUT);
#ifdef MODO_APAGADO
  for (uint8_t pin : SEGMENTOS) digitalWrite(pin, ANODO_COMUN_OFF);
#endif
  Serial.begin(115200);
}

#ifdef MODO_APAGADO
void loop() { delay(1000); }   // display apagado: los pines quedan fijos
#elif defined MODO_SEGMENTOS
// Enciende un segmento cada vez para comprobar el cableado uno a uno
static const char *NOMBRES = "abcdefg.";
void loop() {
  for (uint8_t i = 0; i < 8; i++) {
    Serial.printf("segmento %c\n", NOMBRES[i]);
#ifdef ANODO_COMUN
    digitalWrite(SEGMENTOS[i], LOW);
#else
    digitalWrite(SEGMENTOS[i], HIGH);
#endif
    delay(800);
#ifdef ANODO_COMUN
    digitalWrite(SEGMENTOS[i], HIGH);
#else
    digitalWrite(SEGMENTOS[i], LOW);
#endif
    delay(400);
  }
}
#else
void loop() {
  for (uint8_t n = 0; n < 10; n++) {
    mostrar(n);
    delay(1000);
  }
}
#endif
