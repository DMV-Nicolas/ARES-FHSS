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
 *        {"t":"fhss"}                                 <- report current FHSS params
 *        {"t":"fhss","seed":1234,"m":20,"thop":250}   <- apply new values
 *   Out: {"t":"ok"}  |  {"t":"error","detail":"..."}
 *        {"t":"rx","seq":7,"text":"hola"}   <- unsolicited, on each radio frame
 *        {"t":"stats","tx":12,"rx":10,"lost":2}  <- unsolicited, after tx/rx
 *        {"t":"config","ch":76,"pa":"max","dr":"250k"}  <- current values
 *        {"t":"fhss","seed":1,"m":20,"thop":250,"mode":"off"}  <- current FHSS
 *        {"t":"stats","tx":12,"rx":10,"lost":2}  <- reply to {"t":"stats"}
 *
 * FHSS (stories #4/#5): both nodes share seed, M and T_hop. A 16-bit
 * Galois LFSR (taps 16,14,13,11, mask 0xB400, period 65535) seeded with
 * "seed" picks M distinct channels out of 0..124; the node advances one
 * table entry every T_hop ms.
 *
 * Rendezvous (no dedicated control channel):
 *   - Unlocked (no contact yet): the node scans the sequence, dwelling
 *     2*T_hop per channel split in 4 sub-slots, and sends an unsynced
 *     'S' beacon (frame[4]=1, seq = its scan index) in one RANDOM
 *     sub-slot per dwell; randomness decorrelates two nodes that happen
 *     to align, otherwise their beacons would collide forever.
 *   - A node hearing any 'S' while unlocked locks to it: anchor = now,
 *     hop index = frame seq, and answers ONE anchor-reply 'S'
 *     (frame[4]=2) on the same channel. The original beacon sender
 *     hears that reply and locks too; the chain stops because locked
 *     nodes never answer.
 *   - frame[4] marks the 'S' kind: 0 = boundary beacon (locked node,
 *     sent at its hop start, so its arrival marks that boundary),
 *     1 = unsynced scanner beacon (unlocked, mid-dwell; locked nodes
 *     ignore it), 2 = anchor reply (sent mid-dwell; hard re-anchor,
 *     no phase correction).
 *   - Locked nodes also emit one boundary beacon every HOP_SYNC_EVERY
 *     hops, so a fresh scanner can find a running node.
 *   - Text queued while unlocked ("tx" before rendezvous) is sent once,
 *     at the first hop start after locking, so it is not lost on a
 *     channel the peer is not listening to.
 *
 * Clock drift (story #6): every frame is transmitted at the sender's
 * hop start (queued "tx" included, so a send may take up to T_hop),
 * which makes the arrival time of EVERY valid frame a phase reference.
 * On each valid frame received while locked, the receiver measures
 * error = (arrival - TX_LATENCY_MS) - own hop boundary and nudges its
 * next hop time by half the error, clamped to +-T_hop/4. Boundary
 * beacons and messages also let the receiver re-adopt the sender's hop
 * index, so a node that lost its position self-heals.
 *
 * Link stats (story #7): counters since boot, reported over serial as
 * {"t":"stats","tx":..,"rx":..,"lost":..} after each tx/rx and on the
 * {"t":"stats"} command. There is no Auto-ACK, so loss is measured by
 * COUNTER ECHO: after each 'M' received (aligned or fixed channel) the
 * node answers with a 'C' frame carrying its own rx counter (4 bytes
 * LE); the sender recomputes its losses in absolute terms:
 * lost = sent - (peer_rx + offset), where the offset keeps a virtual
 * count across peer reboots. Recomputed whole on every echo, frames in
 * flight reconcile themselves. 'S'/'C' frames are control: they do not
 * count as packets sent or received.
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

// Link counters (story #7), since boot, not persisted. "lost" is what
// counter echoes reported as sent-but-not-received by the peer.
uint32_t stat_tx = 0;
uint32_t stat_rx = 0;
uint32_t stat_lost = 0;
uint32_t peer_rx_at_last_echo = 0;
uint32_t peer_rx_offset = 0;  // conteo virtual acumulado tras reinicios

// Current radio config: what GET config reports. The radio itself is
// reconfigured in place; these are only for the report.
int current_ch = CANAL;
String current_pa = "max";
String current_dr = "250k";

// FHSS params (story #4): stored and reported; the actual hopping is
// story #5. Defaults match the backend's documented ranges.
int fhss_seed = 1;
int fhss_m = 20;
int fhss_thop_ms = 250;

// FHSS runtime (story #5). hop_table holds the M distinct channels of
// the sequence; hop_index advances every T_hop when locked, and doubles
// as the scan index while unlocked.
const uint16_t LFSR_MASK = 0xB400;  // x^16+x^14+x^13+x^11+1, maximal
const uint8_t SCAN_SUBSLOTS = 4;    // 2*T_hop dwell split in sub-slots
const uint8_t HOP_SYNC_EVERY = 8;   // boundary beacon every N hops
// Estimated airtime + turnaround of one 16-byte frame at 250 kbps; the
// drift correction subtracts it from every arrival time (tunable).
const unsigned long TX_LATENCY_MS = 2;

bool fhss_on = false;
bool locked = false;
uint8_t hop_table[125];
int hop_count = 0;
int hop_index = 0;
unsigned long next_hop_at = 0;
int scan_subslot = 0;
int scan_slot = 0;
unsigned long subslot_end_at = 0;
String pending_text = "";
bool has_pending_text = false;
String outgoing_text = "";
bool has_outgoing_text = false;

bool is_tx_command(const String& line) {
    return line.indexOf("\"t\":\"tx\"") >= 0;
}

bool is_config_command(const String& line) {
    return line.indexOf("\"t\":\"config\"") >= 0;
}

bool is_fhss_command(const String& line) {
    return line.indexOf("\"t\":\"fhss\"") >= 0;
}

bool is_stats_command(const String& line) {
    return line.indexOf("\"t\":\"stats\"") >= 0;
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

// Shared by the fixed-channel receive() and the FHSS receive_fhss():
// prints the incoming message as a serial line (stories #1/#2 format).
void deliver_message(const uint8_t* frame) {
    uint8_t length = frame[4];
    if (length > TEXT_SIZE) {
        return;
    }

    char text[TEXT_SIZE + 1] = {0};
    memcpy(text, &frame[5], length);

    stat_rx++;
    Serial.print("{\"t\":\"rx\",\"seq\":");
    Serial.print(frame[1]);
    Serial.print(",\"text\":\"");
    Serial.print(text);
    Serial.println("\"}");

    // eco del receptor con los contadores actualizados (story #7);
    // desalineado no hay a quien responderle
    if (!fhss_on || locked) {
        send_counters();
    }
    print_stats();
}

void print_stats() {
    Serial.print("{\"t\":\"stats\",\"tx\":");
    Serial.print(stat_tx);
    Serial.print(",\"rx\":");
    Serial.print(stat_rx);
    Serial.print(",\"lost\":");
    Serial.print(stat_lost);
    Serial.println("}");
}

// Eco del receptor (story #7): tras cada 'M' recibida el nodo responde
// con sus contadores; el emisor estima perdidos comparando cuantos
// envio desde el eco anterior contra cuantos el par reporta recibir.
void send_counters() {
    uint8_t frame[FRAME_SIZE] = {0};
    frame[0] = PROTOCOL_VERSION;
    frame[2] = SYNC_ID;
    frame[3] = 'C';
    frame[4] = 4;  // rx propio, little endian
    frame[5] = stat_rx & 0xFF;
    frame[6] = (stat_rx >> 8) & 0xFF;
    frame[7] = (stat_rx >> 16) & 0xFF;
    frame[8] = (stat_rx >> 24) & 0xFF;
    radio.stopListening();
    radio.write(frame, FRAME_SIZE);
    radio.startListening();
}

// Recibe una trama 'C' del par y recalcula los perdidos propios por
// conteo absoluto (ver encabezado).
void update_loss_from_echo(const uint8_t* frame) {
    uint32_t peer_rx = (uint32_t)frame[5] | ((uint32_t)frame[6] << 8) |
                       ((uint32_t)frame[7] << 16) | ((uint32_t)frame[8] << 24);
    if (peer_rx < peer_rx_at_last_echo) {
        // el par se reinicio: su conteo arranca de cero, el virtual
        // sigue de donde quedo para no culparnos de lo anterior
        peer_rx_offset += peer_rx_at_last_echo;
    }
    peer_rx_at_last_echo = peer_rx;
    uint32_t peer_rx_effective = peer_rx + peer_rx_offset;
    // entregadas = lo que el par reporta recibir; perdidas = enviadas
    // menos entregadas. Se recalcula entero en cada eco: las tramas en
    // vuelo se reconcilian solas con el proximo eco.
    stat_lost = (peer_rx_effective < stat_tx) ? (stat_tx - peer_rx_effective) : 0;
}

void receive() {
    if (!radio.available()) {
        return;
    }

    uint8_t frame[FRAME_SIZE];
    radio.read(frame, FRAME_SIZE);

    // trama invalida (version o SYNC_ID equivocado): no se muestra;
    // aqui no hay CRC/FEC todavia (backlog #8), solo se descarta
    if (frame[0] != PROTOCOL_VERSION || frame[2] != SYNC_ID) {
        return;
    }
    if (frame[3] == 'C') {
        update_loss_from_echo(frame);
        return;
    }
    if (frame[3] != 'M') {
        return;
    }
    deliver_message(frame);
}

// Transmits one 'M' frame; the caller owns the serial reply. Returns
// what radio.write said (with Auto-ACK off it does not confirm
// delivery). Counters count the attempt either way.
bool transmit(const String& text) {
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

    stat_tx++;
    return sent;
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

// ---- FHSS engine (story #5) ----

// Turns the seed into the hop sequence: advance the 16-bit LFSR and
// collect fhss_m distinct channels out of 0..124 (the LFSR period,
// 65535, is far larger than 125, so the loop always terminates).
void build_hop_table() {
    uint16_t state = (uint16_t)fhss_seed;
    bool seen[125] = {false};
    hop_count = 0;
    while (hop_count < fhss_m) {
        state = (state >> 1) ^ ((state & 1) ? LFSR_MASK : 0);
        uint8_t channel = state % 125;
        if (!seen[channel]) {
            seen[channel] = true;
            hop_table[hop_count++] = channel;
        }
    }
}

void tune_channel(uint8_t channel) {
    radio.stopListening();
    radio.setChannel(channel);
    radio.startListening();
}

// 'S' frame: seq carries the sender's hop index; frame[4] is the kind:
// 0 = boundary beacon (locked, at hop start), 1 = scanner beacon
// (unlocked, mid-dwell), 2 = anchor reply (unlocked -> locked).
void send_sync(int index, uint8_t kind) {
    uint8_t frame[FRAME_SIZE] = {0};
    frame[0] = PROTOCOL_VERSION;
    frame[1] = (uint8_t)index;
    frame[2] = SYNC_ID;
    frame[3] = 'S';
    frame[4] = kind;
    radio.stopListening();
    radio.write(frame, FRAME_SIZE);
    radio.startListening();
}

void flush_pending_text() {
    if (!has_pending_text) {
        return;
    }
    // sale recien en el proximo inicio de salto: toda trama marca el
    // borde del emisor (story #6)
    outgoing_text = pending_text;
    has_outgoing_text = true;
    has_pending_text = false;
}

// Adopt a peer's sequence position: anchor = now, index = its index.
void lock_to(int index) {
    locked = true;
    hop_index = index % hop_count;
    tune_channel(hop_table[hop_index]);
    unsigned long now = millis();
    // la llegada marco el borde del emisor (o su anclaje): el nuestro
    // arranca desde ese instante, compensando la latencia estimada
    next_hop_at = (now > TX_LATENCY_MS)
                      ? now - TX_LATENCY_MS + fhss_thop_ms
                      : now + fhss_thop_ms;
}

// story #6: every frame is sent at the sender's hop start, so its
// arrival marks that boundary. error = sender's boundary minus ours;
// both live inside the same T_hop window, so no wrap is needed.
void correct_drift(unsigned long now) {
    if (now <= TX_LATENCY_MS) {
        return;
    }
    long sender_boundary = (long)(now - TX_LATENCY_MS);
    long our_boundary = (long)(next_hop_at - fhss_thop_ms);
    long error = sender_boundary - our_boundary;
    // correccion proporcional (mitad del error), acotada a +-T_hop/4:
    // sigue la deriva del cristal sin tragarse el jitter de llegada
    long nudge = error / 2;
    long limit = fhss_thop_ms / 4;
    if (nudge > limit) {
        nudge = limit;
    }
    if (nudge < -limit) {
        nudge = -limit;
    }
    next_hop_at += nudge;
}

// Locked schedule: advance one entry every T_hop; at each hop start
// emit the periodic boundary beacon (every HOP_SYNC_EVERY hops) and
// any queued message, so every frame marks the boundary (story #6).
void locked_tick() {
    unsigned long now = millis();
    if (now < next_hop_at) {
        return;
    }
    // very late (a long blocking command): re-anchor instead of bouncing
    if (now - next_hop_at > 4UL * fhss_thop_ms) {
        next_hop_at = now;
    }
    hop_index = (hop_index + 1) % hop_count;
    tune_channel(hop_table[hop_index]);
    next_hop_at += fhss_thop_ms;
    if (hop_index % HOP_SYNC_EVERY == 0) {
        send_sync(hop_index, 0);  // boundary beacon
    }
    if (has_outgoing_text) {
        has_outgoing_text = false;
        transmit(outgoing_text);  // tambien al inicio del salto
        print_stats();
    }
}

// Unlocked scan: dwell 2*T_hop per channel, split in SCAN_SUBSLOTS
// sub-slots of T_hop/2; the unsynced beacon goes out in one RANDOM
// sub-slot (see header comment). Text is not sent here: an unlocked
// 'M' cannot be locked onto by the peer, so it waits for the lock.
void scan_tick() {
    unsigned long now = millis();
    if (now < subslot_end_at) {
        return;
    }
    if (scan_subslot == scan_slot) {
        send_sync(hop_index, 1);  // hop_index is the scan index here
    }
    scan_subslot++;
    if (scan_subslot < SCAN_SUBSLOTS) {
        subslot_end_at = now + fhss_thop_ms / 2;
        return;
    }
    scan_subslot = 0;
    scan_slot = random(SCAN_SUBSLOTS);
    hop_index = (hop_index + 1) % hop_count;
    tune_channel(hop_table[hop_index]);
    subslot_end_at = now + fhss_thop_ms / 2;
}

// Radio reception in FHSS mode: sync logic for 'S', delivery plus
// drift correction for every valid frame (story #6).
void receive_fhss() {
    if (!radio.available()) {
        return;
    }
    uint8_t frame[FRAME_SIZE];
    radio.read(frame, FRAME_SIZE);
    if (frame[0] != PROTOCOL_VERSION || frame[2] != SYNC_ID) {
        return;
    }
    if (frame[3] == 'S') {
        int index = frame[1];
        uint8_t kind = frame[4];
        if (!locked) {
            lock_to(index);
            send_sync(hop_index, 2);  // one anchor reply per contact
            flush_pending_text();
        } else if (kind == 2) {
            lock_to(index);  // la respuesta no marca borde: re-ancla duro
        } else if (kind == 0) {
            // baliza de borde: re-adota el indice y corrige la fase
            hop_index = index % hop_count;
            tune_channel(hop_table[hop_index]);
            correct_drift(millis());
        }
        // kind == 1 (escaneo): indice sin significado, se ignora
        return;
    }
    if (frame[3] == 'C') {
        // eco de contadores del par: solo sirve estando alineado
        if (locked) {
            update_loss_from_echo(frame);
        }
        return;
    }
    if (frame[3] == 'M') {
        if (locked) {
            // 'M' alineado tambien sale al inicio del salto: corrige
            correct_drift(millis());
        }
        deliver_message(frame);
    }
}

void fhss_set_mode(bool on) {
    if (on) {
        build_hop_table();
        fhss_on = true;
        locked = false;
        hop_index = 0;
        scan_subslot = 0;
        scan_slot = random(SCAN_SUBSLOTS);
        tune_channel(hop_table[0]);
        subslot_end_at = millis() + fhss_thop_ms / 2;
    } else {
        fhss_on = false;
        locked = false;
        // back to the fixed channel from the radio config
        radio.stopListening();
        radio.setChannel(current_ch);
        radio.setDataRate((rf24_datarate_e)dr_to_rate(current_dr));
        radio.setPALevel((rf24_pa_dbm_e)pa_to_level(current_pa));
        radio.openWritingPipe(DIRECCION);
        radio.openReadingPipe(1, DIRECCION);
        radio.startListening();
    }
}

void handle_fhss(const String& line) {
    bool has_seed = line.indexOf("\"seed\":") >= 0;
    bool has_m = line.indexOf("\"m\":") >= 0;
    bool has_thop = line.indexOf("\"thop\":") >= 0;
    bool has_mode = line.indexOf("\"mode\":\"") >= 0;

    if (!has_seed && !has_m && !has_thop && !has_mode) {
        // without values: report the current FHSS params
        reply("{\"t\":\"fhss\",\"seed\":" + String(fhss_seed) +
              ",\"m\":" + String(fhss_m) +
              ",\"thop\":" + String(fhss_thop_ms) +
              ",\"mode\":\"" + (fhss_on ? "on" : "off") + "\"}");
        return;
    }
    if ((has_seed || has_m || has_thop) && !(has_seed && has_m && has_thop)) {
        reply("{\"t\":\"error\",\"detail\":\"fhss needs seed, m and thop\"}");
        return;
    }

    int seed = extract_int(line, "seed");
    int m = extract_int(line, "m");
    int thop = extract_int(line, "thop");

    // validate everything BEFORE storing: an out-of-range value must
    // leave the current params untouched (same rule as radio config)
    if (has_seed && (seed < 1 || seed > 65535)) {
        reply("{\"t\":\"error\",\"detail\":\"invalid seed\"}");
        return;
    }
    if (has_seed && (m < 2 || m > 125)) {
        reply("{\"t\":\"error\",\"detail\":\"invalid m\"}");
        return;
    }
    if (has_seed && (thop < 20 || thop > 10000)) {
        reply("{\"t\":\"error\",\"detail\":\"invalid thop\"}");
        return;
    }
    bool mode_on = fhss_on;
    if (has_mode) {
        String mode = extract_value(line, "mode");
        if (mode != "on" && mode != "off") {
            reply("{\"t\":\"error\",\"detail\":\"invalid mode\"}");
            return;
        }
        mode_on = (mode == "on");
    }

    if (has_seed) {
        fhss_seed = seed;
        fhss_m = m;
        fhss_thop_ms = thop;
    }
    if (fhss_on && has_seed) {
        // params changed while hopping: restart the scan with the new table
        fhss_set_mode(true);
    } else if (has_mode && mode_on != fhss_on) {
        fhss_set_mode(mode_on);
    }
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
    // corre cada ~2ms; trafico mas rapido que eso descarta tramas en
    // silencio. Antes de la historia #7 (PDR) conviene IRQ por pin.
    if (fhss_on) {
        if (locked) {
            locked_tick();
        } else {
            scan_tick();
        }
        receive_fhss();
    } else {
        receive();  // sondeo continuo de la radio (canal fijo)
    }

    if (!Serial.available()) {
        delay(2);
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
        if (fhss_on && !locked) {
            // sin contacto todavia: una 'M' suelta no puede enganchar al
            // par, asi que espera al rendezvous y sale recien alineada
            pending_text = text;
            has_pending_text = true;
            reply("{\"t\":\"ok\"}");
            return;
        }
        if (fhss_on) {
            // alineado: sale al inicio del proximo salto (toda trama
            // marca el borde del emisor, story #6); hasta T_hop de demora
            outgoing_text = text;
            has_outgoing_text = true;
            reply("{\"t\":\"ok\"}");
            return;
        }
        if (transmit(text)) {  // canal fijo: inmediato (story #1)
            reply("{\"t\":\"ok\"}");
        } else {
            reply("{\"t\":\"error\",\"detail\":\"radio.write failed\"}");
        }
        print_stats();  // despues del ok: no compite con la respuesta
        return;
    }

    if (is_config_command(line)) {
        handle_config(line);
        return;
    }

    if (is_fhss_command(line)) {
        handle_fhss(line);
        return;
    }

    if (is_stats_command(line)) {
        print_stats();  // esta linea ES la respuesta del comando
        return;
    }

    reply("{\"t\":\"error\",\"detail\":\"unknown command\"}");
}
