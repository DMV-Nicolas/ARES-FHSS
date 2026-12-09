# Guion de exposición — ARES-FHSS

Presentación: `ARES-FHSS.pptx` (12 diapositivas, notas del orador incluidas en cada una)
Duración objetivo: ~11 min de exposición + ~2 min de demo en vivo
Reparto: **Carlos** (problema, hardware, atacante, riesgos) · **Nicolás** (fundamento, arquitectura, protocolo, defensa, medición, cierre)

> Convención: lo que va entre comillas es lo que se dice. Al final, hoja de respuestas por si preguntan.

---

## 1 · Portada — Carlos (~40 s)

«Buenos días. Somos Carlos y Nicolás, y nuestro proyecto es ARES-FHSS: un sistema de comunicación táctica anti-jamming con salto de frecuencia, hecho con ESP32 y módulos nRF24L01+. La idea central no es prometer un enlace invulnerable: es subirle el costo al ataque y poder medirlo.»

Transición: «Primero, por qué hace falta.»

## 2 · El problema — Carlos (~1 min)

«La banda de 2,4 GHz es un barrio congestionado: WiFi, Bluetooth, hornos microondas… ningún canal está realmente libre. Y hay un problema peor: un jammer sencillo, que solo tiene que transmitir ruido en un canal fijo, tumba cualquier enlace que use un solo canal. Si el defensor se queda quieto, el atacante solo tiene que acertar una vez y quedarse ahí. Nuestro objetivo es que tumbar el enlace cueste acertar el canal correcto en el instante correcto.»

## 3 · Fundamento FHSS — Nicolás (~1,5 min)

«La respuesta clásica es FHSS, espectro ensanchado por salto de frecuencia: emisor y receptor comparten una secuencia pseudoaleatoria y saltan de canal juntos, decenas de veces por segundo. Sin conocer la secuencia, el atacante no sabe dónde escuchar: o bloquea todo el ancho de banda, que es caro, o persigue el salto, que es lento.

¿Y cuánto se gana? La ganancia de procesamiento es diez veces el logaritmo de la cantidad de canales. Con 64 canales serían unos 18 dB y la probabilidad de colisión bajaría a cerca de 1,5 %. En la práctica, el LFSR de 16 bits escoge M canales de 0 a 124 y M y el tiempo de salto se configuran por web. Y la sincronía no usa canal de control: los nodos hacen rendezvous explorando la secuencia y corrigen la deriva con cada trama válida.»

## 4 · Arquitectura — Nicolás (~1 min)

«El sistema tiene tres nodos y dos roles. La defensa son dos equipos ESP32 con nRF24: uno transmite y el otro recibe y cuenta paquetes. El tercer equipo es el atacante, construido como banco de pruebas: no hace parte del enlace útil, su trabajo es intentar romperlo con portadora, barrido e inyección. Separar los roles era deliberado: primero necesitábamos un atacante serio para poder medir a la defensa.»

## 5 · Hardware real — Carlos (~1,5 min)

«Esto es lo que hay físicamente sobre la mesa. El atacante es un ESP32-S3 con un nRF24L01+ estándar, de antena PCB integrada: no es la versión PA+LNA con antena externa, porque a dos metros de demo no hace falta y consume mucho más. La defensa usa dos DevKit V1 con el mismo módulo.

El punto crítico, y lo aprendimos por las malas, es la alimentación: el nRF come de 3,3 voltios siempre — nunca 5 — y lleva sus condensadores de desacople pegados al módulo: dos de 10 microfaradios y uno cerámico de 100 nanofaradios. Sin desacople, cada transmisión le provoca una caída de tensión, se le desconfiguran los registros y la medición queda invalidada. También lleva un display de 7 segmentos que muestra el estado del ataque, que van a ver en la demo.»

## 6 · Protocolo ARES — Nicolás (~1,5 min)

«La trama que acordamos lleva identificador de sincronía, número de secuencia, índice de salto, el payload —texto o PRBS para medir BER— y FEC con CRC en cada paquete. La secuencia es la clave de todo lo que sigue: es lo que nos permite contar huecos.

Sobre la radio: arrancan en el canal 76 a 250 kbps, con el ACK igual en ambos extremos, y el salto se configura por web. Cada 8 saltos hay una baliza de sincronía, y un punto que mucha gente asume mal: el nRF24 no cifra, solo hace CRC. El AES queda como capa siguiente, no lo damos por hecho.»

## 7 · El atacante — Carlos (~1,5 min, enseñar el equipo)

«Este es el atacante y tiene tres modos de ataque, que se ven en el display. El modo P es portadora: un barrido por todos los canales, del 0 al 76, cambiando cada 2 milisegundos a máxima potencia. El modo C es el modo conejo: inyecta la palabra conejo cada 20 milisegundos, saltando de canal al mismo ritmo que la defensa según el protocolo. Y el tercer modo se queda un segundo fijo en cada canal de la lista —5, 15, 25… hasta el 76— y el display va mostrando el número: decenas y unidades alternando, por eso se ve 7 y luego 6 cuando ataca el canal 76.

Se cambia con el botón B1 o con las teclas 1, 2 y 3 por el puerto serial. Y hay una trampa que nos enseñó el modo conejo: si la defensa solo cuenta paquetes, el conejo cuenta como paquete bueno. Por eso el protocolo exige secuencia y AES: lo que no firmó la defensa, se descarta.»

## 8 · La defensa — Nicolás (~1 min)

«Los dos nodos de la defensa ya están enlazados en el canal 76 a 250 kbps, con el FHSS compartido: misma semilla, mismo M y mismo tiempo de salto, rendezvous inicial y baliza de sincronía. Y ya reportan estadísticas de enlace en vivo —enviados, recibidos, perdidos, correcciones FEC y errores PRBS— visibles en un dashboard web. La siguiente capa es el AES, que es lo que cierra el hueco del conejo: sin cifrado, cualquier paquete con el formato correcto pasa.»

## 9 · Plan de medición — Nicolás (~1 min)

«La medición tiene cuatro escenarios. A, base: atacante apagado, para tener el PDR de referencia. B, portadora fija en un canal de la lista. C, barrido completo persiguiendo el salto. Y D, el conejo, para contar paquetes falsos aceptados. El nodo ya reporta los contadores y los errores PRBS, con eco del par para estimar la pérdida absoluta. La métrica es el PDR: paquetes recibidos sobre paquetes esperados, y la evidencia son los huecos en la secuencia. La meta del pre-informe es dos mil paquetes por escenario a dos metros.»

## 10 · Demo en vivo — Ambos (~2 min)

Carlos: «Vamos a verlo en vivo. Primero, la base: la defensa transmitiendo sin atacante.»
*(Escenario A: contar paquetes.)*
Carlos: «Ahora el modo 3, canales específicos: miren el display, va mostrando el canal atacado —7, 6: canal 76.»
*(El RX de la defensa pierde paquetes al ritmo del canal.)*
Nicolás: «Modo 1, barrido completo: la portadora persigue el salto del enlace.»
Carlos: «Y modo 2, el conejo: cada 20 milisegundos llega un paquete que nadie de la defensa envió. Sin AES, contaría como válido: ese es exactamente el hueco que el protocolo viene a cerrar.»

Antes de la demo: atacante a 1-2 m del RX, palanca y modo verificados por serial (`inyecta en canal 76: transmitido`). Si algo falla, volver al escenario A y mostrar el serial.

## 11 · Riesgos y límites — Carlos (~1 min)

«Tres límites honestos de este prototipo. Primero, inhibir la banda de 2,4 GHz está regulado: por eso la demo es corta, en recinto cerrado y a baja potencia, y el solape con el WiFi del salón está declarado, no escondido. Segundo, sin desacople la medición se invalida por brownouts, no por el ataque. Y tercero: esto es un FHSS casero, la sincronía depende del reloj del ESP32, no de un oscilador disciplinado como un equipo militar. Lo que estamos demostrando es el concepto y la medición, no un producto.»

## 12 · Cierre — Nicolás (~40 s)

«Para cerrar: el atacante está hecho y probado en físico, con sus tres modos y su display. La defensa ya enlaza con FHSS sincronizado y estadísticas en vivo; el AES y los datos por escenario siguen en curso. Y la medición por PDR en los cuatro escenarios es el paso que sigue.

La conclusión en una frase: el FHSS no hace el enlace invulnerable; hace el ataque caro, lento y medible. El código y los documentos están en el repositorio ARES-FHSS. Gracias, quedamos atentos a sus preguntas.»

---

## Hoja de respuestas (por si preguntan)

- **¿Por qué FHSS y no DSSS?** El nRF24L01+ salta de canal por hardware y es barato; DSSS exigiría construir la señal a nivel de chip, fuera del alcance del módulo.
- **¿Por qué M configurable y no 64 canales fijos?** M se configura por web (el ejemplo del nodo es 20): el LFSR escoge M canales de 0 a 124. Subir M sube la ganancia de procesamiento, pero los canales se solapan con WiFi en la banda ISM.
- **¿Por qué ese tiempo de salto?** También es configurable por web; el efecto del T_hop frente al barrido es justo una de las cosas que la medición va a cuantificar.
- **¿El AES no consume mucho?** AES-128 sobre una trama corta son ~2 KB de flash y un tiempo despreciable frente al intervalo de salto.
- **¿Esto es legal/interfiere?** Inhibir es regulado: demo corta, recinto cerrado, potencia mínima necesaria, y se declara el solape con WiFi.
- **¿Qué pasa si el atacante usa PA+LNA real?** Alcance y potencia subirían; por eso el protocolo fija PA_LOW en defensa y la demo es de laboratorio a 2 m.

## Checklist de demo

- [ ] Atacante flasheado, serial a 115200 mostrando el modo (`portadora en canal…` / `inyecta en canal…`)
- [ ] Display visible: P / C / 7-6 según el modo
- [ ] Defensa en canal 76 contando paquetes (escenario A primero)
- [ ] Atacante a 1-2 m del RX, con sus 2×10 µF + 100 nF junto al nRF
- [ ] Plan B: si el enlace no cae, mostrar el serial y explicar con la secuencia; no improvisar
