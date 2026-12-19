<p align="right"><b>English</b> | <a href="README.es.md">Español</a></p>

# Ember Engine

A lightweight 2D + 3D game engine with a **visual, no-code editor**, written in C++17 and OpenGL 3.3.
Pick a starting template, drag objects in from the Library, give them behaviours and "when this happens, do that" rules, press Play to test, and export a finished game folder - all without writing code. Programmers can still add their own behaviours in C++. It scales down to machines with **1 GB of RAM** and integrated graphics through quality presets.

![Start screen with templates](docs/v40-hub-en.jpg)

## What's new in 4.0

**A complete game made with Ember, ready to change and export: *The Lake That Remembers*.** A misty lake at dawn, painted like an oil painting. You have a shovel, four buried memories to dig up, the drowned dead to fight, a crypt to go down into and a bell to ring. It takes 20 to 40 minutes. It is open: on the start screen, *Complete example games > Open my own copy to change it* gives you your own copy of every level, script, model and sound. See [its README](samples/The%20Lake%20That%20Remembers/README.md).

![The Lake That Remembers](docs/v40-lake.jpg)

Everything the game needed went into the engine, for any game:

- **Impasto oil**, a new art style: brush strokes that follow the shapes, paint you could touch, a canvas weave and a warm varnish. **Pine forests** for the terrain (*Forest: Leafy trees / Mixed / Pines and firs*).
- **Lua scripts**: give any object the *Lua script* behaviour, write `start()`, `update(dt)`, `touch()`, `interact()`... in any text editor and save. The game reloads it even while you are playing. More than 60 functions cover objects, items, stats, combat, quests, conversations, sound, music, travel between levels, the weather and the look of the world. See [Programming](docs/PROGRAMMING.md#lua-scripts).
- **Sound, done properly**: `.ogg` files, sounds placed in 3D (louder up close, from the left or the right), sounds that repeat at random (an owl, a far bell), several files picked at random, pitch changes, day and night music that fades from one track to the next, footsteps that change with the ground (grass, dirt, wood, stone, water), and *Music / Effects / Ambience* sliders in the players' settings.
- **Things in hands**: models follow a bone of another model (a shovel in the hand, a shield on the arm, a lantern on a belt). Worn items can show a part of the character's model or hold their own model. Hide parts of a model (spare weapons, a second hat) with checkboxes.
- **Animation names**: tell Ember which of a model's animations is *Walk*, *Run*, *Hit* or *Die*, or add your own names. Hits land on the frame the swing connects (*Lands after*), with their own hit sound. Characters without ragdolls play their death animation.
- **Navigation for whole levels**: Ember maps where characters can walk, with up to 4 floors (stairs, ramps, upstairs rooms). Long walks and walks to another floor use the map. Show it in the view, or map it again from a script when the level changes (`ember.bake_navigation()` after a gate opens).
- **Levels that pass on your progress**: going to another level keeps items, quests, flags, the time of day, health, stats and equipment, and you can arrive at a named spot (`levels/crypt.scene.json#Crypt stairs`).
- **Export only what the game uses, as a .zip**: *Export game* now leaves out models, sounds and pictures that no level or script mentions, and makes one .zip to share. `ember_editor --project <game> --export <folder>` does it from the command line.

| Fighting the drowned dead | The crypt |
|---|---|
| ![Fight](docs/v40-fight.jpg) | ![Crypt](docs/v40-crypt.jpg) |
| **Dawn on the lake** | **Example games on the start screen** |
| ![Dawn](docs/v40-dawn.jpg) | ![Start screen](docs/v40-hub-en.jpg) |
| **Sounds placed in the world** | |
| ![Editor](docs/v40-editor-en.jpg) | |

The game's models are KayKit by Kay Lousberg (CC0). The music is by Tanner Helland (CC BY 4.0). The sounds come from Minetest mods by AntumMT and TenPlus1, recorded by many people under CC0, CC BY and CC BY-SA. Every name and licence is in the game's `CREDITS.txt`.

### Honest notes for 4.0

- The oil look is a screen effect, not simulated paint. It is the heaviest of the art styles; on a weak laptop, pick another style.
- The characters are low-poly KayKit models. The painting comes from the filter, not from painted textures.
- Lua scripts have no step-by-step debugger. Errors show in the Console and under the script's name.
- The navigation map is a grid (cells from 0.25 m, bigger on very big levels) of up to 700 × 700 cells and 4 floors per spot. Moving platforms aren't mapped.
- The Windows programs were built and the game was tested on Linux with software OpenGL. Frame rates on real hardware were not measured.
- Still no DLSS, HDR10 or Lumen-style global illumination (OpenGL 3.3).

## What's new in 3.8

RPG systems, made of parts like everything else: anything can wear things, get status effects and craft.

- **Equipment**. Any item can be worn in a slot (*Game data > Items > Worn*: weapon, shield, head, body, hands, feet, neck, ring). While worn it adds damage to every hit, takes armour off every hit taken, makes its wearer faster, raises the most of any stat (Health +25, Mana +20...), gives abilities (a sword's slash, a staff's fireball) and can protect from a status effect (a fire ring: no burning). Characters wear things too (*Equipment* in Details).
- **Status effects**: poison, burning, bleeding, regeneration, slow, haste, stun, frozen, weakness, strength, shield, mana flow - or your own (*Game data > Status effects*): damage or healing per second of any damage type, other stats per second, movement speed, damage given and taken, stun, particles while they last. Abilities give them to what they hit (with a chance), items and rules give and cure them (*Give a status effect*, *Cure a status effect*), brains react to them (*Has a status effect*). They glow on whoever has them and show with their seconds left over the health bar.
- **Crafting** (*Game data > Crafting*): recipes turn items into other items, from the bag or only at a station (*Open crafting* with a station name: workbench, alchemy table, forge - all three are in the Library).
- **The bag** (key I) is now a screen: items in a grid with their pictures or colours, what is worn in each slot, health, stats, damage, armour and status effects, and what the selected thing does. Mouse (double-click), keyboard or gamepad.
- The **Action RPG** template has it all: a chest with a sword and armour, herbs to pick, an alchemy table that makes potions and antidotes, a merchant who sells boots and a fire ring, wolves that poison, fireballs that burn, a ground slam that stuns and ice that slows. It comes translated into Spanish.
- Shops show their texts in Spanish too.

| The bag | Crafting at a station |
|---|---|
| ![Bag](docs/v38-bag-en.jpg) | ![Crafting](docs/v38-crafting.jpg) |
| **Worn items in the editor** | |
| ![Items](docs/v38-items-en.jpg) | |

### Honest notes for 3.8

- Worn items don't show on the character's model yet (no sword in the hand); their effects are all there.
- Stun stops moving and abilities; a stunned player can still jump.
- Damage over time goes through armour (armour stops hits, not poison) but resistances apply (an ice creature burns twice as much).

## What's new in 3.7

Style per object and screen effects that stack: any look, and several looks in one game.

- **Each object has its own style** (*Details > Looks*): *Shading* realistic, toon (the light in 2-8 flat steps, the colour kept) or flat (no light); a *rim light* in any colour (heroes stand out, ghosts glow); an *ink outline* in pixels that stays the same width at any distance. A cartoon hero in a realistic world, outlined things to pick up, a glowing ghost - on models, shapes and buildings.
- **Styles stack** (*World > Art style > On top*): any of the 17 art styles over the first one, each with its own strength - a VHS tape over pixel art, comic dots over noir, a CRT over anything.
- **Colour tables (LUT)**: colour grading like films from a `.cube` file (Resolve, Premiere, Photoshop export them) or a PNG strip. 10 come with the engine in `luts/` (warm film, teal and orange, bleach bypass, moonlight, faded vintage, vivid, pastel...); paint over `luts/neutral.png` in any photo editor to make your own.
- **Your own shader**: a GLSL file with one function, `vec3 Effect(vec2 uv)`, that can read the picture (`Screen`), the distance (`Depth`), the time and four sliders from the editor. It reloads when you save the file; if it doesn't compile, the error shows in the editor and the game is drawn without it. 7 examples in `effects/` (scan lines, posterize, edge glow, under water, RGB split, depth fade, kaleidoscope).
- **Your own fonts** for the HUD, menus and messages (*Game > Menus > Text font / Title font*), any `.ttf`. 7 free fonts come with the engine: Fredoka, Bangers, Cinzel, Press Start 2P, VT323, Orbitron, Creepster.
- New template **Cartoon village**: the living village with toon shading and outlines on every character, house and tree, a warm rim light on the hero, a vivid colour table and rounded fonts.

| One object at a time: realistic, toon + outline + rim, toon ball, flat + rim; edge glow shader | Cartoon village |
|---|---|
| ![Per-object styles](docs/v37-objects.jpg) | ![Cartoon village](docs/v37-cartoon.jpg) |
| **Looks in the editor** | **Comic + VHS + warm film LUT + scan lines** |
| ![Looks](docs/v37-editor-en.jpg) | ![Stacked styles](docs/v37-stack.jpg) |

### Honest notes for 3.7

- Toon shading works on the sun, the sky light and lamps; it doesn't change shadows' softness or reflections. The path-traced photo mode draws every object realistic.
- Outlines are the object drawn again a few pixels bigger behind itself ("inverted hull"): smooth models get clean lines, boxes with hard corners can show small gaps at the corners. They aren't drawn in orthographic (2D / top-down orthographic) views.
- A player who picks an art style in *Settings* replaces the game's look, layers included.
- Custom shaders are GLSL 3.30 fragment code run over the whole picture; they can't change single objects (use *Looks* for that).

## What's new in 3.6

A polish update: games in Spanish, gamepads, and loose ends from the last three versions tied up.

- **Games in Spanish (or English)**. Everything the engine shows players - HUD, menus, settings, messages like "Game saved", shops, the help line, the loading screen - comes in Spanish. Players choose the language in *Settings > Display > Language*; the game maker sets the starting language in *Game data > Translations*.
- **Translate your own texts** (*Game data > Translations*). *Find the texts of my game* collects every text a player can read in your game - item names and descriptions, conversations and answers, quests, messages from rules, HUD pieces, menu buttons, names of people, shops, actions, abilities and forms - into a two-column table: write the Spanish next to each one. The village template comes translated.
- **Gamepads**. Xbox, PlayStation, Switch Pro and most other controllers work in every game with no setup: left stick moves (analog: a small push walks), right stick looks, the d-pad and A choose in menus, Start pauses, B goes back. Each button presses a key you can change in the new *Settings > Controls* tab (defaults: A Space, B Q, X E, Y F, LB R, RB 1, RT / LT left / right mouse button, L3 Shift, R3 Tab, Back M). Mouse look speed and inverted look are there too.
- **Drag HUD pieces** with the mouse on the preview in *Game data > HUD* (Shift: steps of 10); click a piece to open its settings.
- **Turn into a Brain**: the older character behaviours (Fighter, Wandering animal, Pedestrian) get a button that replaces them with a Brain doing the same, ready to be changed state by state.
- Smaller things: fighters and turrets look for foes 5 times a second instead of every frame (less work with many enemies); the centre message no longer covers the pause menu; the HUD goes under the settings page instead of over it; the player has `--settings <tab>` and `--dump-texts <file>` for testing and translating.

| The game in Spanish | Translating your texts |
|---|---|
| ![Pause menu in Spanish](docs/v36-game-es.jpg) | ![Translations](docs/v36-translations-en.jpg) |

### Honest notes for 3.6

- Two languages: English and Spanish. The table is ready for more (`Scene::translations` takes any language code), but the engine's own texts only come in these two and Settings only offers these two.
- Numbers and words built together ("Level 3!", "Sold for 40") are translated piece by piece, so the word order stays the English one.
- Gamepad buttons press keys, so a game made for the keyboard works as it is; there are no per-game button layouts or button pictures in the HUD yet. Rumble isn't supported (GLFW has no rumble).
- Undo already covered every panel (it takes a snapshot whenever an edit ends); 3.6 only checked the new ones.

## What's new in 3.5

The last of the three "systems" updates: characters that think for themselves, things that grow and change, your own HUD, saved games and a camera you choose apart from the character.

- **Brains (AI)** (*Add more > AI > Brain*). Any character gets states: in each one it does one thing - stand, wander, patrol between waypoints, go somewhere, follow, chase, fight with its abilities, keep its distance and shoot, flee, look after its needs (the life-sim free will) or use an object - and rules say when to go to another state: it sees a foe, no foe for a while, health or a stat below or above a number, time in the state, the hour, a flag, the player near or far, far from home, it arrived, it got hit, a random chance. Actions can run when it enters a state. Walking finds its way around walls and furniture (the life sim's path finder moved into the engine). 9 presets: guard, patrol route, shy animal, predator, archer, companion, coward, villager with a daily routine, sim with needs.
- **Growth** (*Changes > Growth*, *Game data > Growth*). Kinds of growth with stages (model, colour, size), days or seconds per stage, seasons, water, what a harvest gives and whether it grows back. Crops, fruit trees, eggs, buildings under construction. Farm fields now plant objects with Growth from the seed items, so new crops are data, not code. Rules: *When it grows*, *Harvest*, *Water*.
- **Forms** (*Changes > Forms*). Transformations: another model, colour, size and speed, their own abilities, stat changes, a cost, how long they last and a cooldown, on a key or from a rule (*Change form*, *When it changes form*). Presets: beast, ball, giant, super mode.
- **Saving and loading** a game in progress: objects with all their parts, time, weather, score, items, flags, quests and the day. Pause menu buttons *Save* and *Load*, rule actions *Save the game* / *Load the saved game* (a save stone, a bed...). Farm fields keep their tiles in the save.
- **HUD designer** (*Game data > HUD*). Your own pieces on the game screen with a live preview: text with values (`{score}`, `{money}`, `{level}`, `{day}`, `{time}`, `{stat:Mana}`, `{item:Apple}`, `{flag:x}`, `{form}`...), bars for any stat, pictures and panels, anchored to a corner or an edge, shown always or only while a flag is set.
- **Camera rig** (behaviour *Camera rig* on the camera). Choose the view apart from the character: behind, over the shoulder, top-down, isometric, side view, through the eyes or fixed. Characters and vehicles then only move, relative to that view.
- New template **Living village** (*Hollow Glen*): villagers with a daily routine, shy foxes, a dog that follows you and fights, wolves, apple trees that grow back, a beast form on T, HUD pieces, a save stone and an isometric camera rig. New Library objects: villager with a routine, shy fox, companion, save stone.

| A brain and the HUD designer | Living village |
|---|---|
| ![Brain and HUD](docs/v35-editor-en.jpg) | ![Living village](docs/v35-village.jpg) |

### Honest notes for 3.5

- A saved game keeps every object and its parts, but behaviours start again from their settings (a door half open, a cinematic half played). Farm fields keep their tiles; other behaviours don't keep their inner state yet.
- Brains follow the first rule that holds, in order; there is no planning or memory beyond the current foe. Paths are found on a grid around the walker (about 48 m indoors), long walks outdoors go in a straight line when nothing is in the way.
- Forms change the look, size, speed and abilities; the speed works with the hero, first-person, top-down and platformer characters.
- The HUD designer places pieces on a 1600 x 900 layout scaled to the window (dragging with the mouse came in 3.6).

## What's new in 3.4

The second of the three "systems" updates: everything that has to do with fighting is now made of parts you can put on any object, in any kind of game.

- **Abilities** (*Add more > Combat > Abilities*). Anything a character can do in a fight, as a list: sword swings (melee), guns and lasers (instant shots), arrows, rockets, grenades and fireballs (projectiles with speed, gravity and explosions), blasts and healing circles (area), heals and buffs (self) and dashes. Each one has a key (mouse buttons, Q, R, 1-5...), damage and a damage type, range, cooldown, a cost (any stat: Mana, Stamina...), ammo, an item it needs or uses up, the level it unlocks at, an animation, effects and sound, and stat changes for the user and for what it hits. 18 presets. The player uses them with their keys and sees them on an **ability bar**; chasers and turrets use them on their own; turn-based battles list them as skills.
- **Damage types, weaknesses and resistances** (*Weaknesses and resistances*). Physical, Fire, Ice, Thunder, Poison, Holy, Dark or your own. Each object takes x2 (weak), x0.5 (resists), x0 (immune) or heals (absorbs) per type, plus armour. "Weak!", "Resist" and optional damage numbers pop up over what is hit.
- **Teams** (*Combat > Team*, *Game data > Combat*). Who fights whom: friends never hurt each other, peaceful teams are left alone, and anything without a team still uses its tag (Player / Enemy). Chasers and turrets go after the nearest foe of their team, so allies, rival factions and animals that attack everyone are just teams.
- **Experience and levels** (*Experience and levels*). Defeating something gives its experience and money to whoever beat it; each level raises the stats you choose (Health +15, Mana +10...) and unlocks abilities. Rules: *When it reaches a level*, *When it gets hit*, *Hurt (damage type)*, *Give experience*, *Use an ability*, *Change team*; story: *Give the player experience*, *Player level is at least*.
- **Lock-on**: `Tab` (you can change the key) locks onto the foe nearest the middle of the view; the camera keeps it in front, abilities aim at it, and its health shows under the marker.
- **Rebuilt on these parts**: guns are abilities now (the old *Weapon* becomes one when a game starts), the *Turret* and the chaser (now *Fighter (chaser)*) use abilities and teams, the third-person hero's sword, arrows and fireballs go through teams and damage types, and the turn-based RPG's skills are abilities with weaknesses and levels they are learned at.
- New template **Action RPG** (*Ashford Fields*): your knights, bandits with bows and a mage, wolves that attack everyone, an ember imp that fire heals, a watchtower, peaceful villagers and a bandit captain. New Library objects: archer, fire mage, ally knight, training dummy.

| An ability in the Details panel | Action RPG |
|---|---|
| ![Abilities](docs/v34-abilities-en.jpg) | ![Action RPG](docs/v34-action-rpg.jpg) |

### Honest notes for 3.4

- Projectiles fly in a straight line (or fall with gravity) and are checked with rays every frame; they don't bounce or home in.
- Computer characters pick the first ability in their list that reaches; for smarter choices (when to flee, when to heal) wait for the AI of 3.5.
- The versus fighter (*Fighter* in *Harbour Brawl*) keeps its own move list with frame data; it does not use abilities.
- Turn-based battles still use the Battler's own attack, defence and magic numbers; what moved to the shared parts are the skills, weaknesses and levels.

## What's new in 3.3

3.3 is the first of three updates that turn the ready-made games of 3.2 into **systems** you can combine any way you like. Nothing here is tied to one kind of game: a sword shop, a bed, a vending machine, a lever and a person to talk to are all the same thing set up differently.

- **Stats** (*Add more > Systems > Stats*). Any object can have values like hunger, energy, mana, thirst, oxygen or your own, each with a max, how much it changes per second, a colour and whether it shows on the HUD. Rules can wait for a stat to run out or drop below a number, and change or set it. *Health* uses the object's health and the player's *Money* is the score, so old rules keep working.
- **Items** (new *Game data* window, *Items* tab). The game's list of kinds of items: name, kind (Food, Seeds, Keys...), description, price, colour, picture, and what using one does (changes stats, runs actions). `I` opens the player's bag, where usable items can be eaten or drunk.
- **Inventories and shops** (*Systems > Inventory / Shop*). Any object can carry items and money. A shop sells a list of items at the prices from the item list, buys back at a percentage, and can have limited stock. Open it with `E`, from a rule (*Open a shop*), or from a line of dialogue (*Open the speaker's shop*).
- **Interactions** (*Systems > Interactions*). What the player (`E` or a click) and computer characters can do with an object: a name, how long it takes, cost, an item it needs or uses up, conditions (stat above/below, money, hour, season, flags, quests...), how it changes the user's stats and the object's own stats, a pose (stand facing it, lie on it), an animation, an effect, and actions to run when it is done. 17 presets: fridge, stove, bed, sofa, chair, TV, shower, toilet, computer, bookshelf, plant, sink, exercise, person, shop counter, sleep spot, lever. `C` stops what you are doing.
- **Calendar** (*Game data > Calendar*). Days and seasons of any length and names, waking hour, an optional pass-out hour and what it costs. Rules for *When a new day starts* and *When the clock reaches*, actions *Sleep until* and *Skip time*, story conditions *Hour is after / before* and *Season is*.
- **The Farm and Life sim templates are rebuilt on these systems.** Their shop counter, farmhouse, furniture and people are plain objects with Interactions, Shop and Stats - change them or copy them into any other game. Sims (player and residents) now choose among *any* object with Interactions, so a new piece of furniture is one preset away.

| Interactions in the Details panel | The farm shop |
|---|---|
| ![Interactions](docs/v33-interactions-en.jpg) | ![Shop](docs/v33-shop.jpg) |

![Game data: the item list](docs/v33-gamedata-en.jpg)

### Honest notes for 3.3

- The 3.2 behaviours *Shop*, *Bed* and *Sim object* were replaced by the Shop and Interactions components. Scenes saved with 3.2 that used them need those objects set up again (the templates and Library objects already are).
- Stat names are the words you type ("Hunger", "Mana"); they are not translated, because rules look them up by name.
- Computer characters pick interactions by how much they fill their lowest stats; smarter AI (state machines, plans) comes in 3.5. Combat stats, abilities and levels come in 3.4.

## What's new in 3.2

- **Farming like Stardew Valley** (new *Farm life* template). A *Farm field* split in tiles: till it with the hoe, plant seeds, water them, and each watered crop grows one stage a day. Five crops (turnip, potato, tomato and corn that grow back, pumpkin), a calendar with seasons (nothing grows in winter), rain waters everything, optional sprinklers. A *Shop* to buy seeds and sell the harvest for gold, a *Bed* to sleep until 6:00 (stay up past 2:00 and you pass out). The tool bar (`1`-`9`) and the calendar show on screen.
- **Life sim like The Sims** (new *Life sim* template, a furnished house). Click the floor to walk; click furniture or a person to see what you can do. Six needs (hunger, energy, fun, social, hygiene, bladder) go down with time and set the mood. Sims find their way through doors and around furniture. Twelve kinds of furniture with their own actions (cook, nap, shower, watch TV, work from the computer for money...), your own actions written as `Name:Need+amount:seconds:money`. *Residents* live on their own (free will) and come to chat. Shift+click queues actions. Walls between the camera and your sim cut away. `Q`/`E` turn the camera.
- **Texture creator** (new *Textures* window). 14 tileable patterns: bricks, stone tiles, wood planks, cobblestone, hexagons, metal plates with rivets, rock, fabric, roof tiles, marble, checker floor, sand ripples, noise, or start from any picture. Change sizes, gaps, rounded edges, colours, wear and dirt; paint colour or relief with a brush; see it lit from any side. Saves the colour and a **normal map** (the relief) as PNGs and puts them on the selected object; for 2D sprites the light can be baked into the colour so they look carved too. The *Life sim* floors were made with it.
- **Modeler** (new *Modeler* window). Join boxes, spheres, cylinders, cones, rings, ramps and capsules; round the edges of boxes; draw an outline and **extrude** it or **spin** it into a vase or column; then **sculpt** with brushes (pull, push, smooth, flatten, with left-right mirror) and **paint** colours on the model. Saved as `models/made/<name>.model.json`, placed in the world in one click and listed in the Library.
- **Art styles** for the whole picture (*World > Art style*, and in the game's graphics menu): pixel art, retro 8-bit, handheld green, 16-bit, cel shading with ink outlines, comic book, pencil sketch, watercolour, oil painting, CRT arcade, VHS tape, noir, old photo, night vision, thermal camera, blueprint and **128-bit era** (a soft 480-line picture with fine colour dithering, like GameCube and PS2 games). Each is one extra pass at the end of the frame and does not touch the materials.
- New Library group **Farm & home** (20 objects), items that stack ("Potion x3"), long messages wrap on small screens.

| Farm life | Life sim |
|---|---|
| ![Farm](docs/v32-farm.jpg) | ![Life sim](docs/v32-lifesim.jpg) |
| **Texture creator** | **Modeler** |
| ![Textures](docs/v32-textures-en.jpg) | ![Modeler](docs/v32-modeler-en.jpg) |

![Patterns of the texture creator](docs/v32-texture-patterns.jpg)

![Made in the Modeler: table, mushroom, snowman, lamp, sculpted boulder, vase - in front of a brick wall from the texture creator](docs/v32-models.jpg)

![The art styles](docs/v32-styles.jpg)

![128-bit era: normal picture on the left, the style on the right](docs/v32-128bit.jpg)

### Honest notes for 3.2

- The Modeler is for blocking out and simple low-poly models: joining shapes, extruding, spinning, rounding, sculpting and painting. It is not Blender: no editing single vertices or edges, no booleans (cutting one shape out of another), no UV unwrapping or rigging. For complex models, make them in Blender and import the `.glb`.
- Painting colour on a model works per triangle, so the edges of a painted spot follow the triangles (raise the *Detail* for finer spots).
- Cel shading and the other art styles are filters on the finished picture (bands of light, outlines found from depth and normals), not per-material toon shaders.
- Sims walk on a flat grid around them; stairs and several floors in one house are not supported yet.
- The *128-bit era* style copies how those games looked on a TV (resolution, softness, colour dithering); the low-poly models and small textures of that time are up to your content.

## What's new in 3.1

- **Your games live in their own folders.** *New game* asks for a name and makes a folder (`Documents/Ember Projects/<name>`) with its levels, models, textures, sounds and exports. The start screen lists your games with a picture of each one. New **Blank** template with nothing but the sky.
- **Story: conversations with answers and quests** (new *Story* window). Lines, answers numbered [1] [2] [3], answers that only show up when a condition holds (an item, a flag, a quest step), and actions (start or advance a quest, give an item, set a flag, win...). While talking, the camera closes in on whoever speaks and the background goes soft (depth of field), like The Outer Worlds. Quests have steps and rewards, show on screen and in a quest log (`J`).
- **Turn-based RPG battles.** Walk into a monster and the battle starts right there: the party lines up, everyone acts by speed, and you choose Attack, Skills (Power strike, Fire, Ice, Thunder, Heal), Items (Potion, Ether, Phoenix feather), Defend or Run. Winning gives experience, levels, gold and items. New *Turn-based RPG* template.
- **Versus fighting (2.5D)** like Street Fighter or Mortal Kombat: 3D fighters on a 2D line, punches, kicks, uppercut, block, a special move with a meter, hit stop, combos, rounds, timer, *K.O.* and a computer opponent (or a second player). New *Versus fighting* template.
- **HD-2D**: pixel-art characters in a lit 3D diorama with tilt-shift blur (Octopath Traveler style). New *Pixel art in 3D* template with a village, a quest and fireflies.
- **Weather you can feel**: volumetric clouds (fluffy, lit by the sun, casting shadows on the ground), detailed rain (thin streaks, a splash crown and droplets where each drop lands, rings on water and puddles), and **camera lens effects**: drops that gather and run down the lens, frost creeping in from the corners in the snow, heat shimmer near fires or in hot places, grit in a dust storm, a soaked lens after leaving the water.
- **Living water**: ripples where things move or fall in, fish schools that flee from you, seaweed and lily pads.
- **Ragdolls**: characters go limp and fall with physics when they die or are knocked out.
- **Portals**: walk through a ring and come out of its twin with your speed, or travel to another level. The *Test* panel offers to make the twin for you.
- **Animation tester**: drive any character with `W A S D` without pressing Play, see idle/walk/run blend from first person, third person, the side or the front, and get told when a clip does not loop cleanly or the feet would slide.
- **Menus you design**: title screen and pause menu with your own title, layout, button style, colours and buttons (start, settings, quit, restart, load a level), with a live preview.
- **Easier editor**: a search box that does anything (`Ctrl+K`: "add a car", "rain", "night", "save", the name of any object), a *Getting started* card for new users, and fixes in the *Test* panel.
- Fixed: ambient occlusion no longer darkens the whole picture with black blotches (it only shades corners and contact). *Dynamic resolution* keeps the frame rate on weak PCs.

| Conversations with depth of field | Turn-based battles |
|---|---|
| ![Dialogue](docs/v31-dialogue.jpg) | ![Battle](docs/v31-battle.jpg) |
| **Versus fighting (2.5D)** | **HD-2D** |
| ![Fighting](docs/v31-fighting.jpg) | ![HD-2D](docs/v31-hd2d.jpg) |
| **Rain on the lens** | **Rain rings on water** |
| ![Lens](docs/v31-rain-lens.jpg) | ![Rain](docs/v31-rain-water.jpg) |

![Story window](docs/v31-story-en.jpg)

### Honest notes for 3.1

- **DLSS** and **HDR output to an HDR monitor** need DirectX 12 / Vulkan and NVIDIA's or the monitor's SDKs; Ember uses OpenGL 3.3 so it runs on almost any PC. Inside, the picture *is* rendered in HDR (bright skies and lamps keep their detail before tone mapping), and *Dynamic resolution* is Ember's way to scale the picture to keep the frame rate.
- **Real-time light like Lumen**: Ember has screen-space bounce light, reflections and ambient occlusion in real time, and the path traced photo mode for exact light. A full Lumen-style system is not in 3.1.
- Everything was tested on a software GPU in the cloud (no real graphics card), so frame rates on your PC are what really counts.

## What's new in 3.0

- **Start screen with 9 templates** - open-world island, 3D adventure, first-person shooter, 2D platformer, top-down shooter, racing, physics sandbox, empty 3D and empty 2D. Templates are ordinary levels made of normal objects: everything in them can be changed, moved or deleted.
- **Library** - 100+ ready objects with pictures: characters, enemies, horses, cars, buildings, street pieces, nature, items, effects, lights, logic, 2D pieces. Drag them into the world (they land on the ground and face the camera) or double-click. Right-click any object in your level → *Save to my library* to reuse it in any game.
- **Behaviour cards** - what an object does (hero, car, horse, enemy, door, spawner, route follower, turret...) is shown as a card with sliders, colours and drop-downs, each with an explanation.
- **Rules** - "When the player touches it → show a message, open the door, change the weather, win the game...": 12 triggers and 28 actions, no code.
- **Test panel** - play inside the editor, restart, god mode, slow motion, start where the editor camera is, *simulate a weak PC*, and automatic checks with one-click fixes (no player, no camera, doors without keys, objects under the ground...).
- **Export game** - *File → Export game* makes a folder with your game's `.exe`, its levels and assets, ready to share.
- **English / Spanish editor** with icons everywhere (switch with the language button).
- **Everything is editable, nothing is canned** - buildings, roads, crossroads, stairs, ramps, walls, fences, street lamps, cars and market stalls are *parametric shapes* (floors, width, roof type, windows, materials, lanes, sidewalks, paint...), not fixed models. Character classes (health, stamina, mana, speed, melee / bow / magic, weapons) are edited per game. The terrain can be sculpted with brushes (raise, lower, flatten, smooth, roughen).
- **Open-world systems** - islands with beaches, lakes and snowy peaks; terrain out to the horizon (up to 8 km); towns with traffic and pedestrians who run from danger; routes for cars, boats and patrols; minimap and full map (`M`); day and night with lit windows and street lamps; weather; streaming with a loading screen.
- **Open-world hero** - walk, run, swim, climb walls, glide, ride horses, drive cars, melee combos, block, dodge, bow or magic depending on the class.
- **Path traced photo mode** - `P` in games, the camera button in the editor. It traces real rays through the scene: exact soft shadows, light bouncing between surfaces, sky light, lamps at night. Cinematics can be recorded path traced too.
- Brighter, more visible sparks, embers and fireflies; *Texture quality* option for GPUs with little video memory.

| Photo mode (path traced) | Same view, real-time |
|---|---|
| ![Path traced](docs/v3-photo-mode.jpg) | ![Real-time](docs/v3-realtime.jpg) |

![Editor](docs/v3-editor-en.jpg)

| Rules: when... do... | Particles at night |
|---|---|
| ![Rules](docs/v3-rules-en.png) | ![Particles](docs/v3-particles.jpg) |

### Honest notes

Ember is a small engine. You can make open-world games *in the style of* GTA or Crimson Desert with it - a town with traffic, a hero who rides and fights, a big island - but not at their scale or level of detail: those games are made by hundreds of artists over many years with their own engines. Hardware ray tracing (RT cores) and DLSS need DirectX 12 / Vulkan and NVIDIA's SDK; Ember uses OpenGL 3.3 so it runs on almost any GPU. Its path tracer runs on the normal GPU cores, so it is meant for still pictures and offline videos, not for playing in real time.

## Making a game (no code)

1. Open **Ember Editor** and pick a template on the start screen.
2. Drag objects from the **Library** into the world. Select one and change everything in **Details**: its shape, behaviours, rules, looks, physics.
3. **World** sets the time of day, weather, fog and the camera look; **Game** sets the on-screen HUD and the character classes.
4. Press **Play** (or `Ctrl+P`). Everything you do while playing is undone when you stop. The **Test** panel lists problems and fixes them.
5. **File → Export game** gives you a folder to share; players double-click the `.exe`.

Editor controls: right mouse + `WASD`/`QE` to fly, middle mouse to pan, wheel to zoom, `W`/`E`/`R` move / rotate / size, `B` sculpt the terrain, `Ctrl+D` duplicate, `Del` delete, `Ctrl+Z`/`Ctrl+Y` undo / redo, `F` show the selection.

## Features

**Rendering**
- HDR forward renderer with PBR materials (metal/roughness, normal maps, ORM maps, emissive), lit windows and lamps that switch on at night
- Cascaded shadow maps (1-4 cascades, soft PCF), point lights, procedural sky with clouds, stars and moon
- Height fog with sun scattering, volumetric light shafts, bloom, ACES tonemapping, colour grading, vignette
- Water with screen-space reflections, refraction, depth absorption and waves; an endless ocean
- Terrain out to the horizon (low-detail far field up to 8 km) with beaches and snow
- Screen-space ray tracing: one-bounce global illumination (SSGI), glossy reflections, contact shadows
- **Path traced photo mode**: progressive, two-level BVH on the GPU, sun and lamp shadow rays, up to 8 light bounces, sky light, anti-aliasing; also for offline cinematic recording
- Ambient occlusion (SSAO), bokeh depth of field, camera motion blur, film grain, chromatic aberration
- Temporal anti-aliasing (TAA) with temporal upscaling: render at 50-75% and let TAA rebuild detail - the main way to gain FPS on integrated GPUs
- Resolution scale 25-200% with bilinear, sharpened (FSR-style) or nearest upscaling; FXAA
- Particles: fire, smoke, dust, sparks, embers, splashes, fireflies, falling leaves, rain, snow, mist
- Cloth (flags, curtains, awnings) and hair strands that react to the head, wind and gravity
- Quality presets: Low (1 GB / iGPU), Medium, High, Ultra, plus every setting individually; texture quality for small GPUs
- Batched 2D sprite renderer for pixel-art games

**Options menu built into the engine** - every game made with Ember gets it for free (`Esc` in games, *Graphics* panel in the editor): display mode, resolution, VSync, FPS limit, field of view, quality presets with a GPU-based recommendation, every lighting / ray-tracing / effect / world option with a description, and a performance tab with the GPU time of every render pass (`F3` in games).

**Animation & import**
- glTF 2.0 (`.gltf` / `.glb`), FBX (Mixamo, Maya, 3ds Max, Blender) and OBJ
- Skeletal animation with cross-fades, speed, looping and root-motion removal ("in place")
- Animation viewer in the editor

**Worlds**
- Endless or island terrain streamed in chunks on a background thread, with LODs; sculpting brushes saved with the level
- Texture splatting by slope / height (grass, dirt, rock, moss, sand, snow); GPU grass with millions of wind-animated blades
- Procedural trees, bushes, ferns, vines and rocks; vegetation stays off roads, plazas and buildings automatically
- Parametric shapes: buildings, roads, crossroads, stairs, ramps, walls with doors / windows, fences, street lamps, cars, crates, barrels, benches, market stalls, tents

**Gameplay**
- Entity-Component-System ([EnTT](https://github.com/skypjack/entt)), JSON levels
- Physics: boxes and spheres, dynamic / static / kinematic bodies, triggers, terrain and shape collision, step climbing, buoyancy
- Destruction (breakable walls and crates), fire that spreads, explosions
- 25+ behaviours with editable settings: hero, first-person, top-down and platformer characters, vehicles, horses, enemies, turrets, pedestrians, route followers, doors, keys, collectibles, checkpoints, goals, spawners, teleporters, moving platforms, dialogue...
- Rules (when → do), character classes, HUD (objective, health, compass, minimap and map, crosshair, timer), cinematics with letterbox and subtitles
- Audio (WAV / MP3 / OGG / FLAC)

**Editor**
- Start screen with templates, Library with pictures and drag & drop, Details with behaviour cards and rules, World and Game panels, Test panel, Export
- Dockable panels, gizmos with snapping, undo / redo, terrain sculpting, English / Spanish
- **Cinematics**: fly the camera and add keys; timeline, per-key field of view and depth of field, letterbox, subtitles
- **Record video**: render a cinematic offline to MP4 at 720p-4K, 30 or 60 fps - optionally path traced. Uses ffmpeg if installed, otherwise saves a JPG sequence

## The demo: "The Lost Sanctuary"

An overgrown temple courtyard: an animated explorer in third person, a pond with reflections, mossy ruins, braziers, a wandering fox, jungle all around, and five relics to collect. It opens with a skippable fly-through cinematic.

Controls: `WASD` move · `Shift` run · `Space` jump / swim up / skip intro · `E` break · mouse to look · wheel to zoom · `P` photo mode · `Esc` menu & graphics settings · `F11` fullscreen · `F3` FPS + GPU · `F9` record video · `F12` screenshot.

![The Lost Sanctuary demo](docs/sanctuary-hud.jpg)

| Water reflections | Millions of grass blades |
|---|---|
| ![Pond](docs/sanctuary-pond.jpg) | ![Grass](docs/sanctuary-grass.jpg) |
| **Intro cinematic** | **Gameplay** |
| ![Cinematic](docs/cinematic.jpg) | ![Gameplay](docs/gameplay.jpg) |

### Laptops with two GPUs
The executables ask Windows for the dedicated NVIDIA/AMD GPU. Press `F3` to see which GPU is in use. If it still shows integrated graphics, go to *Windows Settings → System → Display → Graphics*, add the `.exe` and choose *High performance*.

### Why no DLSS?
DLSS needs NVIDIA's SDK, which only works with DirectX 11/12 and Vulkan on RTX cards; Ember uses OpenGL so it runs on any GPU, including integrated ones. Ember's TAA does the same kind of job on every GPU: turn on *Temporal AA* and lower *Render Scale* to 0.6-0.75.

## Requirements

| | Minimum (Low preset) | Recommended (High/Ultra) |
|---|---|---|
| RAM | 1 GB | 4 GB |
| GPU | OpenGL 3.3 (Intel HD 4000 or newer) | Any dedicated GPU from the last ~8 years |
| OS | Windows 10/11, Linux, macOS 10.13+ | |

The open-world template wants a dedicated GPU for High/Ultra; photo mode on a mid-range GPU takes from a few seconds to a couple of minutes per picture.

## Download (Windows)

Grab the latest release, unzip it and run **Ember Editor.exe** (the editor) or **Lost Sanctuary.exe** (the demo). Keep `ember_player.exe` next to the editor: *Export game* copies it as your game's program. Windows may show "Windows protected your PC" for unsigned programs: click *More info → Run anyway*.

The programs are not digitally signed yet, so Microsoft Defender can mistake a new build (or a game you export) for a threat, usually with a machine-learning name like `Wacatac` or `Sabsik`. They are built from this repository's source code with MinGW, have no network code and carry the Ember version information (*Properties → Details*). You can check a file at [virustotal.com](https://www.virustotal.com), compare its hash with `Get-FileHash` in PowerShell, or build it yourself (see below). If you are sure of it, report it to Microsoft as a false positive at [microsoft.com/wdsi/filesubmission](https://www.microsoft.com/wdsi/filesubmission).

## Building from source

```bash
git clone https://github.com/js3rr4n0/EG.git
cd EG
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j
```

Linux needs `libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl-dev`. On Windows you can open the folder in Visual Studio. Windows binaries can also be cross-compiled from Linux with `-DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake`.

```bash
./build/ember_editor                                         # editor (start screen)
./build/ember_player                                         # The Lost Sanctuary
./build/ember_player templates/open_world/scene.json         # any level or template
ctest --test-dir build                                       # headless engine tests
```

The tools in `tools/` regenerate the textures, models, templates, Library and the editor's Spanish texts (`python3 tools/make_lang.py`).

## Importing from Blender and Mixamo

- **Blender**: *File → Export → glTF 2.0 (.glb)*. Put the file in `assets/models/`: it appears in Library → Models.
- **Mixamo**: download characters / animations as *FBX Binary* into `assets/models/`. Ember converts units and axes automatically. Tick *In place* on the Animator to keep the character on the spot.
- Clip names are matched case-insensitively and partially, so a behaviour asking for `"Walk"` finds `"mixamo.com|Walking"`.

## Writing behaviours in C++

You never need code to make a game in Ember. If you want to program, Ember is written in **C++17** and your own behaviours are C++ classes: see the [programming guide](docs/PROGRAMMING.md) for the whole API (moving things, physics, input, sounds, the story and quests, battles, saving).

Any `.cpp` in `game/` is compiled in; each behaviour appears in the editor's *Add behaviour* list with its settings as sliders:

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

## Project layout

```
engine/   renderer, shaders, path tracer, ECS scene, physics, terrain, shapes, model import, animation, audio, options menu, HUD
editor/   visual editor (Dear ImGui + ImGuizmo): start screen, Library, Details, rules, Test, Export, English / Spanish
player/   game runtime with loading screen, HUD, photo mode and settings menu
game/     behaviours (hero, vehicles, AI, items, platformer...)
assets/   levels, templates, Library, textures, models, sounds, fonts
tools/    generators for textures, models, templates, the Library and the Spanish texts
tests/    headless engine tests
samples/  complete example games (The Lake That Remembers) with their own levels, scripts, models, sounds and music
```

## Credits

Built with [GLFW](https://www.glfw.org), [glad](https://github.com/Dav1dde/glad), [GLM](https://github.com/g-truc/glm), [EnTT](https://github.com/skypjack/entt), [Dear ImGui](https://github.com/ocornut/imgui), [ImGuizmo](https://github.com/CedricGuillemet/ImGuizmo), [cgltf](https://github.com/jkuhlmann/cgltf), [ufbx](https://github.com/ufbx/ufbx), [miniaudio](https://miniaud.io), [stb](https://github.com/nothings/stb), [nlohmann/json](https://github.com/nlohmann/json), [Lua](https://www.lua.org).
Fonts: Roboto, Montserrat, Fredoka, Bangers, Cinzel, Press Start 2P, VT323, Orbitron and Creepster (SIL Open Font License, each with its `-OFL.txt` in `assets/fonts`), Font Awesome Free icons (SIL OFL 1.1 / CC BY 4.0, see `assets/fonts/FontAwesome-LICENSE.txt`). Fox model: see `assets/models/CREDITS.txt`.

## License

MIT - see [LICENSE](LICENSE).
