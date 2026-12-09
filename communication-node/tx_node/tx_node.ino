/*
 * tx_node - story #1 walking skeleton: transmit a text message on request
 * over a fixed channel. It does NOT listen (that is story #2).
 *
 * Wiring (docs/hardware_y_conexiones.md, same as the test sketch):
 *   nRF24L01+  VCC -> 3V3 (never 5V!)   with 100 uF + 100 nF decoupling
 *   CE  -> GPIO 4      CSN -> GPIO 5
 *   SCK -> GPIO 18     MOSI -> GPIO 23     MISO -> GPIO 19
 *   IRQ -> not connected
 *
 * Radio parameters are identical to tests-esp32/esp32-nRF24L01+ in
 * receiver mode (channel 76, 250 kbps, address "NODO1"), with Auto-ACK
 * disabled: this story only confirms delivery over serial, not by radio.
 *
 * Serial protocol (115200 baud, one JSON line per message, both ways):
 *   In:  {"t":"tx","text":"hola"}
 *   Out: {"t":"ok"}  |  {"t":"error","detail":"..."}
 *
 * Frame (16 bytes): version, sequence number (mod 256), sync id, type,
 * text length, then up to 11 bytes of text zero-padded.
 *
 * Compile:  arduino-cli compile --fqbn esp32:esp32:esp32 communication-node/tx_node
 * Upload:   arduino-cli upload -p /dev/ttyUSB0 --fqbn esp32:esp32:esp32 communication-node/tx_node
 * Monitor:  arduino-cli monitor -p /dev/ttyUSB0 -c baudrate=115200
 */

#include <SPI.h>
#include <RF24.h>

const uint8_t PIN_CE = 4;
const uint8_t PIN_CSN = 5;

const uint8_t DIRECCION[] = "NODO1";
const uint8_t CANAL = 76;

const uint8_t FRAME_SIZE = 16;
const uint8_t TEXT_SIZE = 11;  // 16-byte frame minus 5 header bytes
const uint8_t PROTOCOL_VERSION = 1;
const uint8_t SYNC_ID = 0x42;  // shared id, must match on both nodes

RF24 radio(PIN_CE, PIN_CSN);
uint8_t sequence_number = 0;

bool is_tx_command(const String& line) {
    return line.indexOf("\"t\":\"tx\"") >= 0;
}

// Minimal extraction of the "text":"..." value. The walking skeleton
// does not handle escaped characters (\", \\, \\u...) inside the text.
String extract_text(const String& line) {
    const String KEY = "\"text\":\"";
    int start = line.indexOf(KEY);
    if (start < 0) {
        return "";
    }
    start += KEY.length();
    int end = line.indexOf('"', start);
    if (end < 0) {
        return "";
    }
    return line.substring(start, end);
}

void reply(const char* json) {
    Serial.println(json);
}

void transmit(const String& text) {
    uint8_t frame[FRAME_SIZE] = {0};
    frame[0] = PROTOCOL_VERSION;
    frame[1] = sequence_number++;
    frame[2] = SYNC_ID;
    frame[3] = 'M';  // message
    frame[4] = text.length();
    memcpy(&frame[5], text.c_str(), text.length());

    if (radio.write(frame, FRAME_SIZE)) {
        reply("{\"t\":\"ok\"}");
    } else {
        reply("{\"t\":\"error\",\"detail\":\"radio.write failed\"}");
    }
}

void setup() {
    Serial.begin(115200);
    delay(800);
    Serial.println("\n=== tx_node ===");

    if (!radio.begin() || !radio.isChipConnected()) {
        reply("{\"t\":\"error\",\"detail\":\"nRF24L01+ not connected\"}");
        while (true) {
            delay(1000);
        }
    }

    radio.setChannel(CANAL);
    radio.setDataRate(RF24_250KBPS);
    radio.setPALevel(RF24_PA_MAX);
    radio.setAutoAck(false);
    radio.openWritingPipe(DIRECCION);
    radio.stopListening();  // story #1: transmit only

    Serial.println("ready, waiting for {\"t\":\"tx\",\"text\":\"...\"} lines");
}

void loop() {
    if (!Serial.available()) {
        delay(5);
        return;
    }

    String line = Serial.readStringUntil('\n');
    line.trim();
    if (line.length() == 0) {
        return;
    }

    if (!is_tx_command(line)) {
        reply("{\"t\":\"error\",\"detail\":\"unknown command\"}");
        return;
    }

    String text = extract_text(line);
    if (text.length() == 0) {
        reply("{\"t\":\"error\",\"detail\":\"missing text\"}");
        return;
    }
    if (text.length() > TEXT_SIZE) {
        reply("{\"t\":\"error\",\"detail\":\"text too long\"}");
        return;
    }

    transmit(text);
}
