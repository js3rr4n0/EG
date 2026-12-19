<p align="right"><a href="README.md">English</a> | <b>Español</b></p>

# The Lake That Remembers

Una aventura completa hecha con el motor Ember para mostrar lo que puede hacer. Se termina en 20 a 40 minutos, y cada parte se puede abrir y cambiar en el editor.

Hace mucho, el pueblo de Ashmere quedó bajo un lago. Despiertas en su orilla con niebla y una pala. Maren, una anciana acampada junto al agua, te cuenta que el lago guarda los recuerdos del pueblo enterrados a lo largo de la orilla. Desentiérralos, pelea con los muertos ahogados, baja a la cripta y luego toca la campana del santuario al amanecer.

## Cómo se juega

| Tecla | Qué hace |
|---|---|
| WASD | caminar (Shift para correr) |
| Ratón | mirar alrededor |
| Clic izquierdo | golpe de pala |
| Clic derecho | golpe fuerte: alcanza a todo lo que te rodea y gasta aguante |
| F | patada: empuja y puede aturdir |
| E | cavar, hablar, recoger, usar |
| Tab | fijar a un enemigo |
| I / J | bolsa / diario |
| Esc | menú, opciones y guardar |

También funciona con mando.

## Qué pasa

1. **Habla con Maren junto al fuego.** Te da la misión principal y dos secundarias.
2. **Encuentra las cuatro piedras de memoria.** Están enterradas en la casa vieja, al pie del muelle, bajo el árbol muerto de la colina y en la cripta. La tierra blanda brilla un poco donde hay algo enterrado. Cada piedra muestra un recuerdo de Ashmere.
3. **La llave del guardián** (secundaria). La cripta está cerrada. Desentierra la tumba del guardián en el cementerio: ahí está la llave, y también dos esqueletos que despiertan.
4. **Un amuleto de huesos** (secundaria). Llévale a Maren cinco huesos viejos de los esqueletos y te hará un amuleto. Póntelo en el cuello y el frío de la cripta no te alcanza. Después puedes hacer más en la fogata.
5. **La cripta.** Baja las escaleras, tira de la palanca que levanta la reja y enfréntate al Guardián. A media vida llama a los muertos para que lo ayuden. Él tiene la última piedra.
6. **El santuario.** Coloca las cuatro piedras al final del muelle. Suenan las campanas, se levanta la niebla y la historia termina.

De noche los ahogados salen del agua y el cementerio se llena de muertos inquietos. De día el lago está en calma y solo se oyen colimbos, viento y campanas lejanas.

## Qué muestra del motor

- **Estilo óleo empastado**: pinceladas espesas que siguen las formas, trama de lienzo y un barniz cálido. Es una sola opción en *Mundo > Estilo artístico*.
- **Modelos reales**: personajes de KayKit con sus propias animaciones. La pala va en el hueso de la mano y se mueve con cada golpe.
- **Sonido real**: colimbos, búhos, lobos, grillos, ranas, olas y viento, todos ubicados en 3D. Los pasos cambian según el suelo (hierba, tierra, madera, piedra, agua). La música cambia entre el día, la noche y la cripta.
- **Combate**: los golpes llegan cuando el arma conecta, con sonidos de impacto, empujes, aturdimiento, un estado de frío y un jefe con fases.
- **Historia**: misiones con pasos, conversaciones con opciones, recuerdos, objetos, fabricación en la fogata y un final.
- **Dos niveles**: el lago y la cripta. Al pasar de uno a otro conservas tus objetos, misiones y vida.
- **Navegación**: los muertos te siguen rodeando paredes y bajando las escaleras de la cripta. El nivel se mapea al empezar y otra vez cuando se abre la reja.
- **Scripts Lua** para cavar, el santuario, la reja, el jefe y el día y la noche del lago (mira `scripts/`).
- **Traducido completo al español**: cámbialo en *Ajustes > Pantalla > Idioma*.

## Cambiarlo

En la pantalla de inicio del editor, en **Juegos de ejemplo completos**, elige *Abrir mi propia copia para cambiarla*. Tendrás tu propia copia en tu carpeta de juegos, y el original nunca cambia. Cosas para probar:

- Selecciona a **Maren** y cambia lo que dice en *Historia*.
- Selecciona a **Wanderer** y dale otra arma en *Equipo*.
- En *Mundo > Estilo artístico*, cambia *Óleo empastado* por otro estilo, o cambia la hora en *Hora y clima*.
- Abre `scripts/dig.lua` en cualquier editor de texto y cambia lo que da cada sitio. Guarda, y el juego lo usa al instante.

## Exportarlo

Elige *Archivo > Exportar juego...*. Deja marcadas **Solo los archivos que el juego usa** y **Hacer también un .zip**. Obtienes una carpeta con el programa del juego y un .zip para mandárselo a quien quieras. Quien lo reciba lo descomprime y hace doble clic en el programa. No necesita Ember.

## Créditos

Mira [CREDITS.txt](CREDITS.txt). Modelos de Kay Lousberg (KayKit, CC0). Música de Tanner Helland (CC BY 4.0). Sonidos de muchas personas con licencias CC0, CC BY y CC BY-SA. Diseño de niveles, historia y scripts del proyecto Ember (MIT).
