# PACKMARE en Ember: estado

**Hecho: el Día 1.** Título, contrato con firma, pasillo, sala 01, cuota de diez cajas correctas, la puerta roja, tu caja en la repisa y el informe. Español e inglés. Guarda después de cada caja.

**Falta:** los días 2 a 7, las demás salas y monstruos, incinerador, rayos X, linterna, finales y Turno Infinito.

## La historia
A la Planta 04 llegan los paquetes que nunca llegaron. El registro de entrega ya está escrito y el trabajo es hacerlo verdad: intacto, mojado, quemado o aplastado. El pago, después de siete turnos, es la caja con tu nombre. Cada discrepancia agrega un turno. Lo que viene en las cajas dice quién las espera, y vos decidís si obedecés.

El Destinatario viene por un paquete concreto. Podés sellar la puerta o dejarlo pasar. No castiga errores: solo mata si te ponés en su camino o si no soltás su caja.

## Archivos
| Archivo | Qué tiene |
|---|---|
| `data/day1.json` | Las diez cajas, la cuota, el tiempo de la puerta, el casete y dónde se asoma el monstruo |
| `data/texts.json` | Todos los textos en español e inglés (las mismas claves en los dos) |
| `data/dev.json` | Si existe, F8 abre los saltos de prueba. **Borralo antes de publicar** |
| `scripts/packmare.lua` | Une todo: estados, la mirada, las teclas, el título |
| `scripts/hands.lua` | La cabeza, los brazos y cómo se sostiene cada cosa |
| `scripts/items.lua` | Cajas, objetos y herramientas |
| `scripts/shift.lua` | El turno: cinta, cortina, objetivos, veredicto, el Destinatario y el final |
| `scripts/screens.lua` | Etiquetas, computadora, báscula, textos y menús |
| `scripts/test.lua` | El jugador automático |

## Cómo seguir
1. `python3 tools/build_packmare_level.py <carpeta con Modelos, Opciones, Ember>` arma `levels/planta.scene.json`. Para más salas, agregalas en `ROOMS`.
2. `python3 tools/import_packmare.py <carpeta>` copia solo los modelos, texturas y sonidos que se mencionan, y pone madera nítida en la mesa.
3. Prueba automática: poné `{"stop":"none"}` en `saves/autotest.data.json` y abrí el juego. Juega el día entero y escribe `TEST ...` en el registro.

F8 = saltos de prueba. F10 = FPS, RAM y memoria de texturas.

El arte y el audio son de Julio y no están en el repositorio. Las voces son las provisionales de Windows: hay que grabarlas con una persona.
