<p align="right"><b>English</b> | <a href="README.es.md">Español</a></p>

# The Lake That Remembers

A complete adventure made with the Ember Engine, to show what it can do. It takes 20 to 40 minutes to finish, and every part of it can be opened and changed in the editor.

The village of Ashmere drowned under a lake long ago. You wake on its misty shore with a shovel. Maren, an old woman camped by the water, tells you the lake keeps the village's memories buried along the shore. Dig them up, fight the drowned dead, go down into the crypt, then ring the bell at the shrine at dawn.

## How to play

| Key | What it does |
|---|---|
| WASD | walk (Shift runs) |
| Mouse | look around |
| Left click | shovel swing |
| Right click | heavy swing: hits everything around you and uses stamina |
| F | kick: pushes back and can stun |
| E | dig, talk, pick up, use |
| Tab | lock on to an enemy |
| I / J | bag / journal |
| Esc | menu, settings and saving |

A gamepad works too.

## What happens

1. **Talk to Maren by the fire.** She gives you the main quest and two side quests.
2. **Find the four memory stones.** They are buried at the old house, at the foot of the pier, under the dead tree on the hill, and in the crypt. Soft earth glows faintly where something is buried. Each stone plays a memory of Ashmere.
3. **The Keeper's Key** (side quest). The crypt is locked. Dig up the keeper's grave in the graveyard: the key is there, and so are two skeletons who wake up.
4. **A Charm of Bones** (side quest). Bring Maren five old bones from the skeletons and she makes you a charm. Wear it on your neck and the crypt's chill can't touch you. After that you can make more at the campfire.
5. **The crypt.** Go down the stairs, pull the lever that raises the iron gate, and face the Warden. At half health he calls the dead for help. He holds the last stone.
6. **The shrine.** Place the four stones at the end of the pier. The bells ring, the mist lifts, and the story ends.

At night the drowned come out of the water and the graveyard fills with the restless dead. By day the lake is calm and you only hear loons, wind and the far bells.

## What it shows off

- **Impasto oil style**: thick paint strokes that follow the shapes, a canvas weave and a warm varnish. It is one setting under *World > Art style*.
- **Real models**: KayKit characters with their own animations. The shovel sits in the hand bone and moves with every swing.
- **Real sound**: loons, owls, wolves, crickets, frogs, lake waves and wind, all placed in 3D. Footsteps change with the ground (grass, dirt, wood, stone, water). The music changes between day, night and the crypt.
- **Combat**: hits land when the swing connects, with hit sounds, knockback, stun, a chill status effect and a boss with phases.
- **Story**: quests with steps, conversations with choices, memories, items, crafting at the campfire, and an ending.
- **Two levels**: the lake and the crypt. Travelling between them keeps your items, quests and health.
- **Navigation**: the dead follow you around walls and down the crypt stairs. The level is mapped when it starts, and mapped again when the gate opens.
- **Lua scripts** for digging, the shrine, the gate, the boss and the day/night change of the lake (see `scripts/`).
- **Fully translated into Spanish**: switch with *Settings > Display > Language*.

## Changing it

In the editor's start screen, under **Complete example games**, choose *Open my own copy to change it*. You get your own copy in your games folder, and the original never changes. Things to try:

- Select **Maren** and change what she says in *Story*.
- Select **Wanderer** and give it another weapon in *Equipment*.
- In *World > Art style*, change *Impasto oil* to another style, or set the time in *Time and weather*.
- Open `scripts/dig.lua` in any text editor and change what each spot gives. Save, and the game uses it straight away.

## Exporting it

Choose *File > Export game...*. Leave **Only the files the game uses** and **Also make a .zip** ticked. You get a folder with the game's program, plus one .zip to send to anyone. Players unzip it and double-click the program. They don't need Ember.

## Credits

See [CREDITS.txt](CREDITS.txt). Models by Kay Lousberg (KayKit, CC0). Music by Tanner Helland (CC BY 4.0). Sounds by many recordists under CC0, CC BY and CC BY-SA. Level design, story and scripts by the Ember project (MIT).
