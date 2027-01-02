-- Day one: the boxes that come, the record each must match, and who comes to claim them.
local belt, chute, lever, door, doorwall, beacon, beltloop, strip_x
local IN, END = {RX + 3.3, .76, RZ - 1}, {RX + 1.42, .76, RZ - 1}
local DOOR = {7.3, 0, -1.5}
SPOTS.belt = {END[1], END[2], END[3], r = .34, yaw = 0, when = function() return not N.coming end}
SPOTS.scale = {RX - 2.52, 1.07, RZ - .8, r = .26, yaw = 0}
SPOTS.shelf = {RX - 1.61, 1.58, RZ - 2.66, r = .6, yaw = 0, when = function(b) return b.data.mine end}
function on_belt(except)      -- the box that is anywhere on the belt
  for _, b in ipairs(items) do
    local p = b.kind == "box" and b ~= except and not b.leaving and (b.at or b.to)
    if p and p[1] > RX + 1 and math.abs(p[3] - END[3]) < .45 and math.abs(p[2] - END[2]) < .15 then return b end
  end
end

function shift_start_objects()
  belt, chute, lever, door, beacon = E.find("R01.Cinta_Rodillos"), E.find("R01.Chute"), E.find("Palanca"), E.find("R00.Puerta_Pesada.3"), E.find("R00.Baliza.3") or E.find("R00.Baliza")
  doorwall = E.create{name = "Door.Wall", position = {DOOR[1], 1.1, DOOR[3]}, boxCollider = {halfExtents = {.68, 1.1, .1}}}
  strip_x = E.to_world(chute, 0, 0, -.52)
end
function rollers(on)
  if on then E.play(belt, "Girar", true, 1.2, nil, 0); if not beltloop then beltloop = E.loop(snd("Cinta_Bucle"), .45, "effects", belt, 9) end
  else E.pause_anim(belt, true); if beltloop then E.stop_loop(beltloop, .3); beltloop = nil end end
end
function door_to(open, slam)
  N.door = open; E.play(door, open and "Abrir" or slam and "Azotar" or "Cerrar", false, open and 1 or 1.3, 0, .05); play(open and "Puerta_Abrir" or slam and "Puerta_Azotar" or "Volante_Puerta", .9, door)
  run(function() wait(open and .7 or .2); E.enable(doorwall, not open or N.visiting == true) end)
end

-- ---------------------------------------- the strips of the window: each one hangs and swings ---
local strips = {}; for i = 1, 9 do strips[i] = {a = 0, v = 0, k = 34 + (i * 37 % 11), z = -.348 + .087 * (i - 1)} end
function curtain(dt)
  local cx, cy, cz = E.position(chute); local hinge, length, t = cy + .71, .69, E.time(); local near_box
  for _, b in ipairs(items) do if b.kind == "box" and b.id ~= 0 then
    local x, y, z = E.position(b.id); if y > 0 and math.abs(x - strip_x) < b.dims[1] / 2 + .06 and math.abs(z - cz) < 1 then near_box = {x = x, y = y, z = z, b = b} end
  end end
  local steps = math.max(1, math.ceil(dt / .012)); local h = dt / steps
  for i, s in ipairs(strips) do
    local push
    if near_box then
      local b = near_box.b; local lead = b.dims[1] / 2 + .02 - math.abs(near_box.x - strip_x)
      if lead > 0 and math.abs((cz - s.z) - near_box.z) < b.dims[3] / 2 + .05 then
        local up = math.acos(clamp((hinge - near_box.y - box_height(b)) / length, .08, 1)); push = up * smooth(lead / .13) * (b.dir or 1)
      end
    end
    for _ = 1, steps do
      if push and math.abs(push) > math.abs(s.a) * (s.a * push > 0 and 1 or 0) then s.v = (push - s.a) / .05; s.a = near(s.a, push, 34, h)
      else s.v = s.v + (-s.k * math.sin(s.a) - s.v * 2.1 + math.sin(t * 1.3 + i * .9) * .25) * h; s.a = s.a + s.v * h end
    end
    s.a, s.v = clamp(s.a, -1.5, 1.5), clamp(s.v, -14, 14); E.turn_part(chute, "Tira_" .. i, math.deg(s.a), 0, 0)
  end
end

-- ------------------------------------------- what to do next, told once and when it is needed ---
function learn(what, b)
  local g, d = N.goal, b and b.data
  if what == "grab" and g == "o_lift" then aim("o_weigh")
  elseif what == "scale" then
    if d.real and not N.taught.heavy then run(function() wait(1.6); if box_at(SPOTS.scale) == b then N.taught.heavy = true; aim("o_heavy") end end)
    elseif g == "o_weigh" then run(function() wait(2.5); if N.goal == "o_weigh" then aim("o_scan") end end) end
  elseif what == "scan" then
    if not N.taught[d.order] and (#N.results > 0 or d == DAY.boxes[1]) then N.taught[d.order] = true; N.pupil = b; aim("o_read") elseif g == "o_scan" or g == "o_weigh" then aim("o_read"); N.pupil = b end
  elseif what == "read" and g == "o_read" and N.pupil then local o = N.pupil.data.order; aim(o == "INTACT" and "o_cut" or "o_" .. o)
  elseif what == "cut" and g == "o_cut" then aim("o_look")
  elseif what == "told" and g == "o_look" then aim("o_back")
  elseif what == "tape" and (g == "o_back" or g == "o_cut" or g == "o_look") then aim("o_send")
  elseif what == "state" and N.pupil == b and g == "o_" .. d.order then aim("o_send")
  elseif what == "extra" and g == "o_heavy" then aim("o_back")
  elseif what == "sent" and not N.claim and not N.visiting then N.pupil = nil; aim("o_quota") end
end
-- the computer counts as read when somebody stands in front of it and looks at it
function reading(dt)
  if N.goal ~= "o_read" then N.read = 0; return end
  local cx, cy, cz = E.camera(); local fx, fy, fz = E.forward(); local d = sub({RX - 1.2, 1.17, RZ + 2.5}, {cx, cy, cz}); local l = len(d)
  N.read = (N.read or 0) + (l < 3.2 and (d[1] * fx + d[2] * fy + d[3] * fz) / l > .9 and dt or 0); if N.read > 1.6 then learn("read") end
end

-- ------------------------------------------------------------------ boxes come and go ---
local function random_box()
  local M, r = DAY.more, math.random; local W = M[LANG]
  local list, names = {}, {}
  local more = r() < .35
  for i = 1, more and 1 or r(1, 2) do list[i] = M.things[r(#M.things)]; names[i] = T("n_" .. list[i]):match("^(.-)|") end
  local w = math.floor((.5 + r() * 3) * 10) / 10
  local d = {code = string.format("KV-%04d", 420 + N.made), size = M.sizes[r(#M.sizes)], order = M.orders[r(#M.orders)], weight = w, things = list,
    [LANG] = {from = W.from[r(#W.from)], to = W.to[r(#W.to)], city = W.city[r(#W.city)], goods = table.concat(names, ", ")}}
  if more then d.extra = list[1] == "Taza_Cafe" and "Foto_Polaroid" or M.extras[r(#M.extras)]; d.real = w + .8 end
  return d
end
local function next_box()      -- the written boxes in their order, whatever was sent first; then the others
  N.out = N.out or {}
  for _, d in ipairs(DAY.boxes) do if not N.done[d.code] and not N.out[d.code] then N.out[d.code] = true; return d end end
  return random_box()
end
function slide(b, from, to, speed)
  local d = math.abs(to[1] - from[1]); rollers(true); b.moving = true; unsupport(b); b.at = nil; b.dir = to[1] < from[1] and 1 or -1; E.set_position(b.wall, 0, -40, 0)
  over(d / speed, function(k) E.set_position(b.id, mix(from[1], to[1], k), from[2], from[3]) end)
  b.moving = nil; rollers(false)
end
local function hatch(open) E.play(chute, open and "Abrir_Compuerta" or "Cerrar_Compuerta", false, 1.6, 0, .05); play(open and "Chute_Pasar_Paquete" or "Compuerta_Golpe", open and .6 or .5, chute) end
local function goes_out(b) b.leaving = true; hatch(true); play("Tiras_PVC", .6, chute); slide(b, {b.at[1], END[2], END[3]}, IN, 1.1); for _, t in ipairs(b.things) do forget(t) end; forget(b); hatch(false) end
function arrive(d)
  N.coming = true
  local b = new_box(d); b.yaw = 0
  E.set_position(b.id, IN[1], IN[2], IN[3]); play("Campana_Entrada", .55, E.find("R01.Campana_Industrial")); wait(.25); hatch(true); wait(.3); play("Tiras_PVC", .7, chute)
  slide(b, IN, END, 1); rest(b, END[1], END[2], END[3], 0); play("Rodillos", .3, b.id); N.coming = nil; hatch(false)
  if d.mine then return b end
  if N.sent == 0 and N.i == 1 then aim("o_lift") end
  -- far away, before anybody says a word about it, something knocks
  if d.code == "KV-0412" then run(function() wait(14); E.sound_at(snd("Golpe_Tres_Uno_Tres"), -6, 1, -1, .5, 14) end)
  elseif d.code == "KV-0414" then run(function() wait(18); E.sound_at(snd("Golpe_Tres_Uno_Tres"), 2, 1, -1, .7, 12) end)
  elseif d.code == "KV-0420" then run(function() wait(5); if E.exists(b.id) and not b.was_open then play("Despertador_Campana", .5, b.id); if b.tape and not b.moving and hand ~= b then E.play(b.id, "Temblor_Anomalo", false, 1, 0, .05) end end end)
  elseif d.choice == "letter" and not N.claimed then run(function() wait(3.2); while N.leaving or S.inspect > 0 do wait(.2) end; if E.exists(b.id) then claim_start(b) end end) end
  return b
end
-- a box that nobody can reach any more comes in again by the chute
local function lost(b) local p = b.at; return p and not b.moving and not b.leaving and box_at(SPOTS.shelf) ~= b and (p[1] < 4.25 or p[1] > 10.35 or p[3] > -1.65 or p[3] < -6.15) end
local function bring_back()
  for _, b in ipairs(items) do if b.kind == "box" and lost(b) and not on_belt() then
    N.coming = true; play("Campana_Entrada", .4, chute); hatch(true); play("Tiras_PVC", .6, chute)
    slide(b, IN, END, 1); rest(b, END[1], END[2], END[3], 0); N.coming = nil; hatch(false); return end end
end
local function in_room() local n = 0; for _, b in ipairs(items) do if b.kind == "box" and not b.leaving then n = n + 1 end end; return n end
local function quiet() return not N.coming and not N.leaving and not N.claim and not N.visiting end
-- an empty room gets a box by itself; with work at hand, the lever asks for another one
function can_call() return quiet() and not N.over and not on_belt() and in_room() > 0 end
local function call() N.coming = true; N.i = N.i + 1; N.made = N.made + 1; arrive(next_box()) end
function supply()      -- keeps boxes coming until the quota is met
  for _ = 1, 400 do
    wait(.25)
    if S.mode == "play" and N.started and quiet() then
      bring_back()
      if quiet() and not N.over and not on_belt() and in_room() == 0 then wait(.5); if quiet() and in_room() == 0 then call() end end
    end
  end
  run(supply)      -- a fresh one goes on: a script may not run for hours
end
function on_scan(b) b.scanned = true; b.dirty = true; N.screen = b; play("Impresora", .35, E.find("R01.Monitor_CRT")); learn("scan", b) end
function state_changed(b, old)
  local s = box_state(b); b.dirty = true
  if old and s ~= old and (s == b.data.order or s == "RUINED" or old == b.data.order) then toast(T(s), 2); play(s == b.data.order and "Tecla_2" or "Escaner_Error", .5) end
  if s == b.data.order and old and old ~= s then learn("state", b) end
end
-- things that move when nobody looks at them
function behind(dt)
  N.hb = (N.hb or 0) - dt; if N.hb > 0 then return end; N.hb = .3
  for _, t in ipairs(items) do if t.kind == "thing" and not t.inside and t.at and not t.moved and t ~= hand then
    local cx, cy, cz = E.camera(); local fx, fy, fz = E.forward(); local d = sub(item_pos(t), {cx, cy, cz}); local l = len(d); local seen = (d[1] * fx + d[2] * fy + d[3] * fz) / l > .55
    t.out = (t.out or 0) + .3
    if t.name == "Frasco_Ojos" and t.out > 12 and not seen then t.moved = true; play("Frasco_Golpe", .9, t.id); E.play(t.id, "Golpe", false, 1, 0, .1); run(function() wait(1.8); if E.exists(t.id) then E.play(t.id, "Acechar", true, 1, 0, .3) end end)
    elseif t.name == "Muneca_Porcelana" and t.out > 2 then t.moved = true; play("Muneca_Girar_Cabeza", .8, t.id); E.play(t.id, "Girar_Cabeza", false, 1, 0, .1) end
  end end
  -- box eight: four kilos, and then four and a half
  local b = box_at(SPOTS.scale); if b and b.data.creep then b.on_scale = (b.on_scale or 0) + .3; if b.on_scale > 4 and not b.plus then b.plus = 0; play("Susurro_1", .35, b.id); run(function() over(3, function(k) b.plus = b.data.creep * smooth(k) end) end) end end
end

-- ---------------------------------------------------------------------- the verdict ---
local function record(d, state, ok, why) N.results[#N.results + 1] = {code = d.code, state = state, order = d.order, ok = ok, why = why}; N.done[d.code] = true; if ok then N.good = N.good + 1 else N.bad = N.bad + 1 end; return N.results[#N.results] end
local function judge(b)
  local d, s, why = b.data, box_state(b), {}
  if s ~= d.order then why[#why + 1] = (T("e_state"):gsub("{a}", T(d.order)):gsub("{b}", T(s))) end
  if not b.scanned then why[#why + 1] = T("e_scan") end
  local have, broke = 0, b.broken
  for _, t in ipairs(b.things) do broke = broke or t.broken; if t.listed and t.from == b then have = have + 1 else why[#why + 1] = T("e_extra") end end
  local all = have == #d.things; if not all then why[#why + 1] = T("e_miss") end
  if d.choice == "letter" then N.after.letter = all and s == "INTACT" and "kind" or all and s == "WET" and "obey" or "lost"
  elseif d.choice == "radio" then N.after.radio = not all and "kept" or s == "INTACT" and not broke and "obey" or "kind"
  elseif d.choice == "tape" then N.after.tape = not all and "kind" or s == "BURNT" and "obey" or s == "INTACT" and "sent" or "broken" end
  local r = record(d, s, #why == 0, why); S.ticket = {r = r, t = 0}; play("Impresora", .6); play(r.ok and "Sello_Estampar" or "Escaner_Error", .6)
end
function send()
  local b = on_belt(); if b and not b.at then return end
  E.turn_part(lever, "Palanca", 0, 0, 0); if not hand then hands_act("lever", "Palanca", .25, 1.5, .8) end
  run(function() wait(hand and 0 or .18); over(.22, function(k) E.turn_part(lever, "Palanca", 42 * out(k), 0, 0) end); wait(.5); over(.5, function(k) E.turn_part(lever, "Palanca", 42 * (1 - smooth(k)), 0, 0) end) end)
  play("Desvio_Palanca", .8, lever)
  if not b then
    if can_call() then if in_room() >= DAY.queue then toast(T("e_full")) else N.coming = true; run(function() wait(.35); call() end) end elseif not N.coming then toast(T("e_belt")) end
    return
  end
  if b.open then toast(T("e_open")); return end
  if not b.tape then toast(T("e_tape")); return end
  if N.claim then toast(T("claim_first")); return end
  if N.visiting then toast(T("o_away")); return end
  if b.data.mine then toast(T("mine1")); return end
  if N.over then return end
  b.leaving, N.leaving = true, true
  run(function()
    wait(.35); hatch(true); play("Tiras_PVC", .6, chute); slide(b, {b.at[1], END[2], END[3]}, IN, 1.1)
    judge(b); for _, t in ipairs(b.things) do forget(t) end; forget(b); hatch(false); N.leaving = nil; N.sent = N.sent + 1; N.screen = nil
    learn("sent"); save(); if N.good >= DAY.quota then N.over = true; run(ending) end
  end)
end

-- --------------------------------------------------------------------- the Recipient ---
-- Somebody came for one box. The red door can be sealed, or it can be let in.
function claim_start(b)
  if N.claim or N.visiting then return end
  N.claim, N.claimed, N.seal, N.want, N.peek = 0, true, 0, b, nil; E.music("", 0); N.beat = E.loop("music/03_Capa_Latido.ogg", .5, "music")
end
local function claim_end() N.claim, N.want = nil, nil; E.light(beacon, 0); if N.beat then E.stop_loop(N.beat, 1.5); N.beat = nil end; E.music("music/02a_Ambiente_Noches_1_2.ogg", .45); aim("o_quota"); save() end
local function beast_light(en, v) local x, y, z = E.position(en); local _, ry = E.rotation(en); local a = math.rad(ry); E.set_position(S.beastlight, x + math.sin(a) * .9, .55, z + math.cos(a) * .9); E.light(S.beastlight, v, 1, .72, .5, 3.2) end
local function peek()             -- the door gives a hand's width, and it is there
  local P = DAY.peek; local en = E.create{name = "Peek", mesh = MODEL.Enemigo_Real, front = 1, position = {DOOR[1] + P.x, P.y, DOOR[3] + P.z}, rotation = {0, P.yaw, 0}, clip = P.clip}; N.peeker = en
  E.play(door, "Abrir", false, 1.1, 1.15, 0); play("Puerta_Abrir", .5, door); play("Enemigo_Respira", 1, door); E.set_position(S.beastlight, DOOR[1] + P.light[1], P.light[2], DOOR[3] + P.light[3]); E.light(S.beastlight, P.light[4], 1, .78, .58, 1.7)
  wait((P.open - 1.15) / 1.1); E.play(door, "Abrir", false, 0, P.open, 0); wait(2)
  E.play(door, "Azotar", false, 1, .305, 0); play("Puerta_Azotar", 1, door); E.shake(.3); H.kick = 1; E.light(S.beastlight, 0); wait(.15); if E.exists(en) then E.destroy(en) end; N.peeker = nil; N.peek = "over"
end
function sealing(dt)        -- holding E at the door
  if not N.turning then N.turning = true; hands_pose("push") end
  if N.seal >= .6 and not N.peek then N.peek = true; run(peek) end
  if N.peek == true then H.sy = H.sy + math.sin(E.time() * 47) * .002; return end
  N.seal = N.seal + dt / 2.8
  if N.seal >= 1 then N.turning = nil; hands_pose(nil); play("Volante_Sello", .9, door); play("Puerta_Golpes", .7, door); toast(T("sealed"), 3); claim_end() end
end
function claim_update(dt)
  if not N.claim then return end
  local t = N.claim; N.claim = t + dt
  if t == 0 or math.floor(t / 7.5) ~= math.floor(N.claim / 7.5) then
    if N.peek ~= true then play("Golpe_Tres_Uno_Tres", 1, door); E.play(door, "Golpes_De_Afuera", false, 1, 0, 0); E.shake(.12) end
    local b = N.want; if b and E.exists(b.id) and b.at and not b.open and b ~= hand then run(function() wait(2.2); if E.exists(b.id) and b.at and not b.open then play("Caja_Temblor_Anomalo", .8, b.id); E.play(b.id, "Temblor_Anomalo", false, 1, 0, .05) end end) end
    if t > 5 and N.goal ~= "o_claim" then aim("o_claim"); toast(T("claim2"), 4) end
  end
  E.light(beacon, .9 + math.sin(t * 7) * .8)
  if N.turning and not E.key("E") and N.peek ~= true then N.turning = nil; hands_pose(nil) end
  if N.claim > DAY.claim_seconds and N.peek ~= true then N.turning = nil; if H.pose == "push" then hands_pose(nil) end; N.claim = nil; run(visit) end
end
function visit()          -- nobody sealed the door: it comes in for its box
  N.visiting = true; aim("o_away"); play("Luz_Se_Va", .9); lights(.16); wait(1.1); door_to(true); play("Enemigo_Respira", .9, door); wait(2.6)
  local en = E.create{name = "Recipient", mesh = MODEL.Enemigo_Real, front = 1, position = {5.2, 0, -.3}, rotation = {0, 90, 0}, clip = "Andar"}; N.enemy = en
  local goal = N.want; if not (goal and E.exists(goal.id) and not goal.leaving) then goal = nil; for _, b in ipairs(items) do if b.kind == "box" and not b.leaving and not b.data.mine then goal = b end end end
  local function step(tx, tz, speed, dt)       -- one step towards a place; true when it is there
    local x, _, z = E.position(en); local dx, dz = tx - x, tz - z; local l = math.sqrt(dx * dx + dz * dz); if l < .08 then return true end
    local m = math.min(l, speed * dt); E.set_position(en, x + dx / l * m, 0, z + dz / l * m)
    local _, ry = E.rotation(en); local want = math.deg(math.atan(dx, dz)); E.set_rotation(en, 0, ry + ((want - ry + 180) % 360 - 180) * clamp(dt * 5, 0, 1), 0)
    N.stepd = (N.stepd or 0) + m; if N.stepd > .8 then N.stepd = 0; play("Paso_Pesado_Vigilante", .8, en); E.shake(.08) end; beast_light(en, 1.1)
  end
  local function walk(tx, tz, speed) while true do local dt = coroutine.yield(); if not E.exists(en) then return end; if step(tx, tz, speed, dt) then return end end end
  walk(7.3, -.4, 1.1); walk(7.3, -2.4, 1)
  local waited = 0
  while E.exists(en) and goal and E.exists(goal.id) do      -- to the box; if it is in somebody's hands it waits for it, but not for ever
    local dt = coroutine.yield(); if not E.exists(en) then return end
    if goal == hand or goal.moving or goal.falling or not goal.at then
      if N.goal ~= "o_give" and goal == hand then aim("o_give"); E.play(en, "Escuchar", true, 1, 0, .4) end
      local px, _, pz = E.position(E.player()); local x, _, z = E.position(en); local l = math.sqrt((px - x) ^ 2 + (pz - z) ^ 2); waited = waited + dt
      if waited > 14 then if not N.angry then N.angry = true; E.play(en, "Andar", true, 1.5, 0, .3); play("Enemigo_Escuchar", 1, en) end; step(px, pz, 1.9, dt)
      else local a = math.deg(math.atan(px - x, pz - z)); local _, ry = E.rotation(en); E.set_rotation(en, 0, ry + ((a - ry + 180) % 360 - 180) * clamp(dt * 3, 0, 1), 0); if l > 2 and goal ~= hand then step(px, pz, 1, dt) end end
    else
      if N.goal == "o_give" then aim("o_away"); E.play(en, "Andar", true, 1, 0, .4) end; N.angry = nil
      if step(clamp(goal.at[1], RX - 2.4, RX + 2.2), clamp(goal.at[3] + .95, RZ - .2, RZ + 1.4), 1, dt) then break end
    end
  end
  if not E.exists(en) then return end
  E.play(en, "Escuchar", false, 1, 0, .3); play("Enemigo_Escuchar", .8, en); wait(1.8); if not E.exists(en) then return end
  if goal and goal.at and goal ~= hand then
    local full = false; for _, t in ipairs(goal.things) do full = full or t.listed and t.from == goal end; for _, t in ipairs(goal.things) do forget(t) end; E.attach(goal.id, "Recipient", "", 0, DAY.carry[1], DAY.carry[2], 0, 0, 0, 1); E.set_position(goal.wall, 0, -40, 0); unsupport(goal); goal.at = nil; goal.taken = true; play("Brazos_Caja_Levantar", .8, en); if N.screen == goal then N.screen = nil end
    if goal.data.choice == "letter" then N.after.letter = full and "taken" or "lost" end; record(goal.data, "TAKEN", false, {})
  end
  E.play(en, "Andar", true, 1, 0, .3); walk(7.3, -2.4, 1.1); walk(7.3, -.2, 1.1); walk(4.6, -.2, 1.1); if not E.exists(en) then return end
  if goal and goal.taken then forget(goal); N.sent = N.sent + 1 end
  E.light(S.beastlight, 0); E.destroy(en); N.enemy = nil; N.visiting = nil; door_to(false, true); wait(.8); lights(1); claim_end()
end
function touch_check(player)
  if not N.enemy or N.dying then return end
  local x, _, z = E.position(player); local ex, _, ez = E.position(N.enemy)
  if math.sqrt((x - ex) ^ 2 + (z - ez) ^ 2) < .8 then N.dying = true; run(taken) end
end
function taken()
  if hand and hand.kind ~= "tool" then let_go(0) end
  S.mode = "taken"; release_tool(); hands_pose(nil, true); E.freeze(true)
  local x, _, z = E.position(E.player()); if N.enemy then E.destroy(N.enemy) end
  local en = E.create{name = "Recipient2", mesh = MODEL.Enemigo_Real, front = 1, position = {x, 0, z}, clip = "Matar"}; E.play(en, "Matar", false, 1, 0, 0); play("Enemigo_Matar", 1)
  local arms = E.find("Brazos"); H.pose, H.next, H.up = nil, nil, 0; E.detach(arms); E.set_position(arms, x, 0, z); E.set_rotation(arms, 0, 0, 0); E.set_scale(arms, 1, 1, 1); E.hide_parts(arms, {"Brazos_Piel_Mano_Der", "Brazos_Piel_Mano_Izq"})
  E.play(arms, "Enemigo_Matar", false, 1, 0, 0); E.camera_bone(arms, "Camara", 1); beast_light(en, 1.6); wait(5.5)
  E.camera_bone(); S.fade = 1; S.mode = "dead"; S.sel = 1; E.destroy(en); E.light(S.beastlight, 0); E.set_position(arms, 0, -20, 0); E.free_mouse(true)
end

-- -------------------------------------------------------------------------- the end ---
function ending()
  wait(2); N.goal = nil; while N.coming do wait(.1) end
  local left = on_belt(); if left and left.at then N.leaving = true; goes_out(left); N.leaving = nil end      -- a box nobody will work on goes back
  lights(.35); play("Luz_Se_Va", .7); wait(2)
  local b = arrive{code = "KV-0000", size = "Caja_M", order = "MINE", weight = 72.0, things = {}, mine = true, es = {from = "Planta 04", to = "EL INSPECTOR", city = "—", goods = "—"}, en = {from = "Plant 04", to = "THE INSPECTOR", city = "—", goods = "—"}}
  b.scanned = true; b.dirty = true; N.screen = b; aim("o_mine")
  while not box_at(SPOTS.shelf) do wait(.3) end
  N.goal = nil; over(1.5, function(k) E.light(E.find("LuzMia"), 2.4 * k) end); voice("Altavoz_Turno_Fin", .8, 13.8); say_sub("s_end", 14); wait(16)
  play("Golpe_Tres_Uno_Tres", .9, b.id); run(function() wait(.2); E.play(b.id, "Temblor_Anomalo", false, 1, 0, 0) end); wait(2.6)
  S.fade = 1; S.mode = "fade"; E.light(E.find("LuzMia"), 0); wait(1.6)
  E.delete_save("packmare"); S.mode, S.sel, S.rt, S.rn = "report", 1, 0, 0; E.free_mouse(true); E.freeze(true); E.music("music/06_Final_Cinta_Muriendo.ogg", .5)
end
function save() if N.test then return end; E.save("packmare", {done = N.done, i = N.sent, made = N.made, sent = N.sent, good = N.good, bad = N.bad, results = N.results, after = N.after, taught = N.taught, claimed = N.claimed or false}) end
