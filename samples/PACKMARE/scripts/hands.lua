-- The body: how the head moves, how the arms move, and what they hold.
-- Arms and held things are drawn small and very close to the eye. They look the same size and never go into a wall.
NEAR = .3
local arms, cam
local POSE = {box = {"Caja_Sostener", 0, true}, thing = {"Peluche_Apretar", .45}, open = {"Caja_Abrir", .4}, lever = {"Palanca", .15}, Escaner = {"Escaner_Sostener", 0, true}, Cuter = {"Cuter_Sostener", 0, true},
  Pistola_Cinta = {"Pistola_Cinta_Sostener", 0, true}, Atomizador = {"Atomizador_Sostener", 0, true}, Soplete = {"Soplete_Sostener", 0, true}, Mazo_Goma = {"Mazo_Sostener", 0, true}, push = {"Puerta_Empujar", 1.1}}
-- where the thing sits, seen from the eye, in those poses (measured from the clips)
local SPOT = {box = {p = {.002, -.193, -.708}, q = Q.from(39.8, 0, 0)}, thing = {p = {0, .088, -.5}, q = Q.from(14, 0, 0)}, flat = {p = {0, .085, -.5}, q = Q.from(58, 0, 0)}}
-- how low the arms are held in each pose, and what the pointing tools need to aim at the middle of the view
local LOW = {box = -.07, thing = -.2, push = .09}
local AIM = {Soplete = {p = {-.02, -.075, 0}, q = Q.from(-9, 9, 0)}}
local LEFT = {"Brazos_Guante_Izq", "Brazos_Manga_Izq", "Brazos_Piel_Antebrazo_Izq", "Brazos_Vello_Izq"}
local SKIN = {"Brazos_Piel_Mano_Der", "Brazos_Piel_Mano_Izq"}
H = {pose = nil, up = 0, want = 0, sx = 0, sy = 0, px = 0, py = 0, hit = 0, reach = {0, 0, 0}, step = 0, gait = 0, speed = 0, kick = 0, lean = 0, look = 0, tilt = 0, dip = 0, breath = 0}

function hands_start() arms, cam = E.find("Brazos"), E.find("Cam"); E.set_position(arms, 0, -20, 0); E.hide_parts(arms, SKIN) end
-- changes what the arms do. They always come from below the view: no arm ever appears from nowhere.
function hands_pose(kind, now)
  if kind == H.pose then H.next = nil; H.want = kind and 1 or 0; return end
  H.next = kind or false; H.want = 0
  if now then H.up = 0 end
end
local function set_pose(kind)
  H.pose = kind or nil
  if not kind then E.detach(arms); E.set_position(arms, 0, -20, 0); return end
  local p = POSE[kind]
  local one = TOOLS and TOOLS[kind] or kind == "lever"
  local hide = {SKIN[1], SKIN[2]}; if one then for _, n in ipairs(LEFT) do hide[#hide + 1] = n end end
  E.hide_parts(arms, hide); E.play(arms, p[1], p[3] or false, p[3] and 1 or 0, p[2], 0)
  H.want = 1
end
function hands_play(clip, speed, blend) E.play(arms, clip, false, speed or 1, 0, blend or .06) end
function hands_hold(blend) if H.pose then local p = POSE[H.pose]; E.play(arms, p[1], p[3] or false, p[3] and 1 or 0, p[2], blend or .15) end end

-- the hands do something by themselves for a moment: open a box, pull the lever
function hands_act(kind, clip, from, speed, time)
  hands_pose(kind)
  run(function()
    local t = 0; while H.pose ~= kind and t < .6 do t = t + coroutine.yield() end
    if H.pose ~= kind then return end
    E.play(arms, clip, false, speed, from, 0); wait(time); if H.pose == kind and H.next == nil then hands_pose(nil) end
  end)
end

-- the sway shared by the arms and whatever they hold: a small move and turn in front of the eye
local function sway()
  local low = (1 - out(H.up)) * -.42
  return {H.sx * .9 + H.px, H.sy * .9 + H.py + low - H.dip * .05, H.kick * .05}, Q.mul(Q.from(H.sy * 22 - (1 - H.up) * 14 - H.kick * 6, -H.sx * 26, H.sx * 18), {1, 0, 0, 0})
end
-- the place of a held thing seen from the eye: position, turn, size
function hand_spot(kind, size)
  local off, turn = sway(); local s = SPOT[kind]
  local p = Q.rot(turn, add(s.p, {0, kind == "box" and LOW.box or LOW.thing, 0}))
  return scaled(add(p, off), NEAR), Q.mul(turn, s.q), size * NEAR
end
function cam_pose() local x, y, z, rx, ry, rz = E.camera(); return {x, y, z}, Q.from(rx, ry, rz) end
function to_eye(p, q) local cp, cq = cam_pose(); return Q.rot(Q.inv(cq), sub(p, cp)), Q.mul(Q.inv(cq), q) end
function stick_to_eye(id, p, q, s) local x, y, z = Q.euler(q); E.attach(id, "Cam", "", p[1], p[2], p[3], x, y, z, s) end
function bump(v) H.dip = math.max(H.dip, v) end     -- the body feels a weight

local foot = 0
function hands_update(dt, player, moving)
  -- arms: down to change, up to hold
  if H.next ~= nil and H.up < .08 then set_pose(H.next); H.next = nil end
  H.up = clamp(H.up + (H.want > H.up and dt / .26 or -dt / .16), H.want > H.up and 0 or H.want, 1)
  local mx, my = E.mouse_delta(); if S.look_locked or not moving then mx, my = 0, 0 end
  H.sx = near(H.sx, clamp(-mx * .0016, -.045, .045), 9, dt); H.sy = near(H.sy, clamp(my * .0014, -.035, .035), 9, dt)
  H.kick = near(H.kick, 0, 10, dt); H.hit = near(H.hit, 0, 7, dt); if not H.reaching then H.reach = scaled(H.reach, math.exp(-12 * dt)) end; H.dip = near(H.dip, 0, 7, dt)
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
  E.head(math.sin(H.gait) * .016 * b, -math.abs(math.cos(H.gait)) * .03 * b + math.sin(H.breath) * .004 - H.dip * .05,  0,
         math.sin(H.breath * .9) * .22 - H.dip * 1.6 + math.cos(H.gait * 2) * .16 * b + H.look, math.sin(H.breath * .53) * .16, math.sin(H.gait) * .38 * b + H.tilt)
  foot = foot + v * dt
  if foot > (crouch and 1.05 or v > 3.2 and 1.05 or .77) and v > .3 then
    foot = 0; local _, _, z = E.position(player)
    any(z > -1.5 and "Paso_Concreto" or "Paso_Azulejo", 8, crouch and .1 or v > 3.2 and .5 or .28)
  end
  if H.pose then
    local off, turn = sway(); local x, y, z = Q.euler(turn)
    off = add(off, Q.rot(turn, {0, LOW[H.pose] or 0, 0})); off = add(off, H.reach); off = add(off, scaled({-.07, -.06, -.1}, H.hit))
    local a = AIM[H.pose]; if a then off = add(off, a.p); x, y, z = Q.euler(Q.mul(turn, a.q)) end
    E.attach(arms, "Cam", "", off[1] * NEAR, off[2] * NEAR, off[3] * NEAR, x, y, z, NEAR); E.hold_by(arms, "Camara")
  end
end
-- steps: Paso_Concreto_1 Paso_Concreto_2 Paso_Concreto_3 Paso_Concreto_4 Paso_Concreto_5 Paso_Concreto_6 Paso_Concreto_7 Paso_Concreto_8
--        Paso_Azulejo_1 Paso_Azulejo_2 Paso_Azulejo_3 Paso_Azulejo_4 Paso_Azulejo_5 Paso_Azulejo_6 Paso_Azulejo_7 Paso_Azulejo_8
