/*
 * Prueba y diagnóstico del módulo nRF24L01+ conectado a un ESP32 DevKit V1.
 *
 * Cableado esperado (ver docs/hardware_y_conexiones.md):
 *   nRF24L01+  VCC -> 3V3 (¡nunca 5 V!)   con C1 100 µF + C2 100 nF
 *   nRF24L01+  GND -> GND (común con el ESP32, cable corto)
 *   CE  -> GPIO 4      CSN -> GPIO 5
 *   SCK -> GPIO 18     MOSI -> GPIO 23     MISO -> GPIO 19
 *   IRQ -> sin conectar
 *
 * Qué hace:
 *   1. AUTO-TEST que escanea combinaciones: SPI a velocidad normal y baja,
 *      y CE/CSN con y sin intercambiar (el fallo de cableado más común).
 *      Reporta cuál combinación hace vivir el módulo, o falla con causas.
 *   2. Elige rol por teclado al arrancar: 'r' = receptor, 't' = transmisor
 *      (por defecto, transmisor, tras 5 s). Durante la ejecución se puede
 *      cambiar escribiendo 'r' o 't' en el monitor serial.
 *   3. Transmisor: envía un paquete por segundo y cuenta los ACK.
 *   4. Receptor: imprime los paquetes recibidos y su calidad de señal.
 *   Con el mismo sketch en dos placas (una 't' y otra 'r') se valida el
 *   enlace completo por radio.
 *
 * Compilar:  arduino-cli compile --fqbn esp32:esp32:esp32 .
 * Subir:     arduino-cli upload -p /dev/ttyUSB0 --fqbn esp32:esp32:esp32 .
 * Monitor:   arduino-cli monitor -p /dev/ttyUSB0 -c baudrate=115200
 */

#include <SPI.h>
#include <RF24.h>

const uint8_t PIN_CE = 4;
const uint8_t PIN_CSN = 5;
const uint32_t SPI_LENTA = 1000000;  // 1 MHz por si el cableado es largo

const uint8_t DIRECCION[] = "NODO1";
const uint8_t CANAL = 76;

enum Rol { TRANSMISOR, RECEPTOR };
Rol rol = TRANSMISOR;

RF24* radio = nullptr;  // se crea la combinación que funcione en el auto-test

uint32_t contador_paquetes = 0;
uint32_t envios_ok = 0;
uint32_t envios_fallidos = 0;

void imprimirSeparador() {
    Serial.println("------------------------------------------------");
}

// ------------------------- auto-test con diagnóstico -------------------------
// Devuelve un RF24 inicializado, o nullptr si ninguna combinación funciona.
RF24* autoTestModulo() {
    imprimirSeparador();
    Serial.println("AUTO-TEST del nRF24L01+ (cableado esperado: CE=GPIO" +
                   String(PIN_CE) + ", CSN=GPIO" + String(PIN_CSN) + ")");
    imprimirSeparador();

    // (CE, CSN, velocidad SPI, descripción)
    struct Variante {
        uint8_t ce;
        uint8_t csn;
        uint32_t velocidad;
        const char* descripcion;
    };
    const Variante variantes[] = {
        {PIN_CE, PIN_CSN, 0, "CE=4, CSN=5, SPI 10 MHz (cableado esperado)"},
        {PIN_CE, PIN_CSN, SPI_LENTA, "CE=4, CSN=5, SPI 1 MHz (lento)"},
        {PIN_CSN, PIN_CE, 0, "CE=5, CSN=4 (CE/CSN intercambiados)"},
        {PIN_CSN, PIN_CE, SPI_LENTA, "CE=5, CSN=4 intercambiados, SPI 1 MHz"},
    };

    for (const Variante& v : variantes) {
        Serial.print("Probando " + String(v.descripcion) + " ... ");
        Serial.flush();

        RF24* candidato =
            new RF24(v.ce, v.csn, v.velocidad == 0 ? 10000000 : v.velocidad);
        if (candidato->begin() && candidato->isChipConnected()) {
            Serial.println("OK  <-- ESTA combinación funciona");
            return candidato;
        }
        Serial.println("sin respuesta");
        delete candidato;
        delay(100);
    }

    Serial.println();
    Serial.println("NINGUNA combinación responde. Causas más comunes, en orden:");
    Serial.println("  1. VCC del módulo debe medir 3.3 V respecto a GND "
                   "(multímetro, con la placa encendida).");
    Serial.println("  2. ¿Está el ESP32 alimentado por USB y el GND del módulo "
                   "unido al GND del ESP32?");
    Serial.println("  3. ¿Los capacitores C1 (100 µF) y C2 (100 nF) están "
                   "entre VCC y GND del módulo?");
    Serial.println("  4. Orden de pines del módulo: hay clones con el orden "
                   "espejado; si lo conectaste invertido, el módulo pudo "
                   "dañarse (¿se calentó?).");
    Serial.println("  5. Cables Dupont en mal estado: prueba cambiando los "
                   "de SCK/MOSI/MISO.");
    Serial.println("  6. Header del módulo tocando los rieles de la "
                   "protoboard o pines de IRQ en corto.");
    Serial.println("  7. Prueba con otro de los 3 módulos para descartar "
                   "un módulo muerto.");
    return nullptr;
}

// ------------------------------ modos ----------------------------------
void modoTransmisor() {
    radio->stopListening();
    Serial.println("\nMODO TRANSMISOR: enviando un paquete por segundo "
                   "(escribe 'r' para cambiar a receptor)");
}

void modoReceptor() {
    radio->startListening();
    Serial.println("\nMODO RECEPTOR: esperando paquetes "
                   "(escribe 't' para cambiar a transmisor)");
}

void verificarComandosSeriales() {
    if (!Serial.available()) {
        return;
    }
    char c = Serial.read();
    if (c == 'r' && rol != RECEPTOR) {
        rol = RECEPTOR;
        modoReceptor();
    } else if (c == 't' && rol != TRANSMISOR) {
        rol = TRANSMISOR;
        modoTransmisor();
    }
}

void setup() {
    Serial.begin(115200);
    delay(800);

    Serial.println("\n=== Prueba ESP32 + nRF24L01+ ===");

    radio = autoTestModulo();
    if (radio == nullptr) {
        Serial.println("No se puede continuar: el módulo no responde.");
        while (true) {
            delay(1000);
        }
    }

    radio->setChannel(CANAL);
    radio->setDataRate(RF24_250KBPS);
    radio->setPALevel(RF24_PA_MAX);
    radio->openWritingPipe(DIRECCION);
    radio->openReadingPipe(1, DIRECCION);

    Serial.println("Registros del módulo:");
    radio->printDetails();
    imprimirSeparador();

    // Elección de rol por teclado (5 s); por defecto, transmisor
    Serial.println("Elige rol: 't' = transmisor, 'r' = receptor "
                   "(en 5 s arranca el transmisor por defecto)");
    uint32_t inicio = millis();
    while (millis() - inicio < 5000 && rol == TRANSMISOR) {
        if (Serial.available()) {
            char c = Serial.read();
            if (c == 'r' || c == 'R') {
                rol = RECEPTOR;
            }
        }
        delay(10);
    }
    if (rol == RECEPTOR) {
        modoReceptor();
    } else {
        modoTransmisor();
    }
}

void loop() {
    verificarComandosSeriales();

    if (rol == TRANSMISOR) {
        contador_paquetes++;
        char mensaje[32];
        snprintf(mensaje, sizeof(mensaje), "paquete #%lu",
                 (unsigned long)contador_paquetes);

        bool ok = radio->write(mensaje, strlen(mensaje) + 1);
        if (ok) {
            envios_ok++;
            Serial.print("TX " + String(mensaje) + " -> ACK OK  (");
        } else {
            envios_fallidos++;
            Serial.print("TX " + String(mensaje) + " -> sin ACK  (");
        }
        Serial.print("exitosos=" + String(envios_ok));
        Serial.println(", fallidos=" + String(envios_fallidos) + ")");

        delay(1000);
    } else {
        if (radio->available()) {
            char mensaje[32] = {0};
            uint8_t largo = radio->getDynamicPayloadSize();
            radio->read(mensaje, largo);

            contador_paquetes++;
            Serial.print("RX '" + String(mensaje) + "' (paquete #" +
                         String(contador_paquetes) + ")");
            Serial.println(radio->testRPD() ? " [señal fuerte]"
                                           : " [señal débil]");
        }
        delay(10);
    }
}
