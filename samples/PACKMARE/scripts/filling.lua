-- What lies around the things in a box: loose pieces that pile up, paper, air cushions and bubble wrap. And how a box sounds when it is turned.
-- mesh, r: loose pieces and their radius (they are simulated: ember.pieces); layers: how many deep
FILL = {
  Cacahuates = {mesh = {"Cacahuate_S", "Cacahuate_C"}, r = .0125, size = 1.05, layers = 2.7, color = {.5, .48, .41}, sound = "Unicel_Quebrar"},
  Viruta = {mesh = {"Viruta_1", "Viruta_2", "Viruta_3"}, r = .0118, size = 1.55, layers = 2.6, color = {.24, .16, .075}, sound = "Carta_Doblar"},
  Kraft = {mesh = {"Bola_Kraft"}, r = .043, size = .95, layers = .95, color = {.2, .125, .06}, sound = "Carta_Doblar"},
  Burbuja = {sheet = "Lamina_Burbuja", color = {.3, .31, .29}, sound = "Burbuja_Pop"},
  Cojines = {strip = "Tira_Cojines", flat = "Tira_Cojines_Pinchada", color = {.16, .13, .09}, sound = "Burbuja_Pop"}}
local made = 0
local function at_box(b, x, y, z) local a = math.rad(b.yaw or 0); local p = item_pos(b); return p[1] + x * math.cos(a) + z * math.sin(a), p[2] + y, p[3] - x * math.sin(a) + z * math.cos(a) end
local function piece(b, mesh, x, y, z, turn, s, color)
  made = made + 1; local f = {id = E.create{name = "Fill" .. made, mesh = mesh, meshRenderer = color and {mesh = mesh, color = {color[1], color[2], color[3], 1}, roughness = 1} or nil, front = 1, position = {0, -30, 0}, scale = s, animator = not color and {clip = "", playing = false, loop = false, keepPose = true} or nil}, x = x, y = y, z = z, turn = turn or 0}
  b.filler[#b.filler + 1] = f; return f
end
function fill_start(b)
  if b.filler or not b.data.fill then return end
  local F = FILL[b.data.fill]; local w, d = b.dims[1] - .022, b.dims[3] - .022; b.filler = {}; b.fill = F; b.pop = math.max(b.pop or 0, clamp((b.burnt - .3) * .9, 0, 1))
  b.under = piece(b, "Cube", 0, 0, 0, 0, {w, .02, d}, F.color); b.under.under = true
  if F.mesh then
    local list = {}; for i, m in ipairs(F.mesh) do list[i] = MODEL[m] end; local layer = w * d / (4 * F.r * F.r) * .86
    b.deep = F.r * 2 * F.layers * .84; E.pieces(b.id, {mesh = list, radius = F.r, size = F.size, box = {w, b.dims[2], d}, floor = math.max(.004, b.level - b.deep), count = math.floor(layer * F.layers)})
    if F.r > .03 then b.sheet = piece(b, MODEL.Bola_Kraft, w * .2, .012, -d * .2, 40); b.sheet.paper = 0 end      -- one of them opens again, as paper does
  elseif F.sheet then
    local s = {(w - .01) / .39, 1.5, (d - .01) / .244}; b.deep = .03; for i = 1, 2 do local f = piece(b, MODEL[F.sheet], (i - 1.5) * .012, -.012 - (i - 1) * .011, (1.5 - i) * .01, (i - 1.5) * 3, s); f.bubbles = true end
  else
    b.deep = .05; local n = math.max(1, math.floor(d / .135)); for i = 1, n do local f = piece(b, MODEL[F.strip], 0, -.026 + (i % 2) * .005, ((i - .5) / n - .5) * d, i % 2 * 180, {(w - .004) / .4, 1, d / n / .156}); f.air = i <= (b.flats or 0) and 0 or 1 end
  end
  if b.data.corners then for i = 0, 3 do local sx, sz = (i == 0 or i == 3) and -1 or 1, i < 2 and -1 or 1; local f = piece(b, MODEL.Esquinero_Unicel, sx * (w / 2 - .056), -.052, sz * (d / 2 - .056), -90 * i); f.corner = true end; if (b.hits or 0) >= 3 then corners_break(b) end end
end
-- three blows and the foam corners break
function corners_break(b)
  for _, f in ipairs(b.filler or {}) do if f.corner and not f.broken then f.broken = true; E.set_mesh(f.id, MODEL.Esquinero_Unicel_Roto); E.play(f.id, "Romper", false, b.open and 1 or 30, 0, 0) end end; play("Unicel_Romper", .7, b.id)
end
-- bubbles burst with heat or under the fingers; a cushion loses its air at once
function burst(b, amount, where)
  local F = b.fill or FILL[b.data.fill]; if not F or F.mesh then return end
  if F.strip and not b.fill then b.flats = (b.flats or 0) + 1; play("Burbuja_Pop", .5, b.id); return end      -- nobody has opened it yet: it will be found flat
  if F.sheet then if (b.pop or 0) >= 1 then return end; b.pop = math.min(1, (b.pop or 0) + amount); b.popped = (b.popped or 0) + amount; if b.popped > .02 then b.popped = 0; play("Burbuja_Pop", .35 + math.random() * .3, b.id) end
  else local best, f = 9, nil; for _, o in ipairs(b.filler) do if o.air == 1 then local l = where and math.abs(o.z - where) or math.random(); if l < best then best, f = l, o end end end
    if f then f.air = .99; play("Burbuja_Pop", .9, b.id); run(function() over(.28, function(k) f.air = 1 - k end); f.air = 0 end) end end
end
function fill_update(b, dt)          -- called while the box is open, or just closed
  if not b.filler then return end
  local F = b.fill; local top = b.level
  for _, f in ipairs(b.filler) do
    if not E.exists(f.id) then return end
    local y = f.under and math.max(.008, top - b.deep - .004) or math.max(.012, top + f.y); local x, yy, z = at_box(b, f.x, y, f.z); E.set_position(f.id, x, yy, z); E.set_rotation(f.id, 0, (b.yaw or 0) + f.turn, 0)
    if f.bubbles and f.done ~= b.pop then f.done = b.pop; E.morph(f.id, "pop", b.pop) end
    if f.air and f.done ~= f.air then f.done = f.air; E.morph(f.id, MODEL[F.flat], 1 - f.air) end
    if f.paper and f.opens and f.paper < .3 then f.paper = near(f.paper, .31, 1.6, dt); E.morph(f.id, MODEL.Hoja_Kraft, f.paper) end
    local black = clamp((b.burnt - .3) / 1.4, 0, .9); if black > 0 and math.abs((f.black or 0) - black) > .03 then f.black = black; if not f.under then E.burnt(f.id, black) end end
  end
  if F.mesh then
    local bodies = {}; for _, t in ipairs(b.things) do local turned = (inner_turn(t, b) == 90); local sx, sz = t.size[1], t.size[3]; if turned then sx, sz = sz, sx end; bodies[#bodies + 1] = {t.slot and t.slot[1] or 0, (t.sy or 0) + t.size[2] * .5, 0, sx * .46, t.size[2] * .47, sz * .46, 0} end
    for _, f in ipairs(b.filler) do if f.corner then bodies[#bodies + 1] = {f.x, top + f.y + .05, f.z, .035, .05, .035, 0} elseif f.paper then bodies[#bodies + 1] = {f.x, top + f.y + .04, f.z, .035, .035, .035, 0} end end
    b.opened = b.open and (b.opened or 0) + dt or 0; E.pieces_set(b.id, {lid = b.opened < .42, hidden = not (b.open or b.hide_at), floor = math.max(.004, top - b.deep), height = box_height(b), burnt = clamp((b.burnt - .25) / 1.3, 0, 1), bodies = bodies})
  end
end
function fill_hide(b) if b.fill and b.fill.mesh then E.pieces_set(b.id, {lid = true, hidden = true}) end end
-- something comes out, or goes in: the filling makes room and sounds
function spill(b)
  if not (b.fill and b.open) then return end; play(b.fill.sound == "Burbuja_Pop" and "Ropa_Apretar" or b.fill.sound, .4, b.id)
  if b.fill.sheet then burst(b, .03) elseif b.fill.strip and math.random() < .35 then burst(b, 1) end
  if b.sheet and not b.sheet.opens then b.sheet.opens = true; play("Sobre_Abrir", .35, b.id) end
end
-- a thing or a hand that moves among the pieces pushes them
function fill_push(b, p, r) if b and b.fill and b.fill.mesh and b.open and E.exists(b.id) then E.pieces_push(b.id, p[1], p[2], p[3], r) end end
-- an empty hand goes in and looks through it
function stir(b, p)
  if S.stirring or hand then return end; S.stirring = true; local u = 0; local _, cq = cam_pose(); local right, fwd = Q.rot(cq, {1, 0, 0}), Q.rot(cq, {0, 0, -1}); fwd = {fwd[1], 0, fwd[3]}; fwd = scaled(fwd, 1 / math.max(.05, len(fwd))); right = {right[1], 0, right[3]}
  local top = b.at[2] + b.level; local w, d = b.dims[1] * .5 - .1, b.dims[3] * .5 - .09
  local function spot() local a = u * 5.4 - 1; local x, z = math.cos(a) * .06, math.sin(a) * .045; local c = add(add(p, scaled(right, x)), scaled(fwd, z)); local dx, dz = clamp(c[1] - b.at[1], -w, w), clamp(c[3] - b.at[3], -d, d); return {b.at[1] + dx, top - .012 + math.cos(u * 9) * .012, b.at[3] + dz} end
  fingers("Reposo", 0); hand_to("R", function() finger_pose("R", {.2, .2, .2, .35, .4, .4, .4, .45, .45, .45, .5, .5, .5, .55, .55}); local q = turn_of(add(right, {0, 1.15, 0}), add(scaled(fwd, .62), {0, -.75, 0})); return palm_at(spot(), q), q, true end, .2, .12)
  run(function()
    over(.2, function() really(); lean_over(p, .7) end); play(b.fill and b.fill.sound == "Burbuja_Pop" and "Ropa_Apretar" or b.fill and b.fill.sound or "Ropa_Apretar", .5, b.id)
    if b.fill and b.fill.strip then local a = math.rad(b.yaw or 0); burst(b, 1, (p[1] - b.at[1]) * math.sin(a) + (p[3] - b.at[3]) * math.cos(a)) end
    over(.75, function(k) u = k; really(); lean_over(p, .7); if not b.at then return end; fill_push(b, add(spot(), {0, -.005, 0}), .045); if b.fill and b.fill.sheet then burst(b, (H.dt or .016) * .3) end end)
    hands_free(.26); S.stirring = nil
  end)
end

-- ---------------------------------------------------------------- a box that is turned ---
-- what each thing sounds like when it slides inside: the sound and how loud
local RATTLE = {Jarron_Bajo = {"Jarron_Tambalear", .8}, Taza_Cafe = {"Taza_Tambalear", .8}, Frasco_Ojos = {"Frasco_Tambalear", .9}, Muneca_Porcelana = {"Muneca_Ladear", .8}, Zapatos = {"Zapatos_Pasos", .5}, Peluche_Oso = {"Peluche_Apretar", .35}, Peluche_Conejo = {"Peluche_Apretar", .35},
  Sueter_Doblado = {"Ropa_Apretar", .4}, Libro_Grueso = {"Libro_Cerrar", .6}, Libro_Delgado = {"Libro_Cerrar", .45}, Carta_Doblada = {"Carta_Doblar", .4}, Fajo_Cartas = {"Carta_Doblar", .5}, Foto_Polaroid = {"Foto_Voltear", .3}, Radio = {"Radio_Estatica", .2}, Despertador = {"Casete_Girar", .6}, Casete = {"Casete_Girar", .6}}
local ANSWER = {Frasco_Ojos = {"Frasco_Golpe", 1.5}, Muneca_Porcelana = {"Muneca_Respirar", .7}}      -- and what answers from inside
local function knock(it, v)
  local list = it.kind == "box" and it.things or {it}; local t = #list > 0 and list[math.random(#list)]; local soft = it.kind == "box" and it.data.fill and .6 or 1
  it.kick = {(math.random() - .5) * .03 * v, -.012 * v, (math.random() - .5) * .02 * v}
  if it.kind == "box" then play("Brazos_Caja_Dejar", .16 * v, it.id); if it.data.fill then play(FILL[it.data.fill].sound == "Burbuja_Pop" and "Ropa_Apretar" or FILL[it.data.fill].sound, .22 * v, it.id) end end
  if not t then return end
  if t.broken or t.will_break then play("Vidrio_Porcelana_Romper", .22 * v, it.id); return end
  local r = RATTLE[t.name]; if r then play(r[1], r[2] * v * soft, it.id) end
  local a = ANSWER[t.name]
  if a and it.kind == "box" and E.time() > (t.answered or 0) then t.answered = E.time() + 5 + math.random() * 5
    run(function() wait(.55 + math.random() * .5); if hand ~= it then return end; play(a[1], a[2], it.id); it.kick = {.035, .02, 0}; H.kick = .5; E.shake(.08); if not N.heard then N.heard = true; toast(T("sh_answer"), 3) end end) end
end
-- called every frame while a box or a thing is looked at closely: mx, my = how far the mouse went
function shaken(it, mx, my, dt)
  local spin = math.sqrt(mx * mx + my * my) * .35 / math.max(dt, .001); it.swing = near(it.swing or 0, spin, 9, dt)
  it.roll = (it.roll or 0) + math.min(spin, 900) * dt; if it.roll > (it.next_knock or 70) and it.swing > 60 then it.roll = 0; it.next_knock = 55 + math.random() * 70; knock(it, clamp(it.swing / 420, .25, 1)) end
  it.kick = scaled(it.kick or {0, 0, 0}, math.exp(-9 * dt))
  it.strain = clamp((it.strain or 0) + (it.swing > 560 and (it.swing - 560) / 420 * dt or -dt * .4), 0, 2)
  if it.strain > 1 then it.strain = 0
    for _, t in ipairs(it.kind == "box" and it.things or {it}) do if BREAKS[t.name] and not t.broken and not t.will_break then
      play(BREAKS[t.name], .9, it.id); H.kick = .6; E.shake(.12); it.kick = {.03, -.03, 0}
      if it.kind == "box" then t.will_break = true; if it.open then break_thing(t) end; toast(T("sh_broke"), 3) else break_thing(t) end; return end end
  end
end
-- sounds: Unicel_Quebrar Unicel_Romper Carta_Doblar Burbuja_Pop Ropa_Apretar Sobre_Abrir Vidrio_Porcelana_Romper Frasco_Tambalear Casete_Girar Libro_Cerrar Foto_Voltear Radio_Estatica
-- models: Cacahuate_S Cacahuate_C Viruta_1 Viruta_2 Viruta_3 Bola_Kraft Hoja_Kraft Lamina_Burbuja Tira_Cojines Tira_Cojines_Pinchada Esquinero_Unicel Esquinero_Unicel_Roto
