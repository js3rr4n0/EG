-- PACKMARE, night 1. The numbers are in data/nights.json and the words in data/texts.json.
local E = ember
local MODEL, TEXT, DATA = E.data("data/models.json"), E.data("data/texts.json"), E.data("data/nights.json")
local BAL, NIGHT = DATA.balance, DATA.nights[1]
local lang = (E.language():sub(1, 2) == "en" or E.language() == "English") and "en" or "es"
local function T(k) return TEXT[lang][k] or k end
local function snd(n) return "sounds/" .. n .. ".ogg" end
local function clamp(v, a, b) return v < a and a or v > b and b or v end

-- ---------------------------------------------------------------- state ---
S = {mode = "title", busy = false, sel = 1, term = {lines = {}, input = ""}, fade = 1, jump = false, fps = 60, perf = false}
local P                      -- the package on the table (nil between packages)
local N                      -- the night: package number, results, alert, clock
local tasks, hud, held, box = {}, {}, nil, nil
local arms, player = E.find("Brazos"), nil
local OX, OZ = 7.3, -4.6     -- room 01
local SLOT = {belt = {OX + 1.25, .76, OZ - 1.0}, table = {OX + .12, .91, OZ - 1.0}, scale = {OX - 1.65, 1.0, OZ - 1.1}}
local BEACON = {}

local function run(f) local c = coroutine.create(f); tasks[#tasks + 1] = c end
local function wait(t) while t > 0 do t = t - coroutine.yield() end end
local function step_tasks(dt)
  for i = #tasks, 1, -1 do
    local c = tasks[i]
    local ok, err = coroutine.resume(c, dt)
    if not ok then E.log("ERROR " .. tostring(err)); S.busy = false; E.freeze(false) end
    if coroutine.status(c) == "dead" then table.remove(tasks, i) end
  end
end
local function say(k, t) hud.msg, hud.msg_t = T(k), t or 5 end
local function dist(x, y, z) local a, b, c = E.camera(); return math.sqrt((a - x) ^ 2 + (b - y) ^ 2 + (c - z) ^ 2) end

-- ----------------------------------------------------------------- hands ---
local function hands_free()
  E.attach(arms, "Cam", "", 0, 0, 0, 0, 0, 0, 1); E.hold_by(arms, "")
  E.play(arms, held and held.hold or "Reposo", true, 1, nil, .25)
end
-- an action played on an object: the arms sit at the object and the camera follows their "Camara" bone
local function act_at(x, y, z, yaw, clip, dur, events)
  S.busy = true; E.freeze(true)
  E.detach(arms); E.set_position(arms, x, y, z); E.set_rotation(arms, 0, yaw, 0); E.play(arms, clip, false, 1, 0, 0)
  local t, i = 0, 1
  while t < dur do
    E.camera_bone(arms, "Camara", clamp(math.min(t / .4, (dur - t) / .4), 0, 1))
    while events and events[i] and t >= events[i][1] do events[i][2](); i = i + 1 end
    t = t + coroutine.yield()
  end
  while events and events[i] do events[i][2](); i = i + 1 end
  E.camera_bone(); hands_free(); E.freeze(false); S.busy = false
end
local function act(clip, dur, events)   -- an action in front of the camera; the player can keep walking
  S.busy = true
  E.play(arms, clip, false, 1, 0, .08)
  local t, i = 0, 1
  while t < dur do
    while events and events[i] and t >= events[i][1] do events[i][2](); i = i + 1 end
    t = t + coroutine.yield()
  end
  while events and events[i] do events[i][2](); i = i + 1 end
  hands_free(); S.busy = false
end

-- ----------------------------------------------------------------- tools ---
local TOOLS = {
  {name = "Escaner", hold = "Escaner_Sostener", hide = {"Escaner_Laser_Haz", "Escaner_Laser_Punto"}},
  {name = "Cuter", hold = "Cuter_Sostener"},
  {name = "Pistola_Cinta", hold = "Pistola_Cinta_Sostener"},
  {name = "Sello_Alaska", hold = "Reposo", verdict = "APROBADO", ink = {.1, .35, .14}},
  {name = "Sello_China", hold = "Reposo", verdict = "CUARENTENA", ink = {.6, .1, .08}},
  {name = "Sello_Transiberiano", hold = "Reposo", verdict = "CONFIDENCIAL", ink = {.1, .15, .45}}}
for _, t in ipairs(TOOLS) do
  t.id = E.find("R01." .. t.name)
  if t.id then t.home = {E.position(t.id)}; t.rot = {E.rotation(t.id)}; if t.hide then E.hide_parts(t.id, t.hide) end end
end
local function tool_label(t) return t.verdict and (T("seal") .. " " .. T(t.verdict)) or T(t.name) end
local function drop_tool()
  if not held then return end
  E.detach(held.id); E.set_position(held.id, held.home[1], held.home[2], held.home[3]); E.set_rotation(held.id, held.rot[1], held.rot[2], held.rot[3]); E.set_scale(held.id, 1, 1, 1)
  E.sound(snd("Brazos_Guardar"), .5); held = nil; hands_free()
end
local function take_tool(t)
  drop_tool(); held = t
  E.attach(t.id, "Brazos", "Objeto", 0, 0, 0, 0, 0, 0, 1); hands_free()
  E.sound(snd("Brazos_Tomar"), .6)
end

-- -------------------------------------------------------------- packages ---
local function data() return NIGHT.packages[N.i] end
local function words() return data()[lang] end
local function alert(v, why) N.alert = clamp(N.alert + v, 0, 100); if v > 0 then S.flash = 1; E.sound(snd("Fluorescente_Parpadeo"), .6) end end
local function save()
  E.save("packmare", {i = N.i, clock = N.clock, alert = N.alert, results = N.results, log = N.log, tape = N.tape, sealed = N.sealed})
end
local function place(slot)
  local s = SLOT[slot]; P.at = slot
  E.set_position(P.id, s[1], s[2], s[3]); E.set_rotation(P.id, 0, 0, 0)
end
local function clear_package()
  if not P then return end
  for _, o in ipairs({P.id, P.inside, P.mark}) do if E.exists(o) then E.destroy(o) end end
  if P.loop then E.stop_loop(P.loop) end
  P = nil
end
local function arrive()
  local d = data()
  clear_package()
  P = {id = E.create{name = "Paquete", mesh = MODEL[d.box], front = 1, position = {OX + 3, .76, OZ - 1}, animator = {clip = "", playing = false, loop = false}},
       at = "moving", tape = true, winding = d.music and BAL.music_box_seconds or nil}
  E.sound(snd("Campana_Entrada"), .7, E.find("R01.Campana_Industrial")); say("bell")
  local belt = E.loop(snd("Cinta_Bucle"), .5, "effects", E.find("R01.Cinta_Rodillos"), 9)
  E.sound(snd("Chute_Pasar_Paquete"), .7, P.id)
  if d.music then P.loop = E.loop(snd("Reloj_Tic"), .8, "effects", P.id, 6) end
  local x = OX + 3
  while x > SLOT.belt[1] do x = x - .45 * coroutine.yield(); E.set_position(P.id, x, .76, OZ - 1); if P.loop then E.loop_position(P.loop, x, .8, OZ - 1) end end
  E.stop_loop(belt); place("belt")
  if d.knock and not N.sealed then N.knock = 0 end
end
local function finish_night() S.mode = "report"; E.free_mouse(true); E.freeze(true); E.sound(snd("Altavoz_Turno_Fin"), .8); E.delete_save("packmare"); E.save("packmare_done", {night = 1}) end
local function judge()
  local d, w, r = data(), words(), {}
  r.code, r.stamp, r.ok = d.code, P.stamp, P.stamp == d.verdict
  r.notes = {w.why}
  if not r.ok then alert(BAL.wrong_verdict) end
  local function err(k) r.notes[#r.notes + 1] = T(k); r.ok = false; alert(BAL.process_error) end
  if d.sealed and P.opened then err("e_opened") end
  if not P.scanned then err("e_unscanned") end
  if not P.weighed then err("e_unweighed") end
  N.results[#N.results + 1] = r
end
local function dispatch()
  if P.open or not P.tape then say("need_tape"); return end
  if not P.stamp then say("need_stamp"); return end
  S.busy = true; P.at = "moving"
  E.sound(snd("Desvio_Palanca"), .6)
  if P.loop then E.stop_loop(P.loop); P.loop = nil end
  local belt, x = E.loop(snd("Cinta_Bucle"), .5, "effects", E.find("R01.Cinta_Rodillos"), 9), SLOT.belt[1]
  S.busy = false
  while x < OX + 3.1 do x = x + .6 * coroutine.yield(); E.set_position(P.id, x, .76, OZ - 1); if P.mark then E.set_position(P.mark, x + P.mx, P.my, P.mz) end end
  E.stop_loop(belt); judge(); clear_package()
  N.i = N.i + 1; save()
  while N.knock or N.taken do coroutine.yield() end
  wait(6)
  if N.i > #NIGHT.packages then finish_night() else arrive() end
end
local function lift()
  local s = SLOT[P.at]; drop_tool()
  E.sound(snd("Brazos_Caja_Levantar"), .7)
  E.attach(P.id, "Brazos", "Objeto", 0, 0, 0, 0, 0, 0, 1)
  P.at = "hands"; act_at(s[1], s[2], s[3], 0, "Caja_Levantar", 1.9)
  box = true; E.attach(arms, "Cam", "", 0, 0, 0, 0, 0, 0, 1); E.hold_by(arms, "Camara"); E.play(arms, "Caja_Sostener", true, 1, 0, .1)
end
local function put(slot)
  local s = SLOT[slot]; box = nil; E.hold_by(arms, "")
  E.sound(snd("Brazos_Caja_Dejar"), .7)
  act_at(s[1], s[2], s[3], 0, "Caja_Dejar", 3.2)
  E.detach(P.id); E.set_scale(P.id, 1, 1, 1); place(slot)
  if slot == "scale" then P.weighed = true; E.sound(snd("Bascula_Plato"), .8, P.id) end
end
local function open_box()
  local s = SLOT[P.at]; drop_tool()
  local d = data()
  act_at(s[1], s[2], s[3], 0, "Caja_Abrir", 5.4, {{1.0, function()
    E.play(P.id, "Abrir_Superior", false, .4, 0, 0); E.sound(snd("Caja_Abrir"), .8, P.id)
    P.inside = E.create{name = "Contenido", mesh = MODEL[d.content], front = 1, position = {s[1], s[2] + .02, s[3]}, clip = d.music and "Cerrada" or ""}
  end}})
  P.open, P.opened = true, true
end
local function close_box()
  local s = SLOT[P.at]; drop_tool()
  act_at(s[1], s[2], s[3], 0, "Caja_Cerrar", 5.0, {{.9, function() E.play(P.id, "Cerrar_Superior", false, .55, 0, 0); E.sound(snd("Caja_Cerrar"), .8, P.id) end},
    {4.0, function() if E.exists(P.inside) then E.destroy(P.inside) end; P.inside = nil end}})
  P.open = false
end
local function wind()
  local s = SLOT[P.at]; drop_tool()
  act_at(s[1], s[2] + .02, s[3], 0, "Musical_Cuerda", 5.2, {{.95, function() E.play(P.inside, "Dar_Cuerda", false, 1, 0, 0); E.sound(snd("Caja_Musical_Dar_Cuerda"), .9, P.id) end}})
  P.winding, P.sick, P.wound = BAL.music_box_seconds * 1.5, false, true
end
local function use_tool()
  local t = held
  if t.name == "Escaner" then
    E.hide_parts(t.id, {})
    act("Escaner_Leer", 1.5, {{.45, function() E.play(t.id, "Escanear", false); E.sound(snd("Escaner_Bip"), .8) end}})
    E.hide_parts(t.id, t.hide)
    if not P.scanned then P.scanned = true; N.scans[data().code] = N.i; say("scanned") end
  elseif t.name == "Cuter" then
    if P.tape and not P.stamp then
      act("Cuter_Cortar", 1.6, {{.4, function() E.sound(snd("Cinta_Cortar"), .9) end}, {.9, function() E.play(P.id, "Despegar_Cinta_Sup", false, 1.2, 0, 0) end}})
      P.tape = false
    end
  elseif t.name == "Pistola_Cinta" then
    if not P.tape and not P.open then
      act("Pistola_Cinta_Pegar", 2.1, {{.5, function() E.play(t.id, "Jalar", false, 1.25); E.sound(snd("Cinta_Jalar"), .9) end}})
      P.tape = true; E.play(P.id, "Despegar_Cinta_Sup", false, 0, 0, 0)
    end
  elseif t.verdict then
    if P.stamp then say("stamped") elseif P.open or not P.tape then say("need_tape")
    else
      act("Sello_Estampar", 1.8, {{.75, function()
        E.sound(snd("Sello_Estampar"), 1); P.stamp = t.verdict
        local s = SLOT[P.at]; local top = data().box == "Caja_L" and .46 or data().box == "Caja_S" and .2 or .32
        P.mx, P.my, P.mz = .02, s[2] + top, s[3] + .03
        P.mark = E.create{name = "Tinta", position = {s[1] + P.mx, P.my, P.mz}, rotation = {0, 8, 0}, scale = {.2, .06, .075},
          decal = {texture = "textures/" .. (DATA.stamp or "06_Etiquetas_y_Lacre/D_Sello_Marco_Vacio.png"), color = {t.ink[1], t.ink[2], t.ink[3], .9}},
          behaviours = {{type = "TextOnObject", params = {text = T(t.verdict), font = 1}}}}
      end}})
    end
  end
end

-- ---------------------------------------------------------------- doors ---
local doors = {}
local function door(name, x, z, red, solid)
  local id = E.find(name); if not id then return end
  local d = {id = id, x = x, z = z, red = red, open = false, wall = E.create{name = name .. ".Paso", position = {x, 1.1, z}, rotation = {0, solid or 0, 0}, boxCollider = {halfExtents = {.68, 1.1, .1}}}}
  doors[#doors + 1] = d; return d
end
local function toggle_door(d)
  local o = not d.open; d.moving = true
  E.play(d.id, o and "Abrir" or "Cerrar", false, 1, 0, 0)
  E.sound(snd(d.red and "Volante_Puerta" or (o and "Puerta_Gris_Abrir" or "Puerta_Gris_Cerrar")), .8, d.id)
  if not held and not box then run(function() act("Puerta_Empujar", 1.6) end) end
  if not o then E.enable(d.wall, true) end
  wait(1.4); if o then E.enable(d.wall, false) end
  d.open, d.moving = o, false
end
local left                      -- the red door that is knocked on
local function seal_left()
  E.sound(snd("Volante_Sello"), .9, left.id); drop_tool()
  act_at(left.x, 0, left.z, 0, "Volante_Girar", 4.5)
  N.knock, N.sealed = nil, true; say("sealed"); save(); for _, b in ipairs(BEACON) do E.light(b, 0) end
end

-- ----------------------------------------------------------------- death ---
local function die()
  if N.taken then return end
  N.taken = true; S.mode = "taken"; drop_tool()
  if box then box = nil; E.detach(P.id); place("table") end
  E.sound(snd("Luz_Se_Va"), .9); say("coming", 4); E.freeze(true); wait(1.5)
  local px, _, pz = E.position(player)
  local rx, ry = E.rotation(E.find("Cam"))
  local en = E.create{name = "Enemigo", mesh = MODEL.Enemigo_Real, front = 1, position = {px, 0, pz}, rotation = {0, 0, 0}, clip = "Matar"}
  E.play(en, "Matar", false, 1, 0, 0); E.sound(snd("Enemigo_Matar"), 1)
  act_at(px, 0, pz, 0, "Enemigo_Matar", 5.6)
  E.freeze(true); S.fade = 1; E.destroy(en); S.mode = "dead"; S.sel = 1; E.free_mouse(true); E.freeze(true)
end

-- ------------------------------------------------------------ the night ---
local function start_night(saved)
  tasks = {}; clear_package(); held = held and drop_tool() or nil; box = nil
  N = {i = 1, clock = 0, alert = 0, results = {}, scans = {}, log = false, tape = false, sealed = false}
  if saved then for k, v in pairs(saved) do N[k] = v end end
  if type(N.results) ~= "table" then N.results = {} end
  for i = 1, N.i - 1 do N.scans[NIGHT.packages[i].code] = i end
  S.mode, S.busy, S.fade, S.jump = "play", false, 1, false; hud = {}
  E.set_camera(); E.camera_bone(); E.freeze(false); E.free_mouse(false); hands_free(); E.enable(arms, true)
  E.set_position(player, OX - .3, .02, OZ + 1.5); E.set_look(0, -4)
  E.music("music/02a_Ambiente_Noches_1_2.ogg", .5)
  run(function() wait(2); if N.i == 1 then E.sound(snd("Altavoz_Turno_Inicio"), .8, E.find("R00.Altavoz")); wait(9) end; if N.i > #NIGHT.packages then finish_night() else arrive() end end)
end
local function to_title() tasks = {}; if P then clear_package() end; S.mode, S.sel = "title", 1; E.free_mouse(true); E.freeze(true); E.set_camera(-9.4, 1.55, .15, 0, -90, 0); E.detach(arms); E.set_position(arms, 0, -20, 0); E.music("music/01_Backtrack_Tema_Principal.ogg", .6); S.saved = E.load("packmare") end

-- ----------------------------------------------------- what is looked at ---
local function targets()
  local list = {}
  local function add(x, y, z, r, key, label, fn, f_label, f_fn, click, c_fn) list[#list + 1] = {x = x, y = y, z = z, r = r, label = label, fn = fn, f_label = f_label, f_fn = f_fn, click = click, c_fn = c_fn} end
  if box then
    for k, s in pairs(SLOT) do add(s[1], s[2] + .1, s[3], 2.2, k, T("put"), function() run(function() put(k) end) end) end
  else
    if P and SLOT[P.at] then
      local s, fl, ff, cl = SLOT[P.at], nil, nil, nil
      if P.inside and data().music and P.open and (P.winding or 0) < BAL.music_box_seconds then fl, ff = T("wind"), function() run(wind) end
      elseif P.open then fl, ff = T("close"), function() run(close_box) end
      elseif not P.tape then fl, ff = T("open"), function() run(open_box) end end
      if held then cl = held.verdict and (T("stamp") .. " " .. T(held.verdict)) or T(held.name == "Escaner" and "scan" or held.name == "Cuter" and "cut" or "tape") end
      add(s[1], s[2] + .15, s[3], 2.2, "box", P.open and T("box") or T("lift"), not P.open and function() run(lift) end or nil, fl, ff, cl, function() run(use_tool) end)
      if P.at == "belt" then add(OX + 1.75, .95, OZ - .75, 2.0, "send", T("send"), function() run(dispatch) end) end
    end
    for _, t in ipairs(TOOLS) do if t.id and t ~= held then add(t.home[1], t.home[2] + .03, t.home[3], 1.9, t.name, T("take") .. ": " .. tool_label(t), function() take_tool(t) end) end end
    add(-.45 - 0 + .9 - .9, 1.12, OZ - .72, 1.7, "crt", T("terminal"), function() S.mode = "terminal"; E.freeze(true); E.sound(snd("Tecla_1"), .6); S.term.input = "" end)
    if N.log and not N.tape then add(OX - .95, .9, OZ - 2.4, 1.8, "drawer", T("drawer"), function()
      N.tape = true; save(); local a = E.find("R01.Archivero"); E.play(a, "Abrir_1", false); E.sound(snd("Archivero_Abrir"), .8, a)
      run(function() wait(1); E.sound(snd("Casetera_Tecla"), .8); E.sound(snd("Casete_1"), 1); hud.sub, hud.sub_t = T("cassette"), 45 end) end) end
  end
  for _, d in ipairs(doors) do if not d.moving then
    if d == left then if N.knock then add(d.x + .3, 1.2, d.z + .1, 1.9, "wheel", T("wheel"), function() run(seal_left) end) else add(d.x, 1.2, d.z, 1.6, "l", T("locked")) end
    else add(d.x, 1.2, d.z, 1.8, "door", T(d.open and "doorc" or "door"), function() run(function() toggle_door(d) end) end) end end end
  local cx, cy, cz = E.camera(); local fx, fy, fz = E.forward()
  local best, score = nil, .9
  for _, t in ipairs(list) do
    local dx, dy, dz = t.x - cx, t.y - cy, t.z - cz; local l = math.sqrt(dx * dx + dy * dy + dz * dz)
    if l < t.r then local c = (dx * fx + dy * fy + dz * fz) / l; if c > score then best, score = t, c end end
  end
  return best
end

DBG = E.load("debug") ~= nil
-- steps: Paso_Concreto_1 Paso_Concreto_2 Paso_Concreto_3 Paso_Concreto_4 Paso_Concreto_5 Paso_Concreto_6 Paso_Concreto_7 Paso_Concreto_8 Paso_Azulejo_1 Paso_Azulejo_2 Paso_Azulejo_3 Paso_Azulejo_4 Paso_Azulejo_5 Paso_Azulejo_6 Paso_Azulejo_7 Paso_Azulejo_8
-- ---------------------------------------------------------------- update ---
local stepd, light_t = 0, 0
function start()
  player = E.player(); E.own_menus(true)
  for _, m in ipairs({"Caja_M", "Caja_S", "Caja_L"}) do E.preload(MODEL[m]) end
  left = door("R00.Puerta_Pesada", -6.4, -1.5, true); door("R00.Puerta_Pesada.2", .9, -1.5, true); door("R00.Puerta_Pesada.3", 7.3, -1.5, true); door("R01.Puerta_Gris", 4.1, -6.2, false, 90)
  for _, n in ipairs({"R00.Baliza_Roja", "R00.Baliza"}) do BEACON[#BEACON + 1] = E.find(n) end
  BEACON = {E.find("R00.Baliza")}
  to_title()
  local bot = E.load("autotest"); if bot then E.delete_save("autotest"); BOT = bot; start_night({i = bot.from or 1}); run(autotest) end
end
function update(dt)
  S.fps = S.fps + ((dt > 0 and 1 / dt or 60) - S.fps) * .05
  S.fade = clamp(S.fade + (S.mode == "dead" and dt or -dt * .7), 0, 1); S.flash = clamp((S.flash or 0) - dt * .6, 0, 1)
  if hud.msg_t then hud.msg_t = hud.msg_t - dt; if hud.msg_t <= 0 then hud.msg, hud.msg_t = nil, nil end end
  if hud.sub_t then hud.sub_t = hud.sub_t - dt; if hud.sub_t <= 0 then hud.sub, hud.sub_t = nil, nil end end
  if S.mode == "play" or S.mode == "terminal" or S.mode == "taken" then step_tasks(dt) end
  if S.mode ~= "play" and S.mode ~= "terminal" then return end
  -- the clock runs to 05:50 and waits there for the last package
  N.clock = math.min(N.clock + dt / BAL.day_seconds * 6, math.max(5.83, N.clock)); N.alert = clamp(N.alert - BAL.alert_cooldown * dt, 0, 100)
  if P and P.winding and P.at ~= "moving" then
    local b = P.winding; P.winding = b - dt
    if b > 20 and P.winding <= 20 then say("music_warn") end
    if P.winding <= 0 then
      if not P.sick then P.sick = true; say("music_sick", 8); E.sound(snd("Caja_Musical_Vals_Enfermo"), .9, P.id) end
      N.alert = clamp(N.alert + 2.2 * dt, 0, 100)
    end
    if P.loop then local x, y, z = E.position(P.id); E.loop_position(P.loop, x, y, z); E.loop_volume(P.loop, .3 + .5 * clamp(P.winding / 40, 0, 1)) end
  end
  if N.knock then
    local k = N.knock; N.knock = k + dt
    if math.floor(k / 9) ~= math.floor(N.knock / 9) or k == 0 then
      E.sound(snd("Golpe_Tres_Uno_Tres"), 1, left.id); E.play(left.id, "Golpes_De_Afuera", false, 1, 0, 0)
      if k == 0 then say("knock", 8) elseif N.knock > BAL.knock_seconds * .6 then say("knock2") end
    end
    if BEACON[1] then E.light(BEACON[1], 1.2 + math.sin(N.knock * 6)) end
    if N.knock > BAL.knock_seconds then N.knock = nil; N.alert = 100 end
  end
  if N.alert >= 99 and not N.taken and not S.busy then run(die) end
  S.look = nil
  if S.mode == "play" and not S.busy and not S.jump then
    local t = targets(); S.look = t
    if DBG and E.pressed("E") then E.log("E", t and t.label or "-") end
    if t then
      if E.pressed("E") and t.fn then t.fn() elseif E.pressed("F") and t.f_fn then t.f_fn() elseif E.clicked(0) and held and t.click and t.c_fn then t.c_fn() end
    end
    if E.pressed("Q") and held then drop_tool() end
  end
  local vx, _, vz = E.velocity(player); local v = math.sqrt(vx * vx + vz * vz)
  stepd = stepd + v * dt
  if stepd > (E.crouching() and 1.0 or .78) and v > .3 then
    stepd = 0; local _, _, z = E.position(player)
    E.sound(snd((z > -1.5 and "Paso_Concreto_" or "Paso_Azulejo_") .. math.random(1, 8)), E.crouching() and .15 or v > 2.5 and .6 or .35)
  end
  if BOX_WALK ~= (box and v > .5) and box and not S.busy then BOX_WALK = v > .5; E.play(arms, BOX_WALK and "Caja_Caminar" or "Caja_Sostener", true, 1, nil, .25) end
end

-- ---------------------------------------------------------------- screen ---
local PAPER, INK, CRT = {.82, .77, .65, 1}, {.12, .1, .08, 1}, {.45, 1, .55, 1}
local TYPE = "fonts/SpecialElite.ttf"
local function menu(x, y, items, col, size)
  local mx, my = ui.mouse()
  for i, it in ipairs(items) do
    local yy = y + (i - 1) * size * 1.7; local w = ui.measure(size, it[1], TYPE) + 60
    if mx > x and mx < x + w and my > yy - 8 and my < yy + size + 12 then S.sel = i; if ui.clicked() then E.sound(snd("Tecla_2"), .6); it[2](); return end end
    ui.text(x, yy, size, (S.sel == i and "[ " or "  ") .. it[1] .. (S.sel == i and " ]" or ""), S.sel == i and col or {col[1], col[2], col[3], .55}, TYPE)
  end
  if E.pressed("Down") then S.sel = S.sel % #items + 1 elseif E.pressed("Up") then S.sel = (S.sel - 2) % #items + 1 elseif E.pressed("Enter") then items[clamp(S.sel, 1, #items)][2]() end
end
local function clock() local h = math.floor(N.clock); return string.format("%02d:%02d", h, math.floor((N.clock - h) * 60)) end
local function term_out(s) local l = S.term.lines; l[#l + 1] = s; while #l > 15 do table.remove(l, 1) end end
local function manifest(code)
  local i = N.scans[code]; if not i then term_out(T("term_none")); return end
  local d = NIGHT.packages[i]; local w = d[lang]
  term_out("---- " .. code .. " ----"); term_out(T("from") .. ": " .. w.from); term_out(T("to") .. ": " .. w.to); term_out(T("goods") .. ": " .. w.goods)
  term_out(string.format("%s: %.1f KG", T("weight"), d.declared)); if w.note ~= "" then term_out(T("note") .. ": " .. w.note) end
end
local function command(c)
  c = c:upper(); term_out("> " .. c); E.sound(snd("Tecla_2"), .6)
  if c == "LOG_1984" then
    if N.clock < 2 then N.log = true; term_out(T("term_log")); E.sound(snd("Impresora_Matricial"), .9, E.find("R02.Impresora_Matricial")); save() else term_out(T("term_late")) end
  elseif c == "AYUDA" or c == "HELP" then term_out(T("term_cmds")); for k in pairs(N.scans) do term_out("  " .. k) end
  elseif c == "SALIR" or c == "EXIT" then S.mode = "play"; E.freeze(false)
  else local code = c:match("KV%-%d+"); if code then manifest(code) elseif c == "" and P and P.scanned then manifest(data().code) else term_out(T("term_bad")) end end
end
function gui()
  local W = ui.width(); local esc = ui.key("Escape")
  if E.pressed("F8") and N then S.jump = not S.jump; E.free_mouse(S.jump); S.sel = 1 end
  if E.pressed("F10") then S.perf = not S.perf end
  if S.mode == "title" then
    ui.gradient(0, 0, W, 1080, {0, 0, 0, .55}, {0, 0, 0, .8})
    ui.text(140, 170, 130, "PACKMARE", {.8, .76, .64, 1}, TYPE); ui.text(148, 312, 26, "CONSORCIO KESTREL-VANE · PLANTA 04", {.8, .76, .64, .6}, TYPE)
    local m = {{T("new"), function() start_night() end}}
    if S.saved then m[2] = {T("continue"), function() start_night(S.saved) end} end
    m[#m + 1] = {T("options"), E.settings}; m[#m + 1] = {T("quit"), E.quit}
    menu(140, 470, m, {.9, .86, .74, 1}, 36)
  elseif S.mode == "play" or S.mode == "terminal" or S.mode == "taken" then
    if S.mode == "play" and not S.jump then
      ui.text(40, 34, 30, clock(), CRT, TYPE); ui.text(40, 72, 22, string.format("%s %d/%d", T("box"), math.min(N.i, #NIGHT.packages), #NIGHT.packages), {.45, 1, .55, .7}, TYPE)
      if N.alert > 1 then ui.text(40, 106, 20, T("alert"), {1, .35, .25, .9}, TYPE); ui.rect(130, 110, 200, 12, {0, 0, 0, .5}); ui.rect(130, 110, 2 * N.alert, 12, {1, .3, .2, .9}) end
      ui.circle(W / 2, 540, S.look and 5 or 3, {1, 1, 1, S.look and .9 or .35})
      if held then ui.text(W - 40, 1010, 24, tool_label(held), {.85, .82, .7, .8}, TYPE, "right") end
      if S.look then
        local y, t = 575, S.look
        local function line(k, s) ui.text(W / 2, y, 24, "[" .. k .. "]  " .. s, {.95, .92, .82, .95}, TYPE, "center"); y = y + 34 end
        if t.fn then line("E", t.label) elseif t.label and not t.f_fn then ui.text(W / 2, y, 22, t.label, {.9, .9, .85, .6}, TYPE, "center") end
        if t.f_fn then line("F", t.f_label) end
        if t.click and held then line(lang == "es" and "Clic" or "Click", t.click) end
      end
      if P and P.at == "scale" and dist(SLOT.scale[1], 1.1, SLOT.scale[3]) < 2.6 then
        local w = data().real + (data().music and math.random() * .06 - .03 or 0)
        ui.rect(W / 2 - 130, 820, 260, 74, {.02, .06, .03, .9}, 6); ui.text(W / 2, 832, 48, string.format("%.2f kg", w), CRT, TYPE, "center")
      end
      if N.i == 1 and N.clock < .5 then ui.text(W / 2, 1040, 18, T("controls"), {1, 1, 1, .5}, TYPE, "center") end
      if esc and not S.busy then S.mode, S.sel = "pause", 1; E.freeze(true); E.free_mouse(true); esc = false end
    elseif S.mode == "terminal" then
      ui.rect(W / 2 - 620, 110, 1240, 860, {.01, .045, .02, .97}, 18); ui.rect(W / 2 - 620, 110, 1240, 860, {.2, .5, .28, .8}, 18, 4)
      ui.text(W / 2 - 570, 145, 30, T("term_title"), CRT, TYPE); ui.text(W / 2 - 570, 190, 20, T("term_help"), {.45, 1, .55, .6}, TYPE)
      for i, l in ipairs(S.term.lines) do ui.text(W / 2 - 570, 220 + i * 40, 26, l, CRT, TYPE) end
      ui.text(W / 2 - 570, 890, 28, "> " .. S.term.input .. (E.time() % 1 < .5 and "_" or ""), CRT, TYPE)
      local ty = ui.typed(); if ty ~= "" then S.term.input = (S.term.input .. ty):sub(1, 40); E.sound(snd("Tecla_1"), .35) end
      if ui.key("Backspace") then S.term.input = S.term.input:sub(1, -2) end
      if ui.key("Enter") then local c = S.term.input; S.term.input = ""; command(c) end
      if esc then S.mode = "play"; E.freeze(false) end
    end
    if hud.msg then ui.text(W / 2, 930, 28, hud.msg, {.95, .9, .75, clamp(hud.msg_t, 0, 1)}, TYPE, "center", 1300) end
    if hud.sub then ui.text(W / 2, 880, 22, hud.sub, {.8, .8, .8, .7}, TYPE, "center") end
    if S.flash > 0 then ui.rect(0, 0, W, 1080, {.5, 0, 0, S.flash * .25}) end
  elseif S.mode == "pause" then
    ui.rect(0, 0, W, 1080, {0, 0, 0, .6}); ui.rect(W / 2 - 700, 90, 1400, 900, PAPER, 4)
    ui.text(W / 2 - 640, 130, 38, T("pause"), INK, TYPE); ui.text(W / 2 - 640, 210, 25, T("rules"), INK, TYPE, "left", 1260); ui.text(W / 2 - 640, 640, 20, T("controls"), {.3, .2, .15, 1}, TYPE, "left", 1260)
    local function back() S.mode = "play"; E.freeze(false); E.free_mouse(false) end
    menu(W / 2 - 640, 730, {{T("resume"), back}, {T("restart"), function() start_night() end}, {T("options"), E.settings}, {T("menu"), to_title}}, INK, 30)
    if esc then back() end
  elseif S.mode == "dead" then
    ui.rect(0, 0, W, 1080, {0, 0, 0, 1}); ui.text(W / 2, 330, 80, T("dead"), {.7, .1, .08, 1}, TYPE, "center")
    ui.text(W / 2, 450, 30, T("hour") .. " " .. clock() .. "  ·  " .. T("dead_by") .. T("hunter"), {.8, .76, .64, 1}, TYPE, "center")
    menu(W / 2 - 220, 620, {{T("retry"), function() local keep = {log = N.log, tape = N.tape}; start_night(keep) end}, {T("menu"), to_title}}, {.9, .86, .74, 1}, 34)
  elseif S.mode == "report" then
    ui.rect(0, 0, W, 1080, {0, 0, 0, .8}); ui.rect(W / 2 - 760, 50, 1520, 980, PAPER, 4); ui.text(W / 2 - 700, 85, 38, T("report"), INK, TYPE)
    local y = 160
    for _, r in ipairs(N.results) do
      ui.text(W / 2 - 700, y, 25, r.code .. "   " .. T(r.stamp), INK, TYPE); ui.text(W / 2 + 700, y, 25, T(r.ok and "right" or "wrong"), r.ok and {.1, .4, .15, 1} or {.65, .1, .08, 1}, TYPE, "right")
      y = y + 32 + ui.text(W / 2 - 700, y + 32, 20, table.concat(r.notes, " "), {.25, .2, .16, 1}, TYPE, "left", 1400) + 22
    end
    ui.text(W / 2 - 700, 880, 22, T("end1"), {.4, .15, .1, 1}, TYPE, "left", 1400); menu(W / 2 - 700, 950, {{T("menu"), to_title}}, INK, 28)
  end
  if S.jump and N then
    ui.rect(60, 160, 640, 700, {0, 0, 0, .85}, 8); ui.text(90, 185, 28, T("debug"), CRT, TYPE)
    local m = {}; for i, p in ipairs(NIGHT.packages) do m[i] = {p.code .. "  " .. p.verdict, function() E.free_mouse(false); start_night({i = i}) end} end
    m[#m + 1] = {"Golpes / Knocking", function() S.jump = false; E.free_mouse(false); N.sealed = false; N.knock = 0 end}
    m[#m + 1] = {"Muerte / Death", function() S.jump = false; E.free_mouse(false); N.alert = 100 end}
    m[#m + 1] = {"Informe / Report", function() S.jump = false; finish_night() end}; menu(90, 250, m, CRT, 24)
  end
  if S.perf then local a, b, c = E.stats(); ui.text(W - 30, 30, 22, string.format("%d FPS   RAM %d MB   VRAM texturas %d MB   obj %d", S.fps, a, b, c), {1, 1, .5, 1}, "", "right") end
  if S.fade > 0 and S.mode ~= "dead" and S.mode ~= "title" then ui.rect(0, 0, W, 1080, {0, 0, 0, S.fade}) end
end

-- ------------------------------------------- plays the night by itself (tools/tests) ---
function autotest()
  local function until_(f, t) while not f() do t = t - coroutine.yield(); if t < 0 then error("autotest stuck at package " .. N.i) end end end
  local function tool(n) for _, t in ipairs(TOOLS) do if t.name == n or t.verdict == n then take_tool(t) end end; wait(.3) end
  if BOT.die then wait(1); N.alert = 100; return end
  if BOT.term then N.scans["KV-0413"] = 3; wait(1); command("KV-0413"); command("LOG_1984"); S.mode = "terminal"; return end
  if BOT.knock then left.open = false; wait(1); N.knock = 0; E.set_position(player, -5.9, .02, .1); E.set_look(20, -6); return end
  while S.mode == "play" and N.i <= #NIGHT.packages do
    local i = N.i; until_(function() return P and P.at == "belt" end, 60); local d = data()
    lift(); wait(.3); put("scale"); lift(); wait(.2); put("table"); tool("Escaner"); use_tool()
    if not d.sealed then tool("Cuter"); use_tool(); open_box(); if d.music then wind() end; close_box(); tool("Pistola_Cinta"); use_tool() end
    tool(BOT.wrong and "CONFIDENCIAL" or d.verdict); use_tool(); if N.knock then seal_left() end
    lift(); put("belt"); run(dispatch); until_(function() return N.i > i or S.mode ~= "play" end, 40)
    local r = N.results[#N.results]; E.log(string.format("AUTOTEST %s %s ok=%s alert=%.0f clock=%s", r.code, r.stamp, tostring(r.ok), N.alert, clock()))
  end
end
