# Guion de exposición — ARES-FHSS

Presentación: `ARES-FHSS.pptx` (12 diapositivas, notas del orador incluidas en cada una)
Duración objetivo: ~11 min de exposición + ~2 min de demo en vivo
Reparto por autoría: **Carlos hizo el atacante** (diapositivas 5, 7 y su parte de la 10–11) · **Nicolás hizo la defensa** (diapositivas 3, 4, 6, 8, 9 y 12). Cada sección indica número de diapositiva, tema y hablante.

> Convención: lo que va entre comillas es lo que se dice. Al final, hoja de respuestas por si preguntan.

---

## Diapositiva 1 · Portada — Habla: Carlos (~40 s)

«Buenos días. Somos Carlos y Nicolás, y nuestro proyecto es ARES-FHSS: un sistema de comunicación táctica anti-jamming con salto de frecuencia, hecho con ESP32 y módulos nRF24L01+. La idea central no es prometer un enlace invulnerable: es subirle el costo al ataque y poder medirlo.»

Transición: «Primero, por qué hace falta.»

## Diapositiva 2 · El problema — Habla: Carlos (~1 min)

«La banda de 2,4 GHz es un barrio congestionado: WiFi, Bluetooth, hornos microondas… ningún canal está realmente libre. Y hay un problema peor: un jammer sencillo, que solo tiene que transmitir ruido en un canal fijo, tumba cualquier enlace que use un solo canal. Si el defensor se queda quieto, el atacante solo tiene que acertar una vez y quedarse ahí. Nuestro objetivo es que tumbar el enlace cueste acertar el canal correcto en el instante correcto.»

## Diapositiva 3 · Fundamento FHSS — Habla: Nicolás (~1,5 min)

«La respuesta clásica es FHSS, espectro ensanchado por salto de frecuencia: emisor y receptor comparten una secuencia pseudoaleatoria y saltan de canal juntos, decenas de veces por segundo. Sin conocer la secuencia, el atacante no sabe dónde escuchar: o bloquea todo el ancho de banda, que es caro, o persigue el salto, que es lento.

¿Y cuánto se gana? La ganancia de procesamiento es diez veces el logaritmo de la cantidad de canales. Con 64 canales serían unos 18 dB y la probabilidad de colisión bajaría a cerca de 1,5 %. En la práctica, el LFSR de 16 bits escoge M canales de 0 a 124 y M y el tiempo de salto se configuran por web. Y la sincronía no usa canal de control: los nodos hacen rendezvous explorando la secuencia y corrigen la deriva con cada trama válida.»

## Diapositiva 4 · Arquitectura: TX/RX y atacante — Hablan: Nicolás (defensa) y Carlos (atacante) (~1 min)

«El sistema tiene tres nodos y dos roles. La defensa son dos equipos ESP32 con nRF24: uno transmite y el otro recibe y cuenta paquetes. El tercer equipo es el atacante, construido como banco de pruebas: no hace parte del enlace útil, su trabajo es intentar romperlo con portadora, barrido e inyección. Separar los roles era deliberado: primero necesitábamos un atacante serio para poder medir a la defensa.»

## Diapositiva 5 · Hardware real — Habla: Carlos (montaje del atacante) (~1,5 min)

«Esto es lo que hay físicamente sobre la mesa. El atacante es un ESP32-S3 con un nRF24L01+ estándar, de antena PCB integrada: no es la versión PA+LNA con antena externa, porque a dos metros de demo no hace falta y consume mucho más. La defensa usa dos DevKit V1 con el mismo módulo.

El punto crítico, y lo aprendimos por las malas, es la alimentación: el nRF come de 3,3 voltios siempre — nunca 5 — y lleva sus condensadores de desacople pegados al módulo: dos de 10 microfaradios y uno cerámico de 100 nanofaradios. Sin desacople, cada transmisión le provoca una caída de tensión, se le desconfiguran los registros y la medición queda invalidada. También lleva dos displays de 7 segmentos —decenas y unidades— que muestran el canal y el modo del ataque, con resistencias de 100 ohmios, que van a ver en la demo.»

## Diapositiva 6 · Protocolo ARES — Habla: Nicolás (~1,5 min)

«La trama que acordamos lleva identificador de sincronía, número de secuencia, índice de salto, el payload —texto o PRBS para medir BER— y FEC con CRC en cada paquete. La secuencia es la clave de todo lo que sigue: es lo que nos permite contar huecos.

Sobre la radio: arrancan en el canal 76 a 250 kbps, con el ACK igual en ambos extremos, y el salto se configura por web. Cada 8 saltos hay una baliza de sincronía, y un punto que mucha gente asume mal: el nRF24 no cifra, solo hace CRC. El AES queda como capa siguiente, no lo damos por hecho.»

## Diapositiva 7 · El atacante y sus modos — Habla: Carlos (~2 min, enseñar el equipo)

«Este es el atacante y tiene ocho modos, que se cambian con el botón B1, con teclas del 0 al 7 por serial, o con botones en una interfaz web que hicimos para ver los logs en vivo. El modo 0 apaga la radio, para medir la línea base. El 1 es portadora: un barrido por todos los canales, del 0 al 76, cambiando cada 2 milisegundos a máxima potencia —en el display se ve una P. El 2 es suplantación, y en el display se ve una S: forja tramas M bien formadas, con FEC y CRC correctos, que dicen «conejo», cada 20 milisegundos y saltando de canal al mismo ritmo que la defensa. El 3 es Multi: portadora secuencial del canal 1 al 76, de a un canal por paso cada 150 milisegundos, y los displays muestran el número del canal actual. El 4 bloquea un solo canal fijo, el que se elige en la interfaz —por defecto el 76, donde arranca la defensa— y los displays muestran ese canal. El 5 es persecución: escucha hasta sincronizar con el salto de la defensa y pone la portadora en el canal que usan en cada turno. El 6 dibuja un conejo en el espectro con la portadora, canal contra tiempo. Y el 7 es secuestro: manda balizas falsas de sincronía para arrastrar al receptor a un canal y bloquearlo ahí.

Casi todos los modos llevan además un detector intercalado: cada 6 milisegundos se pausan 3 para escuchar en otro canal, en orden aleatorio sin repetir, y la interfaz muestra en qué canal oyó a la defensa. Solo informa: nunca cambia el canal de ataque solo.

Y hay una trampa que nos enseñó la suplantación: si la defensa solo cuenta paquetes, el paquete falso cuenta como bueno —lo medimos: en 6 segundos se colaron 15 y 25 paquetes falsos en cada receptor. Por eso el protocolo exige secuencia y AES: lo que no firmó la defensa, se debería descartar.»

## Diapositiva 8 · La defensa y su enlace — Habla: Nicolás (~1,5 min)

«Los dos nodos de la defensa enlazan en el canal 76 a 250 kbps, con el FHSS compartido: misma semilla, mismo M y mismo tiempo de salto, rendezvous inicial y baliza de sincronía. Ya reportan estadísticas de enlace en vivo —enviados, recibidos, perdidos, correcciones FEC y errores PRBS— visibles en un dashboard web. En el repositorio quedó además un visor de espectro: un waterfall que barre los canales con el detector de portadora del nRF y los pinta en la web; está implementado y probado en compilación, pendiente de flashear en los nodos. La siguiente capa es el AES, que es lo que cierra el hueco de la suplantación: sin cifrado, cualquier paquete con el formato correcto pasa.»

## Diapositiva 9 · Plan y resultados de medición (PDR) — Habla: Nicolás (~1 min)

«La medición tiene cuatro escenarios. A, base: atacante apagado, para tener el PDR de referencia. B, portadora fija en el canal elegido. C, barrido completo persiguiendo el salto. Y D, suplantación, para contar paquetes falsos aceptados. El nodo ya reporta los contadores y los errores PRBS, con eco del par para estimar la pérdida absoluta. La métrica es el PDR: paquetes recibidos sobre paquetes esperados, y la evidencia son los huecos en la secuencia. Ya tenemos una primera medición: sin atacante llegó el 100 % de los mensajes; con portadora fija en su canal, solo ~20 %. La meta del pre-informe es dos mil paquetes por escenario a dos metros.»

## Diapositiva 10 · Demo en vivo — Hablan: Carlos (atacante) y Nicolás (defensa) (~2 min)

Carlos: «Vamos a verlo en vivo. Primero, la base: la defensa transmitiendo sin atacante.»
*(Escenario A: contar paquetes en el RX de Nicolás.)*
Carlos: «Ahora el modo 4, bloqueo del canal 76 —el que eligió la interfaz: miren el display, marca 76 fijo, y el RX pierde paquetes.»
*(El PDR de la defensa cae a ~20 %.)*
Nicolás: «Modo 1, barrido completo: la portadora persigue el salto del enlace.»
Carlos: «Y modo 2, suplantación: cada 20 milisegundos llega una trama M que nadie de la defensa envió, con la palabra conejo adentro. Sin AES, se entrega como mensaje válido: ese es exactamente el hueco que el protocolo viene a cerrar. Y miren el detector: la interfaz muestra en qué canal oye a la defensa sin cambiar el bloqueo solo.»

Antes de la demo: atacante a 1-2 m del RX, modo verificado por serial (`[SUPLANT] inyecta en canal 76: transmitido`) y GUI de logs abierta en http://localhost:8765. Si algo falla, volver al escenario A y mostrar el serial.

## Diapositiva 11 · Riesgos y límites — Habla: Carlos (~1 min)

«Tres límites honestos de este prototipo. Primero, inhibir la banda de 2,4 GHz está regulado: por eso la demo es corta, en recinto cerrado y a baja potencia, y el solape con el WiFi del salón está declarado, no escondido. Segundo, sin desacople la medición se invalida por brownouts, no por el ataque. Y tercero: esto es un FHSS casero, la sincronía depende del reloj del ESP32, no de un oscilador disciplinado como un equipo militar. Lo que estamos demostrando es el concepto y la medición, no un producto.»

## Diapositiva 12 · Avance y cierre — Habla: Nicolás (~40 s)

«Para cerrar: el atacante está hecho y probado en físico, con sus ocho modos, detector intercalado y displays. La defensa ya enlaza con FHSS sincronizado y estadísticas en vivo; el AES y los datos completos por escenario siguen en curso. Y la medición por PDR en los cuatro escenarios es el paso que sigue.

La conclusión en una frase: el FHSS no hace el enlace invulnerable; hace el ataque caro, lento y medible. El código y los documentos están en el repositorio ARES-FHSS. Gracias, quedamos atentos a sus preguntas.»

---

## Hoja de respuestas (por si preguntan)

- **¿Por qué FHSS y no DSSS?** El nRF24L01+ salta de canal por hardware y es barato; DSSS exigiría construir la señal a nivel de chip, fuera del alcance del módulo.
- **¿Por qué M configurable y no 64 canales fijos?** M se configura por web (el ejemplo del nodo es 20): el LFSR escoge M canales de 0 a 124. Subir M sube la ganancia de procesamiento, pero los canales se solapan con WiFi en la banda ISM.
- **¿Por qué ese tiempo de salto?** También es configurable por web; el efecto del T_hop frente al barrido es justo una de las cosas que la medición va a cuantificar.
- **¿El AES no consume mucho?** AES-128 sobre una trama corta son ~2 KB de flash y un tiempo despreciable frente al intervalo de salto.
- **¿Esto es legal/interfiere?** Inhibir es regulado: demo corta, recinto cerrado, potencia mínima necesaria, y se declara el solape con WiFi.
- **¿Qué pasa si el atacante usa PA+LNA real?** Alcance y potencia subirían; por eso el protocolo fija PA_LOW en defensa y la demo es de laboratorio a 2 m.
- **¿Para qué intercalar detección si bloquea?** Para ver en qué canal se están comunicando sin perseguirlo automáticamente: el detector solo informa en la interfaz; cambiar el canal de bloqueo es decisión del operador.
- **¿Por qué el detector visita los canales en orden aleatorio?** Un barrido ordenado puede quedar en fase con el salto de 250 ms de la defensa y perder siempre el mismo canal; la permutación aleatoria sin repetir evita ese punto ciego sistemático.
- **¿El visor de espectro ya corre en los nodos?** Está implementado en el repo (firmware + backend + web) y compila; falta flashear el firmware nuevo en los nodos de la defensa para verlo en vivo.

## Checklist de demo

- [ ] Atacante flasheado, serial a 115200 mostrando el modo (`portadora en canal…` / `[SUPLANT] inyecta en canal…`)
- [ ] Displays visibles: P (portadora) / S (suplantación) / nº de canal (Multi, bloqueo, persecución, secuestro)
- [ ] Defensa en canal 76 contando paquetes (escenario A primero)
- [ ] Atacante a 1-2 m del RX, con sus 2×10 µF + 100 nF junto al nRF
- [ ] Plan B: si el enlace no cae, mostrar el serial y explicar con la secuencia; no improvisar
