<p align="right"><a href="README.md">English</a> | <b>Español</b></p>

# Ember Engine

Un motor de videojuegos 2D + 3D ligero con un **editor visual sin código**, escrito en C++17 y OpenGL 3.3.
Elige una plantilla, arrastra objetos desde la Biblioteca, dales comportamientos y reglas del tipo "cuando pase esto, haz aquello", presiona Jugar para probar y exporta una carpeta con el juego terminado, todo sin programar. Quien programa puede seguir agregando sus propios comportamientos en C++. Funciona en equipos con **1 GB de RAM** y gráficos integrados gracias a los ajustes de calidad.

![Pantalla de inicio con plantillas](docs/v40-hub-es.jpg)

## Novedades de la 4.0

**Un juego completo hecho con Ember, listo para cambiar y exportar: *The Lake That Remembers*.** Un lago con niebla al amanecer, pintado como un óleo. Tienes una pala, cuatro recuerdos enterrados que desenterrar, muertos ahogados con los que pelear, una cripta a la que bajar y una campana que tocar. Dura de 20 a 40 minutos. Está abierto: en la pantalla de inicio, *Juegos de ejemplo completos > Abrir mi propia copia para cambiarla* te da tu propia copia de cada nivel, script, modelo y sonido. Mira [su README](samples/The%20Lake%20That%20Remembers/README.es.md).

![The Lake That Remembers](docs/v40-lake.jpg)

Todo lo que el juego necesitó entró al motor, para cualquier juego:

- **Óleo empastado**, un estilo artístico nuevo: pinceladas que siguen las formas, pintura que casi se puede tocar, trama de lienzo y un barniz cálido. **Bosques de pinos** para el terreno (*Bosque: Árboles de hoja / Mixto / Pinos y abetos*).
- **Scripts Lua**: dale a cualquier objeto el comportamiento *Script Lua*, escribe `start()`, `update(dt)`, `touch()`, `interact()`... en cualquier editor de texto y guarda. El juego lo recarga incluso mientras juegas. Más de 60 funciones cubren objetos, inventario, estadísticas, combate, misiones, conversaciones, sonido, música, viajes entre niveles, el clima y el aspecto del mundo. Mira [Programar](docs/PROGRAMMING.es.md#scripts-lua).
- **Sonido bien hecho**: archivos `.ogg`, sonidos ubicados en 3D (más fuertes de cerca, por la izquierda o la derecha), sonidos que se repiten al azar (un búho, una campana lejana), varios archivos elegidos al azar, cambios de tono, música de día y de noche que pasa de una pista a otra con fundido, pasos que cambian según el suelo (hierba, tierra, madera, piedra, agua) y controles de *Música / Efectos / Ambiente* en las opciones del jugador.
- **Cosas en la mano**: los modelos siguen un hueso de otro modelo (una pala en la mano, un escudo en el brazo, un farol en el cinturón). Los objetos equipados pueden mostrar una parte del modelo del personaje o tener su propio modelo. Oculta partes de un modelo (armas de sobra, un segundo sombrero) con casillas.
- **Nombres de animaciones**: dile a Ember cuál de las animaciones de un modelo es *Caminar*, *Correr*, *Recibir golpe* o *Morir*, o agrega nombres propios. Los golpes llegan en el fotograma en que el arma conecta (*Golpea a los*), con su propio sonido de impacto. Los personajes sin ragdoll reproducen su animación de muerte.
- **Navegación de niveles enteros**: Ember mapea por dónde pueden caminar los personajes, con hasta 4 pisos (escaleras, rampas, cuartos de arriba). Los trayectos largos y a otro piso usan el mapa. Muéstralo en la vista o vuelve a mapearlo desde un script cuando el nivel cambia (`ember.bake_navigation()` después de abrir una reja).
- **Niveles que conservan tu progreso**: al ir a otro nivel se mantienen los objetos, misiones, banderas, la hora del día, la vida, las estadísticas y el equipo, y puedes llegar a un sitio con nombre (`levels/crypt.scene.json#Crypt stairs`).
- **Exportar solo lo que el juego usa, en un .zip**: *Exportar juego* ahora deja fuera los modelos, sonidos e imágenes que ningún nivel ni script menciona, y hace un solo .zip para compartir. `ember_editor --project <juego> --export <carpeta>` lo hace desde la línea de comandos.

| Pelea con los ahogados | La cripta |
|---|---|
| ![Pelea](docs/v40-fight.jpg) | ![Cripta](docs/v40-crypt.jpg) |
| **Amanecer en el lago** | **Juegos de ejemplo en la pantalla de inicio** |
| ![Amanecer](docs/v40-dawn.jpg) | ![Pantalla de inicio](docs/v40-hub-es.jpg) |
| **Sonidos ubicados en el mundo** | |
| ![Editor](docs/v40-editor-es.jpg) | |

Los modelos del juego son KayKit de Kay Lousberg (CC0). La música es de Tanner Helland (CC BY 4.0). Los sonidos vienen de mods de Minetest de AntumMT y TenPlus1, grabados por mucha gente con licencias CC0, CC BY y CC BY-SA. Cada nombre y licencia está en el `CREDITS.txt` del juego.

### Notas honestas de la 4.0

- El aspecto de óleo es un efecto de pantalla, no pintura simulada. Es el más pesado de los estilos artísticos; en una laptop modesta, elige otro estilo.
- Los personajes son modelos low-poly de KayKit. La pintura sale del filtro, no de texturas pintadas.
- Los scripts Lua no tienen depurador paso a paso. Los errores salen en la Consola y bajo el nombre del script.
- El mapa de navegación es una cuadrícula (celdas desde 0,25 m, más grandes en niveles muy grandes) de hasta 700 × 700 celdas y 4 pisos por punto. Las plataformas que se mueven no se mapean.
- Los programas de Windows se compilaron y el juego se probó en Linux con OpenGL por software. No se midieron los FPS en hardware real.
- Sigue sin haber DLSS, HDR10 ni iluminación global tipo Lumen (OpenGL 3.3).

## Novedades de la 3.8

Sistemas de RPG, hechos de piezas como todo lo demás: cualquier cosa puede llevar equipo, recibir estados alterados y fabricar.

- **Equipo**. Cualquier objeto se puede poner en una ranura (*Datos del juego > Objetos > Puesto*: arma, escudo, cabeza, cuerpo, manos, pies, cuello, anillo). Mientras se lleva suma daño a cada golpe, quita armadura a cada golpe recibido, hace más rápido a quien lo lleva, sube el máximo de cualquier estadística (Vida +25, Maná +20...), da habilidades (el tajo de una espada, la bola de fuego de un bastón) y puede proteger de un estado alterado (un anillo de fuego: no te quemas). Los personajes también llevan cosas (*Equipo* en Detalles).
- **Estados alterados**: veneno, quemadura, sangrado, regeneración, lentitud, prisa, aturdido, congelado, debilidad, fuerza, escudo, flujo de maná - o los tuyos (*Datos del juego > Estados alterados*): daño o curación por segundo de cualquier tipo, otras estadísticas por segundo, velocidad, daño que da y recibe, aturdimiento y partículas mientras dura. Las habilidades se los dan a lo que golpean (con una probabilidad), los objetos y las reglas los dan y los curan (*Dar un estado alterado*, *Curar un estado alterado*) y los cerebros reaccionan a ellos (*Tiene un estado alterado*). Brillan sobre quien los tiene y aparecen con sus segundos restantes sobre la barra de vida.
- **Fabricación** (*Datos del juego > Fabricación*): las recetas convierten objetos en otros objetos, desde la bolsa o solo en una estación (*Abrir la fabricación* con el nombre de la estación: banco de trabajo, mesa de alquimia, forja - las tres están en la Biblioteca).
- **La bolsa** (tecla I) ahora es una pantalla: los objetos en una cuadrícula con su imagen o color, lo que llevas en cada ranura, vida, estadísticas, daño, armadura y estados alterados, y lo que hace lo seleccionado. Con ratón (doble clic), teclado o mando.
- La plantilla **RPG de acción** lo tiene todo: un cofre con espada y armadura, hierbas para recoger, una mesa de alquimia que hace pociones y antídotos, un mercader que vende botas y un anillo de fuego, lobos que envenenan, bolas de fuego que queman, un golpe al suelo que aturde y hielo que ralentiza. Viene traducida al español.
- Las tiendas también muestran sus textos en español.

| La bolsa | Fabricar en una estación |
|---|---|
| ![Bolsa](docs/v38-bag-es.jpg) | ![Fabricación](docs/v38-crafting.jpg) |
| **Objetos que se ponen, en el editor** | |
| ![Objetos](docs/v38-items-es.jpg) | |

### Notas honestas de la 3.8

- Lo que llevas puesto todavía no se ve en el modelo del personaje (no aparece la espada en la mano); todos sus efectos sí funcionan.
- Aturdido impide moverse y usar habilidades; un jugador aturdido todavía puede saltar.
- El daño por segundo atraviesa la armadura (la armadura para golpes, no veneno), pero las resistencias cuentan (una criatura de hielo se quema el doble).

## Novedades de la 3.7

Estilo por objeto y efectos de pantalla que se apilan: cualquier aspecto, y varios aspectos en un mismo juego.

- **Cada objeto tiene su propio estilo** (*Detalles > Apariencia*): *Sombreado* realista, toon (la luz en 2-8 pasos planos, conservando el color) o plano (sin luz); una *luz de borde* del color que quieras (los héroes resaltan, los fantasmas brillan); un *contorno de tinta* en píxeles que mantiene el mismo ancho a cualquier distancia. Un héroe de caricatura en un mundo realista, cosas para recoger con contorno, un fantasma que brilla - en modelos, formas y edificios.
- **Los estilos se apilan** (*Mundo > Estilo artístico > Encima*): cualquiera de los 17 estilos artísticos sobre el primero, cada uno con su fuerza - una cinta VHS sobre pixel art, puntos de cómic sobre noir, un CRT sobre lo que sea.
- **Tablas de color (LUT)**: etalonaje como en el cine desde un archivo `.cube` (Resolve, Premiere y Photoshop los exportan) o una tira PNG. Vienen 10 con el motor en `luts/` (película cálida, verde azulado y naranja, bleach bypass, luz de luna, vintage desvaído, vivo, pastel...); pinta sobre `luts/neutral.png` en cualquier editor de fotos para hacer la tuya.
- **Tu propio shader**: un archivo GLSL con una función, `vec3 Effect(vec2 uv)`, que puede leer la imagen (`Screen`), la distancia (`Depth`), el tiempo y cuatro deslizadores del editor. Se recarga cuando guardas el archivo; si no compila, el error aparece en el editor y el juego se dibuja sin él. 7 ejemplos en `effects/` (líneas de escaneo, posterizar, brillo de bordes, bajo el agua, separación RGB, desvanecer con la distancia, caleidoscopio).
- **Tus propias fuentes** para el HUD, los menús y los mensajes (*Juego > Menús > Fuente del texto / Fuente de los títulos*), cualquier `.ttf`. Vienen 7 fuentes libres con el motor: Fredoka, Bangers, Cinzel, Press Start 2P, VT323, Orbitron, Creepster.
- Nueva plantilla **Pueblo de caricatura**: el pueblo vivo con sombreado toon y contornos en cada personaje, casa y árbol, una luz de borde cálida en el héroe, una tabla de color viva y letras redondeadas.

| Un objeto a la vez: realista, toon + contorno + borde, bola toon, plano + borde; shader de brillo de bordes | Pueblo de caricatura |
|---|---|
| ![Estilos por objeto](docs/v37-objects.jpg) | ![Pueblo de caricatura](docs/v37-cartoon.jpg) |
| **Apariencia en el editor** | **Cómic + VHS + LUT de película cálida + líneas de escaneo** |
| ![Apariencia](docs/v37-editor-es.jpg) | ![Estilos apilados](docs/v37-stack.jpg) |

### Notas honestas de la 3.7

- El sombreado toon funciona con el sol, la luz del cielo y las lámparas; no cambia la suavidad de las sombras ni los reflejos. El modo foto con path tracing dibuja todos los objetos realistas.
- Los contornos son el objeto dibujado otra vez unos píxeles más grande detrás de sí mismo ("casco invertido"): los modelos suaves dan líneas limpias, las cajas con esquinas duras pueden mostrar pequeños huecos en las esquinas. No se dibujan en vistas ortográficas (2D / desde arriba ortográfica).
- Si un jugador elige un estilo artístico en *Ajustes*, reemplaza el aspecto del juego, capas incluidas.
- Los shaders propios son código de fragmento GLSL 3.30 que corre sobre toda la imagen; no pueden cambiar objetos sueltos (para eso está *Apariencia*).

## Novedades de la 3.6

Una actualización de pulido: juegos en español, mandos y cabos sueltos de las tres versiones anteriores atados.

- **Juegos en español (o en inglés)**. Todo lo que el motor muestra a los jugadores - HUD, menús, ajustes, mensajes como "Partida guardada", tiendas, la línea de ayuda, la pantalla de carga - viene en español. Los jugadores eligen el idioma en *Ajustes > Pantalla > Idioma*; quien hace el juego elige el idioma inicial en *Datos del juego > Traducciones*.
- **Traduce tus propios textos** (*Datos del juego > Traducciones*). *Buscar los textos de mi juego* reúne cada texto que un jugador puede leer en tu juego - nombres y descripciones de objetos, conversaciones y respuestas, misiones, mensajes de reglas, piezas del HUD, botones del menú, nombres de personas, tiendas, acciones, habilidades y formas - en una tabla de dos columnas: escribe el español junto a cada uno. La plantilla del pueblo viene traducida.
- **Mandos**. Xbox, PlayStation, Switch Pro y casi cualquier otro mando funcionan en todos los juegos sin configurar nada: el stick izquierdo mueve (analógico: un empujoncito camina), el derecho mira, la cruceta y A eligen en los menús, Start pausa, B vuelve. Cada botón pulsa una tecla que puedes cambiar en la nueva pestaña *Ajustes > Controles* (por defecto: A Espacio, B Q, X E, Y F, LB R, RB 1, RT / LT clic izquierdo / derecho, L3 Shift, R3 Tab, Back M). Ahí también están la velocidad de la vista con el ratón y la vista invertida.
- **Arrastra las piezas del HUD** con el ratón sobre la vista previa en *Datos del juego > HUD* (Shift: de 10 en 10); haz clic en una pieza para abrir sus opciones.
- **Convertir en Cerebro**: los comportamientos de personaje antiguos (Peleador, Animal que deambula, Peatón) tienen un botón que los cambia por un Cerebro que hace lo mismo, listo para cambiarlo estado por estado.
- Cosas más pequeñas: los luchadores y torretas buscan enemigos 5 veces por segundo en vez de en cada fotograma (menos trabajo con muchos enemigos); el mensaje del centro ya no tapa el menú de pausa; el HUD queda debajo de la página de ajustes en vez de encima; el reproductor tiene `--settings <pestaña>` y `--dump-texts <archivo>` para probar y traducir.

| El juego en español | Traduciendo tus textos |
|---|---|
| ![Menú de pausa en español](docs/v36-game-es.jpg) | ![Traducciones](docs/v36-translations-es.jpg) |

### Notas honestas de la 3.6

- Dos idiomas: inglés y español. La tabla está lista para más (`Scene::translations` acepta cualquier código de idioma), pero los textos propios del motor solo vienen en estos dos y Ajustes solo ofrece estos dos.
- Los números y palabras que se arman juntos ("Nivel 3!", "Vendido por 40") se traducen por partes, así que el orden de las palabras sigue siendo el del inglés.
- Los botones del mando pulsan teclas, así que un juego hecho para teclado funciona tal cual; todavía no hay distribuciones de botones por juego ni dibujos de botones en el HUD. No hay vibración (GLFW no la tiene).
- Deshacer ya cubría todos los paneles (toma una foto cada vez que termina una edición); la 3.6 solo revisó los nuevos.

## Novedades de la 3.5

La última de las tres actualizaciones de "sistemas": personajes que piensan por su cuenta, cosas que crecen y cambian, tu propio HUD, partidas guardadas y una cámara que eliges aparte del personaje.

- **Cerebros (IA)** (*Agregar más > IA > Cerebro*). Cualquier personaje tiene estados: en cada uno hace una cosa - quedarse quieto, deambular, patrullar entre waypoints, ir a un lugar, seguir, perseguir, pelear con sus habilidades, mantener distancia y disparar, huir, atender sus necesidades (el libre albedrío del simulador de vida) o usar un objeto - y las reglas dicen cuándo pasar a otro estado: ve a un enemigo, no hay enemigo por un rato, vida o estadística mayor o menor a un número, tiempo en el estado, la hora, una bandera, el jugador cerca o lejos, lejos de casa, llegó, recibió un golpe, una probabilidad al azar. Pueden correr acciones al entrar a un estado. Al caminar encuentra el camino alrededor de paredes y muebles (el buscador de caminos del simulador de vida pasó al motor). 9 preajustes: guardia, ruta de patrulla, animal tímido, depredador, arquero, compañero, cobarde, aldeano con rutina diaria y sim con necesidades.
- **Crecimiento** (*Cambios > Crecimiento*, *Datos del juego > Crecimiento*). Tipos de crecimiento con etapas (modelo, color, tamaño), días o segundos por etapa, estaciones, agua, qué da la cosecha y si vuelve a crecer. Cultivos, árboles frutales, huevos, edificios en construcción. Los campos de cultivo ahora siembran objetos con Crecimiento a partir de las semillas, así que los cultivos nuevos son datos, no código. Reglas: *Cuando crece*, *Cosechar*, *Regar*.
- **Formas** (*Cambios > Formas*). Transformaciones: otro modelo, color, tamaño y velocidad, sus propias habilidades, cambios de estadísticas, un costo, cuánto duran y una recarga, con una tecla o desde una regla (*Cambiar de forma*, *Cuando cambia de forma*). Preajustes: bestia, bola, gigante, modo súper.
- **Guardar y cargar** una partida en curso: objetos con todas sus partes, hora, clima, puntaje, objetos, banderas, misiones y el día. Botones *Guardar* y *Cargar* en el menú de pausa, acciones de regla *Guardar la partida* / *Cargar la partida guardada* (una piedra de guardado, una cama...). Los campos de cultivo conservan sus casillas en la partida.
- **Diseñador de HUD** (*Datos del juego > HUD*). Tus propias piezas en la pantalla del juego con vista previa: texto con valores (`{score}`, `{money}`, `{level}`, `{day}`, `{time}`, `{stat:Mana}`, `{item:Apple}`, `{flag:x}`, `{form}`...), barras para cualquier estadística, imágenes y paneles, anclados a una esquina o un borde, siempre visibles o solo mientras una bandera esté activa.
- **Soporte de cámara** (comportamiento *Soporte de cámara* en la cámara). Elige la vista aparte del personaje: detrás, sobre el hombro, desde arriba, isométrica, de lado, por los ojos o fija. Los personajes y vehículos entonces solo se mueven, según esa vista.
- Nueva plantilla **Pueblo vivo** (*Hollow Glen*): aldeanos con rutina diaria, zorros tímidos, un perro que te sigue y pelea, lobos, manzanos que vuelven a dar fruto, forma de bestia con T, piezas de HUD, una piedra de guardado y una cámara isométrica. Nuevos objetos en la Biblioteca: aldeano con rutina, zorro tímido, compañero, piedra de guardado.

| Un cerebro y el diseñador de HUD | Pueblo vivo |
|---|---|
| ![Cerebro y HUD](docs/v35-editor-es.jpg) | ![Pueblo vivo](docs/v35-village.jpg) |

### Notas honestas de la 3.5

- Una partida guardada conserva cada objeto y sus partes, pero los comportamientos empiezan de nuevo desde su configuración (una puerta a medio abrir, una cinemática a medias). Los campos de cultivo conservan sus casillas; los demás comportamientos todavía no guardan su estado interno.
- Los cerebros siguen la primera regla que se cumple, en orden; no hay planificación ni memoria más allá del enemigo actual. Los caminos se buscan en una cuadrícula alrededor de quien camina (unos 48 m en interiores); las caminatas largas al aire libre van en línea recta cuando nada estorba.
- Las formas cambian aspecto, tamaño, velocidad y habilidades; la velocidad funciona con el héroe, el personaje en primera persona, el de vista desde arriba y el de plataformas.
- El diseñador de HUD coloca las piezas en un diseño de 1600 x 900 escalado a la ventana (arrastrarlas con el ratón llegó en la 3.6).

## Novedades de la 3.4

La segunda de las tres actualizaciones de "sistemas": todo lo que tiene que ver con pelear ahora son piezas que puedes poner en cualquier objeto, en cualquier tipo de juego.

- **Habilidades** (*Agregar más > Combate > Habilidades*). Todo lo que un personaje puede hacer en una pelea, en una lista: tajos de espada (cuerpo a cuerpo), armas y láseres (disparos instantáneos), flechas, cohetes, granadas y bolas de fuego (proyectiles con velocidad, gravedad y explosiones), ondas y círculos de curación (área), curaciones y potenciadores (a sí mismo) y embestidas. Cada una tiene una tecla (botones del ratón, Q, R, 1-5...), daño y tipo de daño, alcance, recarga, un costo (cualquier estadística: Maná, Stamina...), munición, un objeto que necesita o gasta, el nivel en que se desbloquea, animación, efectos y sonido, y cambios de estadísticas para quien la usa y para lo que golpea. 18 preajustes. El jugador las usa con sus teclas y las ve en una **barra de habilidades**; los perseguidores y torretas las usan solos; las batallas por turnos las muestran como técnicas.
- **Tipos de daño, debilidades y resistencias** (*Debilidades y resistencias*). Físico, Fuego, Hielo, Trueno, Veneno, Sagrado, Oscuro o los tuyos. Cada objeto recibe x2 (débil), x0.5 (resiste), x0 (inmune) o se cura (absorbe) por tipo, más armadura. Sobre lo que se golpea aparecen "Weak!", "Resist" y, si quieres, números de daño.
- **Equipos** (*Combate > Equipo*, *Datos del juego > Combate*). Quién pelea con quién: los amigos nunca se lastiman, los equipos pacíficos quedan en paz, y lo que no tiene equipo sigue usando su etiqueta (Player / Enemy). Los perseguidores y torretas van por el enemigo más cercano de su equipo, así que aliados, facciones rivales y animales que atacan a todos son solo equipos.
- **Experiencia y niveles** (*Experiencia y niveles*). Derrotar algo da su experiencia y dinero a quien lo venció; cada nivel sube las estadísticas que elijas (Vida +15, Maná +10...) y desbloquea habilidades. Reglas: *Cuando llega a un nivel*, *Cuando recibe un golpe*, *Lastimar (tipo de daño)*, *Dar experiencia*, *Usar una habilidad*, *Cambiar de equipo*; historia: *Dar experiencia al jugador*, *El nivel del jugador es al menos*.
- **Fijar objetivo**: `Tab` (la tecla se puede cambiar) fija al enemigo más cercano al centro de la vista; la cámara lo mantiene enfrente, las habilidades apuntan a él y su vida se ve bajo el marcador.
- **Rehecho con estas piezas**: las armas ahora son habilidades (el viejo *Arma* se convierte en una al empezar el juego), la *Torreta* y el perseguidor (ahora *Peleador (perseguidor)*) usan habilidades y equipos, la espada, flechas y bolas de fuego del héroe en tercera persona pasan por equipos y tipos de daño, y las técnicas del RPG por turnos son habilidades con debilidades y nivel en que se aprenden.
- Nueva plantilla **RPG de acción** (*Ashford Fields*): tus caballeros, bandidos con arcos y un mago, lobos que atacan a todos, un diablillo de brasas al que el fuego cura, una atalaya, aldeanos pacíficos y un capitán bandido. Nuevos objetos en la Biblioteca: arquero, mago de fuego, caballero aliado, muñeco de práctica.

| Una habilidad en el panel Detalles | RPG de acción |
|---|---|
| ![Habilidades](docs/v34-abilities-es.jpg) | ![RPG de acción](docs/v34-action-rpg.jpg) |

### Notas honestas de la 3.4

- Los proyectiles vuelan en línea recta (o caen con gravedad) y se revisan con rayos en cada cuadro; no rebotan ni persiguen.
- Los personajes de la computadora eligen la primera habilidad de su lista que alcanza; para decisiones más listas (cuándo huir, cuándo curarse) espera la IA de la 3.5.
- El peleador versus (*Fighter* en *Harbour Brawl*) mantiene su propia lista de golpes con datos por cuadro; no usa habilidades.
- Las batallas por turnos siguen usando los números propios del Battler de ataque, defensa y magia; lo que pasó a las piezas compartidas son las técnicas, las debilidades y los niveles.

## Novedades de la 3.3

La 3.3 es la primera de tres actualizaciones que convierten los juegos ya hechos de la 3.2 en **sistemas** que puedes combinar como quieras. Nada de esto está atado a un tipo de juego: una tienda de espadas, una cama, una máquina expendedora, una palanca y una persona con quien hablar son lo mismo configurado de otra forma.

- **Estadísticas** (*Agregar más > Sistemas > Estadísticas*). Cualquier objeto puede tener valores como hambre, energía, maná, sed, oxígeno o los tuyos, cada uno con un máximo, cuánto cambia por segundo, un color y si sale en el HUD. Las reglas pueden esperar a que una estadística se agote o baje de un número, y cambiarla o fijarla. *Health* usa la vida del objeto y el *Money* del jugador es el puntaje, así que las reglas viejas siguen funcionando.
- **Objetos** (nueva ventana *Datos del juego*, pestaña *Objetos*). La lista de tipos de objetos del juego: nombre, tipo (Comida, Semillas, Llaves...), descripción, precio, color, imagen y lo que hace usar uno (cambia estadísticas, ejecuta acciones). `I` abre la mochila del jugador, donde los objetos usables se pueden comer o beber.
- **Inventarios y tiendas** (*Sistemas > Inventario / Tienda*). Cualquier objeto puede llevar objetos y dinero. Una tienda vende una lista de objetos a los precios de la lista, compra de vuelta a un porcentaje y puede tener existencias limitadas. Se abre con `E`, desde una regla (*Abrir una tienda*) o desde una línea de diálogo (*Abrir la tienda de quien habla*).
- **Interacciones** (*Sistemas > Interacciones*). Lo que el jugador (`E` o clic) y los personajes de la computadora pueden hacer con un objeto: nombre, cuánto tarda, costo, un objeto que necesita o gasta, condiciones (estadística sobre/bajo, dinero, hora, estación, banderas, misiones...), cómo cambia las estadísticas de quien lo usa y las del propio objeto, una postura (de pie mirándolo, acostado encima), una animación, un efecto y acciones al terminar. 17 preajustes: refrigeradora, cocina, cama, sofá, silla, TV, ducha, inodoro, computadora, librero, planta, lavamanos, ejercicio, persona, mostrador de tienda, lugar para dormir, palanca. `C` detiene lo que estás haciendo.
- **Calendario** (*Datos del juego > Calendario*). Días y estaciones del largo y nombre que quieras, hora de despertar, una hora opcional para desmayarse y lo que cuesta. Reglas *Cuando empieza un nuevo día* y *Cuando el reloj llega a*, acciones *Dormir hasta* y *Adelantar el tiempo*, condiciones de historia *La hora es después / antes de* y *La estación es*.
- **Las plantillas Granja y Simulador de vida están rehechas con estos sistemas.** Su mostrador, la casa de la granja, los muebles y las personas son objetos normales con Interacciones, Tienda y Estadísticas: cámbialos o cópialos a cualquier otro juego. Los sims (jugador y residentes) ahora eligen entre *cualquier* objeto con Interacciones, así que un mueble nuevo está a un preajuste de distancia.

| Interacciones en el panel Detalles | La tienda de la granja |
|---|---|
| ![Interacciones](docs/v33-interactions-es.jpg) | ![Tienda](docs/v33-shop.jpg) |

![Datos del juego: la lista de objetos](docs/v33-gamedata-es.jpg)

### Notas honestas de la 3.3

- Los comportamientos *Tienda*, *Cama* y *Objeto de sim* de la 3.2 se reemplazaron por los componentes Tienda e Interacciones. Las escenas guardadas con la 3.2 que los usaban necesitan configurar esos objetos otra vez (las plantillas y los objetos de la Biblioteca ya lo están).
- Los nombres de las estadísticas son las palabras que escribes ("Hunger", "Maná"); no se traducen porque las reglas los buscan por nombre.
- Los personajes de la computadora eligen interacciones según cuánto llenan sus estadísticas más bajas; una IA más lista (máquinas de estados, planes) llega en la 3.5. Las estadísticas de combate, habilidades y niveles llegan en la 3.4.

## Novedades de la 3.2

- **Granja como Stardew Valley** (nueva plantilla *Vida de granja*). Un *Campo de cultivo* dividido en casillas: ara con la azada, siembra, riega, y cada cultivo regado crece una etapa por día. Cinco cultivos (nabo, papa, tomate y maíz que vuelven a crecer, calabaza), un calendario con estaciones (en invierno nada crece), la lluvia riega todo, aspersores opcionales. Una *Tienda* para comprar semillas y vender la cosecha por oro, una *Cama* para dormir hasta las 6:00 (si te desvelas pasadas las 2:00, te desmayas). La barra de herramientas (`1`-`9`) y el calendario salen en pantalla.
- **Simulador de vida como Los Sims** (nueva plantilla *Simulador de vida*, una casa amueblada). Haz clic en el piso para caminar; clic en un mueble o una persona para ver qué puedes hacer. Seis necesidades (hambre, energía, diversión, social, higiene, vejiga) bajan con el tiempo y marcan el ánimo. Los sims encuentran el camino por las puertas y alrededor de los muebles. Doce tipos de muebles con sus acciones (cocinar, siesta, ducharse, ver TV, trabajar en la computadora por dinero...), y tus propias acciones escritas como `Nombre:Necesidad+cantidad:segundos:dinero`. Los *residentes* viven solos (libre albedrío) y vienen a platicar. Shift+clic pone acciones en cola. Las paredes entre la cámara y tu sim se recortan. `Q`/`E` giran la cámara.
- **Creador de texturas** (nueva ventana *Texturas*). 14 patrones repetibles: ladrillos, baldosas de piedra, tablas de madera, empedrado, hexágonos, placas de metal con remaches, roca, tela, tejas, mármol, piso de ajedrez, ondas de arena, ruido, o empieza desde cualquier imagen. Cambia tamaños, juntas, bordes redondeados, colores, desgaste y suciedad; pinta color o relieve con un pincel; mírala iluminada desde cualquier lado. Guarda el color y un **mapa de normales** (el relieve) como PNG y los pone en el objeto seleccionado; en sprites 2D la luz se puede hornear en el color para que también se vean tallados. Los pisos del *Simulador de vida* se hicieron con él.
- **Modelador** (nueva ventana *Modelador*). Une cajas, esferas, cilindros, conos, anillos, rampas y cápsulas; redondea los bordes de las cajas; dibuja un contorno y **extrúyelo** o **gíralo** para hacer un jarrón o una columna; luego **esculpe** con pinceles (sacar, hundir, suavizar, aplanar, con espejo izquierda-derecha) y **pinta** colores en el modelo. Se guarda como `models/made/<nombre>.model.json`, se pone en el mundo con un clic y aparece en la Biblioteca.
- **Estilos artísticos** para toda la imagen (*Mundo > Estilo artístico*, y en el menú de gráficos del juego): pixel art, retro 8 bits, verde de consola portátil, 16 bits, cel shading con contornos de tinta, cómic, boceto a lápiz, acuarela, pintura al óleo, pantalla de arcade (CRT), cinta VHS, cine negro, foto antigua, visión nocturna, cámara térmica, plano técnico y **era de 128 bits** (una imagen suave de 480 líneas con tramado fino de color, como los juegos de GameCube y PS2). Cada uno es una sola pasada extra al final del cuadro y no toca los materiales.
- Nuevo grupo de la Biblioteca **Granja y hogar** (20 objetos), objetos que se acumulan ("Poción x3"), los mensajes largos se parten en pantallas pequeñas.

| Vida de granja | Simulador de vida |
|---|---|
| ![Granja](docs/v32-farm.jpg) | ![Simulador de vida](docs/v32-lifesim.jpg) |
| **Creador de texturas** | **Modelador** |
| ![Texturas](docs/v32-textures-es.jpg) | ![Modelador](docs/v32-modeler-es.jpg) |

![Patrones del creador de texturas](docs/v32-texture-patterns.jpg)

![Hechos en el Modelador: mesa, hongo, muñeco de nieve, lámpara, roca esculpida, jarrón, frente a una pared de ladrillos del creador de texturas](docs/v32-models.jpg)

![Los estilos artísticos](docs/v32-styles.jpg)

![Era de 128 bits: a la izquierda la imagen normal, a la derecha el estilo](docs/v32-128bit.jpg)

### Notas honestas de la 3.2

- El Modelador sirve para bocetar y para modelos sencillos de pocos polígonos: unir formas, extruir, girar, redondear, esculpir y pintar. No es Blender: no edita vértices ni aristas sueltas, no tiene booleanas (recortar una forma con otra), ni desplegado de UV ni esqueletos. Para modelos complejos, hazlos en Blender e importa el `.glb`.
- Pintar color en un modelo funciona por triángulo, así que los bordes de una mancha siguen los triángulos (sube el *Detalle* para manchas más finas).
- El cel shading y los demás estilos son filtros sobre la imagen terminada (franjas de luz, contornos sacados de la profundidad y las normales), no shaders de caricatura por material.
- Los sims caminan sobre una cuadrícula plana a su alrededor; todavía no hay escaleras ni varios pisos en una misma casa.
- El estilo *era de 128 bits* imita cómo se veían esos juegos en la tele (resolución, suavidad, tramado de color); los modelos de pocos polígonos y las texturas pequeñas de esa época dependen de tu contenido.

## Novedades de la 3.1

- **Cada juego vive en su propia carpeta.** *Juego nuevo* pide un nombre y crea una carpeta (`Documentos/Ember Projects/<nombre>`) con sus niveles, modelos, texturas, sonidos y exportaciones. La pantalla de inicio muestra tus juegos con una imagen de cada uno. Nueva plantilla **En blanco** con solo el cielo.
- **Historia: conversaciones con respuestas y misiones** (nueva ventana *Historia*). Líneas, respuestas numeradas [1] [2] [3], respuestas que solo aparecen si se cumple algo (un objeto, una marca, un paso de misión) y acciones (empezar o avanzar una misión, dar un objeto, poner una marca, ganar...). Al hablar, la cámara se acerca a quien habla y el fondo se desenfoca (profundidad de campo), como en The Outer Worlds. Las misiones tienen pasos y recompensas, se ven en pantalla y en el diario de misiones (`J`).
- **Batallas RPG por turnos.** Choca con un monstruo y la batalla empieza ahí mismo: el grupo se forma, todos actúan según su velocidad y eliges Atacar, Habilidades (Golpe fuerte, Fuego, Hielo, Trueno, Curar), Objetos (Poción, Éter, Pluma de fénix), Defender o Huir. Ganar da experiencia, niveles, oro y objetos. Nueva plantilla *RPG por turnos*.
- **Peleas versus (2.5D)** como Street Fighter o Mortal Kombat: peleadores 3D en una línea 2D, golpes, patadas, gancho, bloqueo, movimiento especial con barra, congelado al golpear, combos, rondas, tiempo, *K.O.* y un rival de la computadora (o un segundo jugador). Nueva plantilla *Peleas versus*.
- **HD-2D**: personajes en pixel art dentro de un diorama 3D iluminado con desenfoque tilt-shift (estilo Octopath Traveler). Nueva plantilla *Pixel art en 3D* con un pueblo, una misión y luciérnagas.
- **Clima que se siente**: nubes volumétricas (esponjosas, iluminadas por el sol y con sombra en el suelo), lluvia detallada (gotas finas, una corona y gotitas donde cae cada gota, anillos en el agua y en los charcos) y **efectos en el lente de la cámara**: gotas que se juntan y escurren, escarcha que entra por las esquinas con nieve, el aire que ondula cerca del fuego o en lugares calientes, polvo pegado en una tormenta de arena y el lente empapado al salir del agua.
- **Agua con vida**: ondas donde algo se mueve o cae, bancos de peces que huyen de ti, algas y nenúfares.
- **Ragdolls**: los personajes caen sueltos con física al morir o quedar noqueados.
- **Portales**: atraviesa un anillo y sal por su gemelo sin perder velocidad, o viaja a otro nivel. El panel *Probar* te ofrece crear el gemelo.
- **Probador de animaciones**: maneja cualquier personaje con `W A S D` sin presionar Jugar, mira cómo se mezclan parado, caminar y correr en primera persona, tercera persona, de lado o de frente, y te avisa si un clip no se repite limpio o si los pies resbalan.
- **Menús que tú diseñas**: pantalla de título y menú de pausa con tu título, distribución, estilo de botones, colores y botones (empezar, opciones, salir, reiniciar, cargar un nivel), con vista previa.
- **Editor más fácil**: un buscador que hace de todo (`Ctrl+K`: "agregar un carro", "lluvia", "noche", "guardar", el nombre de cualquier objeto), una tarjeta de *Primeros pasos* para quien empieza y arreglos en el panel *Probar*.
- Arreglado: la oclusión ambiental ya no oscurece toda la imagen con manchas negras (solo sombrea rincones y contactos). La *resolución dinámica* mantiene los FPS en PCs débiles.

| Conversaciones con profundidad de campo | Batallas por turnos |
|---|---|
| ![Diálogo](docs/v31-dialogue.jpg) | ![Batalla](docs/v31-battle.jpg) |
| **Peleas versus (2.5D)** | **HD-2D** |
| ![Peleas](docs/v31-fighting.jpg) | ![HD-2D](docs/v31-hd2d.jpg) |
| **Lluvia en el lente** | **Anillos de lluvia en el agua** |
| ![Lente](docs/v31-rain-lens.jpg) | ![Lluvia](docs/v31-rain-water.jpg) |

![Ventana Historia](docs/v31-story-es.jpg)

### Notas honestas de la 3.1

- **DLSS** y **la salida HDR a un monitor HDR** necesitan DirectX 12 / Vulkan y los SDK de NVIDIA o del monitor; Ember usa OpenGL 3.3 para funcionar en casi cualquier PC. Por dentro la imagen *sí* se calcula en HDR (los cielos y lámparas brillantes conservan su detalle antes del tone mapping), y la *resolución dinámica* es la forma de Ember de escalar la imagen para mantener los FPS.
- **Luz en tiempo real como Lumen**: Ember tiene luz rebotada, reflejos y oclusión ambiental en espacio de pantalla en tiempo real, y el modo foto con path tracing para la luz exacta. Un sistema completo tipo Lumen no está en la 3.1.
- Todo se probó con una GPU por software en la nube (sin tarjeta gráfica real), así que lo que cuenta de verdad son los FPS en tu PC.

## Novedades de la 3.0

- **Pantalla de inicio con 9 plantillas**: isla de mundo abierto, aventura 3D, disparos en primera persona, plataformas 2D, disparos desde arriba, carreras, sandbox de física, 3D vacío y 2D vacío. Las plantillas son niveles normales hechos con objetos normales: todo se puede cambiar, mover o borrar.
- **Biblioteca**: más de 100 objetos listos con imagen: personajes, enemigos, caballos, carros, edificios, piezas de calle, naturaleza, objetos, efectos, luces, lógica y piezas 2D. Arrástralos al mundo (caen sobre el suelo y miran a la cámara) o haz doble clic. Clic derecho sobre cualquier objeto de tu nivel → *Guardar en mi biblioteca* para reusarlo en cualquier juego.
- **Tarjetas de comportamiento**: lo que hace un objeto (héroe, carro, caballo, enemigo, puerta, generador, seguir una ruta, torreta...) aparece como una tarjeta con deslizadores, colores y listas, cada uno con su explicación.
- **Reglas**: "Cuando el jugador lo toca → mostrar un mensaje, abrir la puerta, cambiar el clima, ganar el juego...": 12 disparadores y 28 acciones, sin código.
- **Panel Probar**: juega dentro del editor, reinicia, modo dios, cámara lenta, empezar donde está la cámara del editor, *simular una PC débil* y revisiones automáticas con arreglo en un clic (sin jugador, sin cámara, puertas sin llave, objetos bajo el suelo...).
- **Exportar juego**: *Archivo → Exportar juego* crea una carpeta con el `.exe` de tu juego, sus niveles y recursos, lista para compartir.
- **Editor en español e inglés** con íconos en todas partes (se cambia con el botón de idioma).
- **Todo es editable, nada viene "hecho"**: edificios, calles, cruces, escaleras, rampas, paredes, cercas, farolas, carros y puestos de mercado son *formas paramétricas* (pisos, ancho, tipo de techo, ventanas, materiales, carriles, aceras, pintura...), no modelos fijos. Las clases de personaje (vida, energía, maná, velocidad, cuerpo a cuerpo / arco / magia, armas) se editan en cada juego. El terreno se esculpe con pinceles (subir, bajar, aplanar, suavizar, hacer rugoso).
- **Sistemas de mundo abierto**: islas con playas, lagos y picos nevados; terreno hasta el horizonte (hasta 8 km); pueblos con tráfico y peatones que huyen del peligro; rutas para carros, botes y patrullas; minimapa y mapa completo (`M`); día y noche con ventanas y farolas encendidas; clima; carga por zonas con pantalla de carga.
- **Héroe de mundo abierto**: camina, corre, nada, escala paredes, planea, monta a caballo, maneja carros, combos cuerpo a cuerpo, bloquea, esquiva, y arco o magia según la clase.
- **Modo foto con path tracing**: `P` en los juegos, el botón de cámara en el editor. Traza rayos reales por la escena: sombras suaves exactas, luz que rebota entre superficies, luz del cielo, lámparas de noche. Las cinemáticas también se pueden grabar con path tracing.
- Chispas, brasas y luciérnagas más brillantes y visibles; opción *Calidad de texturas* para GPUs con poca memoria de video.

| Modo foto (path tracing) | La misma vista, en tiempo real |
|---|---|
| ![Path tracing](docs/v3-photo-mode.jpg) | ![Tiempo real](docs/v3-realtime.jpg) |

![Editor](docs/v3-editor-es.jpg)

| Reglas: cuando... hacer... | Partículas de noche |
|---|---|
| ![Reglas](docs/v3-rules-es.png) | ![Partículas](docs/v3-particles.jpg) |

### Notas honestas

Ember es un motor pequeño. Con él puedes hacer juegos de mundo abierto *al estilo de* GTA o Crimson Desert (un pueblo con tráfico, un héroe que monta y pelea, una isla grande), pero no a su escala ni con su nivel de detalle: esos juegos los hacen cientos de artistas durante años con motores propios. El ray tracing por hardware (núcleos RT) y DLSS necesitan DirectX 12 / Vulkan y el SDK de NVIDIA; Ember usa OpenGL 3.3 para funcionar en casi cualquier GPU. Su path tracer usa los núcleos normales de la GPU, así que sirve para fotos y videos grabados, no para jugar en tiempo real.

## Hacer un juego (sin código)

1. Abre **Ember Editor** y elige una plantilla en la pantalla de inicio.
2. Arrastra objetos desde la **Biblioteca** al mundo. Selecciona uno y cambia todo en **Detalles**: su forma, comportamientos, reglas, apariencia y física.
3. **Mundo** ajusta la hora, el clima, la niebla y el aspecto de la cámara; **Juego** ajusta la interfaz en pantalla y las clases de personaje.
4. Presiona **Jugar** (o `Ctrl+P`). Todo lo que pase mientras juegas se deshace al detener. El panel **Probar** muestra los problemas y los arregla.
5. **Archivo → Exportar juego** te da una carpeta para compartir; los jugadores hacen doble clic en el `.exe`.

Controles del editor: clic derecho + `WASD`/`QE` para volar, clic central para desplazar, rueda para zoom, `W`/`E`/`R` mover / girar / tamaño, `B` esculpir el terreno, `Ctrl+D` duplicar, `Supr` borrar, `Ctrl+Z`/`Ctrl+Y` deshacer / rehacer, `F` mostrar la selección.

## Características

**Gráficos**
- Renderizador HDR con materiales PBR (metal/rugosidad, mapas de normales, mapas ORM, emisión), ventanas y lámparas que se encienden de noche
- Sombras en cascada (1-4 cascadas, PCF suave), luces puntuales, cielo procedural con nubes, estrellas y luna
- Niebla de altura con dispersión del sol, rayos de luz volumétricos, bloom, tonemapping ACES, gradación de color, viñeta
- Agua con reflejos en pantalla, refracción, absorción por profundidad y olas; océano infinito
- Terreno hasta el horizonte (zona lejana de bajo detalle hasta 8 km) con playas y nieve
- Ray tracing en pantalla: iluminación global de un rebote (SSGI), reflejos brillantes, sombras de contacto
- **Modo foto con path tracing**: progresivo, BVH de dos niveles en la GPU, rayos de sombra del sol y las lámparas, hasta 8 rebotes de luz, luz del cielo, antialiasing; también para grabar cinemáticas
- Oclusión ambiental (SSAO), profundidad de campo bokeh, desenfoque de movimiento, grano de película, aberración cromática
- Antialiasing temporal (TAA) con reescalado temporal: renderiza al 50-75% y deja que el TAA reconstruya el detalle, la mejor forma de ganar FPS en GPUs integradas
- Escala de resolución 25-200% con reescalado bilineal, con nitidez (estilo FSR) o vecino más cercano; FXAA
- Partículas: fuego, humo, polvo, chispas, brasas, salpicaduras, luciérnagas, hojas, lluvia, nieve, neblina
- Telas (banderas, cortinas, toldos) y mechones de pelo que reaccionan a la cabeza, el viento y la gravedad
- Ajustes de calidad: Bajo (1 GB / GPU integrada), Medio, Alto, Ultra, y cada opción por separado; calidad de texturas para GPUs pequeñas
- Renderizador de sprites 2D por lotes para juegos pixel art

**Menú de opciones integrado en el motor**: todos los juegos hechos con Ember lo tienen gratis (`Esc` en los juegos, panel *Gráficos* en el editor): modo de pantalla, resolución, VSync, límite de FPS, campo de visión, ajustes de calidad con recomendación según la GPU, cada opción de iluminación / ray tracing / efectos / mundo con su descripción, y una pestaña de rendimiento con el tiempo de GPU de cada pasada (`F3` en los juegos).

**Animación e importación**
- glTF 2.0 (`.gltf` / `.glb`), FBX (Mixamo, Maya, 3ds Max, Blender) y OBJ
- Animación esquelética con transiciones suaves, velocidad, repetición y sin desplazamiento raíz ("en el sitio")
- Visor de animaciones en el editor

**Mundos**
- Terreno infinito o en forma de isla que se carga por bloques en segundo plano, con LODs; lo esculpido se guarda con el nivel
- Texturas por pendiente / altura (pasto, tierra, roca, musgo, arena, nieve); pasto en la GPU con millones de hojas animadas por el viento
- Árboles, arbustos, helechos, lianas y rocas procedurales; la vegetación no crece en calles, plazas ni edificios
- Formas paramétricas: edificios, calles, cruces, escaleras, rampas, paredes con puertas / ventanas, cercas, farolas, carros, cajas, barriles, bancas, puestos de mercado, carpas

**Jugabilidad**
- Entity-Component-System ([EnTT](https://github.com/skypjack/entt)), niveles en JSON
- Física: cajas y esferas, cuerpos dinámicos / estáticos / cinemáticos, zonas de contacto, colisión con terreno y formas, subir escalones, flotación
- Destrucción (paredes y cajas rompibles), fuego que se propaga, explosiones
- Más de 25 comportamientos con ajustes editables: héroe, personajes en primera persona, desde arriba y de plataformas, vehículos, caballos, enemigos, torretas, peatones, seguir rutas, puertas, llaves, coleccionables, puntos de control, metas, generadores, teletransportadores, plataformas móviles, diálogos...
- Reglas (cuando → hacer), clases de personaje, interfaz (objetivo, vida, brújula, minimapa y mapa, mira, cronómetro), cinemáticas con franjas negras y subtítulos
- Audio (WAV / MP3 / OGG / FLAC)

**Editor**
- Pantalla de inicio con plantillas, Biblioteca con imágenes y arrastrar y soltar, Detalles con tarjetas de comportamiento y reglas, paneles Mundo y Juego, panel Probar, Exportar
- Paneles acoplables, gizmos con ajuste a la cuadrícula, deshacer / rehacer, escultura de terreno, español / inglés
- **Cinemáticas**: vuela con la cámara y agrega claves; línea de tiempo, campo de visión y profundidad de campo por clave, franjas negras, subtítulos
- **Grabar video**: renderiza una cinemática a MP4 en 720p-4K, 30 o 60 fps, opcionalmente con path tracing. Usa ffmpeg si está instalado; si no, guarda una secuencia JPG

## La demo: "The Lost Sanctuary"

El patio de un templo cubierto de selva: un explorador animado en tercera persona, un estanque con reflejos, ruinas con musgo, braseros, un zorro que deambula, selva alrededor y cinco reliquias que recoger. Empieza con una cinemática que se puede saltar.

Controles: `WASD` moverse · `Shift` correr · `Espacio` saltar / nadar hacia arriba / saltar la intro · `E` romper · ratón para mirar · rueda para zoom · `P` modo foto · `Esc` menú y gráficos · `F11` pantalla completa · `F3` FPS + GPU · `F9` grabar video · `F12` captura.

![La demo The Lost Sanctuary](docs/sanctuary-hud.jpg)

| Reflejos en el agua | Millones de hojas de pasto |
|---|---|
| ![Estanque](docs/sanctuary-pond.jpg) | ![Pasto](docs/sanctuary-grass.jpg) |
| **Cinemática de entrada** | **Jugabilidad** |
| ![Cinemática](docs/cinematic.jpg) | ![Jugabilidad](docs/gameplay.jpg) |

### Portátiles con dos GPUs
Los ejecutables le piden a Windows la GPU dedicada NVIDIA/AMD. Presiona `F3` para ver qué GPU se usa. Si sigue mostrando la integrada, ve a *Configuración de Windows → Sistema → Pantalla → Gráficos*, agrega el `.exe` y elige *Alto rendimiento*.

### ¿Por qué no DLSS?
DLSS necesita el SDK de NVIDIA, que solo funciona con DirectX 11/12 y Vulkan en tarjetas RTX; Ember usa OpenGL para funcionar en cualquier GPU, incluidas las integradas. El TAA de Ember hace un trabajo parecido en todas las GPUs: activa *TAA* y baja la *Escala de render* a 0.6-0.75.

## Requisitos

| | Mínimo (ajuste Bajo) | Recomendado (Alto/Ultra) |
|---|---|---|
| RAM | 1 GB | 4 GB |
| GPU | OpenGL 3.3 (Intel HD 4000 o más nueva) | Cualquier GPU dedicada de los últimos ~8 años |
| Sistema | Windows 10/11, Linux, macOS 10.13+ | |

La plantilla de mundo abierto pide una GPU dedicada para Alto/Ultra; el modo foto en una GPU de gama media tarda de unos segundos a un par de minutos por imagen.

## Descarga (Windows)

Descarga la última release, descomprímela y abre **Ember Editor.exe** (el editor) o **Lost Sanctuary.exe** (la demo). Deja `ember_player.exe` junto al editor: *Exportar juego* lo copia como el programa de tu juego. Windows puede mostrar "Windows protegió tu PC" con programas sin firmar: haz clic en *Más información → Ejecutar de todas formas*.

Los programas aún no tienen firma digital, así que Microsoft Defender puede confundir una compilación nueva (o un juego que exportes) con una amenaza, normalmente con un nombre de aprendizaje automático como `Wacatac` o `Sabsik`. Se compilan desde el código de este repositorio con MinGW, no tienen código de red y llevan la información de versión de Ember (*Propiedades → Detalles*). Puedes revisar un archivo en [virustotal.com](https://www.virustotal.com), comparar su hash con `Get-FileHash` en PowerShell o compilarlo tú mismo (mira abajo). Si estás seguro, repórtalo a Microsoft como falso positivo en [microsoft.com/wdsi/filesubmission](https://www.microsoft.com/wdsi/filesubmission).

## Compilar desde el código

```bash
git clone https://github.com/js3rr4n0/EG.git
cd EG
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j
```

En Linux se necesitan `libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl-dev`. En Windows puedes abrir la carpeta en Visual Studio. Los binarios de Windows también se pueden compilar desde Linux con `-DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake`.

```bash
./build/ember_editor                                         # editor (pantalla de inicio)
./build/ember_player                                         # The Lost Sanctuary
./build/ember_player templates/open_world/scene.json         # cualquier nivel o plantilla
ctest --test-dir build                                       # pruebas del motor sin ventana
```

Las herramientas de `tools/` regeneran las texturas, modelos, plantillas, la Biblioteca y los textos en español del editor (`python3 tools/make_lang.py`).

## Importar desde Blender y Mixamo

- **Blender**: *File → Export → glTF 2.0 (.glb)*. Pon el archivo en `assets/models/`: aparece en Biblioteca → Modelos.
- **Mixamo**: descarga personajes / animaciones como *FBX Binary* en `assets/models/`. Ember convierte unidades y ejes automáticamente. Marca *En el sitio* en el Animador para que el personaje no se desplace solo.
- Los nombres de los clips se buscan sin distinguir mayúsculas y por coincidencia parcial: un comportamiento que pide `"Walk"` encuentra `"mixamo.com|Walking"`.

## Programar comportamientos en C++

Para hacer un juego en Ember nunca necesitas código. Si quieres programar, Ember está escrito en **C++17** y tus comportamientos son clases de C++: mira la [guía de programación](docs/PROGRAMMING.es.md) con toda la API (mover cosas, física, controles, sonidos, la historia y las misiones, batallas, guardar).

Cualquier `.cpp` en `game/` se compila automáticamente; cada comportamiento aparece en la lista *Agregar comportamiento* del editor con sus ajustes como deslizadores:

```cpp
#include <ember/Ember.h>
using namespace ember;

class Spinner : public Script {
public:
    void OnUpdate(float dt) override { Transform().rotation.y += P("speed") * dt; }
};
EMBER_BEHAVIOUR(Spinner, BehaviourInfo("Spinner", "Movement", "Rotates forever.")
                             .Float("speed", "Speed", 90, 0, 720, "Degrees per second"))
```

## Estructura del proyecto

```
engine/   renderizador, shaders, path tracer, escena ECS, física, terreno, formas, importación, animación, audio, menú de opciones, HUD
editor/   editor visual (Dear ImGui + ImGuizmo): inicio, Biblioteca, Detalles, reglas, Probar, Exportar, español / inglés
player/   programa de los juegos con pantalla de carga, HUD, modo foto y menú de opciones
game/     comportamientos (héroe, vehículos, IA, objetos, plataformas...)
assets/   niveles, plantillas, Biblioteca, texturas, modelos, sonidos, fuentes
tools/    generadores de texturas, modelos, plantillas, la Biblioteca y los textos en español
tests/    pruebas del motor sin ventana
samples/  juegos de ejemplo completos (The Lake That Remembers) con sus niveles, scripts, modelos, sonidos y música
```

## Créditos

Hecho con [GLFW](https://www.glfw.org), [glad](https://github.com/Dav1dde/glad), [GLM](https://github.com/g-truc/glm), [EnTT](https://github.com/skypjack/entt), [Dear ImGui](https://github.com/ocornut/imgui), [ImGuizmo](https://github.com/CedricGuillemet/ImGuizmo), [cgltf](https://github.com/jkuhlmann/cgltf), [ufbx](https://github.com/ufbx/ufbx), [miniaudio](https://miniaud.io), [stb](https://github.com/nothings/stb), [nlohmann/json](https://github.com/nlohmann/json), [Lua](https://www.lua.org).
Fuentes: Roboto, Montserrat, Fredoka, Bangers, Cinzel, Press Start 2P, VT323, Orbitron y Creepster (SIL Open Font License, cada una con su `-OFL.txt` en `assets/fonts`), íconos Font Awesome Free (SIL OFL 1.1 / CC BY 4.0, ver `assets/fonts/FontAwesome-LICENSE.txt`). Modelo del zorro: ver `assets/models/CREDITS.txt`.

## Licencia

MIT: ver [LICENSE](LICENSE).
