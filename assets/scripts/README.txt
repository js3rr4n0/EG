Lua scripts (Ember 4.0)
=======================

Give any object the "Lua script" behaviour and pick a .lua file from this folder. The file can define these
functions (all optional):

    function start() end            when the game starts (and again when you save the file while playing)
    function update(dt) end         every frame; dt = seconds since the last one
    function touch(other) end       something solid touched it
    function enter(other) end       something walked into it (the object needs a trigger collider)
    function death() end           its health reached 0
    function interact(user, action) end   the player pressed E here (set "Prompt (E)"), or a character used it

Objects are numbers. Every function that takes an object uses this one when you leave it out.

The ember table
---------------
Objects     ember.self()  ember.player()  ember.find("Door")  ember.find_all("Enemy")  ember.name(o)  ember.tag(o)
            ember.exists(o)  ember.copy(o, x, y, z)  ember.destroy(o)  ember.enable(o, true/false)
Moving      ember.position(o) -> x, y, z    ember.set_position(o, x, y, z)   ember.move(o, dx, dy, dz)
            ember.rotation(o) -> x, y, z    ember.set_rotation(o, x, y, z)   ember.rotate(o, dx, dy, dz)
            ember.set_scale(o, x, y, z)     ember.velocity(o)  ember.set_velocity(o, x, y, z)   ember.distance(a, b)
            (o can be left out: ember.move(0, 1, 0) moves this object up 1 metre)
Input       ember.key("W") held   ember.pressed("E") this frame   ember.mouse(0) left button held
Time        ember.time() seconds since start   ember.hour() time of day 0-24   ember.random() / ember.random(a, b)
Game        ember.message("Hi!", seconds)  ember.objective("Find the key")  ember.score()  ember.add_score(n)
            ember.win("text")  ember.lose("text")  ember.flag("door_open")  ember.set_flag("door_open", 1)
            ember.quest("find_cat", "start" | "step" | "done" | "fail")   ember.quest_step("find_cat") -> 1, 2...
            ember.talk("conversation id", o)   ember.level("levels/cave.scene.json#Cave door") goes there, items and all
Items       ember.give("Potion", n)  ember.take("Key", n) -> true/false  ember.count("Coin")  ember.equip("Iron sword")
            (they work on the player; add an object at the end for someone else: ember.give("Gem", 1, chest))
Stats       ember.stat("Mana")  ember.change_stat("Hunger", -10)  ember.set_stat("Energy", 100)
            (this object's stat when it has one, otherwise the player's; or name the object: ember.stat(o, "Mana"))
Combat      ember.hurt(o, amount, "Fire")  ember.heal(o, amount)  ember.health(o) -> hp, max
            ember.status(o, "Poison", seconds)  ember.cure(o, "Poison")  ember.has_status(o, "Stun")
            ember.set_max_health(o, 300) more health, filled up (ember.set_max_health(o, 300, false) keeps the hp)
            ember.ability(o, "Fox fire", target, angle) uses one of o's abilities now, aimed at target, turned
            angle degrees (fans of shots); the script decides when, so the cooldown is not checked
Looks       ember.color(o, r, g, b)  ember.anim(o, "Run")  ember.effect("Sparks", x, y, z, scale)
Feel        ember.shake(0.4) the camera trembles   ember.hitstop(0.05, 0.05) the world freezes for a blink
            ember.time_scale(0.3, 1.2) slow motion for 1.2 real seconds; both end by themselves
Sound       ember.sound("sounds/coin.wav", 0.8)  ember.sound("sounds/bell.ogg", 1, o) from where o is
            ember.music("music/night.ogg", 0.7) the level's music from now on ("" = silence)
World       ember.ground(x, z) height of the terrain   ember.bake_navigation() maps where characters walk again   ember.env("fogDensity")  ember.set_env("fogDensity", 0.001)
            (fogDensity fogHeightFalloff timeOfDay exposure saturation contrast temperature cloudCover sunIntensity
             bloom godRays vignette styleAmount volumetric windStrength)
Brains      ember.brain(o, "Flee")   the state the object's Brain goes to
Debug       ember.log("anything", 1, 2)   shows in the editor's Console

Scripts can't open files or run programs. A script that runs too long (an endless loop) stops with an error,
and the editor shows the error under the file name until you save it again.
