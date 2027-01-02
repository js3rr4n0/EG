-- The automatic player (saves/autotest.data.json): goes through the day with the same functions as the keys.
function test(o)
  local function until_(f, t, what) while not f() do t = t - coroutine.yield(); if t < 0 then error("TEST stuck: " .. what .. " box " .. tostring(N and N.i)) end end end
  local p = E.player()
  local function look_to(tx, ty, tz) local x, _, z = E.position(p); local dx, dy, dz = tx - x, ty - 1.63, tz - z; E.set_look(math.deg(math.atan(-dx, -dz)), math.deg(math.atan(dy, math.sqrt(dx * dx + dz * dz)))) end
  local function stand(x, z, tx, ty, tz) E.set_position(p, x, .02, z); look_to(tx, ty, tz); wait(.25) end
  local function face(b) local q = b.at; stand(q[1], q[3] + 1.0, q[1], q[2] + b.dims[2] * .75, q[3]) end
  local function tool(n) if hand then release_tool(); wait(.3) end; grab(TOOLS[n].item); until_(function() return hand.ready and hand_there("R") end, 4, "tool " .. n) end
  local function mark(w) E.log("MARK " .. w .. " " .. math.floor(E.time() / (H.dt or .05) + .5)) end
  local function take(t) mark("take " .. tostring(t.label)); grab(t); until_(function() return hand == t and t.held end, 4, "take") ; wait(.15) end
  local held, click = E.held, E.clicked
      local function use(frames) local f = 0; if hand then mark(hand.name) end E.clicked = function(k) return k == 0 and f == 1 end; E.held = function(k) return k == 0 end; while f < frames do f = f + 1; coroutine.yield() end; E.held, E.clicked = held, click end
  local function look_at(t, clicks) E.held = function(k) return k == 1 end; wait(.9); for _ = 1, clicks or 1 do E.clicked = function(k) return k == 0 end; coroutine.yield(); E.clicked = click; wait(1.2) end end
  local function place(b, s)      -- looks at the place and puts it where the game allows
    stand(s[1], s[3] + 1.15, s[1], s[2] + .05, s[3]); wait(.3); local q, yaw = aim_place(b); if not q then E.log("TEST NO PLACE for " .. b.label); q, yaw = {s[1], s[2], s[3]}, s.yaw or 0 end
    put_down(b, q, yaw, function() if s == SPOTS.scale then learn("scale", b) end end); until_(function() return b.at end, 3, "place"); wait(.3)
  end
  local function open(b, yes) face(b); mark(yes and "open" or "close"); open_close(b, yes); wait(1.1) end
  local function tape(b, part)      -- the strip is pulled along the cut with the eye
    tool("Pistola_Cinta"); local q, w, h = b.at, b.dims[1] / 2 - .012, box_height(b); stand(q[1], q[3] + .85, q[1] - w, q[2] + h, q[3]); wait(.9); look_to(q[1] - w, q[2] + h, q[3]); wait(.2)
    mark("tape"); E.held = function(k) return k == 0 end; E.clicked = function(k) return k == 0 end; coroutine.yield(); E.clicked = click
    over(1.1, function(k) look_to(q[1] + mix(-w, w, k) * (part or 1), q[2] + h, q[3]) end); if o.stop == "taping" then wait(.1); return true end
    if part == nil then over(.5, function(k) look_to(q[1] + w, q[2] + h - .0, q[3]) end) end; E.held = held; wait(.5); E.log(string.format("TEST tape cover %.2f", b.cover))
  end
  if o.title then return end
  if o.intro then intro(); E.set_position(p, o.x or -5, .02, 0); return end
  begin(o.save); if o.stop == "start" then if o.at then wait(.5); stand(table.unpack(o.at)) end; return end
  if o.stop == "dolls" then wait(.5); local i = 0; for _, d in ipairs{"Hueso", "Luto", "Vino", "Azul"} do for _, s in ipairs{"entera", "rota", "quemada", "mojada", "sangre"} do local t = {id = E.create{name = "D" .. i, mesh = MODEL.Muneca_Porcelana, front = 1, position = {6.35 + (i % 5) * .42, .94, -5.2 - (i // 5) * .3}, clip = "Quieta"}}; dress_doll(t, {dress = d, state = s, hair = i % 7 == 6 and "sin" or "con"}); doll_rest(t); i = i + 1 end end; stand(7.2, -3.75, 7.2, .95, -5.5); S.power = 1.6; lights(1.6); E.freeze(true); return end
  if o.stop == "monster" then wait(.5); S.red = .8; monster(o.who, {state = o.state or "normal", wood = o.wood}, "M", {4.1, 0, 0}, -90, o.clip); stand(o.far or 1.5, 0, 4.1, o.who == "Enemigo" and 1.7 or 1.15, 0); E.freeze(true); return end
  if o.report or o.dead then wait(.5); N.results = {}; for i, d in ipairs(DAY.boxes) do N.results[i] = {code = d.code, state = i == 5 and "TAKEN" or d.order, ok = i ~= 5, why = {}} end; N.good, N.bad, N.after = 5, 1, {letter = "taken", doll = "burnt", jar = "out"}; S.mode = o.dead and "dead" or "report"; return end
  if o.pause then wait(1); S.mode = "pause"; return end
  local function claim(b)
    if o.visit then
      if o.die then stand(7.3, -3.2, 7.3, 1, -1.5) else stand(RX - 2.2, RZ + 1.2, 7.3, 1, -1.8) end
      wait(8); N.claim = DAY.claim_seconds; wait(1); if o.stop == "visit" then wait(o.w or 9); E.time_scale(0.01, 1); return true end
      if o.die then until_(function() return S.mode == "dead" end, 60, "dead"); E.log("TEST dead"); return true end
      if o.hold then local w = N.want; face(w); take(w); stand(RX - 1, RZ + .6, 7.3, 1, -2); wait(o.hold); if o.stop == "give" then E.time_scale(0.01, 1); return true end; put_down(w, {RX - .9, .935, RZ - .95}, 0); wait(.5); stand(RX + 1.4, RZ + 1.2, RX - .9, 1, RZ - .9) end
      until_(function() return not N.visiting end, 60, "visit"); E.log("TEST visit over")
    else
      wait(3); if o.stop == "knock" then if o.at then stand(table.unpack(o.at)) end; wait(o.w or 4); return true end; stand(7.05, -2.7, 7, 1.02, -1.65); wheel_take(); N.auto = true
      if o.stop == "wheel" then wait(o.w or 1); return true end
      while N.claim do if o.stop == "peek" and N.peek == true then wait(o.w or .8); E.time_scale(0.01, 1); return true end; coroutine.yield() end; N.auto = nil; E.log("TEST sealed"); if o.stop == "seal" then return true end
    end
  end
  local function look_for_doll(b)       -- the corridor, back to the door, and the table
    mark("waiting"); until_(function() return N.hunt == 1 end, 20, "dark"); mark("hunt1"); wait(.5); if o.stop == "hunt1" then stand(6.6, 0, 1.2, .2, .1); wait(o.w or .5); return true end
    stand(3.4, 0, 1.2, .2, .1); wait(.6); E.set_position(p, 2.2, .02, 0); until_(function() return N.door and N.doll.gone end, 5, "first"); mark("first"); wait(2)
    stand(3.4, -.2, 7.3, .2, -1.25); wait(.6); if o.stop == "hunt2" then wait(o.w or .2); return true end; E.set_position(p, 6.2, .02, -.6); until_(function() return N.hunt == 2 end, 8, "second"); mark("second"); wait(.3)
    local t = N.doll; stand(t.at[1], t.at[3] + 1, t.at[1], t.at[2] + .15, t.at[3]); wait(1); if o.stop == "hunt3" then wait(o.w or .2); return true end; take(t); until_(function() return N.hunt == 3 end, 12, "third"); if o.stop == "hunt4" then return true end
    put_down(t, place_in(t, b), b.yaw or 0, nil, b); wait(1); open(b, false); tape(b); release_tool(); wait(.5); E.log("TEST doll back, hunt " .. tostring(N.hunt))
  end
  local only = o.count or 99
  while S.mode == "play" and not N.over and only > 0 do
    only = only - 1
    until_(function() return box_at(SPOTS.belt) and not N.coming end, 40, "arrival"); local b = box_at(SPOTS.belt); local d = b.data
    if d.choice == "letter" and not N.claimed then until_(function() return N.claim end, 16, "claim"); if claim(b) then return end; wait(1); if not E.exists(b.id) then goto continue end end
    face(b); take(b); if o.stop == "hold" then return end
    if o.stop == "shake" then local md = E.mouse_delta; E.held = function(k) return k == 1 end; wait(.8); local v = 50; E.mouse_delta = function() return v, v * .3 end; wait(2.5); v = 120; wait(3); E.mouse_delta = md; E.held = held; for _, t in ipairs(b.things) do E.log("TEST shaken " .. t.name .. " broken " .. tostring(t.will_break or t.broken)) end; return end
    place(b, SPOTS.scale); face(b); wait(2.6); if o.stop == "scale" then wait(o.w or 0); stand(b.at[1], b.at[3] + .75, b.at[1], b.at[2] - .18, b.at[3]); return end
    take(b); put_down(b, {RX - .9, .935, RZ - .95}, 0); until_(function() return b.at end, 3, "table"); wait(.3); face(b); if o.stop == "table" then return end
    tool("Escaner"); use(2); wait(1); stand(RX - 1.2, RZ + 1.35, RX - 1.2, 1.15, RZ + 2.6); wait(o.stop == "scan" and 1 or 1.8); if o.stop == "scan" then return end
    face(b)
    if d.choice == "doll" and not N.hunted then release_tool(); if o.out then tool("Cuter"); use(2); wait(1.2); release_tool(); open(b, true); for _, t in ipairs(b.things) do if t.name == "Muneca_Porcelana" then take(t); break end end; wait(.5); put_down(hand, {RX + .1, .935, RZ - .8}, 0) end; if look_for_doll(b) then return end; face(b) end
    if (o.lazy or 0) > 0 then o.lazy = o.lazy - 1; release_tool(); wait(.3); take(b); place(b, SPOTS.belt); local n = N.sent; for _ = 1, 3 do if N.sent == n and not b.leaving then stand(RX + 1.9, RZ + .7, RX + 2.3, 1.2, RZ - .4); send(); wait(1.5) end end; until_(function() return N.sent > n end, 20, "lazy"); local r = N.results[#N.results]; E.log("TEST " .. r.code .. " ok=" .. tostring(r.ok) .. " " .. table.concat(r.why, " ") .. " good=" .. N.good .. " bad=" .. N.bad); goto continue end
    if d.extra or o.open then tool("Cuter"); use(2); wait(o.stop == "cut" and .35 or 1.2); if o.stop == "cut" then return end; release_tool(); wait(.3); open(b, true); if o.stop == "open" then local q = b.at; if o.dz then stand(q[1], q[3] + o.dz, q[1], q[2] + .2, q[3]) end; return end
      for _, t in ipairs({table.unpack(b.things)}) do if t.listed then take(t); if o.stop == "thing" then return end; look_at(t, o.clicks); if o.stop == "inspect" then return end; E.held = held; wait(.6); put_down(t, {RX - .2, .935 - t.low, RZ - .9}, 20); wait(.7) end end; if o.stop == "ash" then local t; for _, i in ipairs(items) do if i.from == b and i.at then t = i end end; tool("Soplete"); stand(t.at[1], t.at[3] + .85, t.at[1], t.at[2] + .02, t.at[3]); wait(.8); look_to(t.at[1], t.at[2] + .02, t.at[3]); wait(.2); E.held = function(k) return k == 0 end; wait(o.w or 1); E.log("TEST burnt " .. t.name .. string.format(" %.2f ", t.burnt) .. t.label); return end
      if o.stop == "under" then local q = b.at; if o.dz then stand(q[1], q[3] + o.dz, q[1], q[2] + .2, q[3]) end; return end
      if o.stop == "places" or o.stop == "escape" or o.stop == "smash" or o.stop == "eyes" or o.stop == "tap" then
        local t; for _, i in ipairs(b.things) do if not i.listed then t = i end end; take(t); put_down(t, {RX + .25, .935 - t.low, RZ - .95}, 0); wait(.7)
        if o.stop == "tap" then take(t); look_at(t, o.clicks); return end
        if o.stop == "places" then local i = 1; while true do local x, y, z = alive_probe(t, i); if not x then return end; E.log(string.format("TEST place %d at %.2f %.2f %.2f", i, x, y, z)); local cx, cz = 7.3, -4.6; local d = math.sqrt((cx - x) ^ 2 + (cz - z) ^ 2); stand(x + (cx - x) / d * 1.5, z + (cz - z) / d * 1.5, x, y + .12, z); wait(1); i = i + 1 end end
        if o.stop == "escape" then stand(7.3, -4.4, 9.5, 1, -4.4); t.free, t.when = 0, .5; until_(function() return t.hidden end, 90, "escape"); local q = t.at; E.log(string.format("TEST escaped to %.2f %.2f %.2f", q[1], q[2], q[3])); wait(6); local cx, cz = 7.3, -4.6; local d = math.sqrt((cx - q[1]) ^ 2 + (cz - q[3]) ^ 2); stand(q[1] + (cx - q[1]) / d * 1.3, q[3] + (cz - q[3]) / d * 1.3, q[1], q[2] + .12, q[3]); wait(.5); E.log("TEST look " .. tostring(S.look and S.look.name)); E.clicked = function(k) return k == 0 end; coroutine.yield(); E.clicked = click; wait(1.5); E.log("TEST caught " .. tostring(hand == t) .. " side " .. tostring(N.side)); return end
        take(t); stand(7.3, -4.2, 7.3, .1, -3.2); wait(.3); let_go(.2); wait(o.w or 3); if o.stop == "smash" then return end
        local e; for _, i in ipairs(items) do if i.eyes then e = i end end; for k = 1, 30 do if not E.exists(e.id) or hand == e then break end; local q = e.at; local px, _, pz = E.position(p); local d = math.max(.1, math.sqrt((px - q[1]) ^ 2 + (pz - q[3]) ^ 2)); stand(q[1] + (px - q[1]) / d * .9, q[3] + (pz - q[3]) / d * .9, q[1], q[2] + .05, q[3]); look_to(e.at[1], e.at[2] + .05, e.at[3]); coroutine.yield(); look_to(e.at[1], e.at[2] + .05, e.at[3]); coroutine.yield(); E.clicked = function(k) return k == 0 end; coroutine.yield(); E.clicked = click; wait(.4) end
        E.log("TEST eyes in the hand " .. tostring(hand == e)); wait(3); E.log("TEST jar " .. tostring(N.after.jar)); return
      end
      for _, t in ipairs({table.unpack(b.things)}) do take(t); put_down(t, {RX + .25, .935 - t.low, RZ - .95}, 0); wait(.7) end
      for _, t in ipairs({table.unpack(items)}) do if t.from == b and t.listed and not t.inside then take(t); put_down(t, place_in(t, b), 0, nil, b); wait(.9) end end; if o.stop == "back" then return end
      open(b, false); if tape(b) then return end; release_tool(); wait(.3); if o.stop == "taped" then local q = b.at; stand(q[1] + (o.dx or 0), q[3] + (o.dz or .62), q[1], q[2] + box_height(b), q[3]); return end end
    face(b)
    if d.order == "WET" then tool("Atomizador"); for _ = 1, 40 do if box_state(b) == "WET" then break end; use(4) end elseif d.order == "BURNT" then tool("Soplete"); for i = 1, 60 do if box_state(b) == "BURNT" then break end; use(3); if o.stop == "burning" and i == 10 then E.time_scale(0.01, 2); return end end
    elseif d.order == "CRUSHED" then tool("Mazo_Goma"); local q = b.at; stand(q[1], q[3] + .9, q[1], q[2] + b.dims[2], q[3]); for _ = 1, 9 do if box_state(b) == "CRUSHED" then break end; use(2); wait(.8) end end
    E.log("TEST " .. d.code .. " " .. box_state(b) .. " order " .. d.order .. string.format(" cover %.2f", b.cover)); wait(.3); if o.stop == "work" then return end
    release_tool(); wait(.3); take(b); place(b, SPOTS.belt); local n = N.sent; stand(RX + 1.9, RZ + .7, RX + 2.3, 1.2, RZ - .4); mark("send"); send(); if o.stop == "lever" then wait(.45); E.time_scale(0.01, 1); return end; until_(function() return N.sent > n end, 20, "sending"); if o.stop == "ticket" then wait(1); return end
    local r = N.results[#N.results]; E.log("TEST " .. r.code .. " ok=" .. tostring(r.ok) .. " " .. table.concat(r.why, " ") .. " good=" .. N.good .. " bad=" .. N.bad)
    ::continue::
  end
  if N.over then until_(function() for _, b in ipairs(items) do if b.kind == "box" and b.data.mine and b.at then return true end end end, 40, "my box"); wait(1)
    for _, b in ipairs(items) do if b.kind == "box" and b.data.mine then face(b); take(b); if o.stop == "mine" then look_at(b, 0); return end
      place(b, SPOTS.scale); face(b); wait(2); take(b); stand(RX - 1.9, RZ - .1, SPOTS.shelf[1], SPOTS.shelf[2] + .05, SPOTS.shelf[3]); local q = aim_place(b); E.log("TEST shelf " .. tostring(q and q[2])); put_down(b, {SPOTS.shelf[1], SPOTS.shelf[2], SPOTS.shelf[3]}, 0); wait(.5); stand(RX - 1.9, RZ + .1, SPOTS.shelf[1], 1.6, SPOTS.shelf[3]); if o.stop == "shelf" then wait(3); return end end end
    until_(function() return S.mode == "report" end, 60, "report"); E.log("TEST report bad=" .. N.bad)
    if (o.again or 0) > 0 then o.again = o.again - 1; to_title(); wait(2); local a, b, c = E.stats(); E.log(string.format("TEST memory RAM %.0f MB, pictures %.0f MB, objects %d", a, b, c)); S.mode = "play"; return test(o) end end
end
