-- The body: how the head moves, where each hand is and what it holds.
-- A hand always has a place to be: on the thing it holds, on the lever, on the wheel, or down and out of sight. The arm follows it
-- from the shoulder (ember.reach), and the fingers come from the clips of the arms.
-- Places are in metres from the eye (x right, y up, z back). What is held is drawn NEAR times closer and smaller: it looks the
-- same and never goes into a wall. When a hand touches something of the room, it is drawn where it really is.
NEAR = .3
HD = E.data("data/hands.json")
SIDE = {R = 1, L = -1}
local BONE = {R = {"Mano_Der", "Antebrazo_Der", "Brazo_Der"}, L = {"Mano_Izq", "Antebrazo_Izq", "Brazo_Izq"}}
local PALM = {0, -.035, -.075}                       -- the middle of the palm, seen from the bone of the hand
local arms, cam
H = {R = {}, L = {}, D = NEAR, real = 0, sx = 0, sy = 0, px = 0, py = 0, kick = 0, step = 0, gait = 0, speed = 0, tilt = 0, dip = 0, breath = 0, look = 0, lean = {0, 0, 0}, lean_to = {0, 0, 0}, lean_t = 0}

-- the turn of a hand whose back looks to "back" and whose fingers point to "fingers"
function turn_of(back, fingers)
  local y = scaled(back, 1 / len(back)); local d = fingers[1] * y[1] + fingers[2] * y[2] + fingers[3] * y[3]; local z = sub(scaled(y, d), fingers); z = scaled(z, 1 / len(z))
  local x = {y[2] * z[3] - y[3] * z[2], y[3] * z[1] - y[1] * z[3], y[1] * z[2] - y[2] * z[1]}
  local t, q = x[1] + y[2] + z[3], nil
  if t > 0 then local s = math.sqrt(t + 1) * 2; q = {s / 4, (y[3] - z[2]) / s, (z[1] - x[3]) / s, (x[2] - y[1]) / s}
  elseif x[1] > y[2] and x[1] > z[3] then local s = math.sqrt(1 + x[1] - y[2] - z[3]) * 2; q = {(y[3] - z[2]) / s, s / 4, (y[1] + x[2]) / s, (z[1] + x[3]) / s}
  elseif y[2] > z[3] then local s = math.sqrt(1 + y[2] - x[1] - z[3]) * 2; q = {(z[1] - x[3]) / s, (y[1] + x[2]) / s, s / 4, (z[2] + y[3]) / s}
  else local s = math.sqrt(1 + z[3] - x[1] - y[2]) * 2; q = {(x[2] - y[1]) / s, (z[1] + x[3]) / s, (z[2] + y[3]) / s, s / 4} end
  return q
end
function palm_at(c, q) return sub(c, Q.rot(q, PALM)) end        -- where the bone must be so the palm touches c
local REST = {R = {.21, -.66, -.2}, L = {-.21, -.66, -.2}}

function hands_start()
  arms, cam = E.find("Brazos"), E.find("Cam"); E.hide_parts(arms, {"Brazos_Piel_Mano_Der", "Brazos_Piel_Mano_Izq"}); E.play(arms, "Reposo", true, 1, 0, 0)
  for s in pairs(SIDE) do H[s] = {p = REST[s], q = HD.rest[s].q, t = 1, dur = 0} end
end
-- the hand goes to a place: goal() answers where (place, turn, and true if it is a place of the world). Without a goal it goes down
function hand_to(side, goal, time, arc) local h = H[side]; h.goal, h.fp, h.fq, h.t, h.dur, h.arc = goal, h.p, h.q, 0, time or .22, arc or 0 end
function hands_free(time, one) for s in pairs(SIDE) do if (not one or one == s) and H[s].goal then hand_to(s, nil, time or .26) end end end
function hands_away() for s in pairs(SIDE) do H[s] = {p = REST[s], q = HD.rest[s].q, t = 1, dur = 0} end end      -- at once, for a change of scene
function hand_there(side) return H[side].t >= H[side].dur end
function fingers(clip, from, speed, blend, loop) E.play(arms, clip, loop or false, speed or 0, from or 0, blend or .14) end
function really(t) H.real = math.max(H.real, t or .08, (H.dt or 0) * 1.7) end          -- for a moment the arms are drawn where they are

function cam_pose() local x, y, z, rx, ry, rz = E.camera(); return {x, y, z}, Q.from(rx, ry, rz) end
function to_eye(p, q) local cp, cq = cam_pose(); return Q.rot(Q.inv(cq), sub(p, cp)), q and Q.mul(Q.inv(cq), q) end
function from_eye(p, q) local cp, cq = cam_pose(); return add(cp, Q.rot(cq, p)), q and Q.mul(cq, q) end
function look_angles() local x, y, z = E.forward(); return math.deg(math.atan(-x, -z)), math.deg(math.asin(clamp(y, -1, 1))) end      -- where the eye looks: to the side, up
function bump(v) H.dip = math.max(H.dip, v) end     -- the body feels a weight
-- the body leans so the hands get there
function lean_over(p, reach) local e = to_eye(p); local far = clamp(len(e) - (reach or .74), 0, .42); H.lean_to = {e[1] / len(e) * far * .5, e[2] / len(e) * far * .6, -far}; H.lean_t = .1 end
function glide(x, z, time)          -- two steps to stand in the right place
  local p = E.player(); local a, y, b = E.position(p); run(function() over(time, function(k) local _, h = E.position(p); E.set_position(p, mix(a, x, smooth(k)), h, mix(b, z, smooth(k))) end) end)
end

-- the sway shared by the hands and whatever they hold
function swayed(p, q)
  local turn = Q.from(H.sy * 22 - H.kick * 6, -H.sx * 26, H.sx * 18)
  return add(Q.rot(turn, p), {H.sx * .9 + H.px, H.sy * .9 + H.py - H.dip * .05, H.kick * .05}), Q.mul(turn, q)
end

-- ------------------------------------------------- how each thing is held, from his own clips ---
local LIKE = {Carta_Doblada = "letter", Fajo_Cartas = "letter", Libro_Grueso = "letter", Libro_Delgado = "letter", Foto_Polaroid = "photo", Casete = "photo", Radio = "radio"}
local BODY = {Peluche_Oso = {.066, .085, .03}, Peluche_Conejo = {.05, .1, .02}, Muneca_Porcelana = {.05, .125, .0}, Jarron_Bajo = {.084, .085, 0}, Frasco_Ojos = {.066, .1, 0}, Despertador = {.05, .07, 0}, Taza_Cafe = {.043, .05, 0}, Zapatos = {.145, .06, 0}, Sueter_Doblado = {.13, .022, .03}}     -- half its width where it is held, at what height, how far to the front
function held_like(it) return LIKE[it.name] or "sides" end
-- where the thing is when it is held: from the eye
function hold_pose(it)
  if it.kind == "box" then
    local w, h, d = it.dims[1], box_height(it), it.dims[3]; local q = Q.from(15, 0, 0)
    return sub({0, -.05 - h * .36, -.54 - d * .55}, Q.rot(q, {0, h / 2, 0})), q
  end
  local like = held_like(it)
  if like == "sides" then local b = BODY[it.name] or {it.size[1] / 2, it.size[2] * .45, 0}; local q = Q.from(20, 0, 0); return sub({0, -.1, -.47}, Q.rot(q, {it.mid[1], b[2], it.mid[3]})), q end
  local o = HD.holds[like].object; if like == "letter" then return sub({0, -.035, -.5}, Q.rot(o.q, {it.mid[1], 0, it.mid[3]})), o.q end
  return like == "photo" and add(o.p, {0, .01, -.02}) or add(o.p, {.02, -.02, 0}), o.q
end
-- where a hand holds it, in the thing's own space; "above" 0..1: as it is taken out of a box, from above
function grip(it, side)
  local s = SIDE[side]; local p, q
  if it.kind == "box" then
    local g = HD.box[side]; local w, h, d = it.dims[1], box_height(it), it.dims[3]
    p, q = {s * (w / 2 + .024), h * .42, g.p[3] + (d - .3) / 2}, g.q
    return p, q
  end
  local like = held_like(it); local g = HD.holds[like][side]; if like == "photo" and side == "L" then return end
  if like == "sides" then local b = BODY[it.name] or {it.size[1] / 2, it.size[2] * .45, 0}; q = turn_of({s * .93, .22, .3}, {-s * .2, .12, -.97}); p = palm_at({it.mid[1] + s * b[1], b[2], it.mid[3] + b[3]}, q)
  elseif like == "letter" then q, p = g.q, {it.mid[1] + g.p[1] + s * (it.size[1] / 2 - .105), g.p[2] + it.size[2] * .5, g.p[3]}
  else p, q = g.p, g.q end
  local k = it.above or 0
  if k > 0 then     -- fingers down
    local hw = like == "sides" and (BODY[it.name] or {it.size[1] / 2})[1] or like == "photo" and .01 or it.size[1] / 2
    local q2 = like == "photo" and turn_of({.25, .55, .8}, {-.1, -.9, -.4}) or turn_of({s * .9, .38, .2}, {-s * .2, -.93, -.3}); local top = it.low + it.size[2]
    local p2 = palm_at({it.mid[1] + s * hw, like == "sides" and math.max(top - .07, it.low + it.size[2] * .5) or top + .012, it.mid[3]}, q2); p, q = mix3(p, p2, k), Q.slerp(q, q2, k)
  end
  return p, q
end
FINGERS = {box = {"Caja_Sostener", 0}, sides = {"Peluche_Apretar", .2}, letter = {"Carta_Desdoblar", 1}, photo = {"Foto_Sacudir", 1}, radio = {"Radio_Sintonizar", 2}}
function grip_fingers(it) local f = FINGERS[it.kind == "box" and "box" or held_like(it)]; fingers(f[1], f[2]) end
local function on_it(it, side) return function() local r = it.real; if not r then return end; local p, q = grip(it, side); if not p then return end; return add(r.p, Q.rot(r.q, p)), Q.mul(r.q, q), r.world end end
function hands_on(it, time, arc) grip_fingers(it); for s in pairs(SIDE) do if grip(it, s) then hand_to(s, on_it(it, s), time, arc) else hand_to(s, nil, time) end end end

-- a tool in the right hand: its own clip says where; "extra" moves it for a moment
function tool_goal(t)
  local d = HD.tools[t.name]
  return function()
    local p, q = d.hand.p, d.hand.q
    if t.curve then local c = HD.curves[t.curve.clip]; t.curve.t = t.curve.t + H.dt * t.curve.speed; local i = math.floor(t.curve.t / c.dt) + 1; if i >= #c.p then t.curve = nil else local k = t.curve.t / c.dt + 1 - i; p, q = mix3(c.p[i], c.p[i + 1], k), Q.slerp(c.q[i], c.q[i + 1], k) end end
    if t.name == "Soplete" then local a = Q.from(-9, 9, 0); p, q = add(Q.rot(a, p), {-.02, -.06, 0}), Q.mul(a, q) end
    return swayed(p, q)
  end
end
-- the place of the hand so that a point of the tool is on p with the tool turned q (world)
function tool_on(name, p, q, point) local d = HD.tools[name].tool; local hq = Q.mul(q, Q.inv(d.q)); local tp = sub(p, Q.rot(q, point)); return sub(tp, Q.rot(hq, d.p)), hq end
function tool_in_hand(id, name) local d = HD.tools[name].tool; local x, y, z = Q.euler(d.q); E.attach(id, "Brazos", "Mano_Der", d.p[1], d.p[2], d.p[3], x, y, z, 1) end

-- ------------------------------------------------------------------------ every frame ---
local foot = 0
function body_update(dt, player, moving)
  H.dt = dt; H.real = H.real - dt
  local mx, my = E.mouse_delta(); if S.look_locked or not moving then mx, my = 0, 0 end
  H.sx = near(H.sx, clamp(-mx * .0016, -.045, .045), 9, dt); H.sy = near(H.sy, clamp(my * .0014, -.035, .035), 9, dt)
  H.kick = near(H.kick, 0, 10, dt); H.dip = near(H.dip, 0, 7, dt)
  H.lean_t = H.lean_t - dt; if H.lean_t < 0 then H.lean_to = {0, 0, 0} end; for i = 1, 3 do H.lean[i] = near(H.lean[i], H.lean_to[i], H.lean_t < 0 and 7 or 12, dt) end
  -- steps
  local vx, _, vz = E.velocity(player); local v = moving and math.sqrt(vx * vx + vz * vz) or 0
  H.speed = near(H.speed, v, 8, dt)
  local fx, _, fz = E.forward(); local side = (vx * -fz + vz * fx) * (moving and 1 or 0)
  H.tilt = near(H.tilt, clamp(-side * .55, -1.6, 1.6), 6, dt)
  local amount = clamp(H.speed / 2.6, 0, 1.5)
  H.gait = H.gait + H.speed * dt * 4.1
  H.breath = H.breath + dt * (1.1 + amount * .8)
  local crouch = E.crouching()
  local b = amount * (crouch and .6 or 1) * (S.shake or 1)
  H.px, H.py = math.sin(H.gait) * .011 * b, -math.abs(math.cos(H.gait)) * .014 * b + math.sin(H.breath) * .0035
  E.head(math.sin(H.gait) * .016 * b + H.lean[1], -math.abs(math.cos(H.gait)) * .03 * b + math.sin(H.breath) * .004 - H.dip * .05 + H.lean[2], H.lean[3],
         math.sin(H.breath * .9) * .22 - H.dip * 1.6 + math.cos(H.gait * 2) * .16 * b + H.look, math.sin(H.breath * .53) * .16, math.sin(H.gait) * .38 * b + H.tilt)
  foot = foot + v * dt
  if foot > (crouch and 1.05 or v > 3.2 and 1.05 or .77) and v > .3 then
    foot = 0; local _, _, z = E.position(player)
    any(z > -1.5 and "Paso_Concreto" or "Paso_Azulejo", 8, crouch and .1 or v > 3.2 and .5 or .28)
  end
end
-- after the things have moved: the hands go with them
function hands_update(dt)
  if S.arms_taken then return end
  local D = H.real > 0 and 1 or NEAR
  local seen = false; local cp, cq = cam_pose()
  for s, sd in pairs(SIDE) do
    local h = H[s]; h.t = h.t + dt; local p, q, world; if h.goal then p, q, world = h.goal(dt) end
    if not p then p, q, world = REST[s], HD.rest[s].q, false end
    local k = h.dur > 0 and smooth(h.t / h.dur) or 1; local exact = world and k >= 1 and D == 1
    local ep, eq = p, q; if world then ep, eq = to_eye(p, q) end
    if k < 1 and h.fp then ep, eq = mix3(h.fp, ep, k), Q.slerp(h.fq, eq, k); if h.arc ~= 0 then ep = add(ep, Q.rot(Q.inv(cq), {0, math.sin(k * math.pi) * h.arc, 0})) end end
    h.p, h.q = ep, eq; seen = seen or h.goal ~= nil or k < 1
    local sh, el = {sd * .2, -.33, .05}, {sd * .55, -1, .1}
    if exact then E.reach(arms, BONE[s][1], {at = p, turn = q, shoulder = add(cp, Q.rot(cq, sh)), elbow = Q.rot(cq, el), lower = BONE[s][2], upper = BONE[s][3], stretch = 1.35})
    else E.reach(arms, BONE[s][1], {to = "Cam", at = scaled(ep, D), turn = eq, shoulder = scaled(sh, D), elbow = el, lower = BONE[s][2], upper = BONE[s][3], stretch = 1.35}) end
  end
  if seen then E.attach(arms, "Cam", "", 0, 0, 0, 0, 0, 0, D); E.hold_by(arms, "Camara") else E.detach(arms); E.set_position(arms, 0, -20, 0) end
  H.seen = seen
end
-- steps: Paso_Concreto_1 Paso_Concreto_2 Paso_Concreto_3 Paso_Concreto_4 Paso_Concreto_5 Paso_Concreto_6 Paso_Concreto_7 Paso_Concreto_8
--        Paso_Azulejo_1 Paso_Azulejo_2 Paso_Azulejo_3 Paso_Azulejo_4 Paso_Azulejo_5 Paso_Azulejo_6 Paso_Azulejo_7 Paso_Azulejo_8
