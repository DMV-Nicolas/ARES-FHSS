# Métricas del tablero — Proyecto FHSS

Qué dice cada métrica del dashboard web (`communication-node/backend/web/index.html`), de dónde sale el número y cómo se calcula. Los contadores viven en el firmware (`trx_node.ino`), se reportan por serial como `{"t":"stats",...}` y el backend los reenvía por WebSocket y en `/api/stats`.

## Vista general: dos direcciones de enlace

El módulo es transceptor, así que la página mezcla números de **dos direcciones** en grupos separados:

| Grupo | Mide | Métricas |
| --- | --- | --- |
| **Transmitido** | Lo que *este nodo* envió al par | PDR, Enviados, No entregados |
| **Recibido** | Lo que le llegó *desde el par* | Recibidos, Leídos (RF), Irrecuperables |
| **Calidad** | Ruido del canal observado en recepción | BER (FEC), BER (PRBS) |
| **Canal** | Estado actual del salto de frecuencia | Throughput, Canal |

## Transmitido

### PDR

*Packet Delivery Ratio*: del total de tramas que transmitiste, qué fracción llegó al destino.

```
PDR = (Enviados − No entregados) / Enviados × 100
```

Si aún no se envió nada, muestra `—`. Es la métrica destacada del tablero: responde "¿mi mensaje llegó?". No hay Auto-ACK, así que la confirmación es indirecta: el par devuelve periódicamente una trama 'C' (eco de contadores) con su contador de recibidos, y con eso se reconstruye cuántas tramas propias cayeron en el camino.

### Enviados (`tx`)

Intentos de transmisión de este nodo desde el boot (tramas 'M' de mensajes y del benchmark de mensajes). Se cuenta el intento exista o no confirmación: con Auto-ACK apagado, nadie confirma nada al momento del envío.

### No entregados (`lost`)

Tramas propias que **el par reporta no haber recibido**. Se recalcula entero en cada eco de contadores:

```
No entregados = max(0, mis_enviados − (recibidos_del_par + offset))
```

El *offset virtual* cubre reinicios del par (su contador arranca en 0 y el virtual sigue de donde quedó, para no culparte de tramas anteriores al reinicio). Las tramas en vuelo se reconcilian solas con el próximo eco.

## Recibido

El embudo de recepción, en orden de filtrado:

```
Leídos (RF) ≥ (Header OK, no mostrado) ≥ Recibidos + Irrecuperables
```

### Leídos (RF) (`raw`)

Todo lo que el chip nRF24L01+ le entregó al ESP32, **sin filtrar**. El CRC nativo del chip está apagado, así que entrega también ruido puro (portadoras falsas, interferencia de la banda ISM). Es la medición cruda del medio físico, antes de cualquier interpretación del protocolo.

### Recibidos (`rx`)

Tramas que sobrevivieron todo el pipeline (header → FEC → CRC → validación de largo) y se entregaron como mensaje. Con header válido pero sin recuperación, una trama cuenta en Irrecuperables y **no** en Recibidos.

### Irrecuperables (`bad`)

Tramas con header de protocolo válido que **ni la FEC ni el CRC pudieron rescatar**. Se incrementa en cuatro casos:

1. Largo imposible en el header (≠ tamaño del bloque FEC).
2. Falla del decoder Hamming (el bloque no mapea a ningún codeword válido).
3. La corrección no cierra contra el CRC: si el CRC-8 del bloque recibido no da, se re-codifica lo decodificado y se exige que el CRC vuelva a coincidir; si no, la corrección "arregló" hacia un valor equivocado (típico con ≥ 2 bits errados en el mismo nibble).
4. Largo imposible post-decodificación (el byte de largo del texto excede el máximo de la trama).

> Nota: existió un contador intermedio `sync` (Header OK): tramas con `PROTOCOL_VERSION` y `SYNC_ID` correctos, es decir, tramas de protocolo reconocidas antes de intentar decodificarlas. Hoy no se muestra en la web.

## Calidad

### BER (FEC) (`fix / bits`)

Estimado del BER crudo a partir de lo que la corrección absorbió:

```
BER (FEC) ≈ fix / bits    (en notación exponencial, ej: 1.19e-2)
```

- **`fix`**: bits que Hamming(7,4) corrigió. Cada nibble viaja como codeword de 7 bits; el decoder calcula el síndrome y, si es ≠ 0, invierte el bit errado y suma 1.
- **`bits`**: bits totales de bloques FEC entregados sanos (21 bytes × 8 = 168 por trama).

Solo cuentan tramas *entregadas*: es un estimado condicionado al éxito que no ve las tramas perdidas en el aire ni los errores múltiples por nibble. Para eso está el BER (PRBS).

### BER (PRBS) (`perr / pbits`)

Medición **exacta** del canal durante el benchmark (tramas 'P' a ritmo fijo, canal fijo, un solo nodo transmitiendo por half-duplex). PRBS = *Pseudo-Random Binary Sequence*: patrón generado por LFSR que parece aleatorio pero es reproducible con la semilla compartida.

- Los bloques son **auto-ubicables**: llevan su índice y sus bits derivan del índice + semilla, así el receptor regenera el patrón esperado aunque no llegue nada.
- **`pbits`**: bits del patrón recibidos. **`perr`**: bits distintos al esperado. **`plost`**: bloques cuyo índice saltó (perdidos en el aire).

Es el instrumento de banco: cada bit errado se cuenta individualmente, sin depender de que la trama sobreviva a la FEC.

## Canal

### Throughput

Bytes reales de mensajes recibidos en la última ventana de 1 segundo (se miden en UTF-8 con `TextEncoder`, no con `.length` de JS, que cuenta unidades UTF-16).

### Canal

Canal actual del salto de frecuencia (0–125), difundido en vivo por el WebSocket (`{"t":"hop"}`). En modo canal fijo muestra el canal configurado; en modo saltando, el canal del hop vigente.
