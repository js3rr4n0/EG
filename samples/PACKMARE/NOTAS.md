# PACKMARE en Ember: estado

**Hecho:** Noche 1 (pasillo, sala 01, oficina): 5 paquetes, pesar, escanear, manifiesto en la terminal, cúter, abrir, cinta, sellos, caja musical, golpes en la puerta roja, alerta, muerte, guardado por paquete, título, pausa, informe, secreto LOG_1984 (Casete 1), español e inglés.

**Falta:** noches 2 a 7, salas 03 a 06 y Núcleo, los demás monstruos, incinerador, rayos X, desvío, linterna, finales, archivo, Turno Infinito.

## Cómo seguir
1. `python3 tools/build_packmare_level.py <carpeta con Modelos, Opciones, Ember>`: arma `levels/planta.scene.json`. Para más salas, agregarlas en `ROOMS` (el origen de cada sala está en `Opciones/Planta_plano.json`; Ember = x, -y).
2. `python3 tools/import_packmare.py <carpeta>`: copia solo los modelos, texturas y sonidos que se mencionan.
3. `scripts/packmare.lua`: las reglas. `data/nights.json`: paquetes y números. `data/texts.json`: textos.
4. Prueba sola: `saves/autotest.data.json` con `{"from": 1}` y correr el juego. El robot juega la noche y escribe `AUTOTEST ...` en el registro.

F9 = saltos de prueba. F10 = FPS, RAM y memoria de texturas.
El arte y el audio son de Julio y no están en el repositorio.
