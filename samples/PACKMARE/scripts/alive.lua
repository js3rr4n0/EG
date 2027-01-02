-- Things that do not like to be out of their box. After a while (never the same) they make a noise, turn their head or leave, always when
-- nobody is looking. Whoever let them out has to follow the noise and catch them. And if the jar breaks, what was inside gets out.
local r = math.random
-- noises: the sound, how loud and the clip that goes with it; leaves: how likely it is to go instead; feet: what is heard when it goes
local ALIVE = {
  Frasco_Ojos = {noises = {{"Frasco_Golpe", 1, "Golpe"}, {"Frasco_*_Acechar", .9, "Acechar"}, {"Frasco_Burbujas", .7}}, leaves = .6, feet = "Frasco_Tambalear", rest = "Acechar", goal = "o_catch_jar"},
  Muneca_Porcelana = {noises = {{"Muneca_Ladear", 1, "Ladear"}, {"Muneca_Respirar", .7, "Respirar"}, {"Muneca_Girar_Cabeza", .9, "Girar_Cabeza"}}, leaves = .7, feet = "Silueta_Paso", rest = "Quieta", goal = "o_catch_doll"},
  Peluche_Oso = {noises = {{"Peluche_Girar_Cabeza", .6, "Girar_Cabeza"}, {"Peluche_Saludar", .5, "Saludar"}}, leaves = 0}}
-- where it can be found: place, how high the search for the ground begins, and how it is turned
local PLACES = {{4.72, -3.5, .8, 60}, {5.3, -1.8, 2, 15}, {9.55, -3.45, .5, -70}, {9.0, -6.9, 1, -30}, {4.65, -6.35, 1, 60}, {6.35, -7.2, 2, 0}, {7.65, -7.2, .8, -10}, {8.35, -1.95, 1, 170}, {5.75, -6.9, 1, 15}, {8.5, -6.5, .8, -25}}
local function seen(p, wide) local cx, cy, cz = E.camera(); local fx, fy, fz = E.forward(); local d = sub(p, {cx, cy, cz}); local l = len(d); return (d[1] * fx + d[2] * fy + d[3] * fz) / l > (wide or .5) and not E.ray(cx, cy, cz, d[1], d[2], d[3], math.max(.05, l - .25)), l end
local function ground(x, z, from) local g = E.ray(x, from, z, 0, -1, 0, 3); return g and from - g or 0 end
local function put_at(t, p, yaw) t.at, t.yaw = p, yaw; E.detach(t.id); E.set_scale(t.id, 1, 1, 1); E.set_position(t.id, p[1], p[2], p[3]); E.set_rotation(t.id, 0, yaw, 0) end
function soon(t) t.free, t.when = 0, t.hidden and 2.5 + r() * 3.5 or 11 + r() * 17 end
local function noise(t, A, loud) local n = A.noises[r(#A.noises)]; local p = item_pos(t); E.sound_at(snd((n[1]:gsub("%*", t.what or ""))), p[1], p[2] + .1, p[3], n[2] * (loud or 1), 12, .94 + r() * .12); if n[3] then local c = doll_clip(t, n[3]); E.play(t.id, c, c == "Respirar", 1, 0, .2) end
  if t.hidden then S.caption = {t = T("cap_noise"), left = 1.6, at = {p[1], p[2] + .2, p[3]}, soft = true} end end
-- it goes somewhere else in the room, far from the eyes
local function leave(t, A)
  local px, _, pz = E.position(E.player()); local from = item_pos(t); local best, far = nil, -1
  for i, q in ipairs(PLACES) do if i ~= t.place then local y = ground(q[1], q[2], q[3]); local p = {q[1], y - t.low + .002, q[2]}
    local free = true; for _, o in ipairs(items) do if o ~= t and o.at and math.abs(o.at[1] - q[1]) < .35 and math.abs(o.at[3] - q[2]) < .35 and math.abs(o.at[2] - y) < .4 then free = false end end
    if free and not seen({p[1], y + .15, p[3]}, .3) then local d = math.sqrt((q[1] - px) ^ 2 + (q[2] - pz) ^ 2) + r() * 2.5; if d > far then best, far = i, d end end end end
  if not best then return false end
  local q = PLACES[best]; local p = {q[1], ground(q[1], q[2], q[3]) - t.low + .002, q[2]}; unsupport(t); t.place, t.hidden, t.runs = best, true, (t.runs or 0) + 1
  run(function() for i = 1, 5 do local x, z = mix(from[1], p[1], i / 5), mix(from[3], p[3], i / 5); E.sound_at(snd(A.feet .. (A.feet == "Silueta_Paso" and "_" .. (i % 2 + 1) or "")), x, .2, z, A.feet == "Silueta_Paso" and .7 or .45, 12, 1.3 + r() * .2); wait(.16) end end)
  put_at(t, p, q[4]); if t.name == "Muneca_Porcelana" then doll_rest(t) else E.play(t.id, A.rest, true, 1, 0, 0) end; N.side = {A.goal, t}; soon(t); return true
end
function caught(t) t.hidden = nil; soon(t); if N.side and N.side[2] == t then N.side = nil end; play(t.name == "Muneca_Porcelana" and "Muneca_Despertar" or "Frasco_Golpe", .7, t.id); H.kick = .5 end

-- --------------------------------------------------------------- what was in the jar ---
-- The jar falls and breaks: the eyes come out and run around the room until somebody grabs them.
local eyes
function jar_breaks(t)
  if t.broken then return end; t.broken, t.gone, t.hidden = true, true, nil; if N.side and N.side[2] == t then N.side = nil end
  local p = item_pos(t); play("Frasco_Vidrio_Romper", 1, t.id); fx("Splash", add(p, {0, .08, 0}), .25); E.play(t.id, "Romper", false, 1.3, 0, 0); E.shake(.12)
  run(function() wait(1.1); if not E.exists(t.id) then return end; E.hide_parts(t.id, {"Frasco_" .. t.what .. "_Especimen"}); eyes_out({p[1], p[2], p[3]}, t.what) end)
end
function eyes_out(p, what)
  if eyes and E.exists(eyes.id) then return end
  local id = E.create{name = "Eyes", mesh = MODEL[what .. "_Suelto"], front = 1, position = p, clip = "Salir", animator = {clip = "Salir", playing = true, loop = false}}; local lx, ly, lz, hx, hy, hz = E.size(MODEL[what .. "_Suelto"])
  eyes = {what = what, pace = LOOK.loose[what], kind = "thing", name = "Ojos_Suelto", eyes = true, hidden = true, id = id, low = ly, mid = {0, (ly + hy) / 2, 0}, size = {hx - lx, hy - ly, hz - lz}, radius = .07, at = p, yaw = 0, burnt = 0, wet = 0, things = {}, mode = "out", t = 0, label = T("loose_" .. what)}
  items[#items + 1] = eyes; play(what .. "_Suelto_Salir", 1, id); N.side = {"o_catch_eyes", eyes}; N.after.jar = "free"
end
local function eyes_go(e, clip, speed) if e.clip ~= clip then e.clip = clip; E.play(e.id, clip, clip ~= "Brincar" and clip ~= "Salir" and clip ~= "Esconderse", 1, 0, .12); play(e.what .. "_Suelto_" .. clip, .8, e.id) end; e.speed = speed end
local function eyes_update(dt)
  local e = eyes; if not e then return end; if not E.exists(e.id) then eyes = nil; return end
  e.t = e.t + dt
  if hand == e then      -- it wriggles between the fingers, and then it does not
    if e.mode ~= "held" then e.mode, e.clip = "held", "Correr"; E.play(e.id, "Correr", true, 1.6, 0, .05); e.squeeze = 0; if N.side and N.side[2] == e then N.side = nil end end
    if e.held then e.squeeze = e.squeeze + dt; H.sx = H.sx + math.sin(E.time() * 31) * .004; if e.squeeze > 1.5 then play("Estatuilla_Charco", .9); play("Peluche_Mordida", .5); H.kick = .6; E.shake(.1); local c = from_eye({.05, -.1, -.45}); fx("Splash", c, .12); N.after.jar = "dead"; toast(T("eyes_dead"), 3); hand = nil; hands_free(.3); forget(e); eyes = nil end end
    return
  end
  if e.moving or e.falling or e.inside then return end
  if e.mode == "held" then e.mode, e.t, e.clip = "run", 0, nil end      -- it slipped away
  if e.mode == "out" then if e.t > 1.1 then e.mode, e.t = "run", 0 end; return end
  local px, _, pz = E.position(E.player()); local p = e.at; local away = {p[1] - px, 0, p[3] - pz}; local l = math.max(.05, len(away))
  if e.mode == "rest" then
    eyes_go(e, "Acechar", 0); if e.t > (e.stay or 4) or l < 1.25 then e.mode, e.t = l < 1.25 and r() < .35 and "jump" or "run", 0; e.to = nil end
  else
    local fast = e.mode == "jump" or l < 2.2
    if not e.to or e.stuck > .4 then      -- somewhere out of reach, with a free way to it
      e.stuck = 0; local best, score
      for _ = 1, 12 do local x, z = 4.6 + r() * 5.2, -7.1 + r() * 5; local d = {x - p[1], 0, z - p[3]}; local q = math.max(.05, len(d)); if q > .7 and not E.ray(p[1], p[2] + .05, p[3], d[1], 0, d[3], q + .12) then local s = math.sqrt((x - px) ^ 2 + (z - pz) ^ 2) - q * .2 + r(); if not score or s > score then best, score = {x, z}, s end end end
      e.to = best or {p[1] + (r() - .5), p[3] + (r() - .5)}
    end
    eyes_go(e, e.mode == "jump" and "Brincar" or fast and "Correr" or "Andar", e.mode == "jump" and 2.4 or fast and e.pace.run or e.pace.walk)
    local dx, dz = e.to[1] - p[1], e.to[2] - p[3]; local q = math.sqrt(dx * dx + dz * dz)
    if e.mode == "jump" and e.t > 1.1 then e.mode, e.t = "run", 0 end
    if q < .08 or e.t > 7 then e.to = nil; if l > 2 then e.mode, e.t, e.stay = "rest", 0, 2 + r() * 4 end
    else local m = math.min(q, e.speed * dt); local nx, nz = p[1] + dx / q * m, p[3] + dz / q * m
      if E.ray(p[1], p[2] + .05, p[3], dx, 0, dz, .09) then e.stuck = (e.stuck or 0) + dt; if e.stuck > .1 then e.to = nil end else local y = ground(nx, nz, p[2] + .12); e.at = {nx, near(p[2], y - e.low, 14, dt), nz}; if y < p[2] - .15 then e.at[2] = math.max(y - e.low, p[2] - 2.5 * dt) end end
      local a = math.deg(math.atan(dx, dz)); e.yaw = e.yaw + ((a - e.yaw + 180) % 360 - 180) * clamp(dt * 9, 0, 1) end
    e.stuck = e.stuck or 0
  end
  E.set_position(e.id, e.at[1], e.at[2], e.at[3]); E.set_rotation(e.id, 0, e.yaw, 0)
end

function alive_update(dt)
  if S.mode ~= "play" or not N then return end
  eyes_update(dt)
  if N.hunt or N.claim or N.visiting or N.wheel or N.over then return end
  for _, t in ipairs(items) do local A = t.kind == "thing" and ALIVE[t.name]
    if A and not t.gone and not t.broken and not t.ash then
      if t.inside or t == hand or t.moving or t.falling or not t.at then if t.free ~= 0 then soon(t) end
      else
        if not t.when then soon(t) end; t.free = t.free + dt; local look_, l = seen({t.at[1], t.at[2] + t.low + .1, t.at[3]})
        if t.hidden and l < 1.9 and look_ and not t.met then t.met = true      -- found: now and then it goes once more, in the blink of the lights
          if (t.runs or 0) < 2 and r() < .45 then run(function() lights(0); play("Luz_Se_Va", .7); wait(.3); if t.hidden and t ~= hand then t.met = nil; local cx = E.camera; leave(t, A) end; wait(.12); lights(1) end) end end
        if t.free > t.when then soon(t)
          if not t.hidden and not look_ and (t.runs or 0) < 2 and r() < A.leaves and leave(t, A) then t.met = nil elseif not (look_ and l < 1.2 and not t.hidden) then noise(t, A, look_ and .6 or 1) end end
      end
    end
  end
end
function alive_probe(t, i) local q = PLACES[i]; if not q then return end; unsupport(t); local y = ground(q[1], q[2], q[3]); put_at(t, {q[1], y - t.low + .002, q[2]}, q[4]); t.hidden, t.when, t.free = true, 99, 0; return q[1], y, q[2] end      -- for the tests
function alive_reset() eyes = nil end
-- sounds: Frasco_Golpe Frasco_Burbujas Frasco_Tambalear Frasco_Vidrio_Romper Muneca_Ladear Muneca_Respirar Muneca_Girar_Cabeza Muneca_Despertar Peluche_Girar_Cabeza Peluche_Saludar Silueta_Paso_1 Silueta_Paso_2 Estatuilla_Charco Peluche_Mordida
--         Frasco_Ojos_Acechar Frasco_Mano_Acechar Frasco_Cabeza_Acechar Frasco_Parasito_Acechar
--         Ojos_Suelto_Acechar Ojos_Suelto_Andar Ojos_Suelto_Brincar Ojos_Suelto_Correr Ojos_Suelto_Esconderse Ojos_Suelto_Salir
--         Mano_Suelto_Acechar Mano_Suelto_Andar Mano_Suelto_Brincar Mano_Suelto_Correr Mano_Suelto_Esconderse Mano_Suelto_Salir
--         Cabeza_Suelto_Acechar Cabeza_Suelto_Andar Cabeza_Suelto_Brincar Cabeza_Suelto_Correr Cabeza_Suelto_Esconderse Cabeza_Suelto_Salir
--         Parasito_Suelto_Acechar Parasito_Suelto_Andar Parasito_Suelto_Brincar Parasito_Suelto_Correr Parasito_Suelto_Esconderse Parasito_Suelto_Salir
-- models: Ojos_Suelto
