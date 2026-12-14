# Guion de exposición — ARES-FHSS

Presentación: `ARES-FHSS.pptx` (12 diapositivas). Este guion va **aparte** del PPTX (sin notas embebidas) en `docs/guion-exposicion.md`.
Duración objetivo: ~11 min de exposición + ~2 min de demo en vivo
Reparto por autoría: **Carlos hizo el atacante** (diapositivas 5, 7 y su parte de la 10–11) · **Nicolás hizo la defensa** (diapositivas 3, 4, 6, 8, 9 y 12). Cada sección indica número de diapositiva, tema y hablante.

> Convención: lo que va entre comillas es lo que se dice. Al final, hoja de respuestas por si preguntan.

---

## Diapositiva 1 · Portada — Habla: Carlos (~40 s)

«Buenos días. Somos Carlos y Nicolás. Hicimos ARES-FHSS, un enlace con salto de frecuencia pensado para que sea difícil tumbarlo con interferencia. No les vamos a decir que es invulnerable, porque no lo es. La idea es otra: que atacar cueste más trabajo y que podamos medir cuánto cuesta.»

Transición: «Primero, por qué hace falta.»

## Diapositiva 2 · El problema — Habla: Carlos (~1 min)

«La banda de 2,4 GHz está llena: WiFi, Bluetooth, microondas. Ningún canal está libre de verdad. Y hay un problema más serio: un jammer simple que meta ruido en un solo canal tumba cualquier enlace que se quede quieto ahí. El atacante no tiene que hacer mucho, solo acertar el canal y quedarse. Nosotros queríamos que para tumbar el enlace hubiera que acertar el canal y además el momento exacto.»

## Diapositiva 3 · Fundamento FHSS — Habla: Nicolás (~1,5 min)

«La respuesta clásica es saltar de frecuencia: el emisor y el receptor comparten una secuencia pseudoaleatoria y van cambiando de canal juntos, decenas de veces por segundo. Si no conoces la secuencia, no sabes dónde va a estar el enlace al siguiente salto. Te queda bloquear todo el ancho de banda, que sale caro, o perseguir el salto, que es lento.

¿Y cuánto ganamos con eso? La ganancia de procesamiento es diez veces el logaritmo de la cantidad de canales: con 64 canales serían unos 18 dB, y la probabilidad de colisión bajaría a cerca de 1,5 %. En la práctica usamos un LFSR de 16 bits que escoge M canales de 0 a 124; M y el tiempo de salto se configuran por web. Y ojo: no hay canal de control. Los nodos se encuentran explorando la secuencia y corrigen la deriva con cada trama válida que reciben.»

## Diapositiva 4 · Arquitectura: TX/RX y atacante — Hablan: Nicolás (defensa) y Carlos (atacante) (~1 min)

«Hay tres equipos y dos papeles. La defensa son dos ESP32 con nRF24: uno manda y el otro recibe y cuenta paquetes. El tercero es el atacante, que no hace parte del enlace en absoluto: lo construimos para intentar romperlo, con portadora, barrido e inyección de paquetes. Los separamos a propósito. Primero teníamos que tener un atacante serio para poder medir qué tan bien se defiende esto.»

## Diapositiva 5 · Hardware real — Habla: Carlos (montaje del atacante) (~1,5 min)

«Esto es lo que hay físicamente sobre la mesa. El atacante es un ESP32-S3 con un nRF24L01+ estándar, de antena PCB integrada: no es la versión PA+LNA con antena externa, porque a dos metros de demo no hace falta y consume mucho más. La defensa usa dos DevKit V1 con el mismo módulo.

El punto crítico, y lo aprendimos por las malas, es la alimentación: el nRF come de 3,3 voltios siempre — nunca 5 — y lleva sus condensadores de desacople pegados al módulo: dos de 10 microfaradios y uno cerámico de 100 nanofaradios. Sin desacople, cada transmisión le provoca una caída de tensión, se le desconfiguran los registros y la medición queda invalidada. También lleva dos displays de 7 segmentos —decenas y unidades— que muestran el canal y el modo del ataque, con resistencias de 100 ohmios, que van a ver en la demo.»

## Diapositiva 6 · Protocolo ARES — Habla: Nicolás (~1,5 min)

«La trama que acordamos lleva identificador de sincronía, número de secuencia, índice de salto, el payload —texto o PRBS para medir BER— y FEC con CRC en cada paquete. La secuencia es la clave de todo lo que sigue: es lo que nos permite contar huecos.

«Sobre la radio: los nodos arrancan en el canal 76 a 250 kbps, con el ACK igual en los dos extremos, y el salto se configura por web. Cada 8 saltos hay una baliza de sincronía. Y algo que se suele asumir mal: el nRF24 no cifra nada, solo pone CRC. El AES sería la capa siguiente. No lo damos por hecho.»

## Diapositiva 7 · El atacante y sus modos — Habla: Carlos (~2 min, enseñar el equipo)

«Este es el atacante. Tiene ocho modos y se cambia con el botón B1, con las teclas del 0 al 7 por serial o con botones en una interfaz web donde vemos los logs en vivo. El 0 apaga la radio; sirve para medir la línea base. El 1 es portadora: barre del canal 0 al 76 cambiando cada 2 milisegundos a máxima potencia, y en el display se ve una P. El 2 es suplantación, en el display una S: forja tramas M bien formadas, con FEC y CRC correctos, que dicen «conejo». Las manda cada 20 milisegundos saltando de canal al ritmo de la defensa. El 3, Multi, va de a un canal por paso del 1 al 76, 150 milisegundos en cada uno, y los displays muestran el número. El 4 bloquea un canal fijo, el que se elige en la interfaz; por defecto el 76, que es donde arranca la defensa. El 5 persigue: escucha hasta sincronizar con el salto de ellos y pone la portadora en el canal que están usando en cada turno. El 6 dibuja un conejo en el espectro, canal contra tiempo. Y el 7 secuestra: manda balizas falsas de sincronía para arrastrar al receptor a un canal y bloquearlo ahí.

Casi todos llevan además un detector metido entre el ataque: cada 6 milisegundos frena 3 para escuchar en otro canal, en orden aleatorio y sin repetir, y la interfaz muestra en cuál oyó a la defensa. El detector solo informa. Nunca cambia el canal de ataque por su cuenta.

La suplantación nos enseñó algo incómodo: si la defensa solo cuenta paquetes, el falso cuenta como bueno. Lo medimos. En 6 segundos entraron 15 paquetes falsos en un receptor y 25 en el otro. Por eso el protocolo pide secuencia y AES: lo que no firmó la defensa debería descartarse.»

## Diapositiva 8 · La defensa y su enlace — Habla: Nicolás (~1,5 min)

«Los dos nodos de la defensa enlazan en el canal 76 a 250 kbps. Comparten semilla, M y tiempo de salto; se encuentran con el rendezvous y se mantienen con la baliza de sincronía. Y ya reportan estadísticas en vivo en un dashboard: enviados, recibidos, perdidos, correcciones FEC y errores PRBS. En el repositorio quedó también un visor de espectro, un waterfall que barre los canales con el detector de portadora del nRF y los pinta en la web. Compila, pero falta flashearlo en los nodos para verlo en vivo. Lo que sigue es el AES. Ese hueco, el de la suplantación, es justo el que queremos cerrar: sin cifrado, cualquier paquete bien formado pasa.»

## Diapositiva 9 · Resultados de medición (PDR) — Habla: Nicolás (~1 min)

«Esto ya lo medimos, el 14. Sin atacar, en canal fijo el PDR fue del 100 %, con 1020 enviados y ninguno perdido. Con FHSS y sin atacante bajó un poco: 91 % de 100. Ahí ya se ve el costo de sincronizar. Ahora ataquen: con portadora fija en el canal de la defensa, el canal fijo se cae al 11 % de 1002 enviados. El FHSS, con el mismo ataque, aguanta en 86 %. Y con barrido completo moviéndose por todos los canales cada 2 milisegundos, el canal fijo casi ni se entera, 90 %, pero el FHSS baja al 71 %, que es el escenario que más nos cuesta. El BER acompaña: en PRBS anduvo entre 0 y 4,7 por diez a la menos cuatro según el escenario. La meta del pre-informe son dos mil paquetes por escenario a dos metros; esto fue la primera tanda.»

## Diapositiva 10 · Demo en vivo — Hablan: Carlos (atacante) y Nicolás (defensa) (~2 min)

Carlos: «Vamos a verlo en vivo. Primero, la base: la defensa transmitiendo sin atacante.»
*(Escenario A: contar paquetes en el RX de Nicolás.)*
Carlos: «Ahora el modo 4, bloqueo del canal 76 —el que eligió la interfaz: miren el display, marca 76 fijo, y el RX pierde paquetes.»
*(El PDR en canal fijo cae al 11 % medido; en FHSS aguantó en 86 % con el mismo ataque.)*
Nicolás: «Modo 1, barrido completo: la portadora persigue el salto del enlace.»
Carlos: «Y modo 2, suplantación: cada 20 milisegundos llega una trama M que nadie de la defensa envió, con la palabra conejo adentro. Sin AES, se entrega como mensaje válido: ese es exactamente el hueco que el protocolo viene a cerrar. Y miren el detector: la interfaz muestra en qué canal oye a la defensa sin cambiar el bloqueo solo.»

Antes de la demo: atacante a 1-2 m del RX, modo verificado por serial (`[SUPLANT] inyecta en canal 76: transmitido`) y GUI de logs abierta en http://localhost:8765. Si algo falla, volver al escenario A y mostrar el serial.

## Diapositiva 11 · Riesgos y límites — Habla: Carlos (~1 min)

«Hay tres límites que queremos decir con honestidad. Inhibir la banda de 2,4 GHz está regulado, así que la demo es corta, en un recinto cerrado y a baja potencia. El solape con el WiFi del salón está declarado desde el principio, no lo escondemos. Después, sin desacople la medición se invalida por brownouts, no porque el ataque funcione mejor de lo que es. Y esto es un FHSS casero: la sincronía depende del reloj del ESP32, no de un oscilador disciplinado como el de un equipo militar. Lo que vinimos a mostrar es el concepto y la medición. Nada más.»

## Diapositiva 12 · Avance y cierre — Habla: Nicolás (~40 s)

«Para cerrar: el atacante está hecho y probado en físico, con sus ocho modos, detector intercalado y displays. La defensa ya enlaza con FHSS sincronizado y estadísticas en vivo, y ya tenemos la primera medición: contra portadora fija, el fijo se cae al 11 % y el FHSS aguanta en 86 %; el barrido lo deja en 71 %. El AES sigue pendiente, y completar los dos mil paquetes por escenario también.

La conclusión en una frase: con FHSS el enlace no se vuelve invulnerable. Tumbarlo sale más caro, lleva más tiempo, y queda medible. Eso era lo que queríamos demostrar. El código y los documentos están en el repositorio ARES-FHSS. Gracias, quedamos atentos a sus preguntas.»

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
