# PACKMARE en Ember: estado

**Hecho: el Día 1.** Título, contrato con firma, pasillo, sala 01, cuota de cinco cajas correctas, tres sustos, tu caja en la repisa y el informe. Español e inglés. Guarda después de cada caja.

**Falta:** los días 2 a 7, las demás salas y monstruos, incinerador, rayos X, linterna, finales y Turno Infinito.

## La historia
A la Planta 04 llegan los paquetes que nunca llegaron. El registro de entrega ya está escrito y el trabajo es hacerlo verdad: intacto, mojado, quemado o aplastado. El pago, después de siete turnos, es la caja con tu nombre. Cada discrepancia agrega un turno. El inspector anterior dejó notas pegadas en la sala: los cinco pasos y una regla, no abrir las cajas.

## El Día 1, caja por caja
| Caja | Registro | Para qué está |
|---|---|---|
| KV-0411, oso | Intacto | La de práctica: agarrar, pesar, escanear, leer, mandar |
| KV-0412, jarrón | Aplastado | El mazo |
| KV-0413, suéter | Intacto | Pesa de más. **Susto 1:** el frasco. Hay que abrirla sin que se note |
| KV-0414, muñeca | Quemado | **Susto 2:** apagón, se va de la caja y hay que buscarla |
| KV-0415, carta | Mojado | **Susto 3:** golpean la puerta roja. Se cierra con el volante o se deja pasar |

Si te equivocás llegan dos cajas de repuesto y después otras al azar, sin sustos. La cuota de cada día está en `quotas` (5, 7, 9, 11, 13, 15, 17). La radio, el casete y el despertador salieron del Día 1 y esperan en `data/day2.json`.

## Reglas que se ven
- Una caja abierta deja rastro: hay que tapar al menos tres cuartos del corte con cinta. La cinta se pega en cualquier superficie, manteniendo el clic y arrastrando.
- Lo de adentro también se quema, se moja y se rompe. Si el registro dice intacto, cuenta como error.

## Archivos
| Archivo | Qué tiene |
|---|---|
| `data/day1.json` | Las cajas, la cuota, el relleno de cada una, el tiempo de la puerta y dónde se asoma el monstruo |
| `data/texts.json` | Todos los textos en español e inglés (las mismas claves en los dos) |
| `data/hands.json` | Cómo agarran las manos, leído de los clips. Lo escribe `tools/packmare_hands.py` |
| `data/dev.json` | Si existe, F8 abre los saltos de prueba. **Borralo antes de publicar** |
| `scripts/packmare.lua` | Une todo: estados, la mirada, las teclas, el título |
| `scripts/hands.lua` | La cabeza y los brazos: cada mano va a un lugar y el brazo la sigue |
| `scripts/items.lua` | Cajas, relleno, objetos, cinta, fuego y herramientas |
| `scripts/shift.lua` | El turno: cinta transportadora, pasos, muñeca, puerta y final |
| `scripts/screens.lua` | Etiquetas, notas, computadora, báscula, textos y menús |
| `scripts/test.lua` | El jugador automático |

## Cómo seguir
1. `python3 tools/build_packmare_level.py <carpeta con Modelos, Opciones, Ember>` arma `levels/planta.scene.json`. Para más salas, agregalas en `ROOMS`.
2. `python3 tools/import_packmare.py <carpeta>` copia solo los modelos, texturas y sonidos que se mencionan, y pone madera nítida en la mesa.
3. Prueba automática: poné `{"stop":"none"}` en `saves/autotest.data.json` y abrí el juego. Juega el día entero y escribe `TEST ...` en el registro. Con `--skip 8999 --frames 9000` no dibuja y tarda menos de un minuto.

F8 = saltos de prueba. F10 = FPS, RAM y memoria de texturas.

El arte y el audio son de Julio y no están en el repositorio. Las voces son las provisionales de Windows: hay que grabarlas con una persona.
