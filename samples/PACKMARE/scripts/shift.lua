-- Day one: the boxes that come, the record each must match, the doll that leaves, and who comes to claim his box.
local belt, chute, lever, door, doorwall, beacon, beltloop, strip_x
local IN, END = {RX + 3.3, .76, RZ - 1}, {RX + 1.42, .76, RZ - 1}
local DOOR, WHEEL = {7.3, 0, -1.5}, {7, 1.02, -1.65}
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
  belt, chute, lever, door, beacon = E.find("R01.Cinta_Rodillos"), E.find("R01.Chute"), E.find("Palanca"), E.find("R00.Puerta_Pesada.3"), E.find("R01.Aviso_Luz")
  doorwall = E.create{name = "Door.Wall", position = {DOOR[1], 1.1, DOOR[3]}, boxCollider = {halfExtents = {.68, 1.1, .1}}}
  strip_x = E.to_world(chute, 0, 0, -.52); notes_start()
end
function rollers(on)
  if on then E.play(belt, "Girar", true, 1.2, nil, 0); if not beltloop then beltloop = E.loop(snd("Cinta_Bucle"), .45, "effects", belt, 9) end
  else E.pause_anim(belt, true); if beltloop then E.stop_loop(beltloop, .3); beltloop = nil end end
end
function door_to(open, slam)
  N.door = open; E.turn_part(door, "Volante"); S.wheel_a = 0; E.play(door, open and "Abrir" or slam and "Azotar" or "Cerrar", false, open and 1 or 1.3, 0, .05); play(open and "Puerta_Abrir" or slam and "Puerta_Azotar" or "Volante_Puerta", .9, door)
  run(function() wait(open and .7 or .2); E.enable(doorwall, not open or N.visiting == true) end)
end
function alarm_off() alarm_shine(nil); E.pause_anim(E.find("R01.Aviso"), true); if S.bell then E.stop_loop(S.bell, .2); S.bell = nil end end

-- what the inspector before you left stuck around the room: the five steps, each one where it happens
function notes_start()
  for _, n in ipairs(S.notes or {}) do if E.exists(n.id) then E.destroy(n.id) end end; S.notes = {}
  local function note(i, x, y, z, yaw, w, h, tilt) local id = E.create{name = "Nota" .. i, mesh = "Cube", meshRenderer = {mesh = "Cube", color = {.62, .55, .36, 1}, roughness = .95}, position = {x, y, z}, rotation = {0, yaw, tilt or 0}, scale = {w, h, .003}}; S.notes[i] = {id = id, w = w, h = h} end
  note(1, 10.02, 1.62, RZ - 1, -90, .2, .2, 4); note(2, 4.215, 1.62, RZ - .8, 90, .21, .21, -3); note(3, 6.52, 1.7, -1.612, 180, .2, .2, 3); note(4, 6.1, 1.58, -1.612, 180, .24, .2, -2); note(5, 9.6, .82, -4.72, 0, .19, .19, 3)
  note(6, 5.35, 1.66, -1.612, 180, .34, .3, -2); note(7, 7.35, 1.62, -7.585, 0, .62, .8, 1)
end

function notes_show(all) for i, n in ipairs(S.notes or {}) do if E.exists(n.id) then E.enable(n.id, all or i == #S.notes) end end end
-- the first parcel is gone: from now on, without help. The lights go out, somebody walks, paper is torn off, and only the big note is left
function notes_gone()
  wait(1.4); while N.hunt or N.claim or S.inspect > 0 do wait(.2) end; if N.sent ~= 1 then notes_show(false); return end
  play("Luz_Se_Va", 1); lights(0); wait(.7); local _, _, pz = E.position(E.player())
  for i = 1, 6 do local n = S.notes[i]; if n then local x, y, z = E.position(n.id); E.sound_at(snd("Silueta_Paso_" .. (i % 2 + 1)), x, .1, z, .8, 14, 1); wait(.22); E.sound_at(snd("Etiqueta_Despegar"), x, y, z, .9, 14, .9 + math.random() * .3); E.enable(n.id, false); wait(.12) end end
  wait(.5); for k = 1, 4 do lights(k % 2 == 0 and .35 or 1); wait(.07) end; lights(1); play("Fluorescente_Parpadeo", .7); toast(T("notes_gone"), 4)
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
-- The five steps of the first box. Later only what is new: a box that weighs too much, a new kind of damage.
STEP = {o_lift = 1, o_weigh = 2, o_scan = 3, o_read = 4, o_send = 5, o_send1 = 5}
function learn(what, b)
  local g, d = N.goal, b and b.data
  if N.claim or N.hunt then if what == "close" or what == "tape" then hunt_step(what, b) end; return end
  if what == "grab" and g == "o_lift" then aim("o_weigh")
  elseif what == "scale" then
    if d.real and not N.taught.heavy then run(function() wait(1.6); if box_at(SPOTS.scale) == b then N.taught.heavy = true; N.heavy = b; aim("o_heavy") end end)
    elseif g == "o_weigh" then run(function() wait(2.2); if N.goal == "o_weigh" then aim("o_scan") end end) end
  elseif what == "scan" then
    if N.heavy == b and not b.cleaned then return end
    if not N.taught[d.order] then N.taught[d.order] = true; N.pupil = b; aim("o_read") elseif g == "o_scan" or g == "o_weigh" then aim("o_read"); N.pupil = b end
  elseif what == "read" and g == "o_read" and N.pupil then local o = N.pupil.data.order; aim(o == "INTACT" and (N.sent == 0 and "o_send1" or "o_send") or "o_" .. o)
  elseif what == "cut" and N.heavy == b then aim("o_find")
  elseif what == "extra" then b.cleaned = true; if N.heavy == b then aim("o_close") end
  elseif what == "close" and N.heavy == b and b.cleaned then aim("o_tape")
  elseif what == "tape" and N.heavy == b and b.cleaned then N.heavy = nil; if b.scanned then aim("o_send") else N.taught.INTACT = nil; aim("o_scan") end
  elseif what == "state" and N.pupil == b and g == "o_" .. d.order then aim("o_send")
  elseif what == "cry" then play("Muneca_Grito", .55, b.id); E.play(b.id, "Temblor_Anomalo", false, 1, 0, .05); E.shake(.15)
  elseif what == "sent" and not N.claim and not N.visiting then N.pupil, N.heavy = nil, nil; aim("o_quota") end
end
-- the computer counts as read when somebody stands in front of it and looks at it
function reading(dt)
  if N.goal ~= "o_read" then N.read = 0; return end
  local cx, cy, cz = E.camera(); local fx, fy, fz = E.forward(); local d = sub({RX - 1.2, 1.17, RZ + 2.5}, {cx, cy, cz}); local l = len(d)
  N.read = (N.read or 0) + (l < 3.2 and (d[1] * fx + d[2] * fy + d[3] * fz) / l > .9 and dt or 0); if N.read > 1.6 then learn("read") end
end
-- where the next step is, for the mark that shows the way to somebody new
function goal_place()
  local g, b = N.goal, nil; for _, o in ipairs(items) do if o.kind == "box" and not o.leaving then b = o end end
  if g == "o_lift" then return b and b.at and {b.at[1], b.at[2] + .5, b.at[3]}, 1 elseif g == "o_weigh" then return {SPOTS.scale[1], 1.55, SPOTS.scale[3]}, 2
  elseif g == "o_scan" then return not (hand and hand.name == "Escaner") and {6.4, 1.66, -1.72} or b and b.at and {b.at[1], b.at[2] + .5, b.at[3]}, 3 elseif g == "o_read" then return {6.1, 1.5, -2.05}, 4
  elseif (g == "o_send" or g == "o_send1") and not N.leaving and not N.pulling then return box_at(SPOTS.belt) and {9.6, 1.55, -4.95} or {END[1], 1.35, END[3]}, 5
  elseif g == "o_claim" then return {WHEEL[1], WHEEL[2] + .35, WHEEL[3]}, "!" end
end

-- ------------------------------------------------------------------ boxes come and go ---
local function random_box()
  local M, r = DAY.more, math.random; local W = M[LANG]
  local list, names = {}, {}
  for i = 1, r(1, 2) do list[i] = M.things[r(#M.things)]; names[i] = T("n_" .. list[i]):match("^(.-)|") end
  return {code = string.format("KV-%04d", 418 + N.made), size = M.sizes[r(#M.sizes)], order = M.orders[r(#M.orders)], weight = math.floor((.5 + r() * 3) * 10) / 10, things = list, fill = M.fills[r(#M.fills)],
    [LANG] = {from = W.from[r(#W.from)], to = W.to[r(#W.to)], city = W.city[r(#W.city)], goods = table.concat(names, ", ")}}
end
local function next_box()      -- the written boxes in their order, whatever was sent first; then the spare ones; then any
  N.out = N.out or {}
  for _, list in ipairs({DAY.boxes, DAY.spare}) do for _, d in ipairs(list) do if not N.done[d.code] and not N.out[d.code] then N.out[d.code] = true; return d end end end
  return random_box()
end
function slide(b, from, to, speed)
  local d = math.abs(to[1] - from[1]); rollers(true); b.moving = true; unsupport(b); b.at = nil; b.dir = to[1] < from[1] and 1 or -1; E.set_position(b.wall, 0, -40, 0)
  over(d / speed, function(k) E.set_position(b.id, mix(from[1], to[1], k), from[2], from[3]) end)
  b.moving = nil; rollers(false)
end
local function hatch(open) E.play(chute, open and "Abrir_Compuerta" or "Cerrar_Compuerta", false, 1.6, 0, .05); play(open and "Chute_Pasar_Paquete" or "Compuerta_Golpe", open and .6 or .5, chute) end
local function gone_with(b) for _, t in ipairs(b.things) do forget(t) end; forget(b) end
local function goes_out(b) b.leaving = true; hatch(true); play("Tiras_PVC", .6, chute); slide(b, {b.at[1], END[2], END[3]}, IN, 1.1); gone_with(b); hatch(false) end
function arrive(d)
  N.coming = true
  local b = new_box(d); b.yaw = 0; b.came = E.time()
  E.set_position(b.id, IN[1], IN[2], IN[3]); play("Campana_Entrada", .55, E.find("R01.Campana_Industrial")); wait(.25); hatch(true); wait(.3); play("Tiras_PVC", .7, chute)
  slide(b, IN, END, 1); rest(b, END[1], END[2], END[3], 0); play("Rodillos", .3, b.id); N.coming = nil; hatch(false)
  if d.mine then return b end
  if N.sent == 0 and N.i == 1 then aim("o_lift") end
  if d.choice == "letter" and not N.claimed then run(function() wait(6); while N.leaving or S.inspect > 0 or N.hunt do wait(.2) end; if E.exists(b.id) then claim_start(b) end end)
  elseif d.choice == "doll" and not N.hunted then run(function() doll_waits(b) end) end
  return b
end
-- a box that nobody can reach any more comes in again by the chute; a thing comes back to the table
local function outside(p) return p[1] < 4.25 or p[1] > 10.35 or p[3] > -1.65 or p[3] < -7.55 or p[2] < -.1 end
local function lost(b) local p = b.at; return p and not b.moving and not b.leaving and box_at(SPOTS.shelf) ~= b and (outside(p) or p[3] < -6.15) end
local function bring_back()
  for _, t in ipairs(items) do if t.kind == "thing" and t.at and not t.inside and not t.gone and not N.hunt and outside(t.at) then t.at = {RX - .2, .935 - t.low, RZ - .75}; E.set_position(t.id, t.at[1], t.at[2], t.at[3]) end end
  for _, b in ipairs(items) do if b.kind == "box" and lost(b) and not on_belt() then
    N.coming = true; play("Campana_Entrada", .4, chute); hatch(true); play("Tiras_PVC", .6, chute)
    slide(b, IN, END, 1); rest(b, END[1], END[2], END[3], 0); N.coming = nil; hatch(false); return end end
end
local function in_room() local n, names = 0, {}; for _, b in ipairs(items) do if b.kind == "box" and not b.leaving and not b.taken and not b.data.mine then n = n + 1; names[n] = b.label end end; return n, table.concat(names, ", ") end
local function quiet() return not N.coming and not N.leaving and not N.claim and not N.visiting and not N.hunt end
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
-- ---------------------------------------------------------------------- the verdict ---
local function record(d, state, ok, why) N.results[#N.results + 1] = {code = d.code, state = state, order = d.order, ok = ok, why = why}; N.done[d.code] = true; if ok then N.good = N.good + 1 else N.bad = N.bad + 1 end; return N.results[#N.results] end
local function judge(b)
  local d, s, why = b.data, box_state(b), {}
  if s ~= d.order then why[#why + 1] = (T("e_state"):gsub("{a}", T(d.order)):gsub("{b}", T(s))) end
  if not b.scanned then why[#why + 1] = T("e_scan") end
  if b.cut and b.cover < .75 then why[#why + 1] = T("e_seen") end      -- somebody can tell that it was opened
  local have, hurt, extra = 0, false, false
  for _, t in ipairs(b.things) do if t.listed and t.from == b then have = have + 1; hurt = hurt or t.burnt > .5 or t.wet > .6 or (t.broken or t.will_break) and d.order ~= "CRUSHED" and not b.broken else extra = true; why[#why + 1] = T("e_extra") end end
  local all = have == #d.things; if not all then why[#why + 1] = T("e_miss") end
  if hurt and d.order == "INTACT" then why[#why + 1] = T("e_hurt") end
  if d.choice == "letter" then N.after.letter = all and s == "INTACT" and not hurt and "kind" or all and s == "WET" and "obey" or "lost"
  elseif d.choice == "doll" then local in_ = false; for _, t in ipairs(b.things) do in_ = in_ or t.name == "Muneca_Porcelana" end; N.after.doll = not in_ and "lost" or s == "BURNT" and "burnt" or "sent"
  elseif d.extra == "Frasco_Ojos" and not (N.after.jar == "free" or N.after.jar == "dead") then N.after.jar = extra and "in" or "out" end
  local r = record(d, s, #why == 0, why); S.ticket = {r = r, t = 0}; play("Impresora", .6); play(r.ok and "Sello_Estampar" or "Escaner_Error", .6)
end

-- the lever: the right hand closes around the bar, thumb on top, the forearm from the side; it pulls it down and lets go
local GRIP = {.5, .62, .62, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1}
local bar_angle = -24          -- the bar goes from -24 to 24 degrees; the hand asks for the same number, so it never comes late
local function lever_hold()
  finger_pose("R", GRIP)
  local x, y, z = E.position(lever); local base = Q.from(E.rotation(lever)); local tilt = Q.mul(base, Q.from(bar_angle, 0, 0)); local p = add({x, y, z}, add(Q.rot(base, {0, .93, .02}), Q.rot(tilt, {0, .395, 0})))
  local c = cam_pose(); local f = sub(p, c); f = {f[1], 0, f[3]}; f = scaled(f, 1 / math.max(.05, len(f))); local right = {-f[3], 0, f[1]}
  local q = Q.mul(tilt, turn_of(add(scaled(right, .62), scaled(f, .78)), add(scaled(right, -.78), add(scaled(f, .62), {0, .06, 0})))); return sub(p, Q.rot(q, {0, -.052, -.08})), q, true
end
local function bar_to(k) bar_angle = -24 + 48 * k; local a = math.rad(bar_angle) / 2; E.pose_parts(lever, {Palanca = {math.cos(a), math.sin(a), 0, 0}}, 1) end
local function pull()        -- about a second; the box starts to move when the bar is down
  N.pulling = true; local px, _, pz = E.position(E.player()); local lx, _, lz = E.position(lever); local d = {px - lx, 0, pz - lz}; local l = len(d)
  if l > .82 or l < .6 then local s = .72 / math.max(l, .05); glide(lx + d[1] * s, lz + d[3] * s, .2) end
  if hand and hand.kind == "tool" then release_tool() end; fingers("Palanca", .8); hand_to("R", lever_hold, .26, .03)
  run(function()
    over(.36, function() really(); lean_over({lx, 1.3, lz}, .66) end); play("Desvio_Palanca", .8, lever)
    over(.34, function(k) bar_to(k * k * (3 - 2 * k)); really(); lean_over({lx, 1.22, lz}, .66) end); H.kick = .25; E.shake(.05)
    over(.16, function() really(); lean_over({lx, 1.22, lz}, .66) end); hands_free(.28)
    over(.4, function(k) bar_to(1 - smooth(k)) end); N.pulling = nil
  end)
end
function send()
  local b = on_belt(); if b and not b.at or N.pulling then return end
  pull()
  if not b then
    if can_call() then local n, names = in_room(); if n >= DAY.queue then toast((T("e_full"):gsub("{n}", tostring(n)):gsub("{names}", names)), 4) else N.coming = true; run(function() wait(.55); call() end) end elseif not N.coming then toast(T(N.hunt and "doll_first" or "e_belt")) end
    return
  end
  if b.open then toast(T("e_open")); return end
  if not b.tape then toast(T("e_tape")); return end
  if N.claim then toast(T("claim_first")); return end
  if N.hunt then toast(T(N.doll and N.doll.inside == N.dollbox and "e_cover" or "doll_first")); return end
  if N.visiting then toast(T("o_away")); return end
  if b.data.mine then toast(T("mine1")); return end
  if b.cut and b.cover < .75 and not N.warned then N.warned = true; toast(T("e_cover"), 4); return end      -- told once; after that it is a discrepancy
  if N.over then return end
  b.leaving, N.leaving = true, true
  run(function()
    wait(.42); hatch(true); play("Tiras_PVC", .6, chute); slide(b, {b.at[1], END[2], END[3]}, IN, 1.1)
    judge(b); gone_with(b); hatch(false); N.leaving = nil; N.sent = N.sent + 1; N.screen = nil
    learn("sent"); save(); if N.sent == 1 then run(notes_gone) end; if N.good >= DAY.quota then N.over = true; run(ending) end
  end)
end

-- --------------------------------------------------------------------------- the doll ---
-- She leaves her box in the dark, and somebody has to go and look for her.
local function doll_of(b) for _, t in ipairs(items) do if t.name == "Muneca_Porcelana" and t.from == b then return t end end end
function doll_waits(b)        -- until she is out of the box for a moment, or the box has been left alone for a while
  local out, quiet_, held = 0, 0, 0
  while E.exists(b.id) do
    wait(.25); if N.hunted then return end; local t = doll_of(b); if not t then return end
    if not t.inside then if t == hand then held = held + .25 else out = out + .25 end elseif b.scanned and b.at then quiet_ = quiet_ + .25 end
    if (out > 1.5 or held > 7 or quiet_ > 7 or b.burnt > .3 or E.time() - b.came > 75) and not N.leaving and not b.moving and b ~= hand and S.inspect == 0 then break end
  end
  if E.exists(b.id) then hunt(b, doll_of(b)) end
end
local function doll_at(t, x, z, yaw, clip, loop, from) t.gone, t.at = true, nil; E.detach(t.id); E.enable(t.id, true); E.set_scale(t.id, 1, 1, 1); E.set_position(t.id, x, .01 - t.low, z); E.set_rotation(t.id, 0, yaw, 0); local c = doll_clip(t, clip); E.play(t.id, c, loop or c == "Respirar", 1, c == clip and from or 0, 0); E.shadows(t.id, true) end
local function lamps_to(room, hall) for _, l in ipairs(S.lamps) do if l.hall then l.k = hall[l.name] or 0 else l.k = room end end; lights(1) end      -- the room, and which lamps of the corridor
local function seen_from(x, y, z, r) local cx, cy, cz = E.camera(); local fx, fy, fz = E.forward(); local d = sub({x, y, z}, {cx, cy, cz}); local l = len(d); return l < r and (d[1] * fx + d[2] * fy + d[3] * fz) / l > .86 and not E.ray(cx, cy, cz, d[1], d[2], d[3], l - .3), l end
local function r01(k) return (math.random() * 2 - 1) * k end
function hunt(b, t)
  N.hunt, N.hunted = "dark", true; N.doll, N.dollbox = t, b; aim(nil)
  play("Luz_Se_Va", 1); lights(0); all_out(); wait(.5); if hand == t then let_go(0) end; t.falling = nil
  if t.inside then take_out(t) end; E.enable(t.id, false); t.gone, t.at = true, nil
  play("Cinta_Despegar", .9, b.id); wait(.45); play("Caja_Abrir", .8, b.id)
  if hand ~= b and not b.open then b.cut, b.tape, b.cover = true, false, 0; for _, r in ipairs(b.strips) do r.cut = true end; E.play(b.id, "Despegar_Cinta_Sup", false, 6, 1, 0); wait(.15); box_open(b, true) end
  for i = 1, 5 do wait(.2); E.sound_at(snd("Silueta_Paso_" .. (i % 2 + 1)), mix(6.6, 7.3, i / 5), .1, mix(-4.4, -1.8, i / 5), .9, 14, 1.5) end
  door_to(true); wait(.9); N.hunt = 1; E.music("", 0); N.beat = E.loop("music/03_Capa_Latido.ogg", .35, "music")
  lamps_to(.45, {["R00.Luz.3"] = 1.3}); doll_at(t, 1.2, .15, 90, "Quieta"); S.red = .5; local who, L = any_ghost(); S.far = monster(who == "Enemigo" and "Silueta" or who, L, "FarOne", {-3.9, 0, r01(.5)}, 90, who == "Maniqui" and "Acecho" or r01(1) > 0 and "Llamar" or "Quieto"); aim("o_doll"); play("Fluorescente_Parpadeo", .6)
  -- at the end of the light, under the only lamp
  while N.hunt == 1 do wait(.05); local _, l = seen_from(1.2, .2, .15, 9); local x = E.position(E.player()); if l < 2.7 or x < .2 then break end end
  play("Luz_Se_Va", .8); lamps_to(0, {}); S.red = 0; wait(.15); if S.far and E.exists(S.far) then E.destroy(S.far) end; S.far = nil; E.enable(t.id, false); for i = 1, 6 do wait(.16); E.sound_at(snd("Silueta_Paso_" .. (i % 2 + 1)), mix(1.2, 6.6, i / 6), .1, 0, .9, 14, 1.6) end
  -- behind you, in the door you came through
  S.red = .6; doll_at(t, 7.3, -1.25, -90, "Alcanzar"); E.play(t.id, "Alcanzar", false, 0, 2.2, 0); lamps_to(.5, {["R00.Luz.5"] = .6}); E.sound_at(snd("Muneca_Respirar"), 7.3, .3, -1.2, 1, 12)
  while N.hunt == 1 do wait(.05); local s, l = seen_from(7.3, .2, -1.25, 9); if l < 2.3 then break end end
  play("Luz_Se_Va", .8); lamps_to(0, {}); wait(.5)
  -- and home: sitting next to her box
  local p = b.at and {clamp(b.at[1] + .55, RX - 1.7, RX + .5), .935 - t.low, RZ - .8} or {RX, .935 - t.low, RZ - .8}; doll_at(t, p[1], p[3], 15, "Ladear", true); E.set_position(t.id, p[1], p[2], p[3]); t.gone, t.at = nil, p
  lamps_to(.6, {["R00.Luz.5"] = .5}); N.hunt = 2; E.sound_at(snd("Muneca_Ladear"), p[1], 1, p[3], 1, 12); aim("o_doll2")
  while N.hunt == 2 do wait(.05); local _, _, z = E.position(E.player()); if z < -2.6 and N.door then door_to(false, true); E.shake(.2) end; if t == hand or t.inside then break end end
  if t == hand then if not t.awake then E.play(t.id, "Despertar", false, 1.2, 0, .05); play("Muneca_Despertar", .9, t.id); wait(1.1); doll_wakes(t) end; if t == hand then E.play(t.id, "Grito", false, 1, 0, .05); play("Muneca_Grito", 1, t.id); E.shake(.35); H.kick = 1 end; wait(1.4); if E.exists(t.id) then E.play(t.id, "Respirar", true, 1, 0, .3) end end
  while z_outside() do wait(.1) end; if N.door then door_to(false, true) end
  N.hunt = 3; aim("o_doll3"); if N.beat then E.stop_loop(N.beat, 1.5); N.beat = nil end; E.music("music/02a_Ambiente_Noches_1_2.ogg", .45)
  S.red = nil; for _, l in ipairs(S.lamps) do l.k = nil end; for k = 1, 5 do lights(k % 2 == 0 and .5 or 1); wait(.08) end; lights(1)
  while E.exists(b.id) and E.exists(t.id) and not (t.inside == b and b.tape and not b.open and b.cover >= .75) do wait(.2) end
  N.hunt = nil; if E.exists(b.id) then if b.scanned then N.pupil = b; aim(box_state(b) == "BURNT" and "o_send" or "o_BURNT") else N.pupil = b; aim("o_scan") end end
end
function z_outside() local _, _, z = E.position(E.player()); return z > -2 end
function hunt_step(what, b) if N.hunt == 3 and b == N.dollbox and N.doll and N.doll.inside == b then if what == "close" then aim("o_tape") end end end

-- --------------------------------------------------------------------- the Recipient ---
-- Somebody came for one box. The red door can be locked with its wheel, or it can be let in.
function claim_start(b)
  if N.claim or N.visiting then return end
  N.claim, N.claimed, N.seal, N.want, N.peek = 0, true, 0, b, nil; E.music("", 0); N.beat = E.loop("music/03_Capa_Latido.ogg", .5, "music")
  aim("o_claim"); toast(T("claim1"), 4); E.play(E.find("R01.Aviso"), "Girar", true, 1, 0, 0); S.bell = E.loop(snd("Campana_Bucle"), .55, "effects"); local bell = S.bell; run(function() wait(4.2); if S.bell == bell and bell then E.stop_loop(bell, .3); S.bell = nil end end)
  E.play(E.find("R01.Campana_Industrial"), "Sonar", true, 1, 0, 0); run(function() wait(4.2); E.pause_anim(E.find("R01.Campana_Industrial"), true) end); lights(.4)
end
local function claim_end() N.claim, N.want = nil, nil; alarm_off(); lights(1); if N.beat then E.stop_loop(N.beat, 1.5); N.beat = nil end; E.music("music/02a_Ambiente_Noches_1_2.ogg", .45); aim("o_quota"); save() end
local function beast_light(en, v) local x, y, z = E.position(en); local _, ry = E.rotation(en); local a = math.rad(ry); E.set_position(S.beastlight, x + math.sin(a) * .9, .55, z + math.cos(a) * .9); E.light(S.beastlight, v, 1, .72, .5, 3.2) end

-- the wheel of the door, turned with the mouse: three bolts, and something pushing from the other side
local TURNS = 3
local function leaf() local x, y, z, rx, ry, rz = E.bone(door, "Hoja"); return {x, y, z}, Q.from(rx, ry, rz) end      -- the moving part of the door, a little open or not
local function wheel_frame() local p, q = leaf(); return add(p, Q.rot(q, {.85, 1.02, .07})), q end
function wheel_turn(a) S.wheel_a = a; local _, q = leaf(); local up = Q.mul(Q.inv(Q.from(E.rotation(door))), q); local x, y, z = Q.euler(Q.mul(Q.mul(up, Q.axis(0, 0, 1, a)), Q.inv(up))); E.turn_part(door, "Volante", x, y, z) end
local function wheel_hand(s)      -- the hand goes round with the wheel, and when it is too far it lets go and takes it again
  local sd = SIDE[s]; local g = {a = sd > 0 and 20 or 160, from = S.wheel_a or 0, t = 1}
  return function(dt)
    local W = N.wheel or {}; local p, q = wheel_frame(); local home = sd > 0 and 35 or 145
    local now = g.a + (S.wheel_a or 0) - g.from
    if g.t >= 1 and math.abs(now - home) > 58 then g.t, g.leave = 0, now end
    local lift = 0; if g.t < 1 then g.t = math.min(1, g.t + dt / .2); local to = home - clamp((now - home), -1, 1) * 40; now = mix(g.leave, to, smooth(g.t)); lift = math.sin(g.t * math.pi) * .05; g.a, g.from = now, S.wheel_a or 0 end
    local r = math.rad(now); local out_ = {math.cos(r), math.sin(r), 0}; local rim = add(scaled(out_, .128), {0, 0, .055 + lift})
    local t = turn_of(add(scaled(out_, .55), {0, 0, .85}), add(scaled(out_, -.25), {0, .25, -.9})); t = Q.mul(Q.axis(0, 0, 1, (now - home) * .5), t); local P = add(p, Q.rot(q, rim)); local hq = Q.mul(q, t); return sub(P, Q.rot(hq, {0, -.034, -.07})), hq, true
  end
end
local function door_hand(s)      -- flat on the door, pushing it shut
  local sd = SIDE[s]
  return function() local p, q = leaf(); local c = add(p, Q.rot(q, {sd > 0 and .93 or .62, 1.34 + sd * .04, .062})); local n = Q.rot(q, {0, 0, 1}); local out_ = Q.rot(q, {1, 0, 0}); local hq = turn_of(n, add({0, .9, 0}, scaled(out_, sd * -.1))); return palm_at(c, hq), hq, true end
end
local function hands_on_wheel(time) fingers("Palanca_Forzar", 1, 0, .15); for s in pairs(SIDE) do hand_to(s, wheel_hand(s), time) end end
-- the eyes go to a place by themselves, for a moment
local function gaze(tx, ty, tz, time)
  local ry, rx = look_angles(); run(function() over(time, function(k) k = smooth(k); local x, y, z = E.camera(); local d = {tx - x, ty - y, tz - z}; local yaw = math.deg(math.atan(-d[1], -d[3])); local pitch = math.deg(math.atan(d[2], math.sqrt(d[1] * d[1] + d[3] * d[3]))); E.set_look(ry + ((yaw - ry + 180) % 360 - 180) * k, mix(rx, pitch, k)) end) end)
end
function wheel_take()
  if N.wheel then return end; if hand then if hand.kind == "tool" then release_tool() else let_go(.4) end end
  local W = {a = (N.seal or 0) * TURNS * 360, cx = 0, cy = -1, bolts = math.floor((N.seal or 0) * 3), t = 0, pushes = N.pushes or 0}; N.wheel = W
  E.freeze(true); S.look_locked = true; glide(6.92, -2.4, .28); S.wheel_a = S.wheel_a or 0; gaze(6.97, 1.13, -1.65, .3)
  hands_on_wheel(.26); play("Brazos_Tomar", .5)
end
function wheel_drop() if not N.wheel then return end; N.wheel = nil; S.look_locked = nil; hands_free(.25); if S.mode == "play" then E.freeze(false) end end
-- the door gives a hand's width, and it is there. Pushing (the mouse button) closes it
local function peek()
  N.peek = true; local P = DAY.peek; local V = N.looks.visitor; local low = V.who == "Maniqui"; if low then P = setmetatable(P.low, {__index = P}) end; local en = monster(V.who, V, "Peek", {DOOR[1] + P.x, P.y, DOOR[3] + P.z}, P.yaw, P.clip); N.peeker = en
  play("Puerta_Golpes", 1, door); play("Puerta_Abrir", .5, door); play(CREATURE[V.who].breath, 1, door); E.set_position(S.beastlight, DOOR[1] + P.light[1], P.light[2], DOOR[3] + P.light[3]); E.light(S.beastlight, P.light[4], 1, .78, .58, 1.9); H.kick = 1; E.shake(.3); if N.wheel then glide(6.72, -2.38, .25); gaze(6.93, 1.42, -1.6, .3); fingers("Puerta_Empujar", 1.1); for s in pairs(SIDE) do hand_to(s, door_hand(s), .2) end end
  local open, pushed, t, a0 = 0, 0, 0, S.wheel_a or 0
  while pushed < 1 do local dt = coroutine.yield(); t = t + dt; if not E.exists(en) then return end
    local push = N.wheel and (E.held(0) or N.auto); pushed = clamp(pushed + (push and t > .7 and dt / 1.5 or -dt / 2.5), 0, 1); open = near(open, 1 - pushed * .75, t < .5 and 9 or 4, dt) + (push and math.sin(t * 46) * .006 or 0)
    E.play(door, "Abrir", false, 0, mix(1.15, P.open, open), 0); wheel_turn(a0); E.set_position(en, DOOR[1] + P.x + (1 - open) * .12, P.y, DOOR[3] + P.z + (1 - clamp(open * 1.15, 0, 1)) * .55)
    if t > 6.5 then E.destroy(en); N.peeker = nil; E.light(S.beastlight, 0); N.peek = "over"; wheel_drop(); N.claim = nil; alarm_off(); E.shake(.5); H.kick = 1; glide(7.1, -4, .4); gaze(7.2, 1.3, -1.5, .4); run(function() visit(P.open) end); return end      -- it was stronger: you are thrown back
  end
  E.play(door, "Azotar", false, 1, .305, 0); play("Puerta_Azotar", 1, door); E.shake(.4); H.kick = 1; E.light(S.beastlight, 0); wait(.15); if E.exists(en) then E.destroy(en) end; N.peeker = nil; N.peek = "over"; wheel_turn(a0); if N.wheel then glide(6.92, -2.4, .3); gaze(6.97, 1.13, -1.65, .35); hands_on_wheel(.3) end
end
local function wheel_update(dt)
  local W = N.wheel; if not W then return end
  W.t = W.t + dt; really(.1); lean_over({WHEEL[1], WHEEL[2], WHEEL[3]}, .8); H.sx, H.sy = 0, 0
  if N.peek == true then return end
  if E.pressed("Q") or E.pressed("S") then wheel_drop(); return end
  if W.t < .3 then return end
  -- the mouse goes round and the wheel with it; D turns it too
  local mx, my = E.mouse_delta(); local x, y = W.cx + mx * .011, W.cy + my * .011; local l = math.sqrt(x * x + y * y); local turn = 0
  if l > .35 then local d = math.deg(math.atan(y, x) - math.atan(W.cy, W.cx)); d = (d + 180) % 360 - 180; if math.abs(d) < 120 then turn = d end end
  if l > 1 then x, y = x / l, y / l end; W.cx, W.cy = x, y
  if E.key("D") or N.auto then turn = turn + 260 * dt end; turn = clamp(turn, -420 * dt, 420 * dt)
  W.hold = math.max(0, (W.hold or 0) - dt)
  if W.hold > 0 then      -- it pushes: hold on, or lose what was won
    local held = E.held(0) or N.auto; turn = held and math.sin(E.time() * 40) * 30 * dt or -230 * dt; if math.random() < dt * 5 then E.shake(.1); H.kick = .25 end
  end
  W.a = clamp(W.a + turn, 0, TURNS * 360); W.spun = (W.spun or 0) + math.abs(turn); if W.spun > 75 then W.spun = 0; play("Tuberia_Girar_Llave", .4, door) end
  N.seal = W.a / (TURNS * 360); wheel_turn(-W.a); local bolts = math.floor(N.seal * 3 + .001)
  if bolts > W.bolts then play("Volante_Sello", .8, door); E.shake(.12); H.kick = .4 end; W.bolts = bolts
  if N.seal >= .3 and W.pushes == 0 then W.pushes = 1; N.pushes = 1; run(peek)
  elseif N.seal >= .72 and W.pushes == 1 then W.pushes = 2; N.pushes = 2; W.hold = 1.9; play("Puerta_Golpes", 1, door); E.play(door, "Golpes_De_Afuera", false, 1, 0, 0) end
  if N.seal >= 1 and W.hold <= 0 then play("Volante_Sello", 1, door); play("Puerta_Golpes", .7, door); E.shake(.25); toast(T("sealed"), 3); wheel_drop(); claim_end() end
end
function claim_update(dt)
  wheel_update(dt); if not N.claim then return end
  local t = N.claim; N.claim = t + dt; local every = t < 20 and 6 or 4.5
  if t == 0 or math.floor(t / every) ~= math.floor(N.claim / every) then
    if N.peek ~= true and not N.wheel then E.sound_at(snd("Golpe_Tres_Uno_Tres"), DOOR[1], 1.2, DOOR[3] - .2, 1, 22); E.play(door, "Golpes_De_Afuera", false, 1, 0, 0); E.shake(.16); S.caption = {t = T("cap_knock"), left = 2.8, at = {DOOR[1], 1.2, DOOR[3]}} end
  end
  alarm_shine(t)
  if N.claim > DAY.claim_seconds and N.peek ~= true and not (N.wheel and N.seal > .25) then wheel_drop(); N.claim = nil; alarm_off(); run(visit) end
end
function visit(ajar)          -- nobody locked the door: it comes in for its box
  N.visiting = true; aim("o_away"); play("Luz_Se_Va", .9); lights(.16)
  if ajar then N.door = true; E.play(door, "Abrir", false, 1.5, ajar, 0); play("Puerta_Abrir", 1, door) else wait(1.1); door_to(true) end
  local V = N.looks.visitor; local C = CREATURE[V.who]; play(C.breath, .9, door); wait(2.6)
  local en = monster(V.who, V, "Recipient", {5.2, 0, -.3}, 90, C.walk); N.enemy = en
  local goal = N.want; if not (goal and E.exists(goal.id) and not goal.leaving) then goal = nil; for _, b in ipairs(items) do if b.kind == "box" and not b.leaving and not b.data.mine then goal = b end end end
  local function step(tx, tz, speed, dt)       -- one step towards a place; true when it is there
    local x, _, z = E.position(en); local dx, dz = tx - x, tz - z; local l = math.sqrt(dx * dx + dz * dz); if l < .08 then return true end
    local m = math.min(l, speed * dt); E.set_position(en, x + dx / l * m, 0, z + dz / l * m)
    speed, m = speed * C.pace, math.min(l, speed * C.pace * dt); local _, ry = E.rotation(en); local want = math.deg(math.atan(dx, dz)) + C.back; E.set_rotation(en, 0, ry + ((want - ry + 180) % 360 - 180) * clamp(dt * 5, 0, 1), 0)
    N.stepd = (N.stepd or 0) + m; if N.stepd > .8 then N.stepd = 0; play(C.step or "Paso_Pesado_Vigilante", .8, en); E.shake(C.step and .02 or .08) end; beast_light(en, 1.1)
  end
  local function walk(tx, tz, speed) while true do local dt = coroutine.yield(); if not E.exists(en) then return end; if step(tx, tz, speed, dt) then return end end end
  walk(7.3, -.4, 1.1); walk(7.3, -2.4, 1)
  local waited = 0
  while E.exists(en) and goal and E.exists(goal.id) do      -- to the box; if it is in somebody's hands it waits for it, but not for ever
    local dt = coroutine.yield(); if not E.exists(en) then return end
    if goal == hand or goal.moving or goal.falling or not goal.at then
      if N.goal ~= "o_give" and goal == hand then aim("o_give"); E.play(en, C.hear, true, 1, 0, .4) end
      local px, _, pz = E.position(E.player()); local x, _, z = E.position(en); local l = math.sqrt((px - x) ^ 2 + (pz - z) ^ 2); waited = waited + dt
      if waited > 14 then if not N.angry then N.angry = true; E.play(en, C.walk, true, 1.5, 0, .3); play(C.listen, 1, en) end; step(px, pz, 1.9, dt)
      else local a = math.deg(math.atan(px - x, pz - z)) + C.back; local _, ry = E.rotation(en); E.set_rotation(en, 0, ry + ((a - ry + 180) % 360 - 180) * clamp(dt * 3, 0, 1), 0); if l > 2 and goal ~= hand then step(px, pz, 1, dt) end end
    else
      if N.goal == "o_give" then aim("o_away"); E.play(en, C.walk, true, 1, 0, .4) end; N.angry = nil
      if step(clamp(goal.at[1], RX - 2.4, RX + 2.2), clamp(goal.at[3] + .95, RZ - .2, RZ + 1.4), 1, dt) then break end
    end
  end
  if not E.exists(en) then return end
  E.play(en, C.hear, false, 1, 0, .3); play(C.listen, .8, en); wait(1.8); if not E.exists(en) then return end
  if goal and goal.at and goal ~= hand then
    local full = false; for _, t in ipairs(goal.things) do full = full or t.listed and t.from == goal end; for _, t in ipairs(goal.things) do forget(t) end; for _, f in ipairs(goal.filler or {}) do if E.exists(f.id) then E.destroy(f.id) end end; goal.filler, goal.things = nil, {}; local k = C.back > 0 and DAY.carry_low or DAY.carry; E.attach(goal.id, "Recipient", "", 0, k[1], k[2], 0, 0, 0, 1); E.set_position(goal.wall, 0, -40, 0); unsupport(goal); goal.at = nil; goal.taken = true; play("Brazos_Caja_Levantar", .8, en); if N.screen == goal then N.screen = nil end
    if goal.data.choice == "letter" then N.after.letter = full and "taken" or "lost" end; record(goal.data, "TAKEN", false, {})
  end
  E.play(en, C.walk, true, 1, 0, .3); walk(7.3, -2.4, 1.1); walk(7.3, -.2, 1.1); walk(4.6, -.2, 1.1); if not E.exists(en) then return end
  if goal and goal.taken then forget(goal); N.sent = N.sent + 1 end
  E.light(S.beastlight, 0); E.destroy(en); N.enemy = nil; N.visiting = nil; door_to(false, true); wait(.8); lights(1); claim_end()
end
function touch_check(player)
  if not N.enemy or N.dying then return end
  local x, _, z = E.position(player); local ex, _, ez = E.position(N.enemy)
  if math.sqrt((x - ex) ^ 2 + (z - ez) ^ 2) < .8 then N.dying = true; run(taken) end
end
-- the other one has no teeth: it stands up in front of you, opens, and closes
function taken_by_wood(x, z, V)
  local cx, cy, cz = E.camera(); local fx, _, fz = E.forward(); local l = math.sqrt(fx * fx + fz * fz); fx, fz = fx / l, fz / l; local yaw = math.deg(math.atan(-fx, -fz))
  local en = monster("Maniqui", V, "Recipient2", {x + fx * 1.25, 0, z + fz * 1.25}, yaw, "Despertar"); play("Maniqui_Despertar", 1);
  local function face(k) E.light(S.beastlight, 1.7, 1, .78, .6, 1.7); E.set_position(S.beastlight, x + fx * .3, 1.9, z + fz * .3); local hx, hy, hz = E.position(en); local d = {hx - cx, 1.58 - cy, hz - cz}; E.set_look(math.deg(math.atan(-d[1], -d[3])), math.deg(math.atan(d[2], math.sqrt(d[1] * d[1] + d[3] * d[3])))) end
  over(1.1, face); E.play(en, "Grito", false, 1.1, 0, .12); play("Maniqui_Grito", 1); E.shake(.5); over(1.2, face)
  E.play(en, "Abrir_Pecho", false, 1.5, 0, .1); play("Maniqui_Abrir_Pecho", 1); over(.9, function(k) local d = mix(1.25, .42, smooth(k)); E.set_position(en, x + fx * d, 0, z + fz * d); E.shake(.12); face() end); wait(.25)
  S.fade = 1; S.mode = "dead"; S.sel = 1; E.destroy(en); E.light(S.beastlight, 0); S.arms_taken = nil; E.free_mouse(true)
end
function taken()
  if hand and hand.kind ~= "tool" then let_go(0) end
  S.mode = "taken"; release_tool(); E.freeze(true); S.arms_taken = true; hands_away()
  local x, _, z = E.position(E.player()); if N.enemy then E.destroy(N.enemy) end
  local V = N.looks.visitor; if V.who == "Maniqui" then return taken_by_wood(x, z, V) end
  local en = monster("Enemigo", {state = V.state}, "Recipient2", {x, 0, z}, 0, "Matar"); E.play(en, "Matar", false, 1, 0, 0); play("Enemigo_Matar", 1)
  local arms = E.find("Brazos"); E.reach(arms, ""); E.detach(arms); E.set_position(arms, x, 0, z); E.set_rotation(arms, 0, 0, 0); E.set_scale(arms, 1, 1, 1)
  E.play(arms, "Enemigo_Matar", false, 1, 0, 0); E.camera_bone(arms, "Camara", 1); beast_light(en, 1.6); wait(5.5)
  E.camera_bone(); S.fade = 1; S.mode = "dead"; S.sel = 1; E.destroy(en); E.light(S.beastlight, 0); E.set_position(arms, 0, -20, 0); S.arms_taken = nil; E.free_mouse(true)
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
function save() if N.test then return end; E.save("packmare", {done = N.done, i = N.sent, made = N.made, sent = N.sent, good = N.good, bad = N.bad, results = N.results, after = N.after, taught = N.taught, looks = N.looks, claimed = N.claimed or false, hunted = N.hunted or false}) end
-- sounds: Silueta_Paso_1 Silueta_Paso_2
-- sounds: Maniqui_Acecho Maniqui_Abrir_Pecho Maniqui_Caminar Maniqui_Despertar Maniqui_Grito
