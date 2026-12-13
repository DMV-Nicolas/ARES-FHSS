# Contexto del Proyecto

Sistema de comunicación táctica anti-jamming mediante FHSS (salto de frecuencia pseudoaleatorio) entre dos módulos ESP32 + nRF24L01+, para la materia Teoría de la Información y Sistemas de Comunicaciones.

**Estado actual:** el nodo de comunicación v1 (`communication-node/`) quedó implementado a las apuradas y sirve como referencia de lo aprendido; el desarrollo activo es la **v2** (`communication-node-v2/`), más simple y sólida, con foco en rehacer bien el rendezvous/sincronización.

## Alcance de este backlog
- Comunicación y FHSS entre los **2 módulos transceptores** (TX/RX simétricos: cada uno escucha continuamente y puede transmitir).
- El **nodo atacante (jammer)** lo implementa un compañero: queda fuera de este backlog.

## Arquitectura elegida
- **2 instancias** de backend + web, una por transceptor, cada una en un puerto distinto (ej. 8000 y 8001).
- Cada instancia habla por **puerto serial** con su módulo ESP32.

## Stack
- Backend: **Python + Django** (con **Django Channels** para el WebSocket de métricas en vivo) + **pyserial**.
- Frontend: HTML/JS servido por cada backend.

## Decisiones caras de cambiar
Ninguna (no aplica multi-tenant, permisos/roles, offline/sync, multi-idioma/moneda).

## Documentación
- Pre-informe del proyecto: `docs/Pre-informe de Proyecto - Sistema de Comunicación Táctica Anti-Jamming FHSS.md`
- Backlog de historias de usuario: `docs/backlog.md`

## Convenciones
- Código y comentarios en inglés; textos de UI en español; mensajes de la API en inglés.
- En los nRF24L01+ clonados, EN_AA debe coincidir en ambos extremos (hallazgo de banco: un TX con Auto-ACK desactivado no es recibido por un receptor con EN_AA=1).
