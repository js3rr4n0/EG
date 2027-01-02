-- Every light of the plant. A lamp is two things that always go together: what lights the room (with its shadow and what the floor gives
-- back) and the glass that glows. If one goes off, so does the other.
local r = math.random
-- v: strength; way: "still", "tired" (now and then it blinks), "dying" (it stutters and rests) or "dead"; glass: how bright its tube is
local PLAN = {
  ["R01.Luz"] = {v = 3.3, way = "tired"}, ["R01.Luz.2"] = {v = 1.35, way = "tired"}, ["R01.Luz.3"] = {v = 1.9, way = "tired"},
  ["R00.Luz"] = {v = 2.9, way = "tired"}, ["R00.Luz.2"] = {v = 2.6, way = "dying"}, ["R00.Luz.3"] = {v = 2.8, way = "tired"}, ["R00.Luz.4"] = {v = 1.5, way = "dying"}, ["R00.Luz.5"] = {v = 2.6, way = "tired"},
  LuzPuesto = {v = .3, way = "still"}, ["LuzPuesto.2"] = {v = .22, way = "still"}, ["LuzPuesto.3"] = {v = .28, way = "still"}, LuzAire = {v = .1, way = "still"}, ["LuzAire.2"] = {v = .1, way = "still"}}
local RED = {["R00.Baliza"] = 2.4, ["R00.Baliza.2"] = 2.4, ["R00.Baliza.3"] = 2.4}
local lamps, reds, alarm = {}, {}, nil
S.lamps = lamps
local function shine(l)
  local k = (l.k or 1) * (S.power or 1) * (S.dim or 1) * (l.blink or 1); if l.way == "dead" then k = 0 end
  if math.abs(k - (l.now or -1)) < .002 then return end; l.now = k; E.light(l.id, l.v * k); if l.glass then E.emit(l.glass, 3.4 * math.min(k, 1.2) + .015) end
end
function lights(k) S.power = k; for _, l in ipairs(lamps) do shine(l) end end
function dim_to(k) if math.abs(k - (S.dim or 1)) > .004 then S.dim = k; lights(S.power or 1) end end
function lamps_start()
  for name, p in pairs(PLAN) do local id = E.find(name); if id then lamps[#lamps + 1] = {id = id, name = name, v = p.v, way = p.way, hall = name:find("^R00") ~= nil or name == "LuzAire.2", glass = name:find("^R0") and E.find((name:gsub("Luz", "Lampara_Colgante"))) or nil, next = 2 + r() * 9} end end
  for name, v in pairs(RED) do local id = E.find(name); if id then reds[#reds + 1] = {id = id, v = v, glass = E.find((name:gsub("Baliza", "Baliza_Roja"))), t = r() * 9} end end
  alarm = {glass = E.find("R01.Aviso"), base = E.find("R01.Aviso_Luz"), beams = {}}; E.emit(alarm.glass, .05)
  for i = 1, 2 do alarm.beams[i] = E.create{name = "Beam" .. i, position = {7.3, 2.33, -2.02}, pointLight = {color = {1, .06, .03}, intensity = 0, range = 9, cone = 64, shadows = true, real = true, size = .05, bounce = .5, air = 2.6}} end
  E.emit(E.find("R00.Puerta_Salida"), 1.25); E.emit(E.find("Palanca"), 3)
  lights(1)
end
function lamps_reset() for _, l in ipairs(lamps) do l.k, l.blink, l.beat = nil, nil, nil end end
-- a lamp of the ceiling has its own bad habits
local function habit(l, dt)
  if l.beat then      -- in the middle of a fit: on and off, never twice the same
    l.beat.left = l.beat.left - dt
    if l.beat.left <= 0 then
      if l.beat.n <= 0 then l.beat, l.blink = nil, nil; l.next = l.way == "dying" and 2.5 + r() * 6 or 7 + r() * 22
      else l.beat.n = l.beat.n - 1; l.blink = l.beat.n % 2 == 0 and .55 + r() * .5 or r() * .12; l.beat.left = l.blink < .2 and l.way == "dying" and l.beat.n == l.beat.rest and .7 + r() * 1.8 or .03 + r() * .09 end
    end
    shine(l); return
  end
  l.next = l.next - dt
  if l.next < 0 then local n = l.way == "dying" and 7 + r(8) or 2 + r(3); l.beat = {n = n, left = 0, rest = l.way == "dying" and 3 or -1}
    if (l.k or 1) * (S.power or 1) > .1 and S.mode ~= "title" then local x, y, z = E.position(l.id); E.sound_at(snd("Fluorescente_Parpadeo"), x, y, z, .3, 7, .95 + r() * .1) end end
end
function alarm_shine(t)      -- t: seconds since it began; nil = off
  if not t then if alarm.on then alarm.on = nil; E.light(alarm.base, 0); E.emit(alarm.glass, .05); for _, b in ipairs(alarm.beams) do E.light(b, 0) end end; return end
  alarm.on = true; E.light(alarm.base, 1.15 + .35 * math.sin(t * 5.2)); E.emit(alarm.glass, 3.6)
  for i, b in ipairs(alarm.beams) do local a = t * 4.4 + i * math.pi; local out_ = .62; local x, y, z = math.cos(a), math.sin(a) * .8 - .15, -out_; local l = math.sqrt(x * x + y * y + z * z)      -- the mirror turns like the hand of a clock on the wall
    E.set_rotation(b, math.deg(math.asin(y / l)), math.deg(math.atan(-x, -z)), 0); E.light(b, 7) end
end
function lamps_update(dt)
  for _, l in ipairs(lamps) do if l.way ~= "still" and l.way ~= "dead" then habit(l, dt) end end
  for _, l in ipairs(reds) do l.t = l.t + dt; local k = (S.red or 1) * (.86 + .14 * math.sin(l.t * 2.1)) * (S.mode == "title" and 1 or S.dim or 1); E.light(l.id, l.v * k); E.emit(l.glass, 3.4 * k + .03) end
end
-- fire and the torch: a light that is never still
local flame = {t = 0}
function flame_light(p, k, dt)      -- p: where; k: how strong (0 = out)
  if not S.firelight then S.firelight = E.create{name = "FireLight", position = {0, -9, 0}, pointLight = {color = {1, .47, .16}, intensity = 0, range = 5, real = true}} end
  flame.k = near(flame.k or 0, k, k > 0 and 12 or 6, dt); flame.t = flame.t + dt * 9
  if flame.k < .01 then if flame.on then flame.on = nil; E.light(S.firelight, 0) end; return end
  if p then flame.p = p end; flame.on = true; local w = .8 + .2 * math.sin(flame.t) * math.sin(flame.t * 1.73) + .12 * r(); if flame.p then E.set_position(S.firelight, flame.p[1] + (r() - .5) * .02, flame.p[2] + .1, flame.p[3]) end; E.light(S.firelight, flame.k * w)
end
-- sounds: Fluorescente_Parpadeo
