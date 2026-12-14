"""Genera ARES-FHSS.pptx (16:9) con python-pptx. Ejecutar desde esta carpeta."""
from pathlib import Path

from pptx import Presentation
from pptx.dml.color import RGBColor
from pptx.enum.shapes import MSO_SHAPE
from pptx.enum.text import PP_ALIGN, MSO_ANCHOR
from pptx.util import Inches, Pt, Emu

HERE = Path(__file__).parent
OUT = HERE / "ARES-FHSS.pptx"
MONTAJE = HERE.parent / "docs" / "montaje-completo.png"

BG = RGBColor(0x0B, 0x12, 0x20)
PANEL = RGBColor(0x13, 0x1E, 0x33)
PANEL2 = RGBColor(0x1B, 0x2B, 0x47)
CYAN = RGBColor(0x22, 0xD3, 0xEE)
GREEN = RGBColor(0x34, 0xD3, 0x99)
RED = RGBColor(0xF8, 0x71, 0x71)
AMBER = RGBColor(0xFB, 0xBF, 0x24)
TEXT = RGBColor(0xE5, 0xE7, 0xEB)
MUTED = RGBColor(0x94, 0xA3, 0xB8)
DARK = RGBColor(0x0B, 0x12, 0x20)
FONT = "Calibri"

prs = Presentation()
prs.slide_width = Inches(13.333)
prs.slide_height = Inches(7.5)
BLANK = prs.slide_layouts[6]
TOTAL = 12


def slide():
    s = prs.slides.add_slide(BLANK)
    s.background.fill.solid()
    s.background.fill.fore_color.rgb = BG
    return s


def rect(s, x, y, w, h, fill=PANEL, line=None, shape=MSO_SHAPE.ROUNDED_RECTANGLE, radius=None):
    sp = s.shapes.add_shape(shape, Inches(x), Inches(y), Inches(w), Inches(h))
    sp.fill.solid()
    sp.fill.fore_color.rgb = fill
    if line is None:
        sp.line.fill.background()
    else:
        sp.line.color.rgb = line
        sp.line.width = Pt(1.25)
    sp.shadow.inherit = False
    if radius is not None:
        try:
            sp.adjustments[0] = radius
        except Exception:
            pass
    return sp


def text(s, x, y, w, h, txt, size=20, bold=False, color=TEXT, align=PP_ALIGN.LEFT,
         anchor=MSO_ANCHOR.TOP, italic=False):
    tb = s.shapes.add_textbox(Inches(x), Inches(y), Inches(w), Inches(h))
    tf = tb.text_frame
    tf.word_wrap = True
    tf.vertical_anchor = anchor
    tf.margin_left = tf.margin_right = Inches(0.05)
    tf.margin_top = tf.margin_bottom = Inches(0.02)
    lines = txt.split("\n")
    for i, ln in enumerate(lines):
        p = tf.paragraphs[0] if i == 0 else tf.add_paragraph()
        p.text = ln
        p.alignment = align
        p.space_after = Pt(4)
        for r in p.runs:
            r.font.name = FONT
            r.font.size = Pt(size)
            r.font.bold = bold
            r.font.italic = italic
            r.font.color.rgb = color
    return tb


def bullets(s, x, y, w, h, items, size=19, gap=10, color=TEXT, bullet_color=CYAN):
    tb = s.shapes.add_textbox(Inches(x), Inches(y), Inches(w), Inches(h))
    tf = tb.text_frame
    tf.word_wrap = True
    for i, it in enumerate(items):
        p = tf.paragraphs[0] if i == 0 else tf.add_paragraph()
        p.space_after = Pt(gap)
        p.line_spacing = 1.08
        r0 = p.add_run()
        r0.text = "▸ "
        r0.font.name = FONT
        r0.font.size = Pt(size)
        r0.font.bold = True
        r0.font.color.rgb = bullet_color
        if isinstance(it, tuple):
            head, rest = it
            r1 = p.add_run()
            r1.text = head + " "
            r1.font.name = FONT
            r1.font.size = Pt(size)
            r1.font.bold = True
            r1.font.color.rgb = color
            r2 = p.add_run()
            r2.text = rest
            r2.font.name = FONT
            r2.font.size = Pt(size)
            r2.font.color.rgb = color
        else:
            r1 = p.add_run()
            r1.text = it
            r1.font.name = FONT
            r1.font.size = Pt(size)
            r1.font.color.rgb = color
    return tb


def header(s, n, kicker, title):
    rect(s, 0, 0, 13.333, 0.12, fill=CYAN, shape=MSO_SHAPE.RECTANGLE)
    text(s, 0.55, 0.28, 9.5, 0.35, kicker.upper(), size=13, bold=True, color=CYAN)
    text(s, 0.55, 0.62, 11.5, 0.75, title, size=32, bold=True)
    text(s, 12.35, 0.3, 0.45, 0.35, str(n), size=14, bold=True, color=MUTED, align=PP_ALIGN.RIGHT)
    text(s, 0.55, 7.08, 8, 0.3, "ARES-FHSS · Teoría de la Información y Sistemas de Comunicación",
         size=11, color=MUTED)


def box_text(s, x, y, w, h, title, body, title_color=CYAN, fill=PANEL):
    rect(s, x, y, w, h, fill=fill, radius=0.06)
    text(s, x + 0.22, y + 0.15, w - 0.44, 0.45, title, size=18, bold=True, color=title_color)
    text(s, x + 0.22, y + 0.62, w - 0.44, h - 0.8, body, size=15.5, color=TEXT)


def arrow(s, x, y, w, color=CYAN):
    sp = s.shapes.add_shape(MSO_SHAPE.RIGHT_ARROW, Inches(x), Inches(y), Inches(w), Inches(0.32))
    sp.fill.solid()
    sp.fill.fore_color.rgb = color
    sp.line.fill.background()
    sp.shadow.inherit = False
    return sp


def table(s, x, y, w, rows, col_w, row_h=0.52, head_fill=PANEL2, size=15):
    nrows, ncols = len(rows), len(rows[0])
    gf = s.shapes.add_table(nrows, ncols, Inches(x), Inches(y), Inches(w), Inches(row_h * nrows))
    tbl = gf.table
    for i, cw in enumerate(col_w):
        tbl.columns[i].width = Inches(cw)
    for r, row in enumerate(rows):
        tbl.rows[r].height = Inches(row_h)
        for c, val in enumerate(row):
            cell = tbl.cell(r, c)
            cell.margin_left = cell.margin_right = Inches(0.09)
            cell.margin_top = cell.margin_bottom = Inches(0.03)
            cell.vertical_anchor = MSO_ANCHOR.MIDDLE
            cell.fill.solid()
            cell.fill.fore_color.rgb = head_fill if r == 0 else PANEL
            tf = cell.text_frame
            tf.word_wrap = True
            p = tf.paragraphs[0]
            p.text = val
            for run in p.runs:
                run.font.name = FONT
                run.font.size = Pt(size)
                run.font.bold = (r == 0)
                run.font.color.rgb = CYAN if r == 0 else TEXT
    return gf


# ---------------------------------------------------------------- 1 Portada
s = slide()
rect(s, 0, 0, 13.333, 7.5, fill=BG, shape=MSO_SHAPE.RECTANGLE)
text(s, 0.7, 0.55, 12, 0.4, "TEORÍA DE LA INFORMACIÓN Y SISTEMAS DE COMUNICACIÓN · 2026-II",
     size=15, bold=True, color=CYAN)
text(s, 0.7, 1.15, 12, 1.3, "ARES-FHSS", size=66, bold=True)
text(s, 0.7, 2.55, 11.8, 0.9, "Sistema de comunicación táctica anti-jamming\npor salto de frecuencia (FHSS)",
     size=27, color=TEXT)
text(s, 0.7, 6.15, 11.8, 0.8, "Carlos Javier Cuervo Baracaldo  ·  Nicolas David Moreno Villanueva\nesp32 + nRF24L01+  ·  github.com/DMV-Nicolas/ARES-FHSS",
     size=16, color=MUTED)
# trazo de saltos de frecuencia
canales = [8, 45, 20, 68, 33, 75, 12, 55, 28, 62, 5, 48]
base_y, hmax = 5.75, 1.35
for i, ch in enumerate(canales):
    h = 0.25 + (ch / 76.0) * hmax
    rect(s, 0.85 + i * 0.98, base_y - h, 0.62, h, fill=CYAN if i % 2 == 0 else GREEN,
         shape=MSO_SHAPE.RECTANGLE)
text(s, 0.85, 5.85, 11.5, 0.3, "2405 MHz + salto + salto + salto ... 2475 MHz", size=13, color=MUTED)

# ---------------------------------------------------------------- 2 Problema
s = slide()
header(s, 2, "El problema", "La banda de 2,4 GHz está saturada")
bullets(s, 0.55, 1.7, 6.9, 4.8, [
    ("Un jammer sencillo", "basta para tumbar un enlace fijo: basta transmitir ruido potente en el único canal usado."),
    ("WiFi, Bluetooth y hornos de microondas", "conviven en 2400-2483,5 MHz; ningún canal está realmente libre."),
    ("Un canal fijo es un blanco fijo:", "el atacante solo tiene que acertar una vez y quedarse ahí."),
    ("Objetivo del proyecto:", "que tumbar el enlace cueste acertar el canal correcto en el instante correcto."),
], size=20)
box_text(s, 7.9, 1.7, 4.9, 2.1, "Enlace fijo",
         "TX en canal 76 fijo\n\nJammer: ruido en el 76 -> PDR = 0",
         title_color=RED)
box_text(s, 7.9, 4.1, 4.9, 2.1, "Enlace FHSS",
         "TX salta 40×/s entre 8 canales\n\nEl jammer debe perseguir el salto",
         title_color=GREEN)

# ---------------------------------------------------------------- 3 Fundamento
s = slide()
header(s, 3, "Fundamento", "FHSS: saltar antes de que te tumben")
bullets(s, 0.55, 1.7, 7.1, 4.9, [
    ("Espectro ensanchado por salto de frecuencia:", "emisor y receptor comparten una secuencia pseudoaleatoria y cambian de canal juntos, decenas de veces por segundo."),
    ("Sin la secuencia, el atacante no sabe dónde escuchar:", "solo puede bloquear todo el ancho de banda (caro) o perseguir el salto (lento)."),
    ("Sincronia sin canal de control:", "rendezvous inicial explorando la secuencia y correccion de deriva con cada trama valida."),
], size=19)
rect(s, 8.1, 1.7, 4.7, 2.5, fill=PANEL2, radius=0.07)
text(s, 8.4, 1.95, 4.1, 0.4, "GANANCIA DE PROCESAMIENTO", size=13, bold=True, color=CYAN)
text(s, 8.4, 2.4, 4.1, 0.7, "Gp = 10 · log₁₀(M)", size=32, bold=True)
text(s, 8.4, 3.25, 4.1, 0.8, "M = 64 canales → Gp ≈ 18,06 dB\nProb. de colisión ≈ 1/64 ≈ 1,56 %", size=16, color=TEXT)
box_text(s, 8.1, 4.5, 4.7, 1.8, "La idea en una frase",
         "No hacemos el enlace invulnerable: hacemos el ataque caro, lento y detectable.",
         title_color=AMBER)

# ---------------------------------------------------------------- 4 Arquitectura
s = slide()
header(s, 4, "Arquitectura", "Tres nodos, dos roles")
box_text(s, 0.55, 2.1, 3.5, 1.9, "TX · Defensa",
         "ESP32 DevKit V1\nnRF24L01+ · PA_LOW\nEnvía con secuencia", title_color=GREEN)
arrow(s, 4.15, 2.85, 1.1, GREEN)
box_text(s, 5.35, 2.1, 3.5, 1.9, "RX · Defensa",
         "ESP32 DevKit V1\nnRF24L01+ · PA_LOW\nCuenta paquetes y huecos", title_color=GREEN)
sp = s.shapes.add_shape(MSO_SHAPE.LEFT_ARROW, Inches(5.9), Inches(4.35), Inches(3.0), Inches(0.32))
sp.fill.solid(); sp.fill.fore_color.rgb = RED; sp.line.fill.background(); sp.shadow.inherit = False
text(s, 5.5, 4.82, 3.2, 0.35, "ataque sobre el enlace", size=14, color=MUTED, align=PP_ALIGN.CENTER)
box_text(s, 9.45, 2.1, 3.35, 1.9, "Atacante (Carlos)",
         "ESP32-S3 N16R8\nnRF24L01+ · PA_MAX\nPortadora · Suplantación · Multi · Secuestro",
         title_color=RED)
text(s, 9.45, 4.15, 3.35, 0.6, "⚡ ruido que persigue el salto", size=16, bold=True, color=RED)
bullets(s, 0.55, 5.35, 12.2, 1.5, [
    ("Separación de roles:", "la defensa la construye Nicolás; el atacante es nuestro banco de pruebas."),
    ("Mismo hardware en los tres nodos", "(ESP32 + nRF24L01+): barato, reproducible y suficiente a 2 m de demo."),
], size=17)

# ---------------------------------------------------------------- 5 Hardware
s = slide()
header(s, 5, "Hardware real", "Montaje y puntos críticos")
table(s, 0.55, 1.65, 7.4, [
    ["Componente", "Detalle"],
    ["Atacante", "ESP32-S3 DevKitC-1 N16R8 + nRF24L01+ estándar (antena PCB, sin PA+LNA)"],
    ["Defensa", "2 × ESP32 DevKit V1 + nRF24L01+ estándar"],
    ["Desacople", "2 × 10 µF + 1 × 100 nF junto al módulo nRF"],
    ["Alimentación", "3,3 V SIEMPRE (nunca 5 V); cables cortos; GND común"],
    ["Display", "2 × 5161BS (decenas y unidades), resistencias de 100 Ω"],
    ["SPI del S3", "SCK=12 · MISO=13 · MOSI=21 · CSN=40 · CE=39"],
], col_w=[1.9, 5.5], row_h=0.56, size=14.5)
# Hueco para la foto del montaje (la toma Carlos; no se incrusta ninguna otra)
rect(s, 8.35, 1.6, 4.4, 3.3, fill=PANEL, radius=0.04)
text(s, 8.5, 3.15, 4.1, 0.4, "Foto del montaje — pendiente", size=16, bold=True,
     color=MUTED, align=PP_ALIGN.CENTER)
text(s, 8.5, 3.6, 4.1, 0.4, "(la agrega Carlos)", size=13,
     color=MUTED, align=PP_ALIGN.CENTER)
box_text(s, 8.35, 5.5, 4.4, 1.35, "El error clásico",
         "nRF sin desacople = brownout en cada TX: begin() falla o lee 0xFF.",
         title_color=AMBER)

# ---------------------------------------------------------------- 6 Protocolo
s = slide()
header(s, 6, "Protocolo ARES", "Lo acordado para el enlace")
table(s, 0.55, 1.65, 7.2, [
    ["Campo", "Función"],
    ["SYNC_ID", "Filtro de red: descarta ruido que no es de esta red"],
    ["SEQ_NUM", "Cuantificación exacta de pérdidas (PDR)"],
    ["HOP_IDX", "Verificación/corrección de la alineación TX-RX"],
    ["PAYLOAD", "Texto táctico o secuencia PRBS (benchmark de BER)"],
    ["FEC/CRC", "Corrección de errores Hamming + detección CRC"],
], col_w=[1.9, 5.3], row_h=0.52, size=15)
text(s, 0.55, 5.15, 7.2, 0.4, "Trama de radio con FEC + CRC en cada paquete", size=14,
     bold=True, color=MUTED)
bullets(s, 8.15, 1.7, 4.65, 4.9, [
    ("LFSR de 16 bits", "con semilla compartida: escoge M canales de 0 a 124."),
    ("M y T_hop configurables", "por web; arranque en canal 76 a 250 kbps."),
    ("Rendezvous sin canal de control:", "explora la secuencia y corrige deriva por trama."),
    ("El nRF NO cifra:", "solo CRC y data whitening; el AES es la capa siguiente."),
], size=17)

# ---------------------------------------------------------------- 7 Atacante
s = slide()
header(s, 7, "Firmware del atacante", "Ocho modos, dos displays que los cuentan")
table(s, 0.55, 1.6, 12.2, [
    ["Modo (tecla/serial)", "Qué hace", "Display"],
    ["0 · Apagado", "Radio en powerDown: línea base para medir", "—"],
    ["1 · Portadora", "Barrido 0-76 cada 2 ms con PA_MAX", "P"],
    ["2 · Suplantación", "Tramas M válidas «conejo» cada 20 ms siguiendo su salto (NODO1)", "S"],
    ["3 · Multi", "Portadora secuencial 1→76, 150 ms por canal", "nº de canal"],
    ["4 · Bloqueo de canal", "Portadora fija en el canal elegido por GUI (defecto 76)", "canal bloqueado"],
    ["5 · Persecución", "Sincroniza con su salto y pone portadora en su canal (250 ms)", "canal actual"],
    ["6 · Dibujo", "Pinta la foto del conejo en el espectro: canales 0-99, 8 ms/píxel", "—"],
    ["7 · Secuestro", "Balizas S falsas (índice 0) + portadora en el 80: los arrastra y bloquea", "80"],
], col_w=[3.2, 6.6, 2.4], row_h=0.46, size=14)
box_text(s, 0.55, 5.92, 6.0, 1.45, "Selección de modo + detector",
         "B1, teclas 0-7 o la GUI web.\nDetector intercalado (modos 1-5 y 7): informa, no cambia el ataque.",
         title_color=CYAN)
box_text(s, 6.8, 5.92, 6.0, 1.45, "La suplantación, en serio",
         "Tramas M bien formadas (FEC+CRC) que el RX entrega como mensajes.\nSin AES no hay forma de distinguirlas.",
         title_color=AMBER)

# ---------------------------------------------------------------- 8 Defensa
s = slide()
header(s, 8, "La defensa", "El enlace de la defensa")
bullets(s, 0.55, 1.7, 7.3, 4.6, [
    ("TX/RX enlazados", "en canal 76 a 250 kbps, con Auto-ACK igual en ambos extremos."),
    ("FHSS compartido:", "misma semilla, mismo M y T_hop; rendezvous + baliza de sincronía."),
    ("Estadísticas en vivo:", "contadores tx/rx/lost con eco del par y errores PRBS, en dashboard web."),
    ("Espectro en el repo:", "waterfall por barrido RPD del nRF en su web; pendiente de flashear en los nodos."),
], size=19)
box_text(s, 8.25, 1.7, 4.55, 2.15, "Criterio de aceptación",
         "PDR medido por escenario en la siguiente diapositiva: la evidencia es la secuencia de paquetes.",
         title_color=GREEN)
box_text(s, 8.25, 4.05, 4.55, 2.15, "Dato de montaje",
         "Antena PCB estándar (sin PA+LNA): de sobra a 2 m y consume poco; el alcance no es el cuello de botella, la sincronía sí.",
         title_color=CYAN)

# ---------------------------------------------------------------- 9 Medición
s = slide()
header(s, 9, "Resultados de medición", "Lo medido el 14/12 (PDR del emisor)")
table(s, 0.55, 1.65, 12.2, [
    ["Escenario", "PDR emisor", "Calidad (BER)"],
    ["Sin ataque · canal fijo", "100 % (1020 enviados)", "FEC 5,8×10⁻⁶ · PRBS 0"],
    ["Sin ataque · FHSS", "91 % (100)", "PRBS 2,1×10⁻³"],
    ["Portadora fija → canal fijo", "11 % (1002)", "PRBS 3,2×10⁻⁵"],
    ["Portadora fija → FHSS", "86 % (101)", "FEC 2,1×10⁻⁴ · PRBS 0"],
    ["Barrido 0-76 → canal fijo", "90 % (1026)", "PRBS 2,3×10⁻⁵"],
    ["Barrido 0-76 → FHSS", "71 % (103)", "PRBS 4,7×10⁻⁴"],
], col_w=[4.6, 3.4, 4.2], row_h=0.52, size=15)
bullets(s, 0.55, 5.5, 12.2, 1.7, [
    ("Lectura:", "contra portadora fija, el FHSS sube el PDR de 11 % a 86 %. El barrido es el ataque que más le cuesta: 71 %."),
    ("Meta del pre-informe:", "2000 paquetes por escenario a 2 m; los huecos de secuencia son la evidencia."),
], size=16.5)

# ---------------------------------------------------------------- 10 Demo
s = slide()
header(s, 10, "Demo en vivo", "Guion de 2 minutos")
bullets(s, 0.55, 1.7, 7.4, 4.9, [
    ("1. Base:", "defensa enviando; el RX cuenta sin pérdidas (escenario A)."),
    ("2. Modo 4:", "bloqueo del canal 76: el display muestra 76 y el PDR se desploma (medido: 11 % en canal fijo)."),
    ("3. Modo 1:", "barrido completo: la portadora persigue el salto y el PDR se desploma."),
    ("4. Modo 2:", "suplantación — y la discusión: sin AES, este paquete falso se entrega como bueno."),
], size=19)
box_text(s, 8.35, 1.7, 4.45, 2.3, "Antes de la demo",
         "Defensa contando en el canal 76 (escenario A).\nAtacante a 1-2 m del RX.\nSerial confirmando el modo antes de atacar.",
         title_color=AMBER)
box_text(s, 8.35, 4.2, 4.45, 2.0, "Verificación al vuelo",
         "Serial del atacante: «[SUPLANT] inyecta en canal 76: transmitido», ~50/s.\nDisplay: S = suplantación · P = portadora · nº = canal.",
         title_color=CYAN)

# ---------------------------------------------------------------- 11 Riesgos
s = slide()
header(s, 11, "Riesgos y límites", "Lo que también hay que decir")
bullets(s, 0.55, 1.7, 12.2, 4.9, [
    ("Regulado:", "inhibir 2,4 GHz afecta WiFi/Bluetooth del entorno. Demo en recinto cerrado, potencia baja y segundos, no minutos."),
    ("Efecto colateral declarado:", "los canales se solapan con WiFi a propósito: degradar el WiFi del salón es exactamente lo que se está demostrando."),
    ("Brownouts del nRF:", "sin desacople suficiente, los registros se desconfiguran en cada TX y la medición queda invalidada."),
    ("Límite del prototipo:", "FHSS casero ≠ radio militar: aquí manda el reloj del ESP32, no un oscilador disciplinado."),
], size=19)

# ---------------------------------------------------------------- 12 Cierre
s = slide()
header(s, 12, "Avance y cierre", "Dónde estamos, qué falta")
table(s, 0.55, 1.7, 7.6, [
    ["Pieza", "Estado"],
    ["Atacante (8 modos + detector + displays)", "Hecho y probado en físico"],
    ["Enlace defensa TX-RX", "Rendezvous en 76; bench PRBS saltando, visto por RF"],
    ["Salto sincronizado + LFSR", "Hecho: rendezvous + configuración por web"],
    ["AES-128", "Pendiente (cierra el hueco de la suplantación)"],
    ["Medición PDR", "Portadora: fijo 11 % → FHSS 86 %. Barrido: FHSS 71 %"],
], col_w=[3.6, 4.0], row_h=0.56, size=15)
box_text(s, 8.55, 1.7, 4.25, 2.3, "Conclusión",
         "Con FHSS el enlace no se vuelve invulnerable.\nTumbarlo sale más caro, lleva más tiempo y queda medible.",
         title_color=GREEN)
box_text(s, 8.55, 4.2, 4.25, 2.0, "Preguntas",
         "github.com/DMV-Nicolas/ARES-FHSS\n¡Gracias!",
         title_color=CYAN)
text(s, 0.55, 6.35, 7.6, 0.5, "Fuentes: pre-informe y docs del repo ARES-FHSS · firmware/src/ares_atacante",
     size=13, color=MUTED)

# El guion de exposicion va APARTE (docs/guion-exposicion.md), no embebido
# como notas en el PPTX.
prs.save(OUT)
print("OK", OUT, OUT.stat().st_size, "bytes,", len(prs.slides.__iter__.__self__._sldIdLst), "slides")
