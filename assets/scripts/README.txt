Lua scripts (Ember 4.1)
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

New in 4.1 (for whole games written in Lua, like PACKMARE)
----------------------------------------------------------
Files       ember.include("scripts/part.lua") runs another file here   ember.data("data/x.json") -> a table
            ember.save("slot", table)  ember.load("slot") -> table or nil  ember.delete_save("slot")   ember.tr("text")
Objects     ember.create{name="Box", mesh="models/box.glb", front=1, position={x,y,z}, rotation={0,90,0}, clip="Idle",
            pointLight={intensity=2, range=5}, boxCollider={halfExtents={.5,.5,.5}}} any part of a level file works
            ember.preload(file)  ember.set_mesh(o, file)  ember.hide_parts(o, {"Flame"})  ember.glow(o, r, g, b)
            ember.text_on(o, "text", "second", "third")  ember.param(o, "Behaviour", "setting", value)
            ember.light(o, strength, r, g, b, range, cone)  ember.ambient(r, g, b, strength)
Lamps       pointLight={intensity=3, range=8, cone=120, shadows=true, real=true, size=.06, bounce=.5, air=1}   a lamp with a shadow
            real = strong close to it and weak far away   size = the lamp in metres (bigger = softer shadow)   bounce = light that
            comes back from the floor or wall it hits   air = how much of its light is seen in the air. Up to 32 lights, 16 of them
            lamps with shadows (they share the picture of the sun's shadow, so they cost no extra memory)
Glow        ember.emit(o, 3)   what the model itself gives off: 0 a lamp that is off, 3 a lit one
            ember.part(o, "Dress", r, g, b, emit, roughness)   one part of a model in another colour   ember.part(o) takes it off
Holding     ember.attach(o, "Arms", "Hand", x, y, z, rx, ry, rz, scale)  ember.detach(o)  ember.bone(o, "Hand") -> x,y,z,rx,ry,rz
            ember.hold_by(o, "Camera") which of its own bones lands on the target
Arms        ember.reach(o, "Hand_R", {to="Cam", at={x,y,z}, turn={w,x,y,z}, shoulder={x,y,z}, elbow={x,y,z}, upper="Arm_R",
            lower="Forearm_R", weight=1, stretch=1.2}): the hand goes to that place and the arm follows from the shoulder; the
            fingers keep their animation. Places are in the space of "to" ("" = the world). ember.reach(o, "Hand_R") lets go
Fingers     ember.pose_parts(o, {Bone={w,x,y,z}, ...}, weight)   turns single bones on top of the clip (each finger of a hand, a lever)
Shape keys  ember.morph(o, "pop", 0.5)   or   ember.morph(o, "models/Other.glb", 0.5)   halfway to another shape with the same mesh
Loose bits  ember.pieces(o, {mesh={"models/Peanut.glb"}, radius=.012, size=1, box={w,h,d}, floor=.02, count=300})   they pile up inside a box
            ember.pieces_set(o, {lid=true, hidden=false, burnt=.5, height=.3, floor=.02, bodies={{x,y,z, hx,hy,hz, yaw}, ...}})
            ember.pieces_push(o, x, y, z, radius)   a hand that goes through them
Phones      ember.touch_screen()   true on a touch screen.   ember.ui.touch(key, x, y, w, h)   that rectangle presses the key
Animation   ember.play(o, "Clip", loop, speed, start, blend)  ember.anim_time(o) -> now, length  ember.pause_anim(o)
Camera      ember.camera() -> x,y,z,rx,ry,rz  ember.set_camera(x, y, z, rx, ry, rz)  ember.set_camera() gives it back
            ember.camera_bone(o, "Camera", 0..1)  ember.forward()  ember.fov(60)  ember.set_look(yaw, pitch)
Player      ember.freeze(true)  ember.crouching()  ember.free_mouse(true)  ember.clicked(0)  ember.mouse_delta()  ember.scroll()
World       ember.ray(x,y,z, dx,dy,dz, distance) -> distance, object, x, y, z, and the way the surface looks nx, ny, nz
            ember.path(o, x, y, z) -> points around walls
Sound       ember.loop(file, volume, "ambience"|"music"|"effects", o, range) -> handle   ember.loop_volume(h, v)
            ember.loop_position(h, x, y, z)  ember.stop_loop(h)  ember.sound_at(file, x, y, z, volume, range, pitch)
Menus       ember.own_menus(true) the script draws title and pause (Esc is yours)  ember.settings()  ember.quit()
            ember.language() -> "en"/"es"...   ember.stats() -> memory MB, pictures on the graphics card MB, objects
Screen      function gui() end   runs every frame; draw with ui (the screen is 1080 tall, colours are {r,g,b,a} 0..1)
            ui.width()  ui.rect(x,y,w,h,color,round,border)  ui.text(x,y,size,"words",color,font,"left|center|right",wrap)
            ui.gradient(x,y,w,h,top,bottom)  ui.line(x0,y0,x1,y1,color,thick)  ui.circle(x,y,r,color,border)
            ui.image(file,x,y,w,h,color,degrees)  ui.measure(size,text,font,wrap)  ui.mouse()  ui.clicked()  ui.typed()  ui.key("Enter")
Wear        ember.mark(o, x, y, z, radius, "water|burn|oil|mud|ink|blood", strength, embers)  ember.cool(o, amount)  ember.clear_wear(o)
            ember.dent(o, x, y, z, px, py, pz, radius)  ember.crush(o, 0..1)     (points are in the model's own space: ember.to_local)
            ember.stick(o, "canvas:name", x, y, z, "front|top|back", width, height, v0, v1)     a label on the surface
            ember.tape(o, ax,ay,az, bx,by,bz, nx,ny,nz, half_width, number, depth) -> number: a strip of tape from a to b on the side
            that looks to n; give its number back to change it while it is pulled, and depth for walls that are not flat
            ember.burnt(o, 0..1)  ember.soaked(o, 0..1)     the whole thing burns to charcoal or gets wet
            ember.burnt(o, -0.8)   burnt long ago: charcoal without embers
Parts       ember.skin_part(o, "Screen", "canvas:name", glow)  ember.turn_part(o, "Needle", rx, ry, rz) (without numbers: the animation moves it again)
Space       ember.to_local(o, x, y, z, direction?)  ember.to_world(...)  ember.size(mesh)  ember.on_screen(x, y, z, width)
Head        ember.head(x, y, z, pitch, yaw, roll): steps and breathing on top of the camera   ember.held(0): a mouse button is down
Light       ember.shadows(o, on)  ember.rim(o, strength, r, g, b)  ember.tint(o, r, g, b, a)
Pictures    ui.canvas("name", 512, 512, {r,g,b,a}) ... ui.canvas()     what is drawn in between becomes the picture "canvas:name"
Files       project.json: "loading" {font, background, color, title, subtitle, text, image} = your own loading screen,
            "preload" [files the scripts ask for later], "settings": "simple" = an options page with only what a player needs,
            "fixedCamera": true = the game decides the lens: no field of view and no depth of field for the player to change
Animator    keepPose: the pieces that a clip does not move stay where the last clip left them

Scripts can't open files or run programs. A script that runs too long (an endless loop) stops with an error,
and the editor shows the error under the file name until you save it again.
