// Display 5161BS en Wokwi: el part wokwi-7segment con common "anode"
// se comporta igual que el BS, asi que el segmento se enciende en LOW.
// COM a 3V3, segmentos en GPIO 4-11 (en la simulacion sin resistencias).

const int A = 4, B = 5, C = 6, D = 7, E = 8, F = 9, G = 10, DP = 11;
const int SEGMENTOS[8] = {A, B, C, D, E, F, G, DP};

// Bit 1 = segmento encendido, en orden a b c d e f g dp
const uint8_t DIGITOS[10] = {
  0b11111100, 0b01100000, 0b11011010, 0b11110010, 0b01100110,
  0b10110110, 0b10111110, 0b11100000, 0b11111110, 0b11110110,
};

void mostrar(int n) {
  uint8_t bits = DIGITOS[n];
  for (int i = 0; i < 8; i++) {
    bool encendido = (bits >> (7 - i)) & 1;
    digitalWrite(SEGMENTOS[i], encendido ? LOW : HIGH);   // anodo comun
  }
}

void setup() {
  Serial.begin(115200);
  for (int i = 0; i < 8; i++) pinMode(SEGMENTOS[i], OUTPUT);
}

void loop() {
  for (int n = 0; n < 10; n++) {
    mostrar(n);
    Serial.println(n);
    delay(1000);
  }
}
