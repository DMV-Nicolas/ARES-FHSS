# Trama del enlace (protocolo v2)

Toda trama del enlace aire es un buffer de **27 bytes** (`FRAME_SIZE`, `trx_node.ino`) con una cabecera común de 5 bytes y un payload que depende del tipo. Los dos nodos son simétricos: la misma trama sirve en ambos sentidos.

Implementación: `communication-node/trx_node/trx_node.ino` (`transmit`, `send_sync`, `send_counters`, `send_prbs`), `fec.h` (Hamming + CRC), `prbs.h` (stream PRBS).

## Cabecera común (bytes 0–4)

| Byte | Campo | Valores | Descripción |
|-----:|-------|---------|-------------|
| 0 | `version` | `2` | `PROTOCOL_VERSION`. Si no es `2`, la trama se descarta (una v1 vieja es rechazada). |
| 1 | `seq` | — | Significa otra cosa según el tipo: **'M'** número de secuencia del mensaje; **'S'** índice de salto del emisor; **'P'** índice de bloque PRBS (mod 256); **'C'** sin uso (0). |
| 2 | `sync_id` | `0x42` | `SYNC_ID` compartido entre ambos nodos. Si no coincide, la trama se descarta. |
| 3 | `type` | `'M'` `'S'` `'C'` `'P'` | mensaje / sincronización / eco de contadores / benchmark PRBS. |
| 4 | `len/kind` | 21 · 22 · 4 · 0–3 | **'M'**: largo del bloque FEC (21). **'P'**: largo del payload PRBS (22). **'C'**: largo del contador (4). **'S'**: `kind` de beacon (0–3). |

La verificación de cabecera es solo bytes 0 y 2: una trama que pasa ese filtro cuenta como `sync`; si no, es ruido puro (diferencia entre los contadores `raw` y `sync`).

## Resumen de payloads

| Tipo | Payload (bytes 5–26) | CRC en byte 26 | Enviada por |
|------|----------------------|----------------|-------------|
| `'M'` | 21 bytes: bloque FEC del mensaje | Sí (21 bytes) | `transmit()` al enviar texto |
| `'S'` | 1 byte útil: `kind` en byte 4 | No (0) | `send_sync()` (beacons y anchor) |
| `'C'` | 4 bytes: contador `rx` del par | Sí (4 bytes) | `send_counters()` tras cada `'M'` recibida |
| `'P'` | 22 bytes: bloque PRBS | No (byte 26 es dato) | `send_prbs()` (benchmark BER) |

## `'M'` — mensaje

| Bytes | Campo | Descripción |
|------:|-------|-------------|
| 5–25 | bloque FEC (21 bytes) | 24 codewords Hamming(7,4) × 7 bits = 168 bits. Decodifica a 12 bytes (`FEC_IN_BYTES`): byte 0 = largo del texto (0–11), bytes 1–11 = texto (relleno con 0). |
| 26 | CRC-8 | Sobre bytes 5–25. Poly `0x07`, init `0x00`, sin reflexión (CRC-8/SMBUS). |

Codificación (`fec.h`): cada byte del payload se parte en dos nibbles (alto primero); cada nibble se codifica con Hamming(7,4) y los 24 codewords se empaquetan MSB-first en el bitstream de 21 bytes.

Integridad: Hamming corrige hasta 1 bit por codeword; la corrección solo vale si el bloque decodificado re-codificado produce el mismo CRC. Si no, la trama se descarta (`stat_bad`). Los bits corregidos alimentan `stat_fix`, y los codeword bits de las tramas recuperadas `stat_bits`.

## `'S'` — sincronización

| Bytes | Campo | Descripción |
|------:|-------|-------------|
| 1 | `index` | Índice de salto del emisor dentro de la hop table. |
| 4 | `kind` | `0` beacon de frontera (locked, al inicio de su salto; su llegada marca la frontera); `1` beacon de escaneo (unlocked, mitad del dwell); `2` anchor reply (pasa de unlocked a locked); `3` beacon retry (jittered *después* de la frontera: no alimenta la corrección de drift). |
| 5–26 | — | 0 (padding), sin CRC. |

## `'C'` — eco de contadores

| Bytes | Campo | Descripción |
|------:|-------|-------------|
| 5–8 | `rx` del par | Contador `stat_rx` del receptor, uint32 little-endian (absoluto, desde el arranque). |
| 9–25 | — | 0 (padding). |
| 26 | CRC-8 | Sobre bytes 5–8: un eco corrupto se ignora y no ensancha la ventana de medición de perdidos. |

El emisor computa `lost = sent_since_last_echo − (peer_rx − peer_rx_en_eco_anterior)` (delta-based; wrap y reset del par se tratan en `update_loss_from_echo`).

## `'P'` — benchmark PRBS

| Bytes | Campo | Descripción |
|------:|-------|-------------|
| 1 | `index` | Índice de bloque del stream (mod 256; índice 0 = inicio del stream, auto-localizado). |
| 5–26 | stream PRBS | 22 bytes (176 bits) del LFSR de 16 bits Galois (taps 16,14,13,11, máscara `0xB400`, el mismo generador de la hop table), MSB-first. |

Sin CRC ni FEC a propósito: el receptor compara el bloque contra el stream regenerado y los bits errados son el BER exacto del canal (`stat_pbits`/`stat_perr`); el byte 26 es dato. Si más de la mitad del payload difiere, el byte de índice es el sospechoso y se prueba con los bloques vecinos.

## Sobre el aire

- Payload estático del nRF24: el buffer de 27 bytes viaja dentro del payload de 32 bytes por defecto de la librería RF24; los bytes 27–31 son relleno con 0.
- `Auto-ACK` desactivado y CRC nativo del chip desactivado: la única verificación de integridad es la CRC-8 por software (el BER no queda filtrado por el chip). Ambos extremos con la misma configuración.
- Dirección `"NODO1"`, 250 kbps, PA máx, canal fijo 76 con FHSS apagado; con FHSS encendido, el canal es el de la hop table y toda trama sale al inicio del salto del emisor (su llegada marca esa frontera).
- Con FHSS encendido no se transmite texto unlocked: una `'M'` sin lock no puede ser fijada por el par, así que espera al lock.
