-- Everything that can be picked up: boxes, what is inside them, and tools.
RX, RZ = 7.3, -4.6                      -- the centre of room 01
DIMS = {Caja_S = {.24, .2, .2}, Caja_M = {.4, .32, .3}, Caja_L = {.54, .46, .44}}
TOOLS = {Escaner = {label = true}, Cuter = {}, Pistola_Cinta = {}, Atomizador = {}, Soplete = {}, Mazo_Goma = {}}
FLAT = {Carta_Doblada = true, Foto_Polaroid = true, Libro_Grueso = true, Libro_Delgado = true, Fajo_Cartas = true, Casete = true}     -- lies with the face up
PAPER_ = {Carta_Doblada = true, Foto_Polaroid = true, Libro_Delgado = true, Fajo_Cartas = true}     -- burns to ashes
local HARD = {Jarron_Bajo = true, Frasco_Ojos = true, Taza_Cafe = true, Despertador = true, Radio = true, Muneca_Porcelana = true}     -- blackens, but does not burn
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
function forget(it) for i, o in ipairs(items) do if o == it then table.remove(items, i) end end; if it.id and E.exists(it.id) then E.destroy(it.id) end; if it.wall then E.destroy(it.wall) end; for _, f in ipairs(it.filler or {}) do if E.exists(f.id) then E.destroy(f.id) end end; put_out(it) end
function item_pos(it) local x, y, z = E.position(it.id); return {x, y, z} end

function tools_start()
  for name, t in pairs(TOOLS) do
    local id = E.find("R01." .. name)
    if id then
      local x, y, z = E.position(id); local a, b, c = E.rotation(id)
      t.item = new{kind = "tool", name = name, id = id, home = {x, y, z}, turn = {a, b, c}, radius = .12, label = T(name), push = {0, 0, 0}}
    end
  end
  E.hide_parts(TOOLS.Escaner.item.id, {"Escaner_Laser_Haz", "Escaner_Laser_Punto"}); E.hide_parts(TOOLS.Soplete.item.id, {"Soplete_Llama_Azul", "Soplete_Llama_Naranja"})
end
function use_of(t) local u = t and t.kind == "thing" and not t.broken and not t.ash and USE[t.name]; return u and u[math.min(t.step or 1, #u)] end
function use_thing(t)
  local u = use_of(t); if not u or (t.busy or 0) > E.time() or S.duet then return end
  local D = HD.duets[t.name]; t.told = true
  if t.name:sub(1, 7) == "Peluche" then press(t, u)
  elseif D and D.own[#D.own][1] == u[1] then duet(t, D, u)
  else
    E.play(t.id, doll_clip(t, u[1]), false, 1.15, 0, .05); play(u[2], .7); t.busy = E.time() + .8
    if u.after then run(function() wait(1.7); if E.exists(t.id) and not t.broken then E.play(t.id, u.after, true, 1, 0, .3) end end) end
  end
  if not u.again then t.step = (t.step or 1) % #USE[t.name] + 1 end
end
-- a plush: both hands close on its sides, where they hold it, and press
function press(t, u)
  local q = Q.from(12, 0, 0); local z = math.max(.42, .52 * t.radius * 2 / .24); t.pressed = {object = {p = sub({0, -.03, -z}, Q.rot(q, t.mid)), q = q}}; S.duet, S.duet_k, t.squeeze = t, 0, 0; t.busy = E.time() + 1.9; hands_on(t, .26, .03)
  run(function()
    over(.3, function(k) S.duet_k = k end); E.play(t.id, u[1], false, 1.1, 0, .05); play(u[2], .7)
    for _ = 1, u[1] == "Apretar" and 2 or 1 do over(.16, function(k) t.squeeze = smooth(k) end); over(.26, function(k) t.squeeze = 1 - smooth(k) end) end; over(.2, function() end)
    t.squeeze = nil; if S.inspect > .5 or hand ~= t then hands_free(.24) end; over(.24, function(k) S.duet_k = 1 - k end); S.duet, t.pressed = nil, nil
  end)
end
-- both hands come and do with the thing what he animated, and the thing moves with them
function duet(t, D, u)
  S.duet, S.duet_k = t, 0; t.busy = E.time() + D.time + .3; local at, done = 0, {}
  for s in pairs(SIDE) do local c = D[s]; hand_to(s, function() local i = clamp(math.floor(at / D.dt) + 1, 1, #c - 1); local k = clamp(at / D.dt + 1 - i, 0, 1); return mix3(c[i].p, c[i + 1].p, k), Q.slerp(c[i].q, c[i + 1].q, k) end, .22) end
  fingers(D.clip, 0, 1, .2)
  run(function()
    over(.25, function(k) S.duet_k = k end)
    while at < D.time - .05 do at = at + coroutine.yield(); if hand ~= t or S.inspect < .5 then break end
      for i, o in ipairs(D.own) do if not done[i] and at >= o[2] then done[i] = true; E.play(t.id, o[1], i < #D.own, o[3], 0, .1); if i == #D.own then play(u[2], .8) end end end end
    if S.inspect > .5 or hand ~= t then hands_free(.2) end; over(.2, function(k) S.duet_k = 1 - k end); S.duet = nil
    if hand == t and u.after and not t.broken then E.play(t.id, u.after, true, 1, 0, .3) end
  end)
end
function new_box(d)
  count = count + 1
  local m = DIMS[d.size]
  local hide = {d.size .. "_Etiqueta_Envio", d.size .. "_Etiqueta_Texto", d.size .. "_Codigo_Barras", d.size .. "_Calcomania_Fragil", d.size .. "_Flechas", d.size .. "_Texto_Arriba"}
  local b = new{kind = "box", data = d, name = "Box" .. count, dims = m, radius = math.max(m[1], m[2], m[3]) * .5, label = d.code, wet = 0, burnt = 0, crush = 0, tape = true, cover = 1, strips = {}, open = false, things = {}, dirty = true, level = 0}
  b.id = E.create{name = b.name, mesh = MODEL[d.size], front = 1, position = {0, -30, 0}, hide = hide, animator = {clip = "", playing = false, loop = false, keepPose = true}}
  b.wall = E.create{name = b.name .. ".Wall", position = {0, -40, 0}, boxCollider = {halfExtents = {m[1] / 2, m[2] / 2, m[3] / 2}}}
  if d.extra then new_thing(d.extra, b, false) end
  for i, n in ipairs(d.things) do new_thing(n, b, true) end
  return b
end
function new_thing(name, b, listed)
  count = count + 1
  local lx, ly, lz, hx, hy, hz = E.size(MODEL[name])
  local t = new{kind = "thing", name = name, listed = listed, from = b, low = ly, mid = {(lx + hx) / 2, (ly + hy) / 2, (lz + hz) / 2}, size = {hx - lx, hy - ly, hz - lz}, burnt = 0, wet = 0}
  t.radius = math.max(t.size[1], t.size[2], t.size[3]) * .5
  local clip = name == "Carta_Doblada" and "Desdoblar" or name == "Muneca_Porcelana" and "Quieta" or ""      -- the letter comes folded
  local jar = name == "Frasco_Ojos" and N.looks.jar.what
  t.id = E.create{name = "Thing" .. count, mesh = MODEL[jar and "Frasco_" .. jar or name], front = 1, position = {0, -30, 0}, animator = {clip = clip, playing = false, loop = false, keepPose = true}}
  local words = T("n_" .. name); t.label, t.clue = words:match("^(.-)|(.*)$"); if not t.label then t.label = name end
  if jar then dress_jar(t, jar) elseif name == "Muneca_Porcelana" then dress_doll(t, N.looks.doll); doll_rest(t) end
  put_inside(t, b); return t
end
function put_inside(t, b)
  t.inside = b; b.things[#b.things + 1] = t; t.slot, t.at = nil, nil
  E.detach(t.id); E.set_scale(t.id, 1, 1, 1); E.shadows(t.id, true); E.enable(t.id, b.open)
end
function take_out(t) local b = t.inside; if not b then return end; for i, o in ipairs(b.things) do if o == t then table.remove(b.things, i) end end; t.inside = nil; E.enable(t.id, true); spill(b) end

-- ------------------------------------------------------------ what fills the box ---
-- where each thing lies: on top of the filling, so it is the first thing seen; what was hidden lies under it
local function layout(b)
  local w, top = b.dims[1] - .03, box_height(b) + (b.open and .045 or -.02); local rows, listed = {}, {}
  for _, t in ipairs(b.things) do if t.listed and t.from == b then listed[#listed + 1] = t else rows[#rows + 1] = {t} end end
  if #listed == 2 and listed[1].size[1] + listed[2].size[1] < w then rows[#rows + 1] = listed else table.sort(listed, function(a, c) return a.size[1] * a.size[3] > c.size[1] * c.size[3] end); for _, t in ipairs(listed) do rows[#rows + 1] = {t} end end
  local total = 0; for _, r in ipairs(rows) do r.h = 0; for _, t in ipairs(r) do r.h = math.max(r.h, t.size[2]) end; total = total + r.h end
  local y = b.data.fill and math.max(.014, top - total) or .012; local last, lasth = top * .3, 0
  for _, r in ipairs(rows) do last, lasth = y, r.h; for i, t in ipairs(r) do t.slot = {#r == 2 and (i == 1 and -1 or 1) * (w - t.size[1]) / 2 or 0, y} end; y = y + r.h end
  b.level_to = math.max(.03, math.min(box_height(b) - (b.open and .022 or .05), #rows > 0 and last + lasth - math.max(.03, lasth * .33) or top * .7))      -- full enough to be seen, and the thing shows above it
end
function inner_turn(t, b) return (t.size[1] > b.dims[1] * .92 or t.size[3] > b.dims[3] * .92) and 90 or 0 end
local function inner(b, t)                -- where a thing lies inside its box
  if not t.slot then layout(b) end; local s = t.slot; t.sy = t.sy and near(t.sy, s[2], b.open and 4 or 16, H.dt or .016) or s[2]
  local a = math.rad(b.yaw or 0); local p = item_pos(b)
  return {p[1] + s[1] * math.cos(a) - t.mid[1] * math.cos(a), p[2] + t.sy - t.low, p[3] - s[1] * math.sin(a) - (t.size[3] < .3 and t.mid[3] or 0)}, (b.yaw or 0) + inner_turn(t, b) + (t.flip or 0)
end
local function inside_update(b, dt)
  if b.hide_at then b.hide_at = b.hide_at - dt; if b.hide_at <= 0 then b.hide_at = nil; for _, t in ipairs(b.things) do E.enable(t.id, false) end; for _, f in ipairs(b.filler or {}) do E.enable(f.id, false) end; fill_hide(b) end end
  if not (b.open or b.hide_at) or b.moving then return end
  layout(b); b.level = near(b.level == 0 and b.level_to or b.level, b.level_to, 4, dt)
  for _, t in ipairs(b.things) do local p, w = inner(b, t); E.set_position(t.id, p[1], p[2], p[3]); E.set_rotation(t.id, 0, w, 0) end
  fill_update(b, dt)
end
-- can the eye see a place inside the open box?
function through_top(b, p)
  if not b.at then return false end; local cx, cy, cz = E.camera(); local top = b.at[2] + box_height(b); if p[2] >= top then return true end; if cy < top + .03 then return false end
  local k = (cy - top) / (cy - p[2]); local x, z = cx + (p[1] - cx) * k - b.at[1], cz + (p[3] - cz) * k - b.at[3]; local a = math.rad(b.yaw or 0)
  return math.abs(x * math.cos(a) - z * math.sin(a)) < b.dims[1] / 2 + .02 and math.abs(x * math.sin(a) + z * math.cos(a)) < b.dims[3] / 2 + .02
end
function break_thing(t)
  if not BREAKS[t.name] or t.broken then return end
  put_out(t); t.broken = true; E.set_mesh(t.id, MODEL[t.name .. "_Roto"]); E.play(t.id, "Romper", false, 1, 30, 0)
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

-- what happens when a box is opened or closed: F from any side
function box_open(b, yes)
  if yes and b.tape then toast(T("e_cut")); return end
  if yes == b.open then return end
  b.open = yes; E.play(b.id, yes and "Abrir_Superior" or "Cerrar_Superior", false, 2.4, 0, .05); play(yes and "Caja_Abrir" or "Caja_Cerrar", .8, b.id)
  if yes then b.was_open = true; b.hide_at = nil; layout(b); b.level = b.level_to; fill_start(b); for _, t in ipairs(b.things) do t.sy = nil; if b.broken or t.will_break then break_thing(t) end; E.enable(t.id, true) end; for _, f in ipairs(b.filler or {}) do E.enable(f.id, true) end; learn("open", b)
  else b.hide_at = .9; learn("close", b) end
end
-- both hands on the flaps: out to open it, in to close it
function flaps(b, yes)
  if hand or not b.at then return end
  fingers("Puerta_Empujar", 1.1); local w, h, d = b.dims[1], box_height(b), b.dims[3]; local _, cq = cam_pose(); local yaw = Q.from(0, b.yaw or 0, 0); local u = 0; local id = b.id
  local fwd = Q.rot(cq, {0, 0, -1}); fwd = {fwd[1], 0, fwd[3]}; fwd = scaled(fwd, 1 / math.max(.01, len(fwd))); local right = {-fwd[3], 0, fwd[1]}
  local wide = math.abs(right[1]) > .7 and w or d; local deep = math.abs(right[1]) > .7 and d or w
  for s, sd in pairs(SIDE) do hand_to(s, function()
    local o = yes and mix(.03, wide / 2 + .07, smooth(u)) or mix(wide / 2 + .09, .07, smooth(u)); local y = h + (yes and .03 + math.sin(u * 3.1) * .05 or mix(.0, .035, smooth(u)) + math.sin(u * 3.1) * .07)
    local c = add(add({b.at[1], b.at[2] + y, b.at[3]}, scaled(right, sd * o)), scaled(fwd, -deep * .12)); local tilt = yes and smooth(u) * .8 or (1 - smooth(u)) * .8
    local q = turn_of({right[1] * sd * tilt, 1, right[3] * sd * tilt}, add(fwd, {0, -.25, 0})); return palm_at(c, q), q, true end, .16, .05) end
  run(function() local t = 0; while t < .62 do local dt = coroutine.yield(); t = t + dt; u = clamp((t - .15) / .36, 0, 1); really(); if not E.exists(id) or not b.at then break end; lean_over({b.at[1], b.at[2] + h, b.at[3]}, .8) end; if not hand then hands_free(.24) end end)
end

-- ------------------------------------------------------------------- picking up ---
-- draws a held thing: where it is in the room, or close to the eye
function show(it)
  local r = it.real; local D = H.real > 0 and 1 or NEAR
  if r.world and D == 1 then local x, y, z = Q.euler(r.q); E.detach(it.id); E.set_scale(it.id, 1, 1, 1); E.set_position(it.id, r.p[1], r.p[2], r.p[3]); E.set_rotation(it.id, x, y, z)
  else local p, q = r.p, r.q; if r.world then p, q = to_eye(p, q) end; stick_to_eye(it.id, scaled(p, D), q, D) end
end
function stick_to_eye(id, p, q, s) local x, y, z = Q.euler(q); E.attach(id, "Cam", "", p[1], p[2], p[3], x, y, z, s) end
local function tool_home(t) S.leaving = nil; E.detach(t.id); E.set_scale(t.id, 1, 1, 1); E.set_position(t.id, t.home[1], t.home[2], t.home[3]); E.set_rotation(t.id, t.turn[1], t.turn[2], t.turn[3]); E.shadows(t.id, true) end
function grab(it)
  if hand then release_tool() end; if S.leaving then tool_home(S.leaving) end
  local box = it.inside
  it.out_of = nil
  if it.kind == "thing" then if box then it.out_of = box; take_out(it); if not it.listed then learn("extra", box) end end; if it == S.tape then S.tape = nil end end
  unsupport(it); if it.kind == "box" then learn("grab", it) end; hand = it; it.t = 0; it.held = nil; it.falling = nil; it.at = nil
  if it.kind == "tool" then
    it.ready, it.push, it.curve = false, {0, 0, 0}, nil; play("Brazos_Sacar", .5); fingers(it.name:gsub("_Goma", "") .. "_Sostener", 0, 1, .12, true)
    local c = cam_pose(); it.near = len(sub(it.home, c)) < 1.7; local q = Q.from(it.turn[1], it.turn[2], it.turn[3])
    if it.near then hand_to("R", function() local p, hq = tool_on(it.name, it.home, q, {0, 0, 0}); return p, hq, true end, .2, .04) else hand_to("R", tool_goal(it), .2) end
    return
  end
  local p, q = item_pos(it), Q.from(E.rotation(it.id)); local c = cam_pose()
  it.turnq = {1, 0, 0, 0}; it.wp, it.wq = p, q; it.far = len(sub(p, c)) > 1.75; it.rim = box and box.at and box.at[2] + box_height(box) + .05 - it.low or nil
  it.above = it.kind == "thing" and 1 or nil; it.real = {p = p, q = q, world = true}; it.looked = nil
  if it.kind == "thing" then local f = Q.rot(q, {0, 0, 1}); it.spin = math.floor((math.deg(math.atan(f[1], f[3])) - look_angles()) / 90 + .5) * 90 % 360; it.grip_spin, it.spun = it.spin, it.spin end      -- it stays turned as it was taken: the hands come from the sides of the eye
  if it.wall then E.set_position(it.wall, 0, -40, 0) end
  hands_on(it, .2, it.rim and .28 or it.kind == "thing" and .1 or .03)
  play(it.kind == "box" and "Brazos_Caja_Levantar" or "Brazos_Tomar", it.kind == "box" and .6 or .5)
end
function release_tool()
  if not hand or hand.kind ~= "tool" then return end
  local t = hand; hand = nil; tool_stop(t); play("Brazos_Guardar", .4); hands_free(.2)
  if t.ready then S.leaving = t; run(function() wait(.22); if S.leaving == t then tool_home(t) end end) else tool_home(t) end
end
-- a thing or a box goes from the hands to a place in the world; into an open box it goes in from above
function put_down(it, p, yaw, after, box)
  hand = nil; it.moving = true; it.to = p; local wide = it.kind == "box"; local s0, s1 = it.spin or 0, it.spin or 0
  if not wide then      -- it stands as it is held; in a box it is turned to fit
    if box then yaw = yaw + inner_turn(it, box); local ry = look_angles(); if (math.abs((yaw - ry - s0 + 180) % 360 - 180)) > 90 then yaw = yaw + 180; it.flip = 180 else it.flip = 0 end; s1 = math.floor((yaw - ry) / 90 + .5) * 90; s1 = s0 + (s1 - s0 + 180) % 360 - 180 else yaw = yaw + s0 end
  end
  local to = yaw_of(yaw - s1)
  local first = it.real or {p = hold_pose(it)}
  run(function()
    local rim = box and box.at and box.at[2] + box_height(box) + .05 - it.low; local goal = rim and {p[1], math.max(rim, p[2]), p[3]} or p
    over(rim and .28 or .32, function(k)
      it.spin = s0; local a, q = hold_pose(it); a, q = swayed(a, q); if first.world then a, q = first.p, first.q else a, q = from_eye(a, q) end
      local e = smooth(k); local w = mix3(a, goal, e); w[2] = math.max(w[2] + math.sin(k * math.pi) * .05, goal[2] + (1 - e) * .03)
      if wide then it.real = {p = w, q = Q.slerp(q, to, e), world = true} else it.spin = mix(s0, s1, e); it.grip_spin = k < .5 and s0 or s1; it.real = {p = w, q = Q.mul(Q.slerp(Q.mul(q, yaw_of(-s0)), to, e), yaw_of(it.spin)), world = true}; it.above = e end
      if k > .38 then really() end; lean_over(goal, wide and .8 or .7); show(it)
    end)
    if rim then over(.17, function(k) really(); lean_over(goal, .7); it.real = {p = mix3(goal, p, smooth(k)), q = Q.mul(to, yaw_of(s1)), world = true}; show(it) end) end
    really(.12); if hand == nil then hands_free(.24); if rim then H.R.arc, H.L.arc = .2, .2 end end
    it.moving, it.to, it.real = nil, nil, nil; E.detach(it.id); E.set_scale(it.id, 1, 1, 1)
    if wide then rest(it, p[1], p[2], p[3], yaw); play("Brazos_Caja_Dejar", .7, it.id); bump(.35)
    elseif box then yaw = yaw % 360; put_inside(it, box); it.sy = p[2] - box.at[2]; spill(box); play("Brazos_Guardar", .5, it.id)
    else E.set_position(it.id, p[1], p[2], p[3]); E.set_rotation(it.id, 0, yaw, 0); E.shadows(it.id, true); it.at = p; it.yaw = yaw; play("Brazos_Guardar", .4, it.id) end
    if after then after() end
  end)
end
function place_in(it, box) layout(box); return {box.at[1], box.at[2] + math.min(box.level_to, box_height(box) - .02 - it.size[2]) - it.low, box.at[3]} end
function hold_update(dt)
  for _, it in ipairs(items) do
    if it.kind == "box" then inside_update(it, dt); E.cool(it.id, dt * .12) end
    if it.falling then fall(it, dt) end
  end
  fires_update(dt)
  local it = hand; if not it then return end
  it.t = it.t + dt
  if it.kind == "tool" then
    if not it.ready and it.t > .2 then it.ready = true; tool_in_hand(it.id, it.name); E.shadows(it.id, false); hand_to("R", tool_goal(it), .22) elseif not it.ready and it.near then really(); lean_over(it.home, .7) end
    return
  end
  local reach, lift = it.far and 0 or .2, it.far and 0 or it.rim and .24 or .07; local t = it.t; E.shadows(it.id, false)
  if t < reach then lean_over(it.wp, .72); really(); show(it); return end
  if it.kind == "box" and not it.felt then it.felt = true; bump(it.data.size == "Caja_L" and 1 or .6) end
  local top = {it.wp[1], it.rim and math.max(it.rim, it.wp[2]) or it.wp[2] + .05, it.wp[3]}
  if it.out_of then for s in pairs(SIDE) do if H[s].goal then local c = from_eye(H[s].p); fill_push(it.out_of, c, .045) end end; fill_push(it.out_of, add(it.real.p, it.mid or {0, 0, 0}), math.min(it.radius * .7, .09)); if t > reach + lift then it.out_of = nil end end
  if t < reach + lift then local k = smooth((t - reach) / lift); it.real = {p = mix3(it.wp, top, k), q = it.wq, world = true}; lean_over(it.wp, .72); really(); show(it); return end
  local k = (t - reach - lift) / .3; it.felt = nil
  if it.kind == "thing" and FLAT[it.name] and it.spin ~= 0 then it.spin = mix(it.spun, it.spun > 180 and 360 or 0, smooth(k)); if k >= 1 then it.spin = 0 end; if k > .5 then it.grip_spin = 0 end end      -- what can be read turns to the eye
  local p, q = swayed(hold_pose(it))
  if k < 1 then local a, b = to_eye(top, it.wq); local e = smooth(k); p, q = mix3(a, p, e), Q.slerp(b, q, e); if it.above then it.above = 1 - e end; if k < .4 and not it.far then really() end else it.above = it.above and 0; it.held = true end
  local I = S.inspect or 0
  if I > 0 then     -- in front of the eye, turned with the mouse
    local big = it.kind == "box" and .34 or .24; local w = math.min(big / (it.radius * 2), it.kind == "thing" and 2.4 or 9); local flat = it.kind == "thing" and FLAT[it.name]
    local iq = Q.mul(it.turnq, Q.from(flat and 72 or 14, flat and 0 or -18, 0)); local mid = it.kind == "box" and {0, box_height(it) / 2, 0} or it.mid
    local z = .52 / w / (it.zoom or 1); local ip = sub({0, .01 / w, -z}, Q.rot(iq, mid)); local e = smooth(I); p, q = mix3(p, ip, e), Q.slerp(q, iq, e)
    if it.kick then p = add(p, scaled(it.kick, e)) end
    if S.duet == it then local D = it.pressed or HD.duets[it.name]; local dq = D.object.q; local k2 = smooth(S.duet_k); p, q = mix3(p, D.object.p, k2), Q.slerp(q, dq, k2) elseif not it.looked then it.looked = true; hands_free(.2) end
  elseif it.looked then it.looked = nil; hands_on(it, .2) end
  it.real = {p = p, q = q}; show(it)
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
      else play("Brazos_Guardar", .7, it.id); if BREAKS[it.name] and hit > 2.6 then play(BREAKS[it.name], .9, it.id); break_thing(it) elseif it.name == "Frasco_Ojos" and hit > 2.4 and not it.broken then it.shatter = true end end
    end
    f.v = {f.v[1] * .35, hit > 1.4 and hit * .18 or 0, f.v[3] * .35}
    if it.shatter then it.shatter, it.falling = nil, nil; it.at = {nx, ny, nz}; E.set_position(it.id, nx, ny, nz); E.set_rotation(it.id, 0, f.yaw, 0); jar_breaks(it); return end
    if hit < 1.4 then it.falling = nil; if it.kind == "box" then rest(it, nx, ny, nz, f.yaw) else it.at = {nx, ny, nz}; E.set_rotation(it.id, 0, f.yaw, 0) end; E.set_position(it.id, nx, ny, nz); return end
  end
  E.set_position(it.id, nx, ny, nz); f.tip = near(f.tip, 0, 6, dt); E.set_rotation(it.id, f.tip, f.yaw, f.tip * .5)
end
function let_go(push)
  local it = hand; if not it or it.kind == "tool" then return end
  local fx, fy, fz = E.forward(); local ry = look_angles(); hand = nil; hands_free(.2); it.real, it.above, it.looked = nil, nil, nil
  local cx, cy, cz = E.camera(); local x, y, z = cx + fx * .55, cy + fy * .4 - .3, cz + fz * .55
  local d = E.ray(cx, cy - .2, cz, fx, 0, fz, .9); if d then x, z = cx + fx * (d - .35), cz + fz * (d - .35) end
  E.detach(it.id); E.set_scale(it.id, 1, 1, 1); E.set_position(it.id, x, y, z); E.shadows(it.id, true)
  it.falling = {v = {fx * push, fy * push + push * .3, fz * push}, yaw = ry, tip = 12}
end

-- ---------------------------------------------------------------- where to put it ---
SPOTS = {}      -- places that pull a box to their centre: the belt, the scale, the shelf
function aim_place(it)
  local cx, cy, cz = E.camera(); local fx, fy, fz = E.forward()
  local d, _, hx, hy, hz = E.ray(cx, cy, cz, fx, fy, fz, it.data and it.data.mine and 3.8 or 2.5); if not d then return end
  local ry = look_angles(); local yaw = math.floor(ry / 90 + .5) * 90
  if it.kind == "box" then
    local B = SPOTS.belt
    if hx > RX + 1 and math.abs(hz - B[3]) < .45 and math.abs(hy - B[2]) < .6 then      -- anywhere on the belt means its end
      if N.coming or on_belt(it) or (N.over and not it.data.mine) then return end
      return {B[1], B[2], B[3]}, 0, B
    end
    for _, s in pairs(SPOTS) do if (not s.when or s.when(it)) and math.abs(hx - s[1]) < s.r and math.abs(hz - s[3]) < s.r and math.abs(hy - s[2]) < .6 and not box_at(s, it) then return {s[1], s[2], s[3]}, s.yaw or 0, s end end
  else
    for _, b in ipairs(items) do if b.kind == "box" and b.open and not b.moving and b.at then local p = b.at; if math.abs(hx - p[1]) < b.dims[1] * .75 and math.abs(hz - p[3]) < b.dims[3] * .9 and hy > p[2] - .05 and hy < p[2] + b.dims[2] + .1 then return nil, 0, nil, b end end end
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

-- ------------------------------------------------------- what the eye's line meets ---
-- a box in the object's own space: place, distance, side (1 x, 2 y, 3 z; 0 = from inside), direction
local function hit_sides(id, lo, hi, far)
  local cx, cy, cz = E.camera(); local fx, fy, fz = E.forward()
  local o, d = {E.to_local(id, cx, cy, cz)}, {E.to_local(id, fx, fy, fz, true)}; local t0, t1, side = 0, far, 0
  for i = 1, 3 do
    if math.abs(d[i]) < 1e-6 then if o[i] < lo[i] or o[i] > hi[i] then return end
    else local a, c = (lo[i] - o[i]) / d[i], (hi[i] - o[i]) / d[i]; if a > c then a, c = c, a end; if a > t0 then t0, side = a, i end; t1 = math.min(t1, c); if t0 > t1 then return end end
  end
  return {o[1] + d[1] * t0, o[2] + d[2] * t0, o[3] + d[3] * t0}, t0, side, d
end
function hit_box(b, tall)     -- tall: as high as it was before being crushed, so the mallet does not miss a flat box
  local p, t, side, d = hit_sides(b.id, {-b.dims[1] / 2, 0, -b.dims[3] / 2}, {b.dims[1] / 2, tall and b.dims[2] or box_height(b), b.dims[3] / 2}, 2.6)
  if p then p[2] = math.min(p[2], box_height(b)) end; return p, t, side, d
end
function look_box(b) if not b.open then return hit_box(b) end; local w, h, d = b.dims[1] / 2 + .1, box_height(b) + .05, b.dims[3] / 2 + .1; return hit_sides(b.id, {-w, 0, -d}, {w, h, d}, 2.6) end      -- with its flaps out
function aimed_box(tall) local best, bt, bp, bs, bd; for _, b in ipairs(items) do if b.kind == "box" and b.at and not b.moving then local p, t, s, d = hit_box(b, tall); if p and (not bt or t < bt) then best, bt, bp, bs, bd = b, t, p, s, d end end end; return best, bp, bs, bd, bt end
local function normal_of(side, d) local n = {0, 0, 0}; if side > 0 then n[side] = d[side] > 0 and -1 or 1 else n[2] = 1 end; return n end
-- what a tool touches: a box, a thing, or the room: {it, id, p and n in its own space, world place wp and wn, far}
function aimed(tall, far)
  local b, p, side, d, t = aimed_box(tall); local a = b and t < far and {it = b, id = b.id, p = p, n = normal_of(side, d), d = d, t = t} or nil
  for _, o in ipairs(items) do if o.kind == "thing" and o ~= hand and not o.moving and not o.falling and not o.gone and (not o.inside or o.inside.open and through_top(o.inside, add(item_pos(o), {0, o.low + o.size[2], 0}))) then
    local m, h = o.mid, scaled(o.size, .5); local q, l, s2, dd = hit_sides(o.id, {m[1] - h[1] - .012, o.low - .01, m[3] - h[3] - .012}, {m[1] + h[1] + .012, o.low + o.size[2] + .012, m[3] + h[3] + .012}, far)
    if q and (not a or l < a.t or o.inside == a.it) then a = {it = o, id = o.id, p = q, n = normal_of(s2, dd), d = dd, t = l} end
  end end
  local cx, cy, cz = E.camera(); local fx, fy, fz = E.forward(); local l, id, x, y, z, nx, ny, nz = E.ray(cx, cy, cz, fx, fy, fz, far)
  if l and not (a and a.t < l + .03) and not (E.name(id) or ""):find("^Box%d") then
    local name = E.name(id) or ""; if name:find("Muro") or name == "Suelo" then id = E.find(z > -1.5 and "R00.Sala_00_Pasillo" or "R01.Sala_01_Inspeccion") elseif name == "Door.Wall" then id = E.find("R00.Puerta_Pesada.3") end
    if id then a = {id = id, p = {E.to_local(id, x, y, z)}, n = {E.to_local(id, nx, ny, nz, true)}, t = l, wp = {x, y, z}, wn = {nx, ny, nz}, room = true} end
  end
  if a and not a.wp then a.wp, a.wn = {E.to_world(a.id, a.p[1], a.p[2], a.p[3])}, {E.to_world(a.id, a.n[1], a.n[2], a.n[3], true)} end
  return a
end
-- a point of the box as it was before being crushed (the marks are kept there)
local function uncrushed(b, p) return {p[1], p[2] / (1 - b.crush * .62), p[3]} end

-- ------------------------------------------------------------------------ fire ---
local fires = {}
-- something burns: flames that follow it until the fuel is gone or it gets wet
function ignite(key, p, size, time)
  local f = fires[key]
  if not f then local n = 0; for _ in pairs(fires) do n = n + 1 end; if n > 7 then return end; f = {id = E.effect("Fire", p[1], p[2], p[3], size), size = size}; fires[key] = f; play("Soplete_Encender", .25) end
  f.p, f.left = p, math.max(f.left or 0, time)
end
function put_out(key) local f = fires[key]; if f then if E.exists(f.id) then E.destroy(f.id) end; fires[key] = nil; fx("Smoke", f.p, .1) end end
function all_out() for k, f in pairs(fires) do if E.exists(f.id) then E.destroy(f.id) end; fires[k] = nil end end
function fires_update(dt)
  local most
  for k, f in pairs(fires) do
    f.left = f.left - dt
    if type(k) == "table" and k.id and E.exists(k.id) then
      if k.kind == "thing" then local p = k.real and not k.real.world and {from_eye(k.real.p)} or nil; f.p = p and p[1] or item_pos(k); f.p = add(f.p, {0, k.mid[2], 0}); burn_thing(k, dt * .35) elseif k.leaving or k.moving then f.left = 0 end
    end
    if f.left <= 0 or not E.exists(f.id) then put_out(k) else E.set_position(f.id, f.p[1], f.p[2], f.p[3]); most = f end
  end
  flame_light(most and add(most.p, {0, .12, 0}) or S.torch, most and 1.5 or S.torch and .55 or 0, dt); S.torch = nil
  if most then if not S.firesound then S.firesound = E.loop(snd("Incinerador_Bucle"), .3, "effects") end
  elseif S.firesound then E.stop_loop(S.firesound, .4); S.firesound = nil end
end
function burn_thing(t, amount)
  if HARD[t.name] then t.burnt = math.min(.55, t.burnt + amount * .5); if t.burnt > (t.scorch or 0) then E.burnt(t.id, t.burnt) end; return end
  local before = t.burnt; t.burnt = math.min(1, t.burnt + amount * (PAPER_[t.name] and .75 or .5) * (1 - math.min(.8, t.wet))); E.burnt(t.id, t.burnt)
  if t.burnt > .14 and t.burnt < 1 then ignite(t, add(item_pos(t), {0, t.mid[2], 0}), clamp(t.radius * 1.5, .14, .3), .9) end
  if t.burnt >= 1 and before < 1 then     -- there is nothing left to read
    t.ash = true; local l = T(PAPER_[t.name] and "n_ash" or "n_charred"); local a, c = l:match("^(.-)|(.*)$"); t.label, t.clue, t.told = PAPER_[t.name] and a or t.label .. a, c, true
    E.crush(t.id, PAPER_[t.name] and .9 or .35); fx("Smoke", item_pos(t), .14); if t.inside then state_changed(t.inside) end
  end
end

-- ------------------------------------------------------------------------- tape ---
-- how much of the cut on top is under new tape: 0..1
function seam_cover(b)
  local w, n, got = b.dims[1], 24, 0
  for i = 1, n do local x = ((i - .5) / n - .5) * w
    for _, s in ipairs(b.strips) do if not s.cut and s.n[2] > .9 then
      local dx, dz = s.b[1] - s.a[1], s.b[3] - s.a[3]; local l = math.sqrt(dx * dx + dz * dz)
      if l > .01 then local u = ((x - s.a[1]) * dx - s.a[3] * dz) / l; local v = math.abs((x - s.a[1]) * dz + s.a[3] * dx) / l; if u > -.012 and u < l + .012 and v < .026 then got = got + 1; break end end
    end end
  end
  return got / n
end
local strip, touched, touch_t
local function tape_end(t)      -- the strip is torn off
  if not strip then return end; local s = strip; strip = nil; if s.loop then E.stop_loop(s.loop, .05) end
  play("Cinta_Cortar", .7); E.play(t.id, "Jalar", false, 2); hand_to("R", tool_goal(t), .26)
  local b = s.box; if b then b.cover = seam_cover(b); b.tape = b.cover > .2; b.dirty = true; if b.cover >= .8 and not s.said then learn("tape", b); play("Tecla_2", .5) end end
end
local function tape_step(t, dt, down, click)
  if strip and (not down or hand ~= t) then tape_end(t); return end
  local a = aimed(false, 1.75)
  if click and not strip then
    if a and a.it and a.it.kind == "box" and a.it.open then local b = a.it; box_open(b, false); t.wait = .55; return end
    if a and not (a.it and a.it.kind == "thing") then strip = {id = a.id, box = a.it, at = a.p, n = a.n, wp = a.wp, wn = a.wn, long = 0, part = nil}; strip.loop = E.loop(snd("Cinta_Jalar"), .01, "effects")
      hand_to("R", function()
        local s = strip or touched; local z = scaled(s.wn, -1); local _, cq = cam_pose(); local f = Q.rot(cq, {0, 0, -1}); z = add(scaled(z, .9), scaled(f, .34)); z = scaled(z, 1 / len(z))
        local up = add({0, 1, 0}, scaled(f, .7)); local d = up[1] * z[1] + up[2] * z[2] + up[3] * z[3]; up = sub(up, scaled(z, d)); local q = turn_of(up, scaled(z, -1)); local p, hq = tool_on(t.name, add(s.wp, scaled(s.wn, .006)), q, {0, .11, .112}); return p, hq, true end, .12)
    end
  end
  if not strip then return end
  local s = strip; touched = s; really(); if t.wait and t.wait > 0 then t.wait = t.wait - dt end
  if a and a.id == s.id then
    local same = a.n[1] * s.n[1] + a.n[2] * s.n[2] + a.n[3] * s.n[3] > .9; local p = s.box and uncrushed(s.box, a.p) or a.p; if s.box and a.n[2] > .9 and math.abs(p[3]) < .04 then p[3] = 0 end      -- the cut pulls the tape a little
    if not s.a then s.a = p end
    local function write(last) s.part = E.tape(s.id, s.a[1], s.a[2], s.a[3], last[1], last[2], last[3], s.n[1], s.n[2], s.n[3], .024, s.part or 0, s.box and .02 or .06)
      if s.box then if not s.row then s.row = {a = s.a, n = s.n}; s.box.strips[#s.box.strips + 1] = s.row end; s.row.b = last; s.row.a = s.a end end
    if not same and s.box then     -- round the edge: the tape folds and goes on
      local b = s.box; local i, k = 1, 1; for q = 1, 3 do if math.abs(s.n[q]) > .5 then i = q end; if math.abs(a.n[q]) > .5 then k = q end end
      if i ~= k then
        local m = 6 - i - k; local half = {b.dims[1] / 2, b.dims[2], b.dims[3] / 2}; local e = {0, 0, 0}; local last = s.last or s.a
        e[i] = i == 2 and (s.n[2] > 0 and half[2] or 0) or s.n[i] * half[i]; e[k] = k == 2 and (a.n[2] > 0 and half[2] or 0) or a.n[k] * half[k]
        local d1, d2 = math.abs(last[k] - e[k]), math.abs(p[i] - e[i]); e[m] = mix(last[m], p[m], d1 / math.max(.001, d1 + d2)); write(e); s.a, s.n, s.part, s.row = e, a.n, nil, nil
      end
      same = true
    end
    if same and len(sub(p, s.last or s.a)) > .003 then local old = s.last or s.a; s.long = s.long + len(sub(p, old)); s.pull = .1; if len(sub(p, s.a)) > .006 then write(p) end; s.last = p end
    s.wp, s.wn = a.wp, a.wn
    if s.box then s.box.cover = seam_cover(s.box) end
  end
  s.pull = (s.pull or 0) - dt; E.loop_volume(s.loop, s.pull > 0 and .75 or .01)
end

-- ------------------------------------------------------------------- using tools ---
local busy, spray, flame, loop, torch = 0, 0, 0, nil, nil
function tool_stop(t) if loop then E.stop_loop(loop); loop = nil end; if strip then tape_end(t) end; if t.name == "Soplete" then E.hide_parts(t.id, {"Soplete_Llama_Azul", "Soplete_Llama_Naranja"}) end; t.on = false end
local function back(t, time) if hand == t then hand_to("R", tool_goal(t), time or .24) end end
local function strike(t)      -- up, down on the place the eye looks at, and back
  busy = .58; local u = HD.eye.up.R; hand_to("R", function() return swayed(add(u.p, {.01, .03, .03}), u.q) end, .15)
  run(function()
    wait(.15); if hand ~= t then return end
    local a = aimed(true, 1.95); local c, cq = cam_pose(); local wp = a and a.wp or add(c, Q.rot(cq, {0, -.25, -1})); local n = a and a.wn or Q.rot(cq, {0, .8, .6}); local off = 0
    local away = math.abs(n[2]) > .5 and sub(wp, add(c, {0, -.3, 0})) or add({0, .7, 0}, Q.rot(cq, {-.5, 0, 0})); local d = away[1] * n[1] + away[2] * n[2] + away[3] * n[3]; away = sub(away, scaled(n, d))
    local q = turn_of(away, n); hand_to("R", function() local p, hq = tool_on(t.name, add(wp, scaled(n, .058 + off)), q, {0, .2, 0}); return p, hq, true end, .075)
    over(.075, function() really(); lean_over(wp, .98) end); if hand ~= t then return end
    H.kick = .6
    local b = a and a.it
    if b and b.kind == "box" and E.exists(b.id) then
      any("Mazo_Golpe", 3, 1, b.id); E.shake(.25); local p, dir = a.p, a.d
      if b.open then box_open(b, false) end; local old = box_state(b)
      local m = math.min(b.dims[1], b.dims[2], b.dims[3]); local k = uncrushed(b, p); local soft = 1 + 1.4 * math.min(1, b.wet); local top = a.n[2] > .5
      local deep = top and .13 or .07; E.dent(b.id, k[1], k[2], k[3], dir[1] * m * deep * soft, dir[2] * m * deep * soft, dir[3] * m * deep * soft, m * .55)
      local from = b.crush; local to = math.min(1, b.crush + ((top or dir[2] < -.3) and .24 or .17) * soft)
      run(function() over(.09, function(u2) b.crush = mix(from, to, u2); E.crush(b.id, b.crush) end); fit_wall(b)
        b.hits = (b.hits or 0) + 1; if b.hits == 3 and b.data.corners then corners_break(b) end; burst(b, .25)
        if b.crush >= .5 and not b.broken then b.broken = true; for _, th in ipairs(b.things) do if BREAKS[th.name] then play(BREAKS[th.name], .8, b.id) end end end
        state_changed(b, old) end)
    elseif b then
      if b.name == "Frasco_Ojos" and not b.broken and not b.inside then jar_breaks(b); any("Mazo_Golpe", 3, .6, b.id) elseif BREAKS[b.name] and not b.broken then play(BREAKS[b.name], 1, b.id); break_thing(b) else any("Mazo_Golpe", 3, .6, b.id) end
      if not b.inside and b.name ~= "Frasco_Ojos" then b.at = nil; b.falling = {v = {(math.random() - .5) * .8, 1.1, (math.random() - .5) * .8}, yaw = b.yaw or 0, tip = 8} end
    elseif a then any("Mazo_Golpe", 3, .55); E.shake(.12) else play("Mazo_Golpe_1", .2) end
    over(.1, function(k) really(); off = k * .07 end); back(t, .24)
  end)
end
local function cut(t)        -- the blade runs along the join of the flaps
  local b = aimed_box(); busy = .5; if not (b and b.tape and not b.open) then fingers("Cuter_Cortar", .3, 1.8); play("Cuter_Corte", .4); H.sx = H.sx - .02; run(function() wait(.4); if hand == t then fingers("Cuter_Sostener", 0, 1, .12, true) end end); return end
  busy = .85; local u, w, h = 0, b.dims[1], box_height(b); local _, cq = cam_pose(); local right = Q.rot(cq, {1, 0, 0}); local ax = {E.to_world(b.id, 1, 0, 0, true)}; local s = ax[1] * right[1] + ax[3] * right[3] >= 0 and 1 or -1
  hand_to("R", function()
    local x = mix(-w / 2 + .01, w / 2 - .01, smooth(u)) * s; local p = {E.to_world(b.id, x, h + .004, 0)}; local go = scaled(ax, s); local y = add({0, -.8, 0}, scaled(go, -.5)); local q = Q.mul(turn_of(y, add({0, -.5, 0}, scaled(go, .8))), Q.axis(0, 1, 0, 0))
    local bp, hq = tool_on(t.name, p, q, {0, .086, 0}); return bp, hq, true end, .17, .06)
  run(function()
    local function go(time, f) over(time, function(k) really(); lean_over({b.at and b.at[1] or b.wp[1], (b.at or b.wp)[2] + h, (b.at or b.wp)[3]}, .85); if f then f(k) end end) end
    go(.17); play("Cinta_Cortar", .9, b.id); go(.36, function(k) u = k end); if not E.exists(b.id) then back(t); return end
    b.tape, b.cover = false, 0; for _, r in ipairs(b.strips) do r.cut = true end; b.dirty = true; learn("cut", b); if not b.cut then b.cut = true; E.play(b.id, "Despegar_Cinta_Sup", false, 3.2, 0, 0) end; back(t)
  end)
end
function tool_update(dt)
  busy = busy - dt; local t = hand
  if not t or t.kind ~= "tool" or not t.ready or it_close(t) then return end
  local down, click = E.held(0) and S.can_act, E.clicked(0) and S.can_act; t.push = mix3(t.push, {0, 0, 0}, 1 - math.exp(-9 * dt))
  if t.name == "Escaner" and click and busy <= 0 then
    local b = aimed_box(); busy = .8; t.curve = {clip = "Escaner_Leer", t = 0, speed = 1.7}; fingers("Escaner_Leer", 0, 1.7); E.hide_parts(t.id, {}); E.play(t.id, "Escanear", false, 1.7)
    run(function() wait(.3); if b and E.exists(b.id) then play("Escaner_Bip", .8); on_scan(b) else play("Escaner_Error", .5) end; wait(.4); E.hide_parts(t.id, {"Escaner_Laser_Haz", "Escaner_Laser_Punto"}); if hand == t then fingers("Escaner_Sostener", 0, 1, .15, true) end end)
  elseif t.name == "Cuter" and click and busy <= 0 then cut(t)
  elseif t.name == "Pistola_Cinta" then tape_step(t, dt, down, click)
  elseif t.name == "Mazo_Goma" and click and busy <= 0 then strike(t)
  elseif t.name == "Atomizador" then
    spray = spray - dt
    if down and spray <= 0 then
      spray = .3; t.curve = {clip = "Atomizador_Rociar", t = .1, speed = 2.6}; fingers("Atomizador_Rociar", .1, 2.6, .03); E.play(t.id, "Disparar", false, 1.6); play("Atomizador_Rocio", .5)
      local a = aimed(false, 1.9); if a then
        fx("Splash", a.wp, .16); for k, f in pairs(fires) do if len(sub(f.p, a.wp)) < .4 then put_out(k) end end
        local b = a.it
        if b and b.kind == "box" then local q = uncrushed(b, a.p); E.mark(b.id, q[1], q[2], q[3], b.dims[1] * .24 + .02, "water", .9); E.cool(b.id, .4); local old = box_state(b); b.wet = math.min(1.2, b.wet + .15); state_changed(b, old)
        elseif b then b.wet = math.min(1, b.wet + .2); E.soaked(b.id, math.max(b.wet, b.soak or 0)) else E.mark(a.id, a.p[1], a.p[2], a.p[3], .07, "water", .7) end
      end
    end
    if not down and t.was then fingers("Atomizador_Sostener", 0, 1, .15, true) end; t.was = down
  elseif t.name == "Soplete" then
    if down and not t.on then t.on = true; E.hide_parts(t.id, {}); play("Soplete_Encender", .7); loop = E.loop(snd("Soplete_Arder"), .5, "effects"); fingers("Soplete_Quemar", .5, 0, .1); E.play(t.id, "Arder", true, 1, nil, .1)
    elseif not down and t.on then tool_stop(t); fingers("Soplete_Sostener", 0, 1, .15, true) end
    if t.on then
      local a = aimed(false, 1.9); S.torch = a and add(a.wp, scaled(a.wn or {0, 1, 0}, .14)) or from_eye({.2, -.1, -.6}); if a then
        local e = to_eye(a.wp); t.push = mix3(t.push, scaled(e, clamp(len(e) - .78, 0, .34) / len(e)), 1 - math.exp(-14 * dt)); flame = flame - dt; local b = a.it
        if b and b.kind == "box" then
          local old = box_state(b); b.burnt = b.burnt + dt * .5 * (1 - math.min(.7, b.wet)); b.wet = math.max(0, b.wet - dt * .15); state_changed(b, old); if b.burnt > .3 then ignite(b, a.wp, .22, 1.4) end; if b.open and b.fill then burst(b, b.fill.strip and (math.random() < dt * 1.2 and 1 or 0) or dt / 1.6) end
          if flame <= 0 then flame = .11; local q = uncrushed(b, a.p); E.mark(b.id, q[1], q[2], q[3], .05 + b.dims[1] * .13, "burn", clamp(.5 + b.burnt * .6, 0, 1), 1); fx("Smoke", a.wp, .12); if math.random() < .4 then fx("Sparks", a.wp, .1) end; if b.burnt > .5 then for _, th in ipairs(b.things) do if th.name == "Muneca_Porcelana" and not b.cried then b.cried = true; learn("cry", b) end end end end
        elseif b then b.wet = math.max(0, b.wet - dt * .5); burn_thing(b, dt); if flame <= 0 then flame = .12; fx("Sparks", a.wp, .07) end
        elseif flame <= 0 then flame = .14; E.mark(a.id, a.p[1], a.p[2], a.p[3], .045, "burn", .62, .8); if math.random() < .5 then fx("Smoke", a.wp, .09) end end
      end
    end
  end
end
function it_close(t) return not hand_there("R") and not strip and t.name ~= "Soplete" and t.name ~= "Atomizador" end
-- sounds: Mazo_Golpe_1 Mazo_Golpe_2 Mazo_Golpe_3 Jarron_Romper Radio_Romper Despertador_Romper Taza_Romper
-- models: Jarron_Bajo_Roto Radio_Roto Despertador_Roto Taza_Cafe_Roto
