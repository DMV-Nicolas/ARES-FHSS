/*
 * trx_node - story #2: symmetric node. It listens continuously and shows
 * incoming radio messages over serial; it also transmits on request
 * (story #1 contract unchanged) and goes back to listening after each
 * own transmission, so it never stays deaf (criterion #2).
 *
 * Wiring (docs/hardware_y_conexiones.md, same as the test sketch):
 *   nRF24L01+  VCC -> 3V3 (never 5V!)   with 100 uF + 100 nF decoupling
 *   CE  -> GPIO 4      CSN -> GPIO 5
 *   SCK -> GPIO 18     MOSI -> GPIO 23     MISO -> GPIO 19
 *   IRQ -> not connected
 *
 * Radio parameters are identical on both nodes (channel 76, 250 kbps,
 * address "NODO1"), with Auto-ACK disabled (repo convention: EN_AA must
 * match on both ends).
 *
 * Serial protocol (115200 baud, one JSON line per message, both ways):
 *   In:  {"t":"tx","text":"hola"}
 *        {"t":"config"}                               <- report current radio config
 *        {"t":"config","ch":90,"pa":"low","dr":"1m"}  <- apply new values
 *   Out: {"t":"ok"}  |  {"t":"error","detail":"..."}
 *        {"t":"rx","seq":7,"text":"hola"}   <- unsolicited, on each radio frame
 *        {"t":"config","ch":76,"pa":"max","dr":"250k"}  <- current values
 *
 * Radio config is not persisted: on reset the module returns to the
 * setup() values (story #3 out of scope). Both operators must set the
 * same values on their nodes for the link to keep working.
 *
 * Frame (16 bytes): version, sequence number (mod 256), sync id, type,
 * text length, then up to 11 bytes of text zero-padded.
 *
 * Compile:  arduino-cli compile --fqbn esp32:esp32:esp32 communication-node/trx_node
 * Upload:   arduino-cli upload -p /dev/ttyUSB0 --fqbn esp32:esp32:esp32 communication-node/trx_node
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

// Current radio config: what GET config reports. The radio itself is
// reconfigured in place; these are only for the report.
int current_ch = CANAL;
String current_pa = "max";
String current_dr = "250k";

bool is_tx_command(const String& line) {
    return line.indexOf("\"t\":\"tx\"") >= 0;
}

bool is_config_command(const String& line) {
    return line.indexOf("\"t\":\"config\"") >= 0;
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

void reply(const String& json) {
    Serial.println(json);
}

// Minimal extraction of a string value for "key":"...". Same naive
// parser as extract_text: no escaped characters.
String extract_value(const String& line, const char* key) {
    const String KEY = String("\"") + key + "\":\"";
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

// Minimal extraction of an integer value for "key":<digits>. Missing
// key yields -1 (never a valid channel, so it doubles as invalid).
int extract_int(const String& line, const char* key) {
    const String KEY = String("\"") + key + "\":";
    int start = line.indexOf(KEY);
    if (start < 0) {
        return -1;
    }
    start += KEY.length();
    bool negative = false;
    if (line.charAt(start) == '-') {
        negative = true;
        start++;
    }
    int value = 0;
    while (isDigit(line.charAt(start))) {
        value = value * 10 + (line.charAt(start) - '0');
        start++;
    }
    return negative ? -value : value;
}

void receive() {
    if (!radio.available()) {
        return;
    }

    uint8_t frame[FRAME_SIZE];
    radio.read(frame, FRAME_SIZE);

    // trama invalida (version o SYNC_ID equivocado): no se muestra;
    // aqui no hay CRC/FEC todavia (backlog #8), solo se descarta
    if (frame[0] != PROTOCOL_VERSION || frame[2] != SYNC_ID || frame[3] != 'M') {
        return;
    }
    uint8_t length = frame[4];
    if (length > TEXT_SIZE) {
        return;
    }

    char text[TEXT_SIZE + 1] = {0};
    memcpy(text, &frame[5], length);

    Serial.print("{\"t\":\"rx\",\"seq\":");
    Serial.print(frame[1]);
    Serial.print(",\"text\":\"");
    Serial.print(text);
    Serial.println("\"}");
}

void transmit(const String& text) {
    uint8_t frame[FRAME_SIZE] = {0};
    frame[0] = PROTOCOL_VERSION;
    frame[1] = sequence_number++;
    frame[2] = SYNC_ID;
    frame[3] = 'M';  // message
    frame[4] = text.length();
    memcpy(&frame[5], text.c_str(), text.length());

    radio.stopListening();   // la radio solo transmite o escucha, no ambas
    bool sent = radio.write(frame, FRAME_SIZE);
    radio.startListening();  // criterio #2: volver a escuchar tras transmitir

    if (sent) {
        reply("{\"t\":\"ok\"}");
    } else {
        reply("{\"t\":\"error\",\"detail\":\"radio.write failed\"}");
    }
}

int pa_to_level(const String& name) {
    if (name == "min") return RF24_PA_MIN;
    if (name == "low") return RF24_PA_LOW;
    if (name == "high") return RF24_PA_HIGH;
    if (name == "max") return RF24_PA_MAX;
    return -1;
}

int dr_to_rate(const String& name) {
    if (name == "250k") return RF24_250KBPS;
    if (name == "1m") return RF24_1MBPS;
    if (name == "2m") return RF24_2MBPS;
    return -1;
}

void handle_config(const String& line) {
    bool has_ch = line.indexOf("\"ch\":") >= 0;
    bool has_pa = line.indexOf("\"pa\":\"") >= 0;
    bool has_dr = line.indexOf("\"dr\":\"") >= 0;

    if (!has_ch && !has_pa && !has_dr) {
        // without values: report the current config
        reply("{\"t\":\"config\",\"ch\":" + String(current_ch) +
              ",\"pa\":\"" + current_pa + "\",\"dr\":\"" + current_dr + "\"}");
        return;
    }
    if (!has_ch || !has_pa || !has_dr) {
        reply("{\"t\":\"error\",\"detail\":\"config needs ch, pa and dr\"}");
        return;
    }

    int ch = extract_int(line, "ch");
    String pa = extract_value(line, "pa");
    String dr = extract_value(line, "dr");

    // validate everything BEFORE touching the radio: an out-of-range
    // value must leave the current config untouched (criterion #4)
    if (ch < 0 || ch > 125) {
        reply("{\"t\":\"error\",\"detail\":\"invalid channel\"}");
        return;
    }
    int pa_level = pa_to_level(pa);
    if (pa_level < 0) {
        reply("{\"t\":\"error\",\"detail\":\"invalid pa level\"}");
        return;
    }
    int dr_rate = dr_to_rate(dr);
    if (dr_rate < 0) {
        reply("{\"t\":\"error\",\"detail\":\"invalid data rate\"}");
        return;
    }

    // apply on the fly: no ESP32 restart, back to listening (criterion #2)
    radio.stopListening();
    radio.setChannel(ch);
    radio.setDataRate((rf24_datarate_e)dr_rate);
    radio.setPALevel((rf24_pa_dbm_e)pa_level);
    radio.openWritingPipe(DIRECCION);
    radio.openReadingPipe(1, DIRECCION);
    radio.startListening();

    current_ch = ch;
    current_pa = pa;
    current_dr = dr;
    reply("{\"t\":\"ok\"}");
}

void setup() {
    Serial.begin(115200);
    delay(800);
    Serial.println("\n=== trx_node ===");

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
    radio.openReadingPipe(1, DIRECCION);
    radio.startListening();  // simetrico: escucha desde el arranque

    Serial.println("ready: listening, and waiting for {\"t\":\"tx\",\"text\":\"...\"} lines");
}

void loop() {
    // Ojo: la RX FIFO del nRF24L01+ guarda solo 3 tramas y este sondeo
    // corre cada ~5ms; trafico mas rapido que eso descarta tramas en
    // silencio. Antes de la historia #7 (PDR) conviene IRQ por pin.
    receive();  // sondeo continuo de la radio

    if (!Serial.available()) {
        delay(5);
        return;
    }

    String line = Serial.readStringUntil('\n');
    line.trim();
    if (line.length() == 0) {
        return;
    }

    if (is_tx_command(line)) {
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
        return;
    }

    if (is_config_command(line)) {
        handle_config(line);
        return;
    }

    reply("{\"t\":\"error\",\"detail\":\"unknown command\"}");
}
