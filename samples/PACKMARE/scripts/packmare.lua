-- PACKMARE, day one. This file ties the parts together.
ember.include("scripts/base.lua")
S = {mode = "title", sel = 1, fade = 1}
N = nil
for _, f in ipairs({"hands", "filling", "items", "alive", "shift", "screens"}) do E.include("scripts/" .. f .. ".lua") end
local player, lamps = nil, {}
S.lamps = lamps

function fx(name, p, size) local o = E.effect(name, p[1], p[2], p[3], size); run(function() wait(.9); if E.exists(o) then E.destroy(o) end end) end
local function shine(l, k) E.light(l.id, l.v * (l.k or 1) * (S.power or 1) * (S.dim or 1) * (k or 1)) end      -- a lamp: its own strength, the group, the power of the plant and the close look
function lights(k) S.power = k; for _, l in ipairs(lamps) do shine(l) end end
local function dim(k) if math.abs(k - (S.dim or 1)) > .004 then S.dim = k; lights(S.power or 1) end end

local function clean()
  hush(); stop_tasks(); hand = nil; S.inspect, S.place, S.ticket, S.toast, S.sub, S.jump, S.look_locked, S.leaving, S.arms_taken, S.caption = 0, nil, nil, nil, nil, false, nil, nil, nil, nil
  all_out(); alarm_off(); alive_reset(); S.duet, S.stirring = nil, nil
  for i = #items, 1, -1 do local it = items[i]; if it.kind ~= "tool" then forget(it) else tool_stop(it); E.detach(it.id); E.set_scale(it.id, 1, 1, 1); E.set_position(it.id, it.home[1], it.home[2], it.home[3]); E.set_rotation(it.id, it.turn[1], it.turn[2], it.turn[3]); it.ready = false end end
  if N then for _, k in ipairs({"enemy", "peeker"}) do if N[k] and E.exists(N[k]) then E.destroy(N[k]) end end end; if S.beastlight then E.light(S.beastlight, 0); E.light(S.nearlight, 0) end; for _, o in ipairs(S.stage or {}) do if E.exists(o) then E.destroy(o) end end; S.stage = nil; S.dim = 1; if N and N.beat then E.stop_loop(N.beat) end
  for _, l in ipairs(lamps) do l.k, l.off = nil, nil end
  H.real = 0; hands_away(); S.tape, S.playing = nil, nil; E.hide_parts(TOOLS.Escaner.item.id, {"Escaner_Laser_Haz", "Escaner_Laser_Punto"}); rollers(false); lights(1); E.camera_bone(); E.set_camera(); E.freeze(false); E.free_mouse(false); E.light(E.find("LuzMia"), 0)
end
local function fresh(saved)
  N = {i = 0, made = 0, sent = 0, good = 0, bad = 0, results = {}, after = {}, done = {}, taught = {}, seal = 0}
  notes_show((saved and saved.sent or 0) == 0)
  for k, v in pairs(saved or {}) do N[k] = v end
  if saved and not saved.done then for i = 1, N.i do if DAY.boxes[i] then N.done[DAY.boxes[i].code] = true end end end
end
function begin(saved)          -- inside the room, at the last box
  clean(); fresh(saved); N.started = true; S.mode, S.fade = "play", 1
  E.set_position(player, RX + .2, .02, RZ + .9); E.set_look(0, -6); door_to(false); aim(N.sent == 0 and "o_lift" or "o_quota"); E.music("music/02a_Ambiente_Noches_1_2.ogg", .45); run(supply)
  if N.good >= DAY.quota then N.over = true; run(ending) end
end
function intro()               -- day one: the corridor, the voice, the room
  clean(); fresh(); S.mode, S.fade = "play", 1; E.set_position(player, -8.8, .02, .1); E.set_look(-90, 0); door_to(true); E.music("music/02a_Ambiente_Noches_1_2.ogg", .45)
  run(function()
    S.card = 0; over(4.2, function(k) S.card = k; S.fade = math.max(S.fade, 1 - smooth((k - .7) / .3)) end); S.card = nil
    aim("o_walk"); wait(1); voice("Altavoz_Turno_Inicio", .8, 15.5); say_sub("s_start", 15)
    while true do local _, _, z = E.position(player); if z < -2.7 then break end; wait(.1) end
    door_to(false, true); E.shake(.2); N.goal = nil; wait(1.6); N.started = true; run(supply)
  end)
end
function to_title()
  clean(); E.play(E.find("R00.Puerta_Pesada.3"), "Cerrar", false, 1, 2.3, 0); N = nil; S.mode, S.sel, S.fade = "title", 1, 1; E.free_mouse(true); E.freeze(true); E.music("music/01_Backtrack_Tema_Principal.ogg", .6); S.saved = E.load("packmare")
  -- one parcel nobody picked up, under a lamp, and something at the end of the corridor
  local box = E.create{name = "TitleBox", mesh = MODEL.Caja_M, front = 1, position = {-2.35, 0, .62}, rotation = {0, 62, 0}}
  local glow = E.create{name = "TitleLight", position = {-2.5, 2.35, .5}, pointLight = {color = {1, .88, .66}, intensity = 3.2, range = 4, cone = 62, down = true, shadows = true}}
  S.ghost = E.create{name = "TitleGhost", mesh = MODEL.Enemigo_Real, front = 1, position = {6.6, 0, .1}, rotation = {0, -90, 0}, clip = "Erguido"}; E.enable(S.ghost, false); S.ghost_t = 9
  S.stage = {box, glow, S.ghost}
end
function resume() S.mode = "play"; S.look_locked = nil; E.freeze(false); E.free_mouse(false) end

-- ---------------------------------------------------- what the eyes are on, and the keys ---
local function look()
  local cx, cy, cz = E.camera(); local fx, fy, fz = E.forward(); local best, score, bx, bt
  local function try(o, p, r, bonus, far)
    local d = sub(p, {cx, cy, cz}); local l = len(d); if l > (far or 2.5) + r then return end
    local a = math.deg(math.acos(clamp((d[1] * fx + d[2] * fy + d[3] * fz) / l, -1, 1))) - math.deg(math.atan(r, l)) * .9 - (bonus or 0)
    if a < 4 and (not score or a < score) then best, score = o, a; best.p = p end
  end
  for _, it in ipairs(items) do
    if it ~= hand and not it.moving and not it.falling and not it.leaving and not it.taken and not it.gone then
      if it.kind == "thing" then if not it.inside then local p = item_pos(it); try({item = it}, {p[1], p[2] + it.mid[2], p[3]}, math.max(it.radius * .8, .05), 3, 3.5) end
      elseif it.kind == "box" and it.at then local p, t = look_box(it); if p and (not bt or t < bt) then local c = it.at; bt, bx = t, {item = it, box = it, p = {c[1], c[2] + box_height(it) * .5, c[3]}} end
      elseif it.kind == "tool" then try({item = it}, it.home, .09, 2) end
    end
  end
  if bx and (not score or -3 < score) then
    best, score = bx, -3; local b = bx.box
    best.fill = b.open and b.fill and true or nil
    if b.open then     -- what lies on top is what the hand takes; with two of them, the one the eye is on
      local most; for _, t in ipairs(b.things) do local p = add(item_pos(t), {0, t.low + t.size[2] * .7, 0}); if cy > b.at[2] + box_height(b) then local d = sub(p, {cx, cy, cz}); local v = (d[1] * fx + d[2] * fy + d[3] * fz) / len(d) * 2 + (t.slot and t.slot[2] or 0) * 6; if not most or v > most then most = v; best = {item = t, box = b, p = p, fill = b.fill and true} end end end
    end
  end
  if not hand or hand.kind == "tool" then
    try({act = "send"}, {RX + 2.3, 1.15, RZ - .4}, .16, 2)
    if S.tape and S.tape.at then try({act = "tape"}, {RX - 1.72, .95, RZ + 2.62}, .1, 4) end
  end
  if N.claim then try({act = "seal"}, {7, 1.05, -1.62}, .3, 5, 3) end
  if not best and not (hand and hand.kind ~= "tool") then      -- an open box close by can be closed without looking for the right angle
    for _, b in ipairs(items) do if b.kind == "box" and b.open and b.at then local d = sub({b.at[1], b.at[2] + .2, b.at[3]}, {cx, cy, cz}); local l = len(d); if l < 2.3 and (d[1] * fx + d[2] * fy + d[3] * fz) / l > .7 then best = {item = b, box = b, p = {b.at[1], b.at[2], b.at[3]}} end end end
  end
  return best
end
function END_X() return SPOTS.belt[1] end
-- a finished box in the hands and another one on the belt: say why it cannot go there
function it_blocked()
  if not hand or hand.kind ~= "box" or not (N.coming or on_belt(hand)) then return false end
  local cx, cy, cz = E.camera(); local fx, fy, fz = E.forward(); local d = E.ray(cx, cy, cz, fx, fy, fz, 2.5); if not d then return false end
  return cx + fx * d > RX + 1 and math.abs(cz + fz * d - (RZ - 1)) < .5
end
function open_close(b, yes) if yes and b.tape then toast(T("e_cut")); return end; if hand and hand.kind == "tool" then release_tool() end; flaps(b, yes); run(function() wait(.15); if E.exists(b.id) and b.at then box_open(b, yes) end end) end
local function interact(dt)
  S.look, S.place = nil, nil; S.can_act = true
  if (S.inspect or 0) > 0 or N.wheel or N.hunt == "dark" or S.stirring then S.can_act = false; return end
  local L = look()
  if hand and hand.kind ~= "tool" then
    if not hand.held then return end
    if L and L.act == "seal" then S.look = L; L.lines = {{"E", T("seal")}}; if E.pressed("E") then wheel_take() end; return end
    local p, yaw, spot, box = aim_place(hand)
    if box then
      S.look = {p = {box.at[1], box.at[2] + box.dims[2], box.at[3]}, lines = {{"E", T("inside")}}}
      if E.pressed("E") then put_down(hand, place_in(hand, box), box.yaw or 0, nil, box) end
    elseif p then
      S.place = {p = p, yaw = yaw}; S.look = {p = {p[1], p[2] + .02, p[3]}, lines = {{"E", T("put")}}}
      if E.pressed("E") then local it = hand; put_down(it, p, yaw, function()
        if it.kind == "box" and spot == SPOTS.scale then play("Bascula_Plato", .8, it.id); learn("scale", it) end
        if it.name == "Casete" then S.tape = it end; end) end
    end
    if it_blocked() then S.look = {p = {END_X(), .8, RZ - .8}, lines = {}, note = T("e_busy")} end
    if E.pressed("Q") then let_go(1.2) elseif E.clicked(0) and not p and not box then let_go(5) end
    return
  end
  if E.pressed("Q") then release_tool() end
  if not L then return end
  if L.act == "send" then if N.leaving or N.coming or N.pulling then return end; L.lines = {{"E", T(can_call() and "call" or "send")}}; if E.pressed("E") and not N.leaving and not N.coming then send() end
  elseif L.act == "tape" then L.lines = {{"E", T("play")}}; if E.pressed("E") and not S.playing then S.playing = true; play("Casetera_Tecla", .8); run(function() wait(.6); voice("Casete_1", 1, 42.8); local at = E.time(); for _, s in ipairs(DAY.tape or {}) do S.sub = {t = s[LANG], left = s.time}; at = at + s.time; while E.time() < at do wait(.05) end end; wait(3); S.playing = nil end) end
  elseif L.act == "seal" then L.lines = {{"E", T("seal")}}; if E.pressed("E") then wheel_take() end
  else
    local it, b = L.item, L.box; L.lines = {}
    if it.kind == "box" then
      L.p = {L.p[1], it.at[2] - .03, L.p[3]}
      if hand and not (hand.name == "Cuter" and (not it.tape or it.open)) then L.lines[1] = {T("click"), T("u_" .. hand.name)} end
      if not it.open then L.lines[#L.lines + 1] = {"E", T("grab")}; if not it.tape then L.lines[#L.lines + 1] = {"F", T("open")} end end
      if E.pressed("E") and not it.open then grab(it) end
    elseif it.hidden then L.name = it.label; L.lines = {{T("click"), T("catch")}}; if len(sub(item_pos(it), {E.camera()})) > 2.15 then L.lines, L.note = {}, T("closer"); S.look = L; return end; if E.clicked(0) or E.pressed("E") then local was = it; if hand then release_tool() end; grab(it); if not was.eyes then caught(was) else play("Ojos_Suelto_Brincar", .9, was.id) end; return end
    else L.name = it.label; if hand then L.lines[1] = {T("click"), T("u_" .. hand.name)} end; L.lines[#L.lines + 1] = {"E", T("grab")}; if E.pressed("E") then grab(it) end end
    if L.fill and not hand and not it.hidden then table.insert(L.lines, #L.lines + 1, {T("click"), T("stir")}); if E.clicked(0) then local cx, cy, cz = E.camera(); local fx, fy, fz = E.forward(); local top = b.at[2] + b.level; if fy < -.05 then local k = (top - cy) / fy; stir(b, {cx + fx * k, top, cz + fz * k}) end end end
    if b and b.open then L.lines[#L.lines + 1] = {"F", T("close")} end
    if b and b.cut and not b.open and hand and hand.name == "Pistola_Cinta" then L.bar, L.bar_text = b.cover / .8, T("cut_covered") end
    if b and E.pressed("F") and hand ~= b and b.at then open_close(b, not b.open) end
  end
  S.look = L
end

-- ------------------------------------------------------------------------ every frame ---
local lit
function start()
  player = E.player(); S.inspect = 0; S.beastlight = E.create{name = "BeastLight", position = {0, -9, 0}, pointLight = {color = {1, .72, .5}, intensity = 0, range = 3.2}}; S.nearlight = E.create{name = "NearLight", position = {0, -9, 0}, pointLight = {color = {1, .9, .74}, intensity = 0, range = 2.2}}
  S.dev = E.data("data/dev.json"); E.own_menus(true); hands_start(); tools_start(); shift_start_objects(); S.saved = E.load("packmare")
  for l, v in pairs({["R01.Luz"] = 2.7, LuzPuesto = 1.1, ["LuzPuesto.2"] = .7, ["LuzPuesto.3"] = .8, ["R01.Luz.2"] = 1.2, ["R01.Luz.3"] = 2.1, ["R00.Luz"] = 2.6, ["R00.Luz.2"] = 2.6, ["R00.Luz.3"] = 2.6, ["R00.Luz.4"] = 2.6, ["R00.Luz.5"] = 2.6, LuzAire = .34, ["LuzAire.2"] = .55}) do local id = E.find(l); if id then lamps[#lamps + 1] = {id = id, name = l, v = v, still = l:find("^Luz") ~= nil, hall = l:find("^R00") ~= nil or l == "LuzAire.2"} end end
  for _, list in ipairs({DAY.boxes, DAY.spare}) do for _, d in ipairs(list) do for _, n in ipairs(d.things) do E.preload(MODEL[n]) end end end; for _, f in pairs(FILL) do for _, n in ipairs(f.mesh or {f.sheet or f.strip, f.flat}) do E.preload(MODEL[n]) end end; for _, n in ipairs{"Hoja_Kraft", "Esquinero_Unicel", "Esquinero_Unicel_Roto", "Ojos_Suelto"} do E.preload(MODEL[n]) end
  to_title()
  local t = E.load("autotest"); if t and t.stop == nil and t.title then S.saved = nil end; if t then E.delete_save("autotest"); E.include("scripts/test.lua"); TESTER = coroutine.create(function() test(t) end); if S.mode == "title" and not t.title then S.mode = "play" end end
end
function update(dt)
  S.ticked = true
  dt = math.min(dt, .1); S.fps = near(S.fps or 60, 1 / math.max(dt, .001), 2, dt)
  if S.mode ~= "dead" and S.mode ~= "fade" and not S.card then S.fade = clamp(S.fade - dt * .8, 0, 1) end
  if S.toast then S.toast.left = S.toast.left - dt; if S.toast.left <= 0 then S.toast = nil end end
  if S.caption then S.caption.left = S.caption.left - dt; if S.caption.left <= 0 then S.caption = nil end end
  if S.sub then S.sub.left = S.sub.left - dt; if S.sub.left <= 0 then S.sub = nil end end
  if S.ticket then S.ticket.t = S.ticket.t + dt; if S.ticket.t > 5.6 then S.ticket = nil end end
  S.goal_t = (S.goal_t or 0) + dt
  if S.mode == "pause" or S.mode == "contract" then return end
  if TESTER then local ok, err = coroutine.resume(TESTER, dt); if not ok then E.log("ERROR " .. tostring(err)) end; if coroutine.status(TESTER) == "dead" then TESTER = nil end end
  step_tasks(dt)
  local t = E.time()
  for _, l in ipairs(lamps) do if not l.still and math.random() < .09 * dt then l.off = .12 end; if l.off then l.off = l.off - dt; shine(l, .25); if l.off <= 0 then l.off = nil; shine(l) end end end
  if S.mode == "title" then
    E.set_camera(-5.1 + math.sin(t * .11) * .2, 1.45 + math.sin(t * .4) * .012, -.05 + math.sin(t * .17) * .1, -3 + math.sin(t * .23) * .5, -90 + math.sin(t * .13) * 1.6, math.sin(t * .31) * .3)
    if S.ghost and E.exists(S.ghost) then S.ghost_t = S.ghost_t - dt; local on = S.ghost_t < 0; if on and not S.ghost_on then play("Fluorescente_Parpadeo", .35); for _, l in ipairs(lamps) do l.off = .1 + math.random() * .2 end end; if on ~= S.ghost_on then S.ghost_on = on; E.enable(S.ghost, on) end; if S.ghost_t < -.32 then S.ghost_t = 14 + math.random() * 12 end end
    return
  end
  if not N then return end
  local playing = S.mode == "play"
  -- looking closer: the head stays still and the mouse turns the thing
  local want = playing and hand and hand.kind ~= "tool" and E.held(1) and hand.held
  if N.wheel then want = false elseif want and not S.look_locked then S.look_locked = true; E.freeze(true); hand.zoom = 1; play("Brazos_Tomar", .25) elseif not want and S.look_locked then S.look_locked = nil; if playing then E.freeze(false) end end
  S.inspect = clamp((S.inspect or 0) + (want and dt / .28 or -dt / .22), 0, 1)
  if S.look_locked and hand then local mx, my = E.mouse_delta(); if S.duet then mx, my = 0, 0 end; shaken(hand, mx, my, dt); hand.turnq = Q.mul(Q.mul(Q.axis(0, 1, 0, mx * .35), Q.axis(1, 0, 0, my * .35)), hand.turnq); hand.zoom = clamp(hand.zoom + E.scroll() * .1, .7, 1.8) end
  body_update(dt, player, playing and not S.look_locked); curtain(dt); if playing then reading(dt); alive_update(dt) end
  -- looking closely: the room goes dark and a small light shows the thing
  if S.inspect > 0 or (S.dim or 1) < 1 then
    local I = smooth(S.inspect); dim(1 - .74 * I); local c, q = cam_pose(); local p = add(c, Q.rot(q, {-.34, .36, -.16})); E.set_position(S.nearlight, p[1], p[2], p[3]); E.light(S.nearlight, 1.7 * I)
    if S.inspect > .9 and hand and E.clicked(0) then use_thing(hand) elseif S.inspect > .9 and hand and hand.kind == "thing" and not use_of(hand) then hand.told = true end
  end
  if playing and not S.jump then interact(dt) end
  tool_update(playing and dt or 0); hold_update(dt); claim_update(dt); hands_update(dt); touch_check(player)
  local id = S.look and S.look.item and S.look.item.id
  if id ~= lit then if lit and E.exists(lit) then E.rim(lit, 0) end; if id then E.rim(id, .35, 1, .9, .7) end; lit = id end
  -- the needle of the scale
  local b = box_at(SPOTS.scale); local kg = b and box_kg(b) or 0; N.kgv = (N.kgv or 0) + ((kg - (N.kg or 0)) * 90 - (N.kgv or 0) * 9) * math.min(dt, .033); N.kg = math.max(0, (N.kg or 0) + N.kgv * math.min(dt, .033)); if not b and N.kg < .02 then N.kg = 0 end
end
function gui()
  local W, frozen = ui.width(), not S.ticked; S.ticked = false      -- update() stands still while the options are open
  local e = ui.key("Escape"); local esc = e and not frozen and not S.was_frozen and E.time() - (S.esc_at or -9) > .35
  if e then S.esc_at = E.time() end; S.was_frozen, S.no_input = frozen, frozen
  draw_crt(); draw_dial(); draw_notes(); for _, b in ipairs(items) do if b.kind == "box" and b.dirty then draw_label(b) end end
  if S.dev and E.pressed("F8") and N and S.mode == "play" then S.jump = not S.jump; E.free_mouse(S.jump); S.sel = 1 end
  if E.pressed("F10") then S.perf = not S.perf end
  if S.mode == "title" then draw_title(W) elseif S.mode == "contract" then draw_contract(W, 1 / math.max(S.fps or 60, 10)); if esc then to_title() end
  elseif S.mode == "pause" then draw_pause(W); if esc then resume() end
  elseif S.mode == "dead" then draw_dead(W) elseif S.mode == "report" then draw_report(W)
  else draw_hud(W); draw_words(W); if S.jump then draw_jump(W) end; if esc and S.mode == "play" and not S.card then S.mode, S.sel = "pause", 1; E.freeze(true); E.free_mouse(true); play("Carpeta_Abrir", .6) end end
  if S.fade > 0 and S.mode ~= "dead" and S.mode ~= "report" and S.mode ~= "contract" then ui.rect(0, 0, W, 1080, {0, 0, 0, S.fade}) end
  if S.card then local k = S.card; local a = smooth(k / .15) * (1 - smooth((k - .75) / .2)); ui.text(W / 2, 500, 40, T("date"), {.9, .85, .72, a}, "fonts/SpecialElite.ttf", "center") end
  touch_draw(W)
  if S.perf then local a, b, c = E.stats(); ui.text(W - 24, 24, 20, string.format("%d FPS   RAM %d MB   VRAM %d MB   %d", S.fps or 0, a, b, c), {1, 1, .5, 1}, "", "right") end
end

-- one bad line must not stop the whole game: it is written in the log and the shift goes on
local real_update, real_gui, told = update, gui, {}
local function guard(f, ...) local ok, err = pcall(f, ...); if not ok and not told[err] then told[err] = true; E.log("ERROR " .. tostring(err)) end end
function update(dt) guard(real_update, dt) end
function gui() guard(real_gui) end
