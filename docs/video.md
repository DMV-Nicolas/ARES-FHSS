# Guion del video — Ares FHSS (60 segundos)

Guion completo, escena por escena. Formato: qué se ve ( imagen ), qué se dice (voz en off) y texto en pantalla si aplica. Los tiempos son acumulados.

Nota general: grabar cada escena por separado y armar en el editor. Los dashboards se graban con captura de pantalla (split: emisor izquierda, receptor derecha); los módulos, con celular en tripod.

---

## Escena 1 · El problema (0:00 – 0:08)

**Imagen:** el diagrama del sistema (el mismo del poster, `assets/diagrama_sistema.svg`) sobre fondo oscuro, con el jammer resaltado en rojo. Opcional: 1 segundo de estática/ruido visual para el golpe inicial.

**Texto en pantalla:**

> Canal fijo + jammer = enlace muerto

**Voz en off (≈ 20 palabras):**

> "Un enlace de radio con frecuencia fija no sobrevive a un jammer: basta concentrar potencia sobre la portadora para tumbarlo por completo."

**Notas de producción:** no mostrar hardware ni dashboards todavía. El jammer resaltado en rojo anticipa el actor de la escena 4.

---

## Escena 2 · El sistema (0:08 – 0:20)

**Imagen:** plano único de los 3 módulos sobre la mesa: dos transceptores idénticos (ESP32 + nRF24L01+, protoboard con regulador) y el jammer del compañero. La cámara muestra los 3 desde arriba, brevemente cada uno o los tres juntos.

**Texto en pantalla (etiquetas que aparecen sobre cada módulo al nombrarlo):**

> TX ⇄ RX — transceptores FHSS
> Jammer — nodo atacante

**Voz en off (≈ 35 palabras):**

> "Nuestro sistema ARES FHSS: consiste de tres nodos ESP32 con nRF24L01+ en la banda ISM de 2.4 gigahercios. Los dos transceptores saltan de canal con un generador pseudoaleatorio compartido y corrigen errores con código Hamming."

**Notas de producción:** los módulos deben estar ya energizados y con el enlace activo (se ve el LED o simplemente se dice "activos"). Un solo plano; si entra el detalle del regulador 3.3 V, mejor no mencionarlo: es de la doc, no del video.

---

## Escena 3 · Demo sin ataque (0:20 – 0:35)

**Imagen:** pantalla dividida. Izquierda: dashboard del emisor. Derecha: dashboard del receptor. Ambos con el historial limpio y FHSS activo (M = 64, T_hop = 25 ms).

**Acciones en pantalla:**

1. En el dashboard del emisor, escribir `HOLA ARES` (9 caracteres, entra en el límite de 11).
2. Enviar: la burbuja azul aparece a la derecha del chat del emisor.
3. Corte a la derecha: la burbuja de mensaje recibido aparece a la izquierda en el receptor.
4. Zoom suave (o resaltado) al strip de métricas del receptor: la píldora **Canal** va cambiando de número continuamente.

**Texto en pantalla:**

> Salto cada 25 ms sobre 64 canales — colisión esperada: 1/64

**Voz en off (≈ 30 palabras):**

> "Comunicación en vivo. El mensaje cruza el aire y aparece en el par, mientras el enlace salta de canal cada veinticinco milisegundos. La píldora de canal muestra el salto en tiempo real."
> "Aqui podemos ver como se envia un mensaje en modo FHSS de un nodo a otro. Los dos nodos estan saltando de canal y en cuanto se envia un mensaje trata de coordinar con el otro nodo mediante rendezvous"

**Notas de producción:** ensayar el envío antes: el mensaje debe aparecer sin demora en cámara. Si el chat tiene mensajes viejos, usar "Limpiar historial" justo antes de grabar. El cambio de canal se ve chico: hacer zoom al strip o sobreimprimir un contador de canal grande.

---

## Escena 4 · La prueba de fuego (0:35 – 0:50)

**Imagen:** mismos dashboards en split screen. Dos sub-tomas separadas por un corte duro:

**Sub-toma A — canal fijo bajo ataque (≈ 7 s):**

1. Configuración FHSS en modo `off` (canal fijo).
2. El compañero enciende el jammer sobre ese canal.
3. La métrica **PDR** se desploma: baja hasta ~0%. Se ven los "No entregados" acumulándose y los mensajes dejando de llegar.

**Texto en pantalla (esquina):**

> Canal fijo + jammer → PDR ≈ 0 %

**Voz en off (primera mitad, ≈ 15 palabras):**

> "Con canal fijo, el jammer lo tumba: el PDR cae a cero y los mensajes se pierden."

**Sub-toma B — FHSS bajo el mismo ataque (≈ 7 s):**

1. Configuración FHSS en modo `on` (M = 64, T_hop = 25 ms).
2. Mismo jammer encendido (canal fijo o barrido, el más vistoso).
3. El PDR se sostiene alto y **el chat sigue entregando mensajes** en vivo.

**Texto en pantalla (esquina):**

> FHSS + jammer → enlace sobrevive

**Voz en off (segunda mitad, ≈ 15 palabras):**

> "Con salto de frecuencia, el mismo jammer apenas muerde: el enlace solo colisiona uno de cada sesentaicuatro saltos."

**Notas de producción:** esta es la escena central del video: ensayar 2 o 3 veces con el compañero la sincronía del encendido del jammer. La transición entre sub-tomas es un corte duro, no fundido: el contraste es el mensaje. Si el PDR no baja a 0% exacto en cámara, igual sirve: lo que importa es el contraste visual entre sub-tomas.

---

## Escena 5 · Cierre (0:50 – 1:00)

**Imagen:** fondo limpio con los números clave del poster sobreimpresos, y el QR del repositorio abajo a la derecha. Como respaldo de fondo, un loop lento del dashboard (las métricas en vivo).

**Texto en pantalla (aparece secuencial):**

> Canal fijo + jammer: PDR 11 % → FHSS: PDR 86 %
> Con barrido, FHSS sostiene 71 %
> github.com/DMV-Nicolas/ARES-FHSS

(números medidos sobre radio real; ver `docs/resultados.md`; usar el botón de copiar métricas del dashboard para tomar los snapshots y sobreimprimirlos)

**Voz en off (≈ 25 palabras):**

> "Resultados medidos sobre radio real, no simulación: frecuencia fija colapsa, FHSS sostiene el enlace. Todo el código y la documentación están en el repositorio."

**Notas de producción:** el QR debe estar en pantalla al menos 4 segundos y ser legible (mínimo ~1/6 del alto del frame). Los [TBD] del poster deben estar reemplazados por los números medidos antes de grabar esta escena.

---

## Checklist previo a grabar

- [ ] Ambos dashboards abiertos y conectados (punto de estado en verde / "conexión en vivo" sin error).
- [ ] Historial limpio en ambos ("Limpiar historial").
- [ ] Config FHSS cargada en ambos nodos: misma semilla, M = 64, T_hop = 25 ms.
- [ ] Canal de radio fijo elegido lejos de la banda del Wi-Fi del lugar (probar antes).
- [ ] Mensajes preparados en un bloc de notas (≤ 11 caracteres): `HOLA ARES`, `MENSAJE 2`, etc.
- [ ] Jammer del compañero probado: canal fijo y barrido.
- [ ] Snapshots de métricas tomados con el botón de copiar (para los números del cierre).
- [ ] Ensayo completo cronometrado: las 5 escenas deben entrar en 60 s.
