# Guía teórica — ARES-FHSS

Bases teóricas de las que se sustenta el proyecto *Sistema de Comunicación Táctica Anti-Jamming mediante FHSS* (ESP32 + nRF24L01+, banda ISM de 2,4 GHz), para la materia Teoría de la Información y Sistemas de Comunicaciones.

Cada sección desarrolla la teoría de un pilar del proyecto y la conecta con las decisiones de diseño documentadas en el pre-informe, el backlog, la propuesta ARES (`firmware/docs/protocolo_ares.md`) y el código actual.

## 1. Mapa general: qué sustenta a qué

| # | Pilar | Teoría | Dónde aparece en el proyecto |
| --- | --- | --- | --- |
| 1 | Cuantificación del canal | Entropía, Shannon–Hartley, SINR | Capacidad bajo jamming (pre-informe §3), calculadora de la web (#11) |
| 2 | Anti-jamming | Espectro ensanchado, ganancia de procesamiento $G_p$, $P_{col} = 1/M$ | Salto sobre $M$ canales (#4, #5), escenarios de prueba 2–4 |
| 3 | Secuencia de salto | LFSR, m-secuencias, determinismo con semilla compartida | Generador LFSR con PSK (#4), PRBS (#9) |
| 4 | Coordinación TX–RX | Rendezvous sin canal de control, deriva de reloj | Rendezvous (#5), corrección de deriva (#6), `HOP_IDX` en la trama |
| 5 | Fiabilidad del enlace | Teorema de codificación de canal, CRC, Hamming (7,4) | FEC + CRC por trama (#8) |
| 6 | Medición del enlace | PDR, PER, BER, throughput, latencia; PRBS | Métricas en vivo (#7, #10), benchmark PRBS (#9) |
| 7 | Capa física | Modulación GFSK, canalización de 1 MHz, sensibilidad, ISM 2,4 GHz | nRF24L01+ (hardware doc), coexistencia Wi-Fi |
| 8 | Marco legal | Bandas de uso libre (Colombia), ética del jamming | Restricciones de prueba (README, recomendaciones §5) |

## 2. Teoría de la información

### 2.1 Información y entropía

Una fuente discreta $X$ con símbolos $x_i$ y probabilidades $p(x_i)$ produce por símbolo una información media (entropía, Shannon 1948):

$$H(X) = -\sum_i p(x_i)\,\log_2 p(x_i) \quad [\text{bits/símbolo}]$$

$H$ es máxima cuando la fuente es uniforme: para una fuente binaria, $H_{max} = 1$ bit/bit cuando $p = 1/2$. Esta propiedad es la que justifica el **modo benchmark PRBS** (#9): una secuencia binaria pseudoaleatoria es lo más parecido a una fuente binaria uniforme que puede generarse de forma determinista, así que somete al canal al peor caso estadístico (entropía máxima) y a la vez es reproducible, lo que permite calcular el BER exacto comparando bit a bit. Un texto real, en cambio, no es uniforme: el inglés impreso tiene entropía ≈ 1,0–1,5 bits/carácter (Shannon 1951) frente a los 8 bits de un byte ASCII, lo que implica que hay redundancia natural y que medir BER sobre texto subestima la calidad del canal.

El complemento conceptual: el LFSR que gobierna los saltos y el que genera el PRBS son la misma idea (una fuente pseudoaleatoria determinista). El primero se usa para *ocultar la posición* al atacante; el segundo, para *estandarizar la señal de prueba*. El determinismo compartido (misma semilla en ambos extremos) es lo que los hace útiles sin canal de control.

### 2.2 Capacidad de canal: Shannon–Hartley

La capacidad máxima sin error de un canal de ancho de banda $B$ con ruido blanco gaussiano aditivo (AWGN) y potencia de señal recibida $S$ es:

$$C = B\,\log_2\!\left(1 + \frac{S}{N}\right), \qquad N = N_0 B$$

donde $N_0$ es la densidad espectral de potencia del ruido térmico ($-174$ dBm/Hz a temperatura ambiente) y $B$ el ancho de banda instantáneo del canal (1 MHz por canal en el nRF24L01+). Con interferencia intencional de potencia $J$ (el jammer como fuente de ruido sobre el mismo canal), la capacidad queda acotada por el SINR:

$$C = B\,\log_2\!\left(1 + \frac{S}{N_0 B + J}\right)$$

Dos consecuencias que el proyecto explota directamente:

1. **Colapso del canal fijo:** si el atacante concentra $J$ sobre la portadora y $J \gg S$, entonces $S/(N_0B+J) \to 0$ y $C \to 0$: ningún código de canal recupera un canal sin capacidad. Por eso el escenario "canal fijo + jammer puntual" cae a PDR ≈ 0, y por eso el Auto-ACK (retransmisión sobre el mismo canal bloqueado) no sirve de nada en ese escenario: la retransmisión choca con la misma pared de capacidad.
2. **El ensanchamiento no crea capacidad:** si el jammer repartiera su potencia uniformemente sobre toda la banda $W_{ss} = M\cdot B$, la capacidad total sería idéntica a la del sistema sin ensanchar (mismo $S$, misma $J$, mismo $W$ en el logaritmo). La ventaja del FHSS **no es termodinámica, es informacional**: no aumenta $C$, sino que le niega al atacante la información de *dónde* concentrar la potencia. La ganancia se materializa contra un jammer que concentra (y falla) o que se ve forzado a repartir.

### 2.3 La medida del acierto del codificador de canal

El **teorema de codificación de canal** (segundo teorema de Shannon): para toda tasa $R < C$ existe un código con probabilidad de error tan pequeña como se quiera; para $R > C$ no hay ninguno. Esto da el marco de las historias #8–#9: Hamming y CRC no violan el teorema — pagan su corrección con redundancia (tasa de código $R_c = k/n < 1$), es decir, con throughput útil. La tasa de código es el precio: Hamming (7,4) entrega 4 bits de datos por 7 transmitidos ($R_c = 4/7 \approx 0{,}57$).

## 3. Espectro ensanchado y FHSS

### 3.1 Principio y familias

El espectro ensanchado (*spread spectrum*) transmite usando un ancho de banda $W_{ss}$ muy mayor que el que exige la tasa de datos, gobernado por una secuencia pseudoaleatoria independiente de los datos. Dos familias:

- **DSSS** (*direct sequence*): multiplica cada símbolo por un código PN de $N$ chips (Wi-Fi 802.11b, GPS).
- **FHSS** (*frequency hopping*): salta la portadora entre $M$ canales según la secuencia PN (Bluetooth clásico, radios militares).

El proyecto usa FHSS porque el nRF24L01+ canaliza nativamente en 1 MHz (índices 0–125) y la conmutación de canal es rápida (PLL en ≤ 130 µs), lo que hace viable saltar cada $T_{hop} = 25$ ms (40 saltos/s, valor alineado con README y propuesta ARES).

### 3.2 Ganancia de procesamiento

La métrica central del espectro ensanchado es la **ganancia de procesamiento** (*processing gain*), la relación entre el ancho de banda ensanchado y el original:

$$G_p = \frac{W_{ss}}{B} = \frac{M \cdot B}{B} = M \quad\Rightarrow\quad G_p(\text{dB}) = 10\log_{10}(M)$$

Con los valores del proyecto:

| $M$ | $G_p$ (dB) | $P_{col} = 1/M$ |
| ---: | ---: | ---: |
| 8 (lista ARES) | 9,03 | 12,5 % |
| 20 (default firmware) | 13,01 | 5 % |
| 64 (pre-informe) | 18,06 | 1,56 % |

Lectura física de $G_p$: es el factor por el que el jammer se ve penalizado cuando debe cubrir toda la banda en lugar del canal actual. En términos de *margen anti-jamming* (presupuesto de enlace del sistema ensanchado, Dixon; Simon et al.):

$$M_J(\text{dB}) = G_p(\text{dB}) - \big(\text{SNR}_\text{min}(\text{dB}) + L_\text{sys}(\text{dB})\big)$$

donde $L_\text{sys}$ agrupa pérdidas de implementación. El sistema sobrevive a un jammer mientras su relación de potencia $J/S$ no supere ese margen.

### 3.3 Resiliencia ante jammer puntual: $P_{col} = 1/M$

Si el jammer ocupa un solo canal y la secuencia de salto es uniforme sobre $M$ canales independientes, la probabilidad de que un dwell caiga sobre el canal atacado es $P_{col} = 1/M$. Con una trama por dwell y sin retransmisión, la predicción teórica es:

$$\text{PDR} \approx 1 - \frac{1}{M}$$

que es exactamente el criterio de éxito del escenario 3 del protocolo de pruebas ("recuperación del $1-1/M$ del enlace"). Con $M = 64$ el enlace retiene el 98,4 % de los dwells; con la lista ARES de 8 canales, el 87,5 %. Esta expresión es el contraste experimental central del proyecto: mismo jammer, canal fijo vs. salto.

Matices que el diseño ya contempla:

- **Colisión parcial:** el nRF canaliza en 1 MHz con separación ≥ 1 MHz; la potencia del jammer derrama fuera de su canal (filtro RX no ideal). Una colisión "casi" no siempre destruye la trama: ahí entra la FEC (#5 de la sección 6): Hamming corrige el error de uno o pocos bits en el borde de la interferencia, y el CRC descarta lo que quedó corrupto.
- **Retransmisión:** sin Auto-ACK, la pérdida por colisión es definitiva para esa trama. El diseño lo acepta deliberadamente (pre-informe §4): retransmitir sobre un canal atacado agrava la exposición, y la métrica que se quiere es la pérdida *acotada* por $1/M$.

### 3.4 Jammer parcial y jammer que persigue

- **Jammer parcial** (cubre una fracción $\rho = M_j/M$ de la banda): la fracción de dwells afectados es $\rho$. Sin codificación, los bits recibidos en los canales interferidos salen con error ≈ 1/2 (la interferencia domina la decisión binaria), de modo que el BER medio ≈ $\rho/2$; con codificación y repartición de los bits de una trama, el error residual cae mucho más rápido que $\rho/2$ (clásico de espectro ensanchado, Proakis; Torrieri). Esto es el fundamento del escenario de jamming multicanal del atacante.
- **Jammer de barrido:** recorre canales a razón $R$ canales/s. Cada canal queda cubierto un tiempo $1/R$. Si $1/R \ll T_{hop}$, el barrido "pasa de largo" la mayor parte del tiempo y solo golpea cuando coincide con un dwell. Si el barrido es lento (cubre la banda en tiempo mayor que $M \cdot T_{hop}$), se comporta como jammer puntual móvil: $P_{col}$ sigue ≈ $1/M$. El estudio del efecto de $T_{hop}$ (escenario 4) es exactamente esta comparación de escalas de tiempo. La lista ARES de 8 canales separados 10 MHz (2405–2475 MHz) está pensada para que un barrido estrecho y lento no pueda cubrir todos los canales a la vez.
- **Jammer que sigue la secuencia** (*follower*): solo es efectivo si conoce la semilla o si puede correlacionar la secuencia y conmutar tan rápido como el enlace (el PLL del nRF cambia en 130 µs, así que la conmutación no es el obstáculo; la información sí). Por eso la semilla se mantiene secreta y por eso el diseño no publica la secuencia en la trama.

### 3.5 FH lento vs. rápido y la ventana de exposición

- **FHSS lento:** varios símbolos (o una trama completa) por dwell. Es el caso del proyecto: una trama de 32 bytes a 2 Mbps ocupa en el aire ≈ 160 µs, muy menor que $T_{hop} = 25$ ms (duty cycle ≈ 0,6 % por canal). A 250 kbps la misma trama ocupa ≈ 1,3 ms (≈ 5 % del dwell).
- **FHSS rápido:** un símbolo repartido entre varios saltos; defiende contra jammer *follower* que logra seguir un salto. El proyecto es FH lento por construcción del hardware y de la trama, y su defensa contra el follower es la secrecía de la semilla, no la velocidad.

La ventana de exposición explica la asimetría: el transmisor es vulnerable solo mientras transmite dentro del dwell; el receptor, en cambio, debe estar escuchando en el canal correcto todo el dwell para no perder la trama (la radio es simplex en cada instante: `stopListening()`/`startListening()` en el firmware).

### 3.6 Elección de canales y coexistencia Wi-Fi

El nRF24L01+ define canales de 1 MHz desde 2400 MHz: $f = 2400 + n$ MHz, $n = 0\ldots125$ (cubre hasta 2525 MHz). La banda ISM va de 2400 a 2483,5 MHz, así que solo los canales $n = 0\ldots83$ están dentro de la banda de uso libre (los canales ≥ 84 — como el 85, 2485 MHz señalado en `recomendaciones_esenciales_fhss.md` — quedan fuera).

Los canales Wi-Fi de 20 MHz solapan cada uno ≈ 20 canales nRF consecutivos (Wi-Fi 1 centrado en 2412 MHz cubre ≈ 2402–2422; Wi-Fi 6 en 2437 cubre ≈ 2427–2447; Wi-Fi 11 en 2462 cubre ≈ 2452–2472). Dentro de 2400–2483,5 MHz es **imposible** elegir 8–64 canales a 1 MHz de separación sin solapar Wi-Fi: solo hay estrechas bandas de guarda entre canales Wi-Fi. La propuesta ARES lo declara y asume la coexistencia degradada (la interferencia que el sistema sufre del Wi-Fi del salón es, además, parte de lo que se mide como "pérdida natural" en la línea base). El pre-informe, en cambio, propone $M = 64$ canales "libres de tráfico Wi-Fi": esa lista debe construirse **midiendo** el entorno primero (caracterización de canales), no asumiéndola (hallazgo de `recomendaciones_esenciales_fhss.md`: "no asuman que existen 64 canales libres").

## 4. La secuencia de salto: LFSR

### 4.1 Definición

Un registro de desplazamiento con retroalimentación lineal (LFSR) de $n$ estados genera bits según una recurrencia lineal sobre GF(2):

$$s_{t+n} = c_1 s_{t+n-1} \oplus c_2 s_{t+n-2} \oplus \cdots \oplus c_n s_t$$

Si el polinomio de retroalimentación $c(x) = c_1 x^{n-1} + \cdots + c_n$ es **primitivo** sobre GF(2), la secuencia (m-secuencia) tiene periodo máximo $2^n - 1$ y visita todos los estados no nulos antes de repetirse. El estado cero es fijo (la recurrencia lineal nunca lo abandona), por eso la semilla debe ser no nula — de ahí el rango de semillas del backend: 1–65535, nunca 0. Polinomios primitivos de grado bajo de uso común (p. ej. de 8 etapas: $x^8+x^6+x^5+x^4+1$; de 16: $x^{16}+x^{14}+x^{13}+x^{11}+1$).

### 4.2 Propiedades de las m-secuencias (postulados de Golomb)

1. **Balance:** en cada periodo hay $2^{n-1}$ unos y $2^{n-1}-1$ ceros (diferencia 1): la secuencia es casi uniforme.
2. **Rachas (*runs*):** la distribución de longitudes de rachas consecutivas es la esperada de una fuente aleatoria ($2^{-k}$ proporción de rachas de longitud $k$).
3. **Autocorrelación de dos niveles:** la autocorrelación de la secuencia consigo misma es máxima para desfase 0 y constante mínima $-1/(2^n-1)$ para cualquier otro desfase.

La propiedad 3 es la relevante para anti-jamming y anti-interferencia: un observador que no conoce la semilla no puede predecir el siguiente canal a partir de los anteriores (la secuencia se ve blanca). El $G_p$ de la sección 3.2 asume exactamente esa uniformidad: si la secuencia favoreciera canales, el jammer podría concentrarse en los favorecidos y $P_{col} \ne 1/M$.

### 4.3 Semilla, fase y determinismo compartido

Ambos nodos ejecutan la **misma recurrencia** con la **misma semilla** (pre-shared key, PSK — historia #4). Consecuencia exacta que conviene tener presente: en un LFSR maximal, cualquier semilla no nula produce la **misma m-secuencia, solo desplazada en fase**. La semilla no crea una secuencia distinta, fija el *punto de inicio*. El secreto real frente a un atacante es el par (polinomio, fase); si el polinomio es público y conocido, un adversario que capture unos pocos bits de la secuencia de saltos puede reconstruir el LFSR con el algoritmo de **Berlekamp–Massey** (la complejidad lineal de una m-secuencia de grado $n$ es $n$: basta $2n$ bits para deducirla). El FHSS con LFSR es **ofuscación anti-jamming reproducible, no cifrado**: evita el jamming estadístico, no un adversario que analice el tráfico.

### 4.4 Mapeo estado → canal

Dos formas implementables de convertir el estado del LFSR en canal:

1. **Canal = lista[estado mod M]:** flexible (la lista puede ser un subconjunto con espaciado elegido, como la lista ARES de 8 canales separados 10 MHz) pero el `mod M` introduce un sesgo pequeño cuando $2^n - 1$ no es múltiplo de $M$ (diferencia ≈ $1/(2^n-1)$ por canal: despreciable para $n$ grande).
2. **El salto como función de reloj:** canal = lista[$(\lfloor t/T_{hop}\rfloor) \bmod M$] (la versión mínima de la propuesta ARES). Reproducible y trivial de verificar en clase, pero **lineal en el tiempo**: un atacante que observe dos dwells consecutivos deduce el siguiente. Es la versión didáctica; el LFSR es la versión con la que cumple el objetivo anti-jamming.

El diseño del proyecto es el 1 con semilla configurable (#4): la lista de canales se materializa a partir de la caracterización del entorno (sección 3.6) y el índice dentro de la lista lo gobierna el LFSR.

### 4.5 El mismo LFSR como fuente PRBS

El payload del modo benchmark (#9) es una secuencia binaria pseudoaleatoria conocida (familia PRBS: PRBS-7 = $2^7-1 = 127$ bits, PRBS-15 = 32767, PRBS-23…, generadas exactamente igual: LFSR con polinomio primitivo y semilla elegida). El receptor regenera la misma secuencia y compara bit a bit: los bits erróneos son el XOR no nulo. Así se obtiene el **BER exacto** sobre miles de paquetes, algo que un payload de texto no permite (el texto no define qué bits "debían" ser).

## 5. Sincronización sin canal de control

### 5.1 El problema del rendezvous

Dos radios que saltan de canal pseudoaleatoriamente deben coincidir en el mismo canal en el mismo instante para poder comunicarse. Si no hay canal de control dedicado (y el proyecto deliberadamente no lo tiene: un canal de control es un punto único de fallo que el jammer atacaría primero), el problema se resuelve compartiendo todo lo que define la secuencia: polinomio, semilla, $M$ y la referencia temporal. El **rendezvous** del proyecto (#5) entonces es: engancharse a la secuencia del otro sin negociación explícita, usando que ambos ya conocen la misma lista de canales y que la trama misma transporta la información de alineación (campo `HOP_IDX`, pre-informe tabla 1).

La salida no depende de adivinar: el receptor que recibe una trama válida en cualquier canal sabe, por `HOP_IDX`, en qué posición de la secuencia estaba el transmisor, y con eso recalcula su propio desfase temporal. El rendezvous inicial se convierte en "recibir una trama válida en algún canal" — la tolerancia a ±1 posición de desfase declarada en la propuesta ARES es la ventana de captura durante ese enganche.

### 5.2 Deriva de reloj

Cada nodo salta según su propio cristal. Dos cristales independientes difieren en decenas de ppm (partes por millón). Si la deriva relativa es $\delta$ ppm, los índices de salto divergen a razón $\delta \cdot 10^{-6}$ s por segundo de operación; el receptor pierde una posición de salto cada

$$T_\text{slip} \approx \frac{T_{hop}}{\delta \cdot 10^{-6}}$$

Con $T_{hop} = 25$ ms y deriva relativa de 40 ppm (dos cristales de ±20 ppm): $T_\text{slip} \approx 625$ s ≈ 10 minutos. Es decir: incluso con rendezvous perfecto, el sistema se desalinearía periódicamente si no se corrijo. Por eso la historia #6 existe: **cada trama válida recibida re-alinea el temporizador** (`micros()` del ESP32) del receptor con el transmisor. La corrección por trama convierte la deriva en un problema acotado: solo puede perderse alineación después de un intervalo sin tramas válidas mayor que $T_\text{slip}$.

### 5.3 Presupuesto temporal del dwell

Con $T_{hop} = 25$ ms por dwell y trama de 32 bytes:

| Operación | Tiempo | % del dwell |
| --- | ---: | ---: |
| Trama en el aire a 2 Mbps (≈ 40 B con preámbulo/dirección/control/CRC) | ≈ 160 µs | 0,6 % |
| Trama en el aire a 250 kbps | ≈ 1,3 ms | 5,2 % |
| Conmutación de canal (PLL, máximo del datasheet) | 130 µs | 0,5 % |
| Ventana de recepción del RX | resto del dwell | ≈ 99 % |

Consecuencias de diseño: el transmisor puede (y en el walking skeleton, lo hace) transmitir y volver a escuchar dentro del mismo dwell; la simetría TX/RX exige gestionar la radio en modo simplex con cambios rápidos; y la estrategia del atacante de barrido debe medirse contra esta escala (un barrido de 1 canal/ms recorre 8 canales en 8 ms — cubre la lista ARES dentro de un solo dwell, pero solo "toca" cada canal unos microsegundos/milisegundos: el efecto sobre el PDR es lo que se mide en el escenario 4).

## 6. Codificación de canal

### 6.1 Detección: CRC

Un código cíclico de redundancia de grado $r$ (CRC-$r$) interpreta la trama como un polinomio sobre GF(2) y transmite su resto módulo un polinomio generador $g(x)$ de grado $r$ (Peterson & Brown). Propiedades de detección:

- Detecta **todos** los patrones de error de ráfaga de longitud ≤ $r$ bits.
- Detecta todos los patrones con un número impar de bits erróneos si $g(x)$ es divisible por $(x+1)$ (los CRC estándar cumplen).
- Para errores aleatorios independientes, la probabilidad de error no detectado es ≈ $2^{-r}$.

Con CRC-16: ráfagas hasta 16 bits garantizadas y $P_\text{no detectado} \approx 2^{-16} \approx 1{,}5\times10^{-5}$. El nRF24L01+ integra el CRC en hardware (CRC8 con $x^8+x^2+x+1$ o CRC16 con $x^{16}+x^{12}+x^5+1$, según configuración) y **descarta** en la propia radio cualquier paquete con CRC inválido: esas tramas se cuentan como perdidas en el PDR, pero sus bits no son observables, con lo cual no pueden entrar al cómputo del BER (ver 7.3).

El CRC no corrige nada: detecta y descarta. Sin FEC, el sistema responde a los errores tirando la trama entera; el PDR paga todo el costo.

### 6.2 Corrección: Hamming (7,4)

El código de Hamming (Hamming 1950) agrega $r$ bits de paridad a $k$ bits de datos con paridades en las posiciones que son potencias de 2. En el (7,4): $k = 4$ datos + $r = 3$ paridades = $n = 7$ bits, definido por matrices generadora $G$ y de control $H$ ($H G^T = 0$). Propiedades:

- **Distancia mínima $d_{min} = 3$** → corrige todos los errores de 1 bit ($t = \lfloor (d_{min}-1)/2 \rfloor = 1$) y detecta (sin corregir) los de 2 bits.
- El receptor calcula el **síndrome** $s = H r^T$ de la palabra recibida $r$: un síndrome distinto de cero identifica directamente el bit erróneo (su posición es el índice de la columna de $H$ que coincide con el síndrome); voltearlo corrige el error.
- **Tasa de código** $R_c = 4/7 \approx 0{,}57$: el throughput útil baja al 57 % del nominal a cambio de tolerar 1 error por nibble codificado.

La decisión de incluir FEC en la trama (#8) responde a la **colisión parcial** (3.3): cuando la interferencia derrama en el borde del canal, los errores llegan aislados (1 bit por palabra de 7), que es exactamente el régimen donde Hamming es óptimo en su clase. Cuando la colisión es total, el BER por palabra supera la capacidad de corrección y el CRC descarta — el FEC no recupera tramas, solo baja el umbral de descarte.

### 6.3 El precio en la trama: 42 > 32

Codificar los 24 bytes de payload del pre-informe con Hamming (7,4): 24 B = 48 nibbles → 48 × 7 = 336 bits = **42 bytes**, más los 5 bytes de cabecera → 47 bytes, por encima del máximo de 32 bytes del FIFO del nRF24L01+ (hallazgo ya documentado en `recomendaciones_esenciales_fhss.md`). Opciones de diseño coherentes con la teoría: reducir el payload útil (cada byte de datos se expande a 14 bits = 1,75 B, así que el máximo que cabe es 14 B de datos: 5 de cabecera + 25 de FEC + 2 de CRC = 32 exactos) o fragmentar el mensaje en varias tramas. La trama del walking skeleton y la propuesta ARES usan payloads de 11–12 bytes, en línea con esa cota. Es un ejemplo concreto de que el throughput no es gratis: la redundancia $1 - R_c$ se paga en espacio de la trama (o en más tramas por mensaje).

### 6.4 Lo que ya trae la radio: Enhanced ShockBurst

La pila nativa del nRF24L01+ (Enhanced ShockBurst) ya incluye por trama: preámbulo, dirección (3–5 bytes), campo de control (longitud, PID, flags de NoAck), payload de 1–32 bytes y CRC de 1–2 bytes; además aplica *data whitening* ( blanqueo con un PN7, polinomio $x^7+x^4+1$, sobre toda la trama salvo preámbulo y dirección) para romper patrones largos de bits repetidos que degradan el receptor GFSK. La trama de aplicación del proyecto (SYNC_ID/SEQ_NUM/HOP_IDX/payload/FEC) vive *dentro* del payload de ESC: el CRC de la radio y el de aplicación son capas distintas — el del hardware protege el enlace radio, el de aplicación (con FEC) protege el contenido frente a errores que la radio aceptó.

## 7. Medición del enlace

### 7.1 Definiciones

| Métrica | Definición | Cómo se mide en el proyecto |
| --- | --- | --- |
| **PDR** (*packet delivery ratio*) | $\text{PDR} = \dfrac{N_\text{rx ok}}{N_\text{tx}}$ | `SEQ_NUM` consecutivo: el receptor sabe exactamente cuántas y cuáles faltaron |
| **PER** | $1 - \text{PDR}$ (o la definición del ensayo) | Complemento del PDR; separar descartadas por CRC |
| **BER** | $\dfrac{\text{bits erróneos}}{\text{bits comparados}}$ | Solo en modo PRBS (#9): comparación bit a bit contra la secuencia conocida |
| **Throughput útil** | bits de payload entregados / tiempo | Payload de tramas con CRC válido / duración del ensayo |
| **Latencia** | $t_\text{rx} - t_\text{tx}$ | Marca de tiempo en extremos; el batching por dwell añade jitter acotado por $T_{hop}$ |

"Medición honesta" (propuesta ARES): PDR y BER **no son la misma señal**. Una trama con CRC inválido cuenta como perdida (baja el PDR) pero sus bits no se conocen (no contribuyen al BER); una trama con CRC válido entregada con FEC corregido cuenta como entregada aunque traiga bits corregidos. Por eso el protocolo mide ambos y registra además los descartes por CRC.

### 7.2 Relación BER ↔ PDR

Si los errores de bit fueran independientes con probabilidad $p$ (aproximación AWGN razonable en la línea base), una trama de $L$ bits sobrevive con probabilidad:

$$P_\text{trama ok} \approx (1 - p)^L$$

Ejemplos con $L = 256$ bits (payload de 32 B): BER $10^{-3}$ → PDR ≈ 77 %; BER $10^{-4}$ → PDR ≈ 97,5 %. Dos lecturas para el informe: (a) un BER que parece pequeño destruye el PDR porque la trama es larga — por eso el BER se mide en el nivel de bits y el PDR en el de tramas; (b) la FEC rompe esta expresión: los errores ya no son independientes a nivel de trama, porque Hamming absorbe los aislados. El contraste PDR con y sin FEC bajo la misma interferencia es un resultado esperable del escenario 3.

### 7.3 BER exacto con PRBS

El modo benchmark (#9) transmite continuamente la secuencia PRBS conocida. El receptor: (1) regenera la secuencia con su propio LFSR (misma semilla, cuenta de bits sincronizada con `SEQ_NUM`); (2) para cada trama con CRC válido, XOR de lo recibido contra lo esperado → número de bits erróneos; (3) acumula sobre todos los bits comparados:

$$\text{BER} = \frac{\sum_\text{tramas} \text{popcount}(\text{rx} \oplus \text{esperado})}{\sum_\text{tramas} \text{bits comparados}}$$

Sobre una muestra de $N$ bits, el error estadístico del BER medido es ≈ $\sqrt{\text{BER}(1-\text{BER})/N}$; con 2000 paquetes × 256 bits ≈ $5\times10^5$ bits, un BER de $10^{-3}$ se mide con incertidumbre ≈ $4\times10^{-5}$ — suficiente para comparar escenarios. La fuente PRBS es determinista (reproducible entre corridas y entre equipos), uniforme (entropía máxima, 2.1) y de autocorrelación de dos niveles (no favorece patrones) — el equivalente binario perfecto del generador de saltos.

## 8. Capa física: nRF24L01+ en la banda ISM de 2,4 GHz

### 8.1 Parámetros relevantes (datasheet Nordic)

| Parámetro | Valor | Consecuencia para el diseño |
| --- | --- | --- |
| Banda de operación | 2400–2525 MHz | Solo 2400–2483,5 MHz es ISM (canales 0–83) |
| Canalización | 1 MHz, $f = 2400 + n$ MHz, $n = 0\ldots125$ | $M \le 84$ canales internos a la banda |
| Modulación | GFSK (FSK con filtro Gaussiano) | Enlace digital binario de un símbolo por tiempo |
| Tasa de datos | 250 kbps / 1 Mbps / 2 Mbps | A mayor tasa: menos tiempo en el aire (3.5) pero menos sensibilidad |
| Sensibilidad RX | −82 dBm @ 2 Mbps / −85 @ 1 Mbps / −90 @ 250 kbps | A 250 kbps gana 8 dB de margen de enlace |
| Potencia TX | 0 / −6 / −12 / −18 dBm | Configurable por la web (#3) |
| Conmutación de canal (PLL) | ≤ 130 µs | Viable saltar cada 25 ms (5.3) |
| Payload por trama | 1–32 bytes | Cota dura del diseño de trama (6.3) |
| CRC hardware | 1 o 2 bytes, configurable | Primera capa de detección (6.1) |

La modulación GFSK con filtrado Gaussiano limita el derrame espectral a los bordes del canal de 1 MHz — es lo que permite que 84 canales de 1 MHz coexistan en 83,5 MHz con interferencia gestionable entre vecinos, y a la vez hace que el jammer de canal estrecho sea plausible (su potencia cabe en un canal).

### 8.2 Comparación con el límite de Shannon

El piso térmico en 1 MHz es $N_0 B = -174 + 10\log_{10}(10^6) = -114$ dBm. La sensibilidad de −82 dBm @ 2 Mbps implica que la radio real necesita un SINR de demodulación ≈ 32 dB, cuando el límite de Shannon para 2 Mbps en 1 MHz es $2^2 - 1 = 3$ (≈ 4,8 dB). El receptor GFSK simple opera ≈ 27 dB por encima del límite ideal (pérdida de implementación del demodulador de decisiones duras). Lectura para la materia: los radios comerciales de bajo costo están lejos de la capacidad de Shannon, y ese margen es justamente el que el jammer puede explotar — un enlace que "necesita" 32 dB de SINR se cae con interferencia moderada.

### 8.3 Auto-ACK (EN_AA) y la lógica del enlace

El Auto-ACK de ESC hace que el receptor transmita un acuse por el mismo canal inmediatamente después de recibir. Dos razones para desactivarlo en el diseño final (pre-informe §4): (1) bajo jamming, el ACK jamás llega y el transmisor agota reintentos sobre el canal atacado — desperdicia el dwell y agrava la exposición; (2) el proyecto es simétrico (ambos escuchan y transmiten) sin semántica de confirmación en el protocolo de aplicación. Hallazgo de banco (AGENTS.md): en los módulos clonados, la configuración EN_AA debe **coincidir en ambos extremos** — un TX con Auto-ACK desactivado no fue recibido por un receptor con EN_AA=1. Consecuencia operativa: es un parámetro que debe verificarse idéntico al configurar cada nodo, junto con la semilla LFSR (el riesgo nº 1 del backlog con dos instancias es la asimetría de parámetros).

### 8.4 Alimentación y brownouts

Los picos de corriente en la conmutación TX del nRF24L01+ causan caídas de tensión que reinician los registros de la radio (volátiles): el síntoma observable es pérdida del primer paquete tras cada salto y reinicios del ESP32. La mitigación (regulador dedicado de 3,3 V + condensadores de desacoplo 100 µF + 100 nF cerca de la radio) está documentada en `docs/hardware_y_conexiones.md`. Relevancia teórica-metodológica: un brownout durante el ensayo invalida la muestra en curso de PDR/BER (introduce pérdidas que no son del canal), por lo que la estabilidad eléctrica es condición de validez de las métricas, no un detalle cosmético.

## 9. Regulación y ética

- La banda 2400–2483,5 MHz es de **uso libre** en Colombia (Resolución ANE 105 de 2020 —planeación y atribución del espectro— y sus actualizaciones, p. ej. la Resolución ANE 809 de 2025 que actualiza el Cuadro Nacional de Atribución de Bandas de Frecuencias). "Uso libre" autoriza operar sin licencia; **no** autoriza interferir comunicaciones de terceros.
- Las pruebas de jamming se limitan a: recinto cerrado, potencia baja, duración de segundos, sin afectar redes de terceros; preferentemente con el atacante conectado por cable (método conducido) o en entorno controlado. Para escenarios restantes, simulación. El ataque multicanal sobre la lista ARES degrada además el Wi-Fi del salón: efecto declarado, no incidental.
- Los canales del sistema se eligen dentro de la banda (0–83); nunca canal 85 (2485 MHz, fuera de ISM).

## 10. Números de trabajo (casos de cálculo listos para la demo)

| Caso | Cálculo | Resultado |
| --- | --- | --- |
| Ganancia con $M=64$ | $10\log_{10}(64)$ | 18,06 dB |
| Ganancia con $M=8$ (ARES) | $10\log_{10}(8)$ | 9,03 dB |
| Pérdida de dwells con jammer puntual, $M=64$ | $1/64$ | 1,56 % → PDR esperado ≈ 98,4 % |
| Ídem con $M=8$ | $1/8$ | 12,5 % → PDR esperado ≈ 87,5 % |
| Trama de 32 B @ 2 Mbps | 40 B × 8 / 2 Mb/s | ≈ 160 µs en el aire (0,6 % de un dwell de 25 ms) |
| Desalineación por deriva | 25 ms / 40 ppm | ~10 min entre resincronizaciones sin corrección |
| Cota Shannon de 2 Mbps en 1 MHz | $2^2-1 = 3$ | ≈ 4,8 dB de SINR ideal (la radio real pide ≈ 32 dB) |
| Presupuesto de enlace a 2 m | $0$ dBm $-$ FSPL(2 m, 2,45 GHz) ≈ $-46{,}3$ dBm | Margen ≈ 36 dB sobre la sensibilidad de −82 dBm: el ensayo mide jamming, no alcance |
| PDR con BER $10^{-3}$ en trama de 256 bits | $(1-10^{-3})^{256}$ | ≈ 77 % |
| Coste FEC de 24 B con Hamming (7,4) | 48 nibbles × 7 bits | 42 B > 32 B del FIFO → fragmentar o reducir payload |
| Error no detectado con CRC-16 | $2^{-16}$ | ≈ 1,5 × 10⁻⁵ |

## 11. Historias del backlog ↔ teoría

| Historia | Fundamento teórico (sección) |
| --- | --- |
| #1 canal fijo extremo a extremo | Trama + capa física (6.4, 8) |
| #2 escucha continua | Simplex por conmutación; ventana de recepción del dwell (5.3) |
| #3 config de radio | Parámetros físicos y su tradeoff tasa/sensibilidad/potencia (8.1) |
| #4 semilla LFSR compartida, $M$, $T_{hop}$ | LFSR y determinismo compartido (4.3); uniformidad → $P_{col} = 1/M$ (4.2, 3.3) |
| #5 rendezvous | Sincronización sin canal de control (5.1) |
| #6 corrección de deriva | Deriva de reloj y resincronización por trama (5.2) |
| #7 PDR | Métricas de enlace (7.1) |
| #8 FEC Hamming + CRC | Codificación de canal (6.1–6.3) |
| #9 benchmark PRBS | Entropía máxima y BER exacto (2.1, 4.5, 7.3) |
| #10 tablero de métricas | PDR/BER/throughput/canal actual (7.1) |
| #11 sección de teoría en la web | Shannon–Hartley, $G_p$, $P_{col}$ (2.2, 3.2, 3.3) |
| #12 registro histórico | Trazabilidad de los ensayos (7.1) |

## 12. Referencias

- C. E. Shannon, "A Mathematical Theory of Communication", *Bell System Technical Journal*, 27(3–4), 1948. (Entropía, teoremas de codificación, capacidad.)
- C. E. Shannon, "Communication Theory of Secrecy Systems", *Bell System Technical Journal*, 28(4), 1949. (Claves pseudoaleatorias y el rol de la obscuridad.)
- C. E. Shannon, "Prediction and Entropy of Printed English", *Bell System Technical Journal*, 30(1), 1951. (Entropía del texto natural.)
- R. W. Hamming, "Error Detecting and Error Correcting Codes", *Bell System Technical Journal*, 29(2), 1950. (Código (7,4).)
- W. W. Peterson, D. T. Brown, "Cyclic Codes for Error Detection", *Proceedings of the IRE*, 49(1), 1961. (Propiedades de detección del CRC.)
- J. L. Massey, "Shift-Register Synthesis and BCH Decoding", *IEEE Transactions on Information Theory*, 15(1), 1969. (Berlekamp–Massey: límite del LFSR como secreto.)
- M. K. Simon, J. K. Omura, R. A. Scholtz, B. K. Levitt, *Spread Spectrum Communications Handbook*, McGraw-Hill. (Ganancia de procesamiento, FH lento/rápido, jamming parcial.)
- R. C. Dixon, *Spread Spectrum Systems with Commercial Applications*, Wiley. (Margen anti-jamming.)
- D. Tse, P. Viswanath, *Fundamentals of Wireless Communication*, Cambridge University Press, 2005.
- A. Goldsmith, *Wireless Communications*, Cambridge University Press, 2005.
- J. G. Proakis, M. Salehi, *Communication Systems Engineering*, 2.ª ed., Pearson. (Jamming parcial, FSK.)
- B. Sklar, F. Harris, *Digital Communications: Fundamentals and Applications*, 3.ª ed., Pearson. (Codificación de canal, síndrome.)
- Nordic Semiconductor, *nRF24L01+ Single 2.4 GHz Transceiver Product Specification*, v1.0. (Datasheet: canalización, GFSK, sensibilidad, PLL 130 µs, ESC, CRC, whitening.)
- Agencia Nacional del Espectro (Colombia), Resolución ANE 105 de 2020 y sus modificaciones (Res. ANE 809 de 2025): planeación del espectro y bandas de uso libre.
- Documentos internos: `docs/Pre-informe de Proyecto - Sistema de Comunicación Táctica Anti-Jamming FHSS.md` (marco y metodología), `docs/backlog.md` (alcance), `firmware/docs/protocolo_ares.md` (protocolo y ataques), `docs/hardware_y_conexiones.md` (capa eléctrica), `docs/recomendaciones_esenciales_fhss.md` (cotas de diseño: 42 > 32, canales, regulación).
