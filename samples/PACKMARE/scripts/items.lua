-- Everything that can be picked up: boxes, what is inside them, and tools.
RX, RZ = 7.3, -4.6                      -- the centre of room 01
DIMS = {Caja_S = {.24, .2, .2}, Caja_M = {.4, .32, .3}, Caja_L = {.54, .46, .44}}
TOOLS = {Escaner = {label = true}, Cuter = {}, Pistola_Cinta = {}, Atomizador = {}, Soplete = {}, Mazo_Goma = {}}
FLAT = {Carta_Doblada = true, Foto_Polaroid = true, Libro_Grueso = true, Libro_Delgado = true, Fajo_Cartas = true, Casete = true}     -- held with the face up
-- what a click does while looking at it closely: the clip, its sound and the word of the hint. The words of the thing are told after the first one.
USE = {
  Libro_Grueso = {{"Abrir", "Libro_Abrir", "v_open"}, {"Hojear", "Libro_Hojear", "v_page", again = true}}, Libro_Delgado = {{"Abrir", "Libro_Abrir", "v_open"}, {"Cerrar", "Libro_Cerrar", "v_close"}},
  Carta_Doblada = {{"Desdoblar", "Carta_Desdoblar", "v_unfold"}, {"Doblar", "Carta_Doblar", "v_fold"}}, Foto_Polaroid = {{"Voltear", "Foto_Voltear", "v_flip", again = true}},
  Peluche_Oso = {{"Apretar", "Peluche_Apretar", "v_squeeze"}, {"Saludar", "Peluche_Saludar", "v_squeeze"}, {"Girar_Cabeza", "Peluche_Girar_Cabeza", "v_squeeze"}}, Peluche_Conejo = {{"Apretar", "Peluche_Apretar", "v_squeeze"}, {"Orejas", "Peluche_Orejas", "v_squeeze"}},
  Sueter_Doblado = {{"Apretar", "Ropa_Apretar", "v_squeeze", again = true}}, Zapatos = {{"Pasos", "Zapatos_Pasos", "v_shake", again = true}}, Despertador = {{"Sonar", "Despertador_Campana", "v_wind", again = true}},
  Radio = {{"Sintonizar", "Radio_Sintonizar", "v_tune", again = true}}, Muneca_Porcelana = {{"Ladear", "Muneca_Ladear", "v_tilt"}, {"Girar_Cabeza", "Muneca_Girar_Cabeza", "v_tilt"}},
  Frasco_Ojos = {{"Golpe", "Frasco_Golpe", "v_tap", again = true, after = "Acechar"}}, Jarron_Bajo = {{"Tambalear", "Jarron_Tambalear", "v_shake", again = true}}, Taza_Cafe = {{"Tambalear", "Taza_Tambalear", "v_shake", again = true}}, Casete = {{"Girar", "Casete_Girar", "v_spin", again = true}}}
BREAKS = {Jarron_Bajo = "Jarron_Romper", Radio = "Radio_Romper", Despertador = "Despertador_Romper", Taza_Cafe = "Taza_Romper"}
items, hand, inspect = {}, nil, nil
local count = 0

local function new(it) items[#items + 1] = it; return it end
function forget(it) for i, o in ipairs(items) do if o == it then table.remove(items, i) end end; if it.id and E.exists(it.id) then E.destroy(it.id) end; if it.wall then E.destroy(it.wall) end end
function item_pos(it) local x, y, z = E.position(it.id); return {x, y, z} end

function tools_start()
  for name, t in pairs(TOOLS) do
    local id = E.find("R01." .. name)
    if id then
      local x, y, z = E.position(id); local a, b, c = E.rotation(id)
      t.item = new{kind = "tool", name = name, id = id, home = {x, y, z}, turn = {a, b, c}, radius = .12, label = T(name)}
    end
  end
  E.hide_parts(TOOLS.Escaner.item.id, {"Escaner_Laser_Haz", "Escaner_Laser_Punto"}); E.hide_parts(TOOLS.Soplete.item.id, {"Soplete_Llama_Azul", "Soplete_Llama_Naranja"})
end
function use_of(t) local u = t and t.kind == "thing" and not t.broken and USE[t.name]; return u and u[math.min(t.step or 1, #u)] end
function use_thing(t)
  local u = use_of(t); if not u or (t.busy or 0) > E.time() then return end
  E.play(t.id, u[1], false, 1.15, 0, .05); play(u[2], .7); t.told = true; learn("told", t.from); t.busy = E.time() + .8
  if u.after then run(function() wait(1.7); if E.exists(t.id) and not t.broken then E.play(t.id, u.after, true, 1, 0, .3) end end) end
  if not u.again then t.step = (t.step or 1) % #USE[t.name] + 1 end
end

function new_box(d)
  count = count + 1
  local m = DIMS[d.size]
  local hide = {d.size .. "_Etiqueta_Envio", d.size .. "_Etiqueta_Texto", d.size .. "_Codigo_Barras", d.size .. "_Calcomania_Fragil", d.size .. "_Flechas", d.size .. "_Texto_Arriba"}
  local b = new{kind = "box", data = d, name = "Box" .. count, dims = m, radius = math.max(m[1], m[2], m[3]) * .5, label = d.code, wet = 0, burnt = 0, crush = 0, tape = true, open = false, things = {}, dirty = true}
  b.id = E.create{name = b.name, mesh = MODEL[d.size], front = 1, position = {0, -30, 0}, hide = hide, animator = {clip = "", playing = false, loop = false, keepPose = true}}
  b.wall = E.create{name = b.name .. ".Wall", position = {0, -40, 0}, boxCollider = {halfExtents = {m[1] / 2, m[2] / 2, m[3] / 2}}}
  for i, n in ipairs(d.things) do new_thing(n, b, true) end
  if d.extra then new_thing(d.extra, b, false) end
  return b
end
function new_thing(name, b, listed)
  count = count + 1
  local lx, ly, lz, hx, hy, hz = E.size(MODEL[name])
  local t = new{kind = "thing", name = name, listed = listed, from = b, low = ly, mid = {(lx + hx) / 2, (ly + hy) / 2, (lz + hz) / 2}, size = {hx - lx, hy - ly, hz - lz}}
  t.radius = math.max(t.size[1], t.size[2], t.size[3]) * .5
  t.id = E.create{name = "Thing" .. count, mesh = MODEL[name], front = 1, position = {0, -30, 0}, animator = {clip = "", playing = false, loop = false, keepPose = true}}
  if name == "Frasco_Ojos" then E.play(t.id, "Flotar", true); t.size, t.mid, t.radius, t.low = {.13, .23, .13}, {0, .115, 0}, .12, 0 end
  local words = T("n_" .. name); t.label, t.clue = words:match("^(.-)|(.*)$"); if not t.label then t.label = name end
  put_inside(t, b); return t
end
function put_inside(t, b)
  t.inside = b; b.things[#b.things + 1] = t; t.slot = #b.things
  E.detach(t.id); E.set_scale(t.id, 1, 1, 1); E.shadows(t.id, true); E.enable(t.id, b.open)
end
function take_out(t) local b = t.inside; if not b then return end; if not t.listed then learn("extra", b) end; for i, o in ipairs(b.things) do if o == t then table.remove(b.things, i) end end; t.inside = nil; E.enable(t.id, true) end
function break_thing(t)
  if not BREAKS[t.name] or t.broken then return end
  t.broken = true; E.set_mesh(t.id, MODEL[t.name .. "_Roto"]); E.play(t.id, "Romper", false, 1, 30, 0)
  local words = T("n_" .. t.name .. "_Roto"); local l, c = words:match("^(.-)|(.*)$"); if l then t.label, t.clue = l, c end
end

-- -------------------------------------------------------------- the state of a box ---
function box_state(b)
  local N = DAY.need
  local wet, burnt, flat = b.wet >= N.wet, b.burnt >= N.burnt, b.crush >= N.crushed
  local n = (wet and 1 or 0) + (burnt and 1 or 0) + (flat and 1 or 0)
  if b.burnt > 2.2 or n > 1 then return "RUINED" end
  if wet then return "WET" elseif burnt then return "BURNT" elseif flat then return "CRUSHED" end
  return (b.wet < N.clean and b.burnt < N.clean and b.crush < N.clean) and "INTACT" or "MIXED"
end
function box_height(b) return b.dims[2] * (1 - b.crush * .62) end
function fit_wall(b)                     -- what can be touched is as high as the box is now
  local p = b.at; if not p then return end; local h = box_height(b)
  E.set_scale(b.wall, 1, h / b.dims[2], 1); E.set_position(b.wall, p[1], p[2] + h / 2, p[3]); E.set_rotation(b.wall, 0, b.yaw, 0)
end
function unsupport(b)                    -- what stood on it falls
  local p = b.at; if b.kind ~= "box" or not p then return end
  for _, o in ipairs(items) do local q = o.at
    if o ~= b and q and not o.moving and not o.inside and o.kind ~= "tool" and math.abs(q[2] + (o.kind == "thing" and o.low or 0) - p[2] - box_height(b)) < .05 and math.abs(q[1] - p[1]) < b.dims[1] * .6 and math.abs(q[3] - p[3]) < b.dims[1] * .6 then
      unsupport(o); if o.wall then E.set_position(o.wall, 0, -40, 0) end; o.at = nil; o.falling = {v = {0, 0, 0}, yaw = o.yaw or 0, tip = 0}
    end
  end
end
function box_kg(b)                       -- what the scale says: less when something was taken out, more with something foreign
  local d = b.data; local kg, has = d.weight, 0
  for _, t in ipairs(b.things) do if t.from == b and t.listed then has = has + 1 else kg = kg + (t.from == b and (d.real or d.weight) - d.weight or .5) end end
  return (#d.things > 0 and kg - d.weight * .8 * (1 - has / #d.things) or kg) + (b.plus or 0)
end
function rest(b, x, y, z, yaw)            -- leaves the box standing there
  b.yaw = yaw or b.yaw or 0; b.at = {x, y, z}
  E.detach(b.id); E.set_scale(b.id, 1, 1, 1); E.set_position(b.id, x, y, z); E.set_rotation(b.id, 0, b.yaw, 0); E.shadows(b.id, true); fit_wall(b)
end
local function inner(b, t)                -- where a thing lies inside its box
  local dx, dy = 0, 0; local o = b.things[1]; local w = b.dims[1] - .03
  if #b.things == 2 then     -- side by side if they fit, one on top of the other if not
    if o.size[1] + t.size[1] < w or t == o and b.things[2].size[1] + t.size[1] < w then dx = (t == o and -1 or 1) * (w - t.size[1]) / 2 elseif t ~= o then dy = o.size[2] end
  end
  local a = math.rad(b.yaw or 0); local p = item_pos(b)
  return {p[1] + dx * math.cos(a), p[2] + .012 + dy - t.low, p[3] - dx * math.sin(a)}, (b.yaw or 0) + ((t.size[1] > b.dims[1] * .92 or t.size[3] > b.dims[3] * .92) and 90 or 0)
end
function box_open(b, yes)
  if yes and b.tape then toast(T("e_cut")); return end
  if yes == b.open then return end
  b.open = yes; E.play(b.id, yes and "Abrir_Superior" or "Cerrar_Superior", false, 2.4, 0, .05); play(yes and "Caja_Abrir" or "Caja_Cerrar", .8, b.id)
  if yes then b.was_open = true; b.hide_at = nil; for _, t in ipairs(b.things) do if b.broken then break_thing(t) end; local p, w = inner(b, t); E.enable(t.id, true); E.set_position(t.id, p[1], p[2], p[3]); E.set_rotation(t.id, 0, w, 0) end
  else b.hide_at = .9 end
end

-- ------------------------------------------------------------------- picking up ---
function grab(it)
  if hand then release_tool() end
  if it.kind == "thing" then take_out(it); if it == S.tape then S.tape = nil end end
  unsupport(it); if it.kind == "box" then learn("grab", it) end; hand = it; it.t = 0; it.falling = nil; it.at = nil
  if it.kind == "tool" then
    hands_pose(it.name); it.ready = false; play("Brazos_Sacar", .5)
  else
    it.late = 0; it.turnq = {1, 0, 0, 0}        -- it starts to move when the hands get there
    if it.wall then E.set_position(it.wall, 0, -40, 0) end
    hands_pose(it.kind == "box" and "box" or "thing")
    play(it.kind == "box" and "Brazos_Caja_Levantar" or "Brazos_Tomar", it.kind == "box" and .6 or .5); if it.kind == "box" then bump(it.data.size == "Caja_L" and 1 or .6) end
    if it.place then it.place = nil end
  end
end
function release_tool()
  if not hand or hand.kind ~= "tool" then return end
  local t = hand; hand = nil; tool_stop(t)
  E.detach(t.id); E.set_scale(t.id, 1, 1, 1); E.set_position(t.id, t.home[1], t.home[2], t.home[3]); E.set_rotation(t.id, t.turn[1], t.turn[2], t.turn[3]); E.shadows(t.id, true)
  play("Brazos_Guardar", .4); hands_pose(nil)
end
-- a thing or a box goes from the hands to a place in the world
function put_down(it, p, yaw, after)
  hand = nil; it.moving = true; it.to = p; H.reaching = true
  local eye = to_eye(item_pos(it), {1, 0, 0, 0}); local near_ = E.scale(it.id) / (it.grip or 1)
  local a, q = item_pos(it), Q.from(E.rotation(it.id)); local s = E.scale(it.id); local to = Q.from(0, yaw, 0)
  E.detach(it.id)
  run(function()
    over(.24, function(k) k = smooth(k); local m = mix3(a, p, k); local x, y, z = Q.euler(Q.slerp(q, to, k)); local w = mix(s, 1, k)
      E.set_position(it.id, m[1], m[2] + math.sin(k * math.pi) * .04, m[3]); E.set_rotation(it.id, x, y, z); E.set_scale(it.id, w, w, w)
      if H.reaching then    -- the hands go with it for most of the way
        local e2 = to_eye(item_pos(it), {1, 0, 0, 0}); local g = mix(near_, 1 / (it.grip or 1), k); local r = sub(scaled(e2, NEAR / math.max(g, .01)), scaled(eye, NEAR / math.max(near_, .01)))
        r = scaled(r, 1 / NEAR); local l = len(r); if l > .26 then r = scaled(r, .26 / l) end; H.reach = r
        if k > .8 then H.reaching = nil; if not hand then hands_pose(nil) end end
      end end)
    H.reaching = nil; if not hand and H.pose == (it.kind == "box" and "box" or "thing") then hands_pose(nil) end
    it.moving, it.to = nil, nil
    if it.kind == "box" then rest(it, p[1], p[2], p[3], yaw); play("Brazos_Caja_Dejar", .7, it.id); bump(.35)
    else E.set_scale(it.id, 1, 1, 1); E.set_position(it.id, p[1], p[2], p[3]); E.set_rotation(it.id, 0, yaw, 0); E.shadows(it.id, true); it.at = p; it.yaw = yaw; play("Brazos_Guardar", .4, it.id) end
    if after then after() end
  end)
end
-- what the held thing looks like now: in the hands, or close to the eye to look at it
local function held_size(it) if it.kind == "box" then return .4 / it.dims[1] end; return clamp(math.min(.155 / it.size[1], .24 / it.size[2], .3 / it.size[3]), .3, 1.5) end
function hold_update(dt)
  for _, it in ipairs(items) do
    if it.kind == "box" then
      if it.hide_at then it.hide_at = it.hide_at - dt; if it.hide_at <= 0 then it.hide_at = nil; for _, t in ipairs(it.things) do E.enable(t.id, false) end end end
      if it.open and not it.moving then for _, t in ipairs(it.things) do local p, w = inner(it, t); E.set_position(t.id, p[1], p[2], p[3]); E.set_rotation(t.id, 0, w, 0) end end
      E.cool(it.id, dt * .12)
    end
    if it.falling then fall(it, dt) end
  end
  local it = hand; if not it then return end
  if it.kind == "tool" then
    if not it.ready and H.pose == it.name and H.up > 0 then it.ready = true; E.attach(it.id, "Brazos", "Objeto", 0, 0, 0, 0, 0, 0, 1); E.shadows(it.id, false) end
    return
  end
  if it.late then
    it.late = it.late + dt; if H.pose ~= (it.kind == "box" and "box" or "thing") or H.up < .45 and it.late < .5 then return end
    it.late = nil; it.fp, it.fq = to_eye(item_pos(it), Q.from(E.rotation(it.id))); E.shadows(it.id, false)
  end
  it.t = it.t + dt
  local kind = it.kind == "box" and "box" or FLAT[it.name] and "flat" or "thing"
  local size = held_size(it); it.grip = size; local p, q, s = hand_spot(kind, size)
  if H.up < 1 and it.t < .6 then local u = H.up; H.up = 1; p, q, s = hand_spot(kind, size); H.up = u end
  if it.kind == "thing" then p = sub(p, Q.rot(q, scaled(it.mid, s))) end
  if it.kind == "box" then p = sub(p, Q.rot(q, {0, box_height(it) * s * .5, 0})) end      -- the hands hold it by the middle of its sides
  local I = S.inspect or 0
  if I > 0 then     -- in front of the eye, turned with the mouse
    local big = it.kind == "box" and .34 or .24; local w = big / (it.radius * 2) ; if it.kind == "thing" then w = math.min(w, 2.4) end
    local iq = Q.mul(it.turnq, Q.from(it.kind == "thing" and FLAT[it.name] and 72 or 14, it.kind == "thing" and FLAT[it.name] and 0 or -18, 0)); local mid = it.kind == "box" and {0, box_height(it) / 2, 0} or it.mid
    local c = Q.rot(iq, scaled(mid, w * NEAR)); local ip = sub({0, .01, -.52 * NEAR / (it.zoom or 1)}, c); local k = smooth(I)
    p, q, s = mix3(p, ip, k), Q.slerp(q, iq, k), mix(s, w * NEAR, k)
  end
  local k = out(it.t / .28)
  if k < 1 then p, q, s = mix3(it.fp, p, k), Q.slerp(it.fq, q, k), mix(1, s, k) end
  stick_to_eye(it.id, p, q, s)
end
-- pushed out of walls and furniture, as far as its own sides reach; the third answer says if it fits
function clear_of(x, y, z, w, d, h, yaw)
  local a = math.rad(yaw or 0); local c, s, ok = math.cos(a), math.sin(a), true
  for _ = 1, 4 do ok = true
    for _, q in ipairs({{c, -s, w, s, c, d}, {-c, s, w, s, c, d}, {s, c, d, c, -s, w}, {-s, -c, d, c, -s, w}}) do
      local deep = 0
      for _, k in ipairs({-.46, 0, .46}) do for _, up in ipairs({.02, h * .7}) do
        local r = E.ray(x + q[4] * q[6] * k, y + up, z + q[5] * q[6] * k, q[1], 0, q[2], q[3] / 2); if r then deep = math.max(deep, q[3] / 2 - r) end end end
      if deep > .003 then ok = false; x, z = x - q[1] * (deep + .003), z - q[2] * (deep + .003) end
    end
    if ok then break end
  end
  return x, z, ok
end
local function footprint(it, yaw) local w, d, h = it.dims and it.dims[1] or it.size[1], it.dims and it.dims[3] or it.size[3], it.dims and box_height(it) or it.size[2]; if math.abs(math.sin(math.rad(yaw or 0))) > .7 then w, d = d, w end; return w, d, h end
-- let go in the air: it falls, bounces a little, and cardboard keeps the dent
function fall(it, dt)
  local f = it.falling; f.v[2] = f.v[2] - 9.8 * dt
  local x, y, z = E.position(it.id); local low = it.kind == "thing" and it.low or 0
  local nx, nz = x + f.v[1] * dt, z + f.v[3] * dt
  local w_, d_, h_ = footprint(it, f.yaw); local step = math.sqrt(f.v[1] ^ 2 + f.v[3] ^ 2) * dt; step = step > .001 and step + math.max(w_, d_) * .5 or 0; local d = step > 0 and E.ray(x, y + low + h_ * .4, z, f.v[1], 0, f.v[3], step); if d then f.v[1], f.v[3] = -f.v[1] * .2, -f.v[3] * .2; nx, nz = x, z end
  local g = E.ray(nx, y + low + .25, nz, 0, -1, 0, 3); local floor = g and (y + low + .25 - g) or 0
  local ny = y + f.v[2] * dt
  if ny + low <= floor and f.v[2] < 0 then
    local fw, fd = footprint(it, 0); nx, nz = clear_of(nx, floor, nz, fw, fd, h_, f.yaw)
    local under = E.ray(nx, floor + .1, nz, 0, -1, 0, 3); if under and under > .15 then f.v = {0, f.v[2] * .5, 0}; E.set_position(it.id, nx, y, nz); return end      -- pushed over an edge: it goes on falling
    local hit = -f.v[2]; ny = floor - low
    if hit > 1.2 then
      if it.kind == "box" then
        play("Brazos_Caja_Dejar", clamp(hit * .2, .3, 1), it.id); local m = it.dims; local sx, sz = math.random() < .5 and -1 or 1, math.random() < .5 and -1 or 1
        E.dent(it.id, sx * m[1] / 2, .02, sz * m[3] / 2, -sx * hit * .012, hit * .01, -sz * hit * .012, m[1] * .45); if hit > 3.4 then local old = box_state(it); it.crush = math.min(1, it.crush + .08); it.broken = true; E.crush(it.id, it.crush); state_changed(it, old) end
      else play("Brazos_Guardar", .7, it.id); if BREAKS[it.name] and hit > 2.6 then play(BREAKS[it.name], .9, it.id); break_thing(it) end end
    end
    f.v = {f.v[1] * .35, hit > 1.4 and hit * .18 or 0, f.v[3] * .35}
    if hit < 1.4 then it.falling = nil; if it.kind == "box" then rest(it, nx, ny, nz, f.yaw) else it.at = {nx, ny, nz}; E.set_rotation(it.id, 0, f.yaw, 0) end; E.set_position(it.id, nx, ny, nz); return end
  end
  E.set_position(it.id, nx, ny, nz); f.tip = near(f.tip, 0, 6, dt); E.set_rotation(it.id, f.tip, f.yaw, f.tip * .5)
end
function let_go(push)
  local it = hand; if not it or it.kind == "tool" then return end
  local x, y, z = E.position(it.id); local fx, fy, fz = E.forward(); local _, ry = E.rotation(E.find("Cam")); hand = nil; hands_pose(nil)
  local cx, cy, cz = E.camera(); x, y, z = cx + fx * .55, cy + fy * .4 - .3, cz + fz * .55
  local d = E.ray(cx, cy - .2, cz, fx, 0, fz, .9); if d then x, z = cx + fx * (d - .35), cz + fz * (d - .35) end
  E.detach(it.id); E.set_scale(it.id, 1, 1, 1); E.set_position(it.id, x, y, z); E.shadows(it.id, true)
  it.falling = {v = {fx * push, fy * push + push * .3, fz * push}, yaw = ry, tip = 12}
end

-- ---------------------------------------------------------------- where to put it ---
SPOTS = {}      -- places that pull a box to their centre: the belt, the scale, the shelf
function aim_place(it)
  local cx, cy, cz = E.camera(); local fx, fy, fz = E.forward()
  local d, _, hx, hy, hz = E.ray(cx, cy, cz, fx, fy, fz, it.data and it.data.mine and 3.8 or 2.5); if not d then return end
  local _, ry = E.rotation(E.find("Cam")); local yaw = math.floor(ry / 90 + .5) * 90
  if it.kind == "box" then
    local B = SPOTS.belt
    if hx > RX + 1 and math.abs(hz - B[3]) < .45 and math.abs(hy - B[2]) < .6 then      -- anywhere on the belt means its end
      if N.coming or on_belt(it) or (N.over and not it.data.mine) then return end
      return {B[1], B[2], B[3]}, 0, B
    end
    for _, s in pairs(SPOTS) do if (not s.when or s.when(it)) and math.abs(hx - s[1]) < s.r and math.abs(hz - s[3]) < s.r and math.abs(hy - s[2]) < .6 and not box_at(s, it) then return {s[1], s[2], s[3]}, s.yaw or 0, s end end
  else
    for _, b in ipairs(items) do if b.kind == "box" and b.open and not b.moving and b.at then local p = b.at; if math.abs(hx - p[1]) < b.dims[1] * .6 and math.abs(hz - p[3]) < b.dims[3] * .7 and hy > p[2] - .05 and hy < p[2] + b.dims[2] + .1 then return nil, 0, nil, b end end end
  end
  local w, dz = it.kind == "box" and it.dims[1] or it.size[1], it.kind == "box" and it.dims[3] or it.size[3]
  if math.abs(yaw % 180) == 90 then w, dz = dz, w end
  local px, pz = hx + fx * .02, hz + fz * .02
  local function top(x, z) local g = E.ray(x, hy + .34, z, 0, -1, 0, 1.2); return g and hy + .34 - g end
  local y = top(px, pz); if not y then return end
  local l = math.sqrt(fx * fx + fz * fz)      -- the eye met a wall or the front of a table: start from this side of it, a ray that begins inside sees nothing
  if l > .05 then local bx, bz = hx - fx / l * .04, hz - fz / l * .04; if E.ray(bx, y + .05, bz, fx, 0, fz, .08) then px, pz = bx, bz; y = top(px, pz); if not y then return end end end
  for _ = 1, 8 do      -- slides in from the edge so it does not hang in the air
    local mx, mz = 0, 0
    for _, c in ipairs({{-1, -1}, {1, -1}, {-1, 1}, {1, 1}}) do local h = top(px + c[1] * w * .42, pz + c[2] * dz * .42); if not h or math.abs(h - y) > .03 then mx, mz = mx - c[1], mz - c[2] end end
    if mx == 0 and mz == 0 then break end
    px, pz = px + clamp(mx, -1, 1) * .035, pz + clamp(mz, -1, 1) * .035; local t = top(px, pz); if t and math.abs(t - y) > .2 then return end; y = t or y
  end
  if y - cy > -.1 then return end
  if it.kind == "box" then for _, b in ipairs(items) do if b.kind == "box" and b ~= it and b.at and math.abs(b.at[2] - y) < math.min(.25, b.dims[2] * .6) then
    local ox, oz = (w + b.dims[1]) / 2 - math.abs(px - b.at[1]), (dz + b.dims[3]) / 2 - math.abs(pz - b.at[3])
    if ox > .01 and oz > .01 then if ox < oz then px = px + (px > b.at[1] and ox or -ox) else pz = pz + (pz > b.at[3] and oz or -oz) end end end end end
  if it.kind == "box" then for _, t in ipairs(items) do local q = t.at; if t.kind == "thing" and q and not t.inside and math.abs(q[2] + t.low - y) < .2 then
    local ox, oz = (w + t.size[1]) / 2 - math.abs(px - q[1]), (dz + t.size[3]) / 2 - math.abs(pz - q[3])
    if ox > 0 and oz > 0 then if ox < oz then px = px + (px > q[1] and ox or -ox) else pz = pz + (pz > q[3] and oz or -oz) end end end end end
  local fits; px, pz, fits = clear_of(px, y, pz, w, dz, it.kind == "box" and box_height(it) or it.size[2]); if not fits then return end
  local n = 0; for _, c in ipairs({{0, 0}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}}) do local t = top(px + c[1] * w * .4, pz + c[2] * dz * .4); if t and math.abs(t - y) < .03 then n = n + 1 end end; if n < 3 then return end      -- most of it stands on something
  return {px, y - (it.kind == "thing" and it.low or 0), pz}, yaw
end
function box_at(s, except) for _, b in ipairs(items) do if b.kind == "box" and b ~= except and b.at and math.abs(b.at[1] - s[1]) < .12 and math.abs(b.at[3] - s[3]) < .12 and math.abs(b.at[2] - s[2]) < .1 then return b end end end

-- where the eye's line meets a box, in the box's own space
function hit_box(b, tall)     -- tall: as high as it was before being crushed, so the mallet does not miss a flat box
  local cx, cy, cz = E.camera(); local fx, fy, fz = E.forward()
  local o, d = {E.to_local(b.id, cx, cy, cz)}, {E.to_local(b.id, fx, fy, fz, true)}
  local lo, hi = {-b.dims[1] / 2, 0, -b.dims[3] / 2}, {b.dims[1] / 2, tall and b.dims[2] or box_height(b), b.dims[3] / 2}
  local t0, t1, side = 0, 2.6, 0
  for i = 1, 3 do
    if math.abs(d[i]) < 1e-6 then if o[i] < lo[i] or o[i] > hi[i] then return end
    else local a, c = (lo[i] - o[i]) / d[i], (hi[i] - o[i]) / d[i]; if a > c then a, c = c, a end; if a > t0 then t0, side = a, i end; t1 = math.min(t1, c); if t0 > t1 then return end end
  end
  return {o[1] + d[1] * t0, math.min(o[2] + d[2] * t0, box_height(b)), o[3] + d[3] * t0}, t0, side, d
end
function aimed_box(tall) local best, bt, bp, bs, bd; for _, b in ipairs(items) do if b.kind == "box" and b.at and not b.moving then local p, t, s, d = hit_box(b, tall); if p and (not bt or t < bt) then best, bt, bp, bs, bd = b, t, p, s, d end end end; return best, bp, bs, bd end
-- a point of the box as it was before being crushed (the marks are kept there)
local function uncrushed(b, p) return {p[1], p[2] / (1 - b.crush * .62), p[3]} end

-- ------------------------------------------------------------------- using tools ---
local busy, spray, flame, loop = 0, 0, 0, nil
function tool_stop(t) if loop then E.stop_loop(loop); loop = nil end; if t.name == "Soplete" then E.hide_parts(t.id, {"Soplete_Llama_Azul", "Soplete_Llama_Naranja"}) end; t.on = false end
function tool_update(dt)
  busy = busy - dt; local t = hand
  if not t or t.kind ~= "tool" or not t.ready or H.up < .9 then return end
  local down, click = E.held(0) and S.can_act, E.clicked(0) and S.can_act
  local b, p, side, d = aimed_box(t.name == "Mazo_Goma")
  if t.name == "Escaner" and click and busy <= 0 then
    busy = .9; hands_play("Escaner_Leer", 1.7); E.hide_parts(t.id, {}); E.play(t.id, "Escanear", false, 1.7)
    run(function() wait(.3); if b and E.exists(b.id) then play("Escaner_Bip", .8); on_scan(b) else play("Escaner_Error", .5) end; wait(.4); E.hide_parts(t.id, {"Escaner_Laser_Haz", "Escaner_Laser_Punto"}); if hand == t then hands_hold() end end)
  elseif t.name == "Cuter" and click and busy <= 0 then
    busy = 1; hands_play("Cuter_Cortar", 1.6)
    run(function() wait(.25); if b and b.tape and not b.open then play("Cinta_Cortar", .9, b.id); b.tape = false; learn("cut", b); E.play(b.id, "Despegar_Cinta_Sup", false, 3.2, 0, 0) else play("Cuter_Corte", .4) end; wait(.7); if hand == t then hands_hold() end end)
  elseif t.name == "Pistola_Cinta" and click and busy <= 0 then
    if b and b.open then toast(T("e_open")); return end
    busy = 1.2; hands_play("Pistola_Cinta_Pegar", 1.7); E.play(t.id, "Jalar", false, 1.7)
    run(function() wait(.25); play("Cinta_Jalar", .8); if b and not b.tape then b.tape = true; learn("tape", b); E.play(b.id, "Despegar_Cinta_Sup", false, -2.6, 2.3, 0) end; wait(.9); if hand == t then hands_hold() end end)
  elseif t.name == "Mazo_Goma" and click and busy <= 0 then
    busy = .75; hands_play("Mazo_Golpear", 1.55)
    run(function() over(.27, function(k) H.hit = smooth(k) end)
      if b and p and E.exists(b.id) then
        any("Mazo_Golpe", 3, 1, b.id); E.shake(.25); H.kick = .6
        if b.open then box_open(b, false) end; local old = box_state(b)
        local m = math.min(b.dims[1], b.dims[2], b.dims[3]); local q = uncrushed(b, p); local soft = 1 + 1.4 * math.min(1, b.wet)
        local deep = side == 2 and .13 or .07; E.dent(b.id, q[1], q[2], q[3], d[1] * m * deep * soft, d[2] * m * deep * soft, d[3] * m * deep * soft, m * .55)
        local from = b.crush; local to = math.min(1, b.crush + ((side == 2 or d[2] < -.3) and .24 or .17) * soft)
        over(.09, function(k) b.crush = mix(from, to, k); E.crush(b.id, b.crush) end); fit_wall(b)
        if b.crush >= .5 and not b.broken then b.broken = true; for _, th in ipairs(b.things) do if BREAKS[th.name] then play(BREAKS[th.name], .8, b.id) end end end
        state_changed(b, old)
      else play("Mazo_Golpe_1", .25) end
      wait(.35); if hand == t then hands_hold() end end)
  elseif t.name == "Atomizador" then
    spray = spray - dt
    if down and spray <= 0 then
      spray = .3; hands_play("Atomizador_Rociar", 2.6, .03); E.play(t.id, "Disparar", false, 1.6); play("Atomizador_Rocio", .5)
      if b and p then
        local q = uncrushed(b, p); E.mark(b.id, q[1], q[2], q[3], b.dims[1] * .24 + .02, "water", .9); E.cool(b.id, .4)
        local w = {E.to_world(b.id, p[1], p[2], p[3])}; fx("Splash", w, .16)
        local old = box_state(b); b.wet = math.min(1.2, b.wet + .15); if b.wet > .5 and not b.drip then b.drip = true end; state_changed(b, old)
      end
    end
    if not down and t.was then hands_hold() end; t.was = down
  elseif t.name == "Soplete" then
    if down and not t.on then t.on = true; E.hide_parts(t.id, {}); play("Soplete_Encender", .7); loop = E.loop(snd("Soplete_Arder"), .5, "effects"); hands_play("Soplete_Quemar", 1, .1); E.play(t.id, "Arder", true, 1, nil, .1)
    elseif not down and t.on then tool_stop(t); hands_hold() end
    if t.on and b and p then
      flame = flame - dt; local old = box_state(b); b.burnt = b.burnt + dt * .5 * (1 - math.min(.7, b.wet)); b.wet = math.max(0, b.wet - dt * .15); state_changed(b, old)
      if flame <= 0 then flame = .11; local q = uncrushed(b, p); E.mark(b.id, q[1], q[2], q[3], .05 + b.dims[1] * .13, "burn", clamp(.5 + b.burnt * .6, 0, 1), 1); local w = {E.to_world(b.id, p[1], p[2], p[3])}; fx("Smoke", w, .12); if math.random() < .4 then fx("Sparks", w, .1) end end
    end
  end
end
-- sounds: Mazo_Golpe_1 Mazo_Golpe_2 Mazo_Golpe_3 Jarron_Romper Radio_Romper Despertador_Romper Taza_Romper
-- models: Jarron_Bajo_Roto Radio_Roto Despertador_Roto Taza_Cafe_Roto
