-- The automatic player (saves/autotest.data.json): goes through the day with the same functions as the keys.
function test(o)
  local function until_(f, t, what) while not f() do t = t - coroutine.yield(); if t < 0 then error("TEST stuck: " .. what .. " box " .. tostring(N and N.i)) end end end
  local p = E.player()
  local function stand(x, z, tx, ty, tz) E.set_position(p, x, .02, z); local dx, dy, dz = tx - x, ty - 1.63, tz - z; E.set_look(math.deg(math.atan(-dx, -dz)), math.deg(math.atan(dy, math.sqrt(dx * dx + dz * dz)))); wait(.25) end
  local function face(b) local q = b.at; stand(q[1], q[3] + 1.05, q[1], q[2] + b.dims[2] * .6, q[3]) end
  local function tool(n) if hand then release_tool(); wait(.2) end; grab(TOOLS[n].item); until_(function() return hand.ready and H.up > .95 end, 4, "tool " .. n) end
  local held, click = E.held, E.clicked
  local function use(frames) local f = 0; E.clicked = function(k) return k == 0 and f == 1 end; E.held = function(k) return k == 0 end; while f < frames do f = f + 1; coroutine.yield() end; E.held, E.clicked = held, click end
  local function look_at(t, clicks) E.held = function(k) return k == 1 end; wait(.9); for _ = 1, clicks or 1 do E.clicked = function(k) return k == 0 end; coroutine.yield(); E.clicked = click; wait(1.2) end end
  local function place(b, s)      -- looks at the place and puts it where the game allows
    stand(s[1], s[3] + 1.15, s[1], s[2] + .05, s[3]); wait(.3); local q, yaw = aim_place(b); if not q then E.log("TEST NO PLACE for " .. b.label); q, yaw = {s[1], s[2], s[3]}, s.yaw or 0 end
    put_down(b, q, yaw, function() if s == SPOTS.scale then learn("scale", b) end end); wait(.5)
  end
  if o.title then return end
  if o.intro then intro(); E.set_position(p, o.x or -5, .02, 0); return end
  begin(o.save); if o.stop == "start" then return end
  if o.report or o.dead then wait(.5); N.results = {}; for i, d in ipairs(DAY.boxes) do N.results[i] = {code = d.code, state = i == 6 and "TAKEN" or d.order, ok = i ~= 4 and i ~= 6, why = {}} end; N.good, N.bad, N.after = 10, 2, {letter = "taken", radio = "obey", tape = "kind"}; S.mode = o.dead and "dead" or "report"; return end
  if o.pause then wait(1); S.mode = "pause"; return end
  local function claim()
    if o.visit then
      if o.die then stand(7.3, -3.2, 7.3, 1, -1.5) else stand(RX - 2.2, RZ + 1.2, 7.3, 1, -1.8) end
      wait(8); N.claim = DAY.claim_seconds; wait(1); if o.stop == "visit" then wait(o.w or 9); E.time_scale(0.01, 1); return true end
      if o.die then until_(function() return S.mode == "dead" end, 60, "dead"); E.log("TEST dead"); return true end
      if o.hold then local b = N.want; face(b); grab(b); stand(RX - 1, RZ + .6, 7.3, 1, -2); wait(o.hold); if o.stop == "give" then E.time_scale(0.01, 1); return true end; put_down(b, {RX - .9, .91, RZ - .95}, 0) end
      until_(function() return not N.visiting end, 60, "visit"); E.log("TEST visit over")
    else
      wait(8); stand(7.3, -2.35, 7.3, 1.2, -1.6); if o.stop == "knock" then return true end
      local key = E.key; E.key = function(k) return k == "E" or key(k) end
      while N.claim do if o.stop == "peek" and N.peek == true then wait(o.w or 1.2); E.time_scale(0.01, 1); return true end; sealing(E.dt and E.dt() or .1); coroutine.yield() end; E.key = key; E.log("TEST sealed"); if o.stop == "seal" then return true end
    end
  end
  local only = o.count or 99
  while S.mode == "play" and not N.over and only > 0 do
    only = only - 1
    until_(function() return box_at(SPOTS.belt) and not N.coming end, 40, "arrival"); local b = box_at(SPOTS.belt); local d = b.data
    if d.choice == "letter" and not N.claimed then until_(function() return N.claim end, 12, "claim"); if claim() then return end; wait(1); if not E.exists(b.id) then goto continue end end
    face(b); grab(b); wait(.8); if o.stop == "hold" then return end
    place(b, SPOTS.scale); face(b); wait(2.6); if o.stop == "scale" then wait(o.w or 0); stand(b.at[1], b.at[3] + .75, b.at[1], b.at[2] - .18, b.at[3]); return end
    grab(b); wait(.7); put_down(b, {RX - .9, .91, RZ - .95}, 0); wait(.5); face(b); if o.stop == "table" then return end
    tool("Escaner"); use(2); wait(1); stand(RX - 1.2, RZ + 1.35, RX - 1.2, 1.15, RZ + 2.6); wait(o.stop == "scan" and 1 or 1.8); if o.stop == "scan" then return end
    face(b)
    if d.extra or o.open or d == DAY.boxes[1] or d.choice == "tape" then tool("Cuter"); use(2); wait(1); release_tool(); face(b); hands_act("open", "Caja_Abrir", .5, 2.6, .55); box_open(b, true); wait(1); if o.stop == "open" then return end
      for _, t in ipairs({table.unpack(b.things)}) do if not t.listed or o.open or d == DAY.boxes[1] then grab(t); wait(.9); if o.stop == "thing" then return end; look_at(t); if o.stop == "inspect" then return end; E.held = held; wait(.5)
        put_down(t, {RX - .2, .91 - t.low, RZ - .9}, 20); wait(.6); if t.listed then put_inside(t, b) end end end
      box_open(b, false); wait(1.1); tool("Pistola_Cinta"); use(2); wait(1.3) end
    face(b)
    if d.order == "WET" then tool("Atomizador"); for _ = 1, 40 do if box_state(b) == "WET" then break end; use(4) end elseif d.order == "BURNT" then tool("Soplete"); for i = 1, 60 do if box_state(b) == "BURNT" then break end; use(3); if o.stop == "burning" and i == 10 then E.time_scale(0.01, 2); return end end
    elseif d.order == "CRUSHED" then tool("Mazo_Goma"); local q = b.at; stand(q[1], q[3] + .8, q[1], q[2] + b.dims[2], q[3]); for _ = 1, 9 do if box_state(b) == "CRUSHED" then break end; use(2); wait(.8) end end
    E.log("TEST " .. d.code .. " " .. box_state(b) .. " order " .. d.order); wait(.3); if o.stop == "work" then return end
    release_tool(); grab(b); wait(.7); place(b, SPOTS.belt); local n = N.sent; stand(RX + 1.9, RZ + .5, RX + 2.3, 1.1, RZ - .4); send(); if o.stop == "lever" then wait(.45); E.time_scale(0.01, 1); return end; until_(function() return N.sent > n end, 20, "sending"); if o.stop == "ticket" then wait(1); return end
    local r = N.results[#N.results]; E.log("TEST " .. r.code .. " ok=" .. tostring(r.ok) .. " " .. table.concat(r.why, " ") .. " good=" .. N.good .. " bad=" .. N.bad)
    ::continue::
  end
  if N.over then until_(function() for _, b in ipairs(items) do if b.kind == "box" and b.data.mine and b.at then return true end end end, 40, "my box"); wait(1)
    for _, b in ipairs(items) do if b.kind == "box" and b.data.mine then face(b); grab(b); wait(.8); if o.stop == "mine" then look_at(b, 0); return end
      place(b, SPOTS.scale); face(b); wait(2); grab(b); wait(.7); stand(RX - 1.9, RZ - .1, SPOTS.shelf[1], SPOTS.shelf[2] + .05, SPOTS.shelf[3]); local q = aim_place(b); E.log("TEST shelf " .. tostring(q and q[2])); put_down(b, {SPOTS.shelf[1], SPOTS.shelf[2], SPOTS.shelf[3]}, 0); wait(.5); stand(RX - 1.9, RZ + .1, SPOTS.shelf[1], 1.6, SPOTS.shelf[3]); if o.stop == "shelf" then wait(3); return end end end
    until_(function() return S.mode == "report" end, 60, "report"); E.log("TEST report bad=" .. N.bad) end
end
