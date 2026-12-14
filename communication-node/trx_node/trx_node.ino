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
 *        {"t":"prbs","on":1}                          <- benchmark PRBS on/off
 *        {"t":"stats"}                                <- report link counters
 *        {"t":"reset"}                                <- zero link counters + PRBS sync
 *   Out: {"t":"ok","id":N}  |  {"t":"error","detail":"...","id":N}
 *        (every reply echoes the command's transaction id when present)
 *        {"t":"rx","seq":7,"text":"hola"}   <- unsolicited, on each radio frame
 *        {"t":"stats","tx":12,"rx":10,"lost":2,"raw":4,"sync":4,"fix":0,
 *         "bits":168,"bad":0,"pbits":176,"perr":0,"plost":0,"prbs":0}
 *                                              <- unsolicited, after tx/rx
 *        {"t":"hop","ch":76}                <- unsolicited, on each channel change
 *        {"t":"config","ch":76,"pa":"max","dr":"250k","id":N}  <- current values
 *        {"t":"fhss","seed":1,"m":20,"thop":250,"mode":"off","id":N}
 *        {"t":"stats",...}  <- reply to {"t":"stats"}
 *
 * FHSS (stories #4/#5): both nodes share seed, M and T_hop. A 16-bit
 * Galois LFSR (taps 16,14,13,11, mask 0xB400, period 65535) seeded with
 * "seed" picks M distinct channels out of 0..124; the node advances one
 * table entry every T_hop ms.
 *
 * Rendezvous (no dedicated control channel):
 *   - Unlocked (no contact yet): the node scans the sequence, dwelling
 *     alternately 2*T_hop and 1*T_hop per channel (one rate per full
 *     pass, random start parity), split in 4 sub-slots, and sends an
 *     unsynced 'S' beacon (frame[4]=1, seq = its scan index) in one
 *     RANDOM sub-slot per dwell. The alternating rate makes the index
 *     offset between two unlocked scanners sweep until they cross (a
 *     constant rate would freeze the offset forever, and the table is a
 *     permutation: different index = different channel = never heard);
 *     the random sub-slot decorrelates the beacons once both nodes are
 *     on the same channel.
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
 * PRBS benchmark (story #9): with prbs on, the node transmits 'P'
 * frames carrying 176 bits of the shared 16-bit LFSR stream (seed =
 * the FHSS seed), one block per hop in FHSS or every 10 ms on the
 * fixed channel. Blocks are SELF-LOCATING: the bits of block index i
 * are always stream[i*176..+176), so the receiver regenerates the
 * expected bits from the index alone - a transmitter restart, a late
 * start or a corrupted index only spoil that one block, never the
 * measurement. ANY 'P' received (locked or fixed) is compared bit by
 * bit and feeds the exact BER counters pbits/perr/plost. Index gaps
 * (delta > 1, up to 128) count lost blocks; delta == 0 is the index
 * cycle wrap and delta > 128 is treated as a transmitter restart
 * (neither counts fake losses). Only ONE node should have prbs on:
 * both transmitting collides (half duplex). 'P' frames do not feed the
 * message counters (tx/rx/lost) nor the echo, and the stats line is
 * throttled to one every 500 ms (a stats line per received block at
 * the fixed-channel pace would exceed the serial bandwidth).
 *

 * Radio config is not persisted: on reset the module returns to the
 * setup() values (story #3 out of scope). Both operators must set the
 * same values on their nodes for the link to keep working.
 *
 * Frame 'M' v2 (27 bytes, story #8): version, seq, sync id, type, then
 * the FEC payload: length of the encoded block (21), the Hamming(7,4)
 * encoding of [text length + up to 11 text bytes] (21 bytes), and a
 * CRC-8 over the encoded block. 'S'/'C' keep the raw layout and are
 * zero-padded to the same 27-byte size (single static payload size).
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

const uint8_t FRAME_SIZE = 27;   // 'M' v2 (story #8); 'S'/'C' quedan padded
const uint8_t TEXT_SIZE = 11;    // bytes de texto dentro del payload FEC
const uint8_t PROTOCOL_VERSION = 2;  // v2: FEC+CRC (una v1 vieja es rechazada)
const uint8_t SYNC_ID = 0x42;  // shared id, must match on both nodes

#include "fec.h"  // Hamming(7,4) + CRC-8, testada aparte (tests/test_fec.cpp)
#include "prbs.h"  // stream PRBS del benchmark, testada aparte (tests/test_prbs.cpp)

RF24 radio(PIN_CE, PIN_CSN);
uint8_t sequence_number = 0;

// Transaction id of the command being handled: every reply echoes it so
// the backend can match reply and transaction by id, not by timing.
unsigned int command_id = 0;

// Bench build marker: printed in the banner so the operator can confirm
// which build is flashed on each module (rendezvous debugging).
const char* BUILD_TAG = "r7-scanalt";

// TEMPORARY bench debug (remove after validation): rendezvous events.
void debug_event(const char* event, int index) {
    Serial.print("{\"t\":\"dbg\",\"e\":\"");
    Serial.print(event);
    Serial.print("\",\"i\":");
    Serial.print(index);
    Serial.println("}");
}

// Link counters (story #7), since boot, not persisted. "lost" is the
// delta-accounted sum of sent-but-not-received frames per echo window
// (single-sided resets and peer reboots no longer skew it). Story #8
// adds the BER inputs: "fix" = bits corrected by the FEC, "bits" =
// codeword bits of recovered frames, "bad" = unrecoverable frames.
// With native CRC off, "raw" counts every frame the chip hands up
// (noise included) and "sync" those passing the version/SYNC header:
// raw - sync = pure noise hits, sync - rx = corrupted protocol frames.
uint32_t stat_tx = 0;
uint32_t stat_rx = 0;
uint32_t stat_lost = 0;
uint32_t stat_fix = 0;
uint32_t stat_bits = 0;
uint32_t stat_bad = 0;
uint32_t stat_raw = 0;
uint32_t stat_sync = 0;
uint32_t stat_tx_at_last_echo = 0;
uint32_t peer_rx_at_last_echo = 0;

// PRBS benchmark (story #9). pbits/perr measure the raw channel BER
// (no FEC on 'P' frames); plost counts blocks whose index jumped.
const uint8_t PRBS_PAYLOAD = 22;  // 176 bits per block
const unsigned long PRBS_INTERVAL_MS = 10;  // fixed-channel pace
bool prbs_on = false;
uint16_t prbs_tx_state = 0;  // stream position = prbs_tx_block * 176 bits
uint8_t prbs_tx_block = 0;
bool prbs_rx_synced = false;
uint16_t prbs_rx_state = 0;  // stream position = prbs_rx_block * 176 bits
uint8_t prbs_rx_block = 0;
uint32_t stat_pbits = 0;
uint32_t stat_perr = 0;
uint32_t stat_plost = 0;
unsigned long next_prbs_at = 0;
unsigned long last_prbs_stats_at = 0;
unsigned long last_tx_stats_at = 0;  // post-transmit stats throttle
unsigned long last_rx_stats_at = 0;  // per-delivered-frame stats throttle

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
// Delay from the SENDER's hop boundary to the frame's arrival at the
// peer, measured on the bench: tune_channel plus write setup plus
// airtime (~1.1 ms at 250 kbps) is ~4 ms. The receiver anchors its
// boundary at arrival - TX_LATENCY_MS, so this value must be LARGER
// than the real delay: too small and the receiver tunes after the
// sender's frame is already flying (the phase equilibrium sits exactly
// on the margin and every hop becomes a race, measured as ~35% PDR);
// too large only wastes a few ms of margin.
const unsigned long TX_LATENCY_MS = 6;

bool fhss_on = false;
bool locked = false;
uint8_t hop_table[125];
int hop_count = 0;
int hop_index = 0;
unsigned long next_hop_at = 0;
int scan_subslot = 0;
int scan_slot = 0;
bool scan_pass_slow = true;
unsigned long subslot_end_at = 0;
String pending_text = "";
bool has_pending_text = false;
String outgoing_text = "";
bool has_outgoing_text = false;

// Recovery (review phase 1): a locked node that stops hearing ANY valid
// frame for this long re-scans, because a lost hop index cannot be
// re-adopted (the hop table is a permutation: hearing a frame already
// implies the index matched).
const unsigned long SILENCE_WATCHDOG_MS = 5000;
unsigned long last_rx_at = 0;
bool beacon_retry_pending = false;
unsigned long beacon_retry_at = 0;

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

bool is_prbs_command(const String& line) {
    return line.indexOf("\"t\":\"prbs\"") >= 0;
}

bool is_reset_command(const String& line) {
    return line.indexOf("\"t\":\"reset\"") >= 0;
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
    reply(String(json));
}

void reply(const String& json) {
    // el eco del id solo si el comando lo trajo: por el monitor serial
    // sin id las respuestas quedan como siempre
    if (command_id > 0) {
        String echoed = json;
        echoed.remove(echoed.length() - 1);  // el '}' final
        echoed += ",\"id\":" + String(command_id) + "}";
        Serial.println(echoed);
        return;
    }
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
    int digits = 0;
    while (isDigit(line.charAt(start))) {
        // cap de digitos: un literal enorme haria wrap del int32 y
        // podria pasar la validacion (ej. seed 4294967301 -> 5)
        if (++digits > 9) {
            break;
        }
        value = value * 10 + (line.charAt(start) - '0');
        start++;
    }
    return negative ? -value : value;
}

// Shared by the fixed-channel receive() and the FHSS receive_fhss():
// decodes the 'M' v2 payload (FEC + CRC, story #8) and prints the
// incoming message as a serial line (stories #1/#2 format).
void deliver_message(const uint8_t* frame) {
    if (frame[4] != FEC_OUT_BYTES) {
        stat_bad++;  // largo imposible en el byte fuera del bloque FEC
        return;
    }
    uint8_t decoded[FEC_IN_BYTES];
    uint32_t fixed = 0;
    if (fec_decode(&frame[5], FEC_OUT_BYTES, decoded, &fixed) < 0) {
        stat_bad++;  // inalcanzable con la constante actual, pero barato
        return;
    }

    bool crc_ok = crc8(&frame[5], FEC_OUT_BYTES) == frame[26];
    if (!crc_ok) {
        // the correction must re-encode to a block consistent with the
        // CRC: otherwise the frame is unrecoverable and gets dropped
        uint8_t reencoded[FEC_OUT_BYTES];
        fec_encode(decoded, FEC_IN_BYTES, reencoded);
        if (crc8(reencoded, FEC_OUT_BYTES) != frame[26]) {
            stat_bad++;
            return;
        }
    }

    uint8_t length = decoded[0];
    if (length > TEXT_SIZE) {
        stat_bad++;  // recovered but with an impossible length: garbage
        return;
    }
    // only truly delivered frames feed the BER counters (#10 board)
    stat_fix += fixed;
    stat_bits += (uint32_t)FEC_OUT_BYTES * 8;

    char text[TEXT_SIZE + 1] = {0};
    memcpy(text, &decoded[1], length);

    stat_rx++;
    Serial.print("{\"t\":\"rx\",\"seq\":");
    Serial.print(frame[1]);
    Serial.print(",\"text\":\"");
    Serial.print(text);
    Serial.println("\"}");

    // counter echo with the updated counters (story #7); unlocked there
    // is nobody to answer to
    if (!fhss_on || locked) {
        send_counters();
    }
    // stats for the dashboard, throttled to ~2 Hz: each line is ~180
    // bytes (~15 ms of blocking serial) and printing one per frame
    // starves the radio poll and silently drops RX FIFO frames
    unsigned long now = millis();
    if (now - last_rx_stats_at >= 500) {
        last_rx_stats_at = now;
        print_stats(0);
    }
}

void print_stats(unsigned int id) {
    Serial.print("{\"t\":\"stats\",\"tx\":");
    Serial.print(stat_tx);
    Serial.print(",\"rx\":");
    Serial.print(stat_rx);
    Serial.print(",\"lost\":");
    Serial.print(stat_lost);
    Serial.print(",\"raw\":");
    Serial.print(stat_raw);
    Serial.print(",\"sync\":");
    Serial.print(stat_sync);
    Serial.print(",\"fix\":");
    Serial.print(stat_fix);
    Serial.print(",\"bits\":");
    Serial.print(stat_bits);
    Serial.print(",\"bad\":");
    Serial.print(stat_bad);
    Serial.print(",\"pbits\":");
    Serial.print(stat_pbits);
    Serial.print(",\"perr\":");
    Serial.print(stat_perr);
    Serial.print(",\"plost\":");
    Serial.print(stat_plost);
    // estado real del benchmark PRBS: la UI lo usa para sincronizar el
    // toggle (una recarga de pagina no detiene al modulo)
    Serial.print(",\"prbs\":");
    Serial.print(prbs_on ? 1 : 0);
    if (id > 0) {
        // eco del id en la respuesta al comando {"t":"stats"}
        Serial.print(",\"id\":");
        Serial.print(id);
    }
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
    // CRC del contador: un eco corrupto no debe corromper la medicion
    // de perdidos (la ventana delta del emisor quedaria ancha de mas)
    frame[26] = crc8(&frame[5], 4);
    radio.stopListening();
    radio.write(frame, FRAME_SIZE);
    radio.startListening();
}

// Recibe una trama 'C' del par y acumula los perdidos de la ventana
// delta-based: sent_since_last_echo menos received_since_last_echo.
// Un eco perdido solo ensancha la ventana (peer_rx es absoluto); un
// reinicio del par produce un delta envuelto que el clamp trata como
// cero; y un reset unilateral ya no oculta ni fabrica perdidos.
void update_loss_from_echo(const uint8_t* frame) {
    if (frame[4] != 4 || crc8(&frame[5], 4) != frame[26]) {
        return;  // eco corrupto: se ignora, no ensucia la medicion
    }
    uint32_t peer_rx = (uint32_t)frame[5] | ((uint32_t)frame[6] << 8) |
                       ((uint32_t)frame[7] << 16) | ((uint32_t)frame[8] << 24);
    uint32_t sent_delta = stat_tx - stat_tx_at_last_echo;
    // unsigned wrap on purpose: a peer reboot goes "backwards" and the
    // clamp below reads that window as zero lost
    uint32_t recvd_delta = peer_rx - peer_rx_at_last_echo;
    stat_lost += (sent_delta > recvd_delta) ? (sent_delta - recvd_delta) : 0;
    stat_tx_at_last_echo = stat_tx;
    peer_rx_at_last_echo = peer_rx;
}

void receive() {
    if (!radio.available()) {
        return;
    }

    uint8_t frame[FRAME_SIZE];
    radio.read(frame, FRAME_SIZE);
    stat_raw++;  // CRC nativo apagado: el chip entrega ruido tambien

    // trama invalida (version o SYNC_ID equivocado): no se muestra;
    // aca se distingue el ruido puro (raw) de las tramas del protocolo
    if (frame[0] != PROTOCOL_VERSION || frame[2] != SYNC_ID) {
        return;
    }
    stat_sync++;
    if (frame[3] == 'C') {
        update_loss_from_echo(frame);
        return;
    }
    if (frame[3] == 'P') {
        handle_prbs_frame(frame);  // canal fijo: siempre comparar
        return;
    }
    if (frame[3] != 'M') {
        return;
    }
    deliver_message(frame);
}

// Transmits one 'M' frame v2: the payload (text length + text) is
// Hamming-encoded and CRC-stamped; the caller owns the serial reply.
// Returns what radio.write said (with Auto-ACK off it does not confirm
// delivery). Counters count the attempt either way.
bool transmit(const String& text) {
    uint8_t payload[FEC_IN_BYTES] = {0};
    payload[0] = text.length();
    memcpy(&payload[1], text.c_str(), text.length());

    uint8_t frame[FRAME_SIZE] = {0};
    frame[0] = PROTOCOL_VERSION;
    frame[1] = sequence_number++;
    frame[2] = SYNC_ID;
    frame[3] = 'M';  // message
    frame[4] = FEC_OUT_BYTES;
    fec_encode(payload, FEC_IN_BYTES, &frame[5]);
    frame[26] = crc8(&frame[5], FEC_OUT_BYTES);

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

// ---- PRBS benchmark (story #9) ----

// Stream position of block index i (see prbs.h): seed advanced by
// i*176 bits. The shared implementation lives in prbs.h so the native
// tests can pin the self-locating invariant.
uint16_t prbs_block_state(uint8_t index) {
    return prbs_block_state((uint16_t)fhss_seed, index, PRBS_PAYLOAD * 8);
}uint32_t count_bit_errors(const uint8_t* expected, const uint8_t* received) {
    uint32_t errors = 0;
    for (int i = 0; i < PRBS_PAYLOAD; i++) {
        uint8_t diff = expected[i] ^ received[i];
        while (diff) {
            errors += diff & 1;
            diff >>= 1;
        }
    }
    return errors;
}

void send_prbs() {
    uint8_t frame[FRAME_SIZE] = {0};
    frame[0] = PROTOCOL_VERSION;
    frame[1] = prbs_tx_block;
    frame[2] = SYNC_ID;
    frame[3] = 'P';
    frame[4] = PRBS_PAYLOAD;
    prbs_fill(prbs_tx_state, &frame[5], PRBS_PAYLOAD);
    // avanza al proximo bloque; al envolver el indice, el stream
    // auto-localizado vuelve a la semilla (el bloque 0 siempre es el
    // inicio del stream)
    for (int i = 0; i < PRBS_PAYLOAD * 8; i++) {
        (void)prbs_next_bit(&prbs_tx_state);
    }
    prbs_tx_block++;
    if (prbs_tx_block == 0) {
        prbs_tx_state = (uint16_t)fhss_seed;
    }
    radio.stopListening();
    radio.write(frame, FRAME_SIZE);
    radio.startListening();
}

// Compara un bloque 'P' recibido contra el stream regenerado y alimenta
// el BER exacto del canal (sin FEC: los errores que ve son del aire).
// The position decision lives in prbs.h (prbs_expected_block_state /
// prbs_lost_blocks), covered by the native tests/test_prbs.cpp.
void handle_prbs_frame(const uint8_t* frame) {
    if (frame[4] != PRBS_PAYLOAD) {
        return;
    }
    uint8_t index = frame[1];
    uint16_t block_state = prbs_expected_block_state(
        (uint16_t)fhss_seed, index, PRBS_PAYLOAD * 8, prbs_rx_synced,
        prbs_rx_block, prbs_rx_state);

    uint8_t expected[PRBS_PAYLOAD];
    prbs_fill(block_state, expected, PRBS_PAYLOAD);
    uint32_t errors = count_bit_errors(expected, &frame[5]);
    if (errors * 2 > (uint32_t)PRBS_PAYLOAD * 8) {
        // mas de la mitad del payload errado: el sospechoso es el byte
        // de indice (un bit errado ahi genera ~93 de 176 errores), el
        // bloque real es el vecino
        uint8_t candidates[2] = {(uint8_t)(index + 1), (uint8_t)(index - 1)};
        for (int k = 0; k < 2; k++) {
            uint8_t alt[PRBS_PAYLOAD];
            prbs_fill(prbs_block_state(candidates[k]), alt, PRBS_PAYLOAD);
            uint32_t alt_errors = count_bit_errors(alt, &frame[5]);
            if (alt_errors < errors) {
                index = candidates[k];
                errors = alt_errors;
                memcpy(expected, alt, PRBS_PAYLOAD);
                block_state = (index == 0) ? (uint16_t)fhss_seed
                                           : prbs_block_state(index);
            }
        }
    }

    // TEMPORARY bench debug (prbs mystery): 1 of every 20 compared
    // frames, the received index + errors + first payload bytes
    // (r = received, x = regenerated expectation)
    static uint8_t dbg_skip = 0;
    if (++dbg_skip >= 20) {
        dbg_skip = 0;
        Serial.print("{\"t\":\"dbgp\",\"i\":");
        Serial.print(index);
        Serial.print(",\"e\":");
        Serial.print(errors);
        Serial.print(",\"r\":[");
        Serial.print(frame[5]);
        Serial.print(",");
        Serial.print(frame[6]);
        Serial.print(",");
        Serial.print(frame[7]);
        Serial.print("],\"x\":[");
        Serial.print(expected[0]);
        Serial.print(",");
        Serial.print(expected[1]);
        Serial.print(",");
        Serial.print(expected[2]);
        Serial.println("]}");
    }

    stat_plost += prbs_lost_blocks(prbs_rx_block, index);
    // index == 0: vuelta de ciclo o reinicio del emisor (y una
    // perdida que cae en 0); ninguno cuenta perdidos falsos
    prbs_rx_synced = true;
    prbs_rx_block = index;
    // the incremental state stays at the START of the block just
    // processed: the delta of the next arrival does the stepping
    // (the old extra 176-bit advance here ran the stream one whole
    // block ahead per received block: the PRBS "BER" read ~50%)
    prbs_rx_state = block_state;

    stat_pbits += (uint32_t)PRBS_PAYLOAD * 8;
    stat_perr += errors;
    // stats limitadas: a ritmo de canal fijo llegan ~100 bloques/s y el
    // serial no da el ancho de banda para una linea por bloque
    unsigned long now = millis();
    if (now - last_prbs_stats_at >= 500) {
        print_stats(0);
        last_prbs_stats_at = now;
    }
}

void handle_prbs_command(const String& line) {
    bool has_on = line.indexOf("\"on\":") >= 0;
    if (!has_on) {
        reply("{\"t\":\"error\",\"detail\":\"prbs needs on\"}");
        return;
    }
    int on = extract_int(line, "on");
    prbs_on = on != 0;
    if (prbs_on) {
        // block 0 = first 176 bits from the seed
        prbs_tx_block = 0;
        prbs_tx_state = (uint16_t)fhss_seed;
        next_prbs_at = millis();
    } else {
        // sin benchmark: el receptor arranca de cero en el proximo on
        prbs_rx_synced = false;
        prbs_rx_block = 0;
    }
    reply("{\"t\":\"ok\"}");
    // post-change stats line: the UI syncs the toggle from the "prbs"
    // field, so the last line must always reflect the new state
    print_stats(0);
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

    // apply on the fly: no ESP32 restart, back to listening (criterion #2).
    // With FHSS on, the channel belongs to the hop engine: skipping
    // setChannel keeps the node on its current hop; the new fixed channel
    // takes over when FHSS is turned off
    radio.stopListening();
    if (!fhss_on) {
        radio.setChannel(ch);
    }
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

// Board line (story #10): the current channel of THIS node, emitted on
// every channel change so the web shows the hop live.
void report_hop(uint8_t channel) {
    Serial.print("{\"t\":\"hop\",\"ch\":");
    Serial.print(channel);
    Serial.println("}");
}

// 'S' frame: seq carries the sender's hop index; frame[4] is the kind:
// 0 = boundary beacon (locked, at hop start), 1 = scanner beacon
// (unlocked, mid-dwell), 2 = anchor reply (unlocked -> locked),
// 3 = beacon retry (jittered AFTER the boundary: it must NOT feed the
// peer's drift correction, its arrival does not mark the boundary)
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
    bool was_locked = locked;
    locked = true;
    hop_index = index % hop_count;
    tune_channel(hop_table[hop_index]);
    last_rx_at = millis();
    if (!was_locked) {
        debug_event("locked", hop_index);  // TEMPORARY bench debug
    }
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
    if (labs(error) > (long)fhss_thop_ms) {
        return;  // imposible en regimen: solo el wrap de millis() llega aca
    }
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
    if (now - last_rx_at > SILENCE_WATCHDOG_MS) {
        // sin rastro del par (el indice perdido no se puede re-adoptar):
        // la unica recuperacion honesta es volver a escanear
        fhss_set_mode(true);
        return;
    }
    if (now < next_hop_at) {
        // segundo intento de la baliza, desfasado al azar: dos nodos
        // alineados emiten la baliza en el mismo instante y colisionan
        if (beacon_retry_pending && now >= beacon_retry_at) {
            beacon_retry_pending = false;
            send_sync(hop_index, 3);  // retry: off-boundary on purpose
        }
        return;
    }
    // very late (a long blocking command): the anchor is unreliable, a
    // lost index cannot be re-adopted, so re-scan instead of bouncing
    if (now - next_hop_at > 4UL * fhss_thop_ms) {
        fhss_set_mode(true);
        return;
    }
    beacon_retry_pending = false;
    hop_index = (hop_index + 1) % hop_count;
    tune_channel(hop_table[hop_index]);
    next_hop_at += fhss_thop_ms;
    // transmit BEFORE reporting the hop: report_hop blocks ~2 ms on the
    // serial and the blip must leave as close to the boundary as
    // possible (the receiver's phase is anchored to the arrival)
    if (hop_index % HOP_SYNC_EVERY == 0) {
        send_sync(hop_index, 0);  // boundary beacon
        beacon_retry_pending = true;
        beacon_retry_at = now + 3 + random(6);  // jitter anti-colision
    }
    if (has_outgoing_text) {
        has_outgoing_text = false;
        transmit(outgoing_text);  // tambien al inicio del salto
        // dashboard stats: the sender's PDR feeds from this line ("lost"
        // is recomputed from the peer's echo). Throttled to ~2 Hz: each
        // line is ~180 bytes and the serial cannot carry more
        if (now - last_tx_stats_at >= 500) {
            last_tx_stats_at = now;
            print_stats(0);
        }
    }
    if (prbs_on) {
        send_prbs();  // un bloque por salto (story #9)
    }
    report_hop(hop_table[hop_index]);
}

// Unlocked scan: dwell alternates between 2*T_hop and 1*T_hop per
// channel, one rate per full pass over the table (random start parity).
// Two unlocked scanners moving at the same constant rate would keep a
// FIXED index offset forever (the table is a permutation, so different
// index = different channel = never heard); the alternating rate makes
// that offset sweep until they cross. The unsynced beacon goes out in
// one RANDOM sub-slot of each dwell (decorrelates the beacons once both
// are on the same channel). Text is not sent here: an unlocked 'M'
// cannot be locked onto by the peer, so it waits for the lock.
unsigned long scan_subslot_ms() {
    unsigned long dwell = scan_pass_slow ? 2UL * fhss_thop_ms : fhss_thop_ms;
    return dwell / SCAN_SUBSLOTS;
}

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
        subslot_end_at = now + scan_subslot_ms();
        return;
    }
    scan_subslot = 0;
    scan_slot = random(SCAN_SUBSLOTS);
    hop_index = (hop_index + 1) % hop_count;
    if (hop_index == 0) {
        scan_pass_slow = !scan_pass_slow;  // pasada completa: cambia el ritmo
    }
    tune_channel(hop_table[hop_index]);
    report_hop(hop_table[hop_index]);
    subslot_end_at = now + scan_subslot_ms();
}

// Radio reception in FHSS mode: sync logic for 'S', delivery plus
// drift correction for every valid frame (story #6).
void receive_fhss() {
    if (!radio.available()) {
        return;
    }
    uint8_t frame[FRAME_SIZE];
    radio.read(frame, FRAME_SIZE);
    stat_raw++;  // CRC nativo apagado: el chip entrega ruido tambien
    if (frame[0] != PROTOCOL_VERSION || frame[2] != SYNC_ID) {
        return;
    }
    stat_sync++;
    last_rx_at = millis();  // trama valida: el par esta vivo (watchdog)
    if (frame[3] == 'S') {
        int index = frame[1];
        uint8_t kind = frame[4];
        if (!locked) {
            debug_event("s-heard", index);  // TEMPORARY bench debug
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
        } else if (kind == 3) {
            // beacon retry: arrives off-boundary BY DESIGN (anti-collision
            // jitter), so it only recovers the index. Feeding its arrival
            // to the drift correction kicks the equilibrium back into the
            // timing race that measured ~35% PDR
            hop_index = index % hop_count;
            tune_channel(hop_table[hop_index]);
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
    if (frame[3] == 'P') {
        if (locked) {
            // el bloque sale al inicio del salto: corrige la fase
            correct_drift(millis());
            handle_prbs_frame(frame);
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
        scan_pass_slow = random(2);  // paridad inicial al azar: decorrela
        // a stale retry would fire a spurious off-boundary beacon right
        // after re-locking (the pending flag survives the watchdog path)
        beacon_retry_pending = false;
        tune_channel(hop_table[0]);
        report_hop(hop_table[0]);
        subslot_end_at = millis() + scan_subslot_ms();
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
        report_hop(current_ch);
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
        if (prbs_on) {
            prbs_tx_block = 0;  // el stream nuevo arranca en la semilla
            prbs_tx_state = (uint16_t)fhss_seed;
        }
        prbs_rx_synced = false;  // los bloques viejos ya no valen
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
    Serial.print("build: ");
    Serial.println(BUILD_TAG);
    // en ESP32 random() ya usa el RNG de hardware; esto lo explicita
    randomSeed(esp_random());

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
    // native CRC off on purpose: the SW CRC-8 in fec.h must be the only
    // integrity check, so BER measurements are not filtered by the chip
    // (both modules run this firmware, so both ends match)
    radio.setCRCLength(RF24_CRC_DISABLED);
    radio.openWritingPipe(DIRECCION);
    radio.openReadingPipe(1, DIRECCION);
    radio.startListening();  // simetrico: escucha desde el arranque

    Serial.println("ready: listening, and waiting for {\"t\":\"tx\",\"text\":\"...\"} lines");
}

// Non-blocking serial line assembly: readStringUntil would block the
// loop up to 1 s on a fragmented line (its default timeout equals
// 4*T_hop with the defaults), desyncing the hop clock.
String line_buffer = "";

void poll_serial() {
    while (Serial.available()) {
        char c = (char)Serial.read();
        if (c == '\n') {
            line_buffer.trim();
            if (line_buffer.length() > 0) {
                handle_line(line_buffer);
            }
            line_buffer = "";
            return;  // un comando por iteracion: el loop vuelve a la radio
        }
        if (c != '\r') {
            line_buffer += c;
        }
        if (line_buffer.length() > 200) {
            // desborde sin fin de linea: descartar y seguir escuchando
            line_buffer = "";
            reply("{\"t\":\"error\",\"detail\":\"line too long\"}");
            return;
        }
    }
}

// Espectro (waterfall): barrido secuencial de canales con el detector de
// portadora (RPD). Emite una fila por barrido: cada bit es un canal con
// energia. Es la unica forma de "ver" el salto con un receptor de un canal.
bool spec_on = false;
const uint8_t SPEC_CH0 = 0;
const uint8_t SPEC_CH1 = 99;
const uint16_t SPEC_SETTLE_US = 600;  // asentamiento del RPD al cambiar canal

bool is_spec_command(const String& line) {
    return line.indexOf("\"t\":\"spec\"") >= 0;
}

void spec_sweep() {
    const uint8_t bits = SPEC_CH1 - SPEC_CH0 + 1;
    const uint8_t bytes = (bits + 7) / 8;
    uint8_t row[13] = {0};
    for (uint8_t ch = SPEC_CH0; ch <= SPEC_CH1; ch++) {
        radio.setChannel(ch);
        delayMicroseconds(SPEC_SETTLE_US);
        if (radio.testCarrier()) {
            uint8_t bit = ch - SPEC_CH0;
            row[bit / 8] |= (uint8_t)(0x80 >> (bit % 8));
        }
    }
    Serial.print("{\"t\":\"spec\",\"row\":\"");
    for (uint8_t i = 0; i < bytes; i++) {
        if (row[i] < 16) {
            Serial.print('0');
        }
        Serial.print(row[i], HEX);
    }
    Serial.println("\"}");
}

void handle_spec_command(const String& line) {
    bool on = extract_int(line, "on") != 0;
    spec_on = on;
    if (on) {
        radio.stopListening();
        radio.startListening();  // en RX el RPD mide energia del canal
    } else {
        radio.stopListening();
        radio.setChannel(current_ch);
        radio.setDataRate((rf24_datarate_e)dr_to_rate(current_dr));
        radio.setPALevel((rf24_pa_dbm_e)pa_to_level(current_pa));
        radio.openWritingPipe(DIRECCION);
        radio.openReadingPipe(1, DIRECCION);
        radio.startListening();
    }
    reply("{\"t\":\"ok\"}");
}
void loop() {
    if (spec_on) {           // el espectro toma la radio: ni salto ni tx
        spec_sweep();
        poll_serial();
        return;
    }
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
        if (prbs_on && millis() >= next_prbs_at) {
            send_prbs();          // benchmark en canal fijo (story #9)
            next_prbs_at = millis() + PRBS_INTERVAL_MS;
        }
    }

    poll_serial();
    delay(2);
}

// {"t":"reset"}: zeroes every link/PRBS counter and the PRBS sync state
// so a measurement session starts clean. The PRBS stream is
// self-locating, so re-syncing after the wipe costs nothing (index 0 and
// a fresh regen from the seed both work). Radio config is NOT touched.
void reset_counters() {
    stat_tx = 0;
    stat_rx = 0;
    stat_lost = 0;
    stat_fix = 0;
    stat_bits = 0;
    stat_bad = 0;
    stat_raw = 0;
    stat_sync = 0;
    stat_tx_at_last_echo = 0;
    peer_rx_at_last_echo = 0;
    stat_pbits = 0;
    stat_perr = 0;
    stat_plost = 0;
    prbs_rx_synced = false;
    prbs_rx_block = 0;
    prbs_rx_state = (uint16_t)fhss_seed;
    prbs_tx_block = 0;
    prbs_tx_state = (uint16_t)fhss_seed;
    reply("{\"t\":\"ok\"}");
    print_stats(0);  // after the ok: it must not compete with the reply
}

void handle_line(const String& line) {
    command_id = (unsigned int)max(extract_int(line, "id"), 0);
    if (spec_on && !is_spec_command(line)) {
        reply("{\"t\":\"error\",\"detail\":\"spectrum mode active\"}");
        return;
    }
    if (is_spec_command(line)) {
        handle_spec_command(line);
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
            // par, asi que espera al rendezvous y sale recien alineada;
            // un segundo tx pisaria el primero sin rastro: se rechaza
            if (has_pending_text) {
                reply("{\"t\":\"error\",\"detail\":\"a message is already waiting for the rendezvous\"}");
                return;
            }
            pending_text = text;
            has_pending_text = true;
            reply("{\"t\":\"ok\"}");
            return;
        }
        if (fhss_on) {
            // alineado: sale al inicio del proximo salto (toda trama
            // marca el borde del emisor, story #6); hasta T_hop de demora.
            // Un segundo tx en la misma ventana pisaria al primero: error
            if (has_outgoing_text) {
                reply("{\"t\":\"error\",\"detail\":\"previous send is still waiting for its hop\"}");
                return;
            }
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
        // stats for the dashboard, throttled to ~2 Hz (see the note in
        // deliver_message); after the ok so it cannot eat the reply
        unsigned long now = millis();
        if (now - last_tx_stats_at >= 500) {
            last_tx_stats_at = now;
            print_stats(0);
        }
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
        print_stats(command_id);  // this line IS the command's reply
        return;
    }

    if (is_prbs_command(line)) {
        handle_prbs_command(line);
        return;
    }

    if (is_reset_command(line)) {
        reset_counters();
        return;
    }

    reply("{\"t\":\"error\",\"detail\":\"unknown command\"}");
}
