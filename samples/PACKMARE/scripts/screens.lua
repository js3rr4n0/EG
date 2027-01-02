-- What is read: on the computer, on the labels, on the screen and in the menus.
local FONT = "fonts/SpecialElite.ttf"
local PAPER, INK, CRT, DIM = {.83, .78, .66, 1}, {.1, .085, .07, 1}, {.5, 1, .62, 1}, {.5, 1, .62, .8}
local WHITE = {.92, .88, .78, 1}
function toast(t, s) S.toast = {t = t, left = s or 3} end
function aim(k) if N.goal == k then return end; N.goal = k; S.goal_t = 0 end
function say_sub(k, s) S.sub = {t = T(k), left = s} end
local function bars(x, y, w, h, code, c) local r = 7; for i = 1, #code do r = (r * 31 + code:byte(i)) % 9973 end; local p = x; while p < x + w do r = (r * 73 + 19) % 9973; local b = 2 + r % 5; ui.rect(p, y, math.min(b, x + w - p), h, c); p = p + b + 2 + (r // 7) % 5 end end

local function fit(size, words, width) local w = ui.measure(size, words, FONT); return w > width and size * width / w or size end
-- a sheet of paper on the table: shadow, edge and the stains of the plant
local function sheet(x, y, w, h, a)
  ui.rect(x + 12, y + 16, w, h, {0, 0, 0, .45 * a}, 3); ui.rect(x, y, w, h, {PAPER[1] * a, PAPER[2] * a, PAPER[3] * a, 1}, 2)
  ui.image("textures/Calcomanias/T_Calco_Humedad_Muro_Albedo.png", x + w * .42, y, w * .58, h, {1, 1, 1, .11 * a}); ui.image("textures/Calcomanias/T_Calco_Mancha_Tinta_Albedo.png", x + w * .06, y + h * .74, w * .2, w * .2, {1, 1, 1, .1 * a})
  ui.gradient(x, y + h * .8, w, h * .2, {.2, .14, .08, 0}, {.2, .14, .08, .16 * a}); ui.rect(x, y, w, h, {.3, .24, .16, .5 * a}, 2, 2)
end

-- the label of a box, what somebody wrote by hand, and the order that the scanner prints on it
function draw_label(b)
  if b.dirty == true then b.dirty = 3 end      -- drawn again for a few frames: new letters reach the graphics card one frame late
  local d = b.data; local w = d[LANG]; local name = "label" .. b.name
  ui.canvas(name, 512, 704, {0, 0, 0, 0})
  ui.rect(0, 172, 512, 340, d.mine and {.07, .065, .06, 1} or {.8, .78, .72, 1}); local ink = d.mine and PAPER or INK
  ui.text(20, 182, 24, "KESTREL-VANE", ink, FONT); ui.text(492, 182, 26, d.code, ink, FONT, "right"); ui.line(18, 214, 494, 214, ink, 3)
  ui.text(20, 220, 18, T("l_from"), ink, FONT); ui.text(20, 238, fit(26, w.from, 470), w.from, ink, FONT)
  ui.text(20, 270, 18, T("l_to"), ink, FONT); ui.text(20, 288, fit(40, w.to, 470), w.to, ink, FONT); ui.text(20, 332, fit(28, w.city, 470), w.city, ink, FONT)
  ui.line(18, 370, 494, 370, ink, 2); ui.text(20, 378, 18, T("l_weight"), ink, FONT); ui.text(20, 404, 72, string.format("%.1f kg", d.weight), ink, FONT); bars(330, 384, 164, 112, d.code, ink)
  if b.scanned then ui.rect(0, 0, 512, 164, {.8, .78, .71, 1}); ui.rect(6, 6, 500, 152, {.1, .08, .07, 1}, 0, 4); ui.text(256, 18, 30, T("l_must"), INK, FONT, "center"); local z = fit(78, T(d.order), 466); ui.text(256, 62 + (78 - z) / 2, z, T(d.order), d.order == "INTACT" and {.1, .3, .15, 1} or {.6, .08, .05, 1}, FONT, "center") end
  if d.note then for k = 0, 1 do ui.text(256 + k * 1.5, 522, 84, d.note[LANG], {.05, .06, .26, 1}, "fonts/Caveat.ttf", "center") end end
  ui.canvas()
  local m = b.dims; local lw = math.min(.25, m[1] * .68)
  if not b.labelled then b.labelled = true
    E.stick(b.id, "canvas:" .. name, 0, m[2] * (d.note and .38 or .5), m[3] / 2, "front", lw, lw * .664, .2727, .7557)
    if d.note then E.stick(b.id, "canvas:" .. name, .01, m[2] * .8, m[3] / 2, "front", lw, lw * .36, 0, .2614) end
  end
  if b.scanned and not b.ordered then b.ordered = true; E.stick(b.id, "canvas:" .. name, 0, m[2], m[3] * .22, "top", lw, lw * .32, .767, 1); play("Etiqueta_Pegar", .5, b.id) end
  b.dirty = b.dirty > 1 and b.dirty - 1 or false
end
local crt_key, crt_left
function draw_crt()
  local b = N and N.screen; local blink = math.floor(E.time() * 2) % 2 == 0
  local key = (b and b.data.code or "") .. tostring(blink) .. (N and N.good .. "/" .. tostring(N.claim ~= nil) or "") .. S.mode; if key == crt_key and (crt_left or 0) <= 0 then return end; if key ~= crt_key then crt_left = 3 end; crt_key = key; crt_left = crt_left - 1
  ui.canvas("crt", 640, 480, {.008, .03, .014, 1})
  for y = 0, 480, 4 do ui.rect(0, y, 640, 1, {0, 0, 0, .35}) end
  if N and N.claim then if blink then ui.rect(30, 110, 580, 260, CRT) end; ui.text(320, 138, 52, (T("r_claim"):gsub("{c}", N.want and N.want.data.code or "")), blink and {0, .05, .02, 1} or CRT, FONT, "center")
  elseif b then
    local d = b.data; local w = d[LANG]
    ui.text(36, 34, 32, T("r_title"), CRT, FONT); ui.text(604, 34, 32, d.code, CRT, FONT, "right"); ui.line(36, 74, 604, 74, CRT, 2)
    if d.mine then ui.text(320, 110, 30, w.to, CRT, FONT, "center"); ui.text(320, 165, 40, T("r_mine"), CRT, FONT, "center")
    else
      ui.text(36, 84, 25, T("r_to"), DIM, FONT); ui.text(36, 110, fit(34, w.to, 560), w.to, CRT, FONT); ui.text(36, 150, 25, T("r_city"), DIM, FONT); ui.text(36, 176, fit(34, w.city, 560), w.city, CRT, FONT)
      ui.text(36, 218, 25, T("r_goods"), DIM, FONT); ui.text(36, 244, fit(30, w.goods, 410), w.goods, CRT, FONT); ui.text(604, 218, 25, T("r_weight"), DIM, FONT, "right"); ui.text(604, 244, 36, string.format("%.1f kg", d.weight), CRT, FONT, "right")
    end
    ui.text(36, 300, 26, T("r_state"), DIM, FONT); ui.rect(36, 340, 568, 92, CRT); ui.text(320, 350, 72, T(d.order), {0, .05, .02, 1}, FONT, "center")
  else ui.text(320, 190, 44, T("r_wait") .. (blink and " _" or "  "), CRT, FONT, "center") end
  if N then ui.text(604, 442, 28, T("r_quota") .. " " .. N.good .. "/" .. DAY.quota, DIM, FONT, "right") end
  ui.canvas()
  if not S.crt then S.crt = true; E.skin_part(E.find("R01.Monitor_CRT"), "Monitor_CRT_Raiz_pantalla", "canvas:crt", 1.5) end
end

-- the notes that the inspector before you left: a big number and a few words, by hand
local noted = 0
function draw_notes()
  if noted > 3 or not S.notes then return end; noted = noted + 1; local pen, hand_ = {.07, .09, .3, 1}, "fonts/Caveat.ttf"
  for i, n in ipairs(S.notes) do
    local a, b, c = (T("note" .. i) .. "|"):match("^(.-)|(.-)|(.*)$"); local w, h = 512, math.floor(512 * n.h / n.w); ui.canvas("nota" .. i, w, h, {.80, .74, .55, 1})
    ui.gradient(0, 0, w, h * .3, {.3, .2, .08, .22}, {.3, .2, .08, 0}); ui.gradient(0, h * .8, w, h * .2, {.3, .2, .08, 0}, {.3, .2, .08, .25}); for k = 1, 8 do ui.line(0, h * k / 8.5, w, h * k / 8.5, {.25, .35, .5, .16}, 2) end
    if i < 6 then local two = b:find("\n"); local y, r = h * (two and .26 or .34), h * (two and .19 or .25); ui.circle(256, y, r, pen, 9); ui.text(256, y - r * .88, r * 1.68, a, pen, hand_, "center"); ui.text(256, h * (two and .47 or .66), two and h * .19 or h * .27, b, pen, hand_, "center")
    elseif i == 6 then ui.text(256, 40, 84, a, {.5, .05, .04, 1}, hand_, "center"); ui.line(40, 130, 472, 138, {.5, .05, .04, 1}, 6); ui.text(256, 170, 74, b, pen, hand_, "center")
    else ui.text(40, 26, 70, a, pen, hand_); ui.text(40, 118, 56, b, pen, hand_); ui.text(256, h - 104, 66, (c:gsub("|", "")), {.5, .05, .04, 1}, hand_, "center"); ui.line(60, h - 24, 452, h - 30, {.5, .05, .04, 1}, 5) end
    ui.canvas(); if noted == 1 then E.stick(n.id, "canvas:nota" .. i, 0, 0, .5, "front", 1, 1, 0, 1) end
  end
end

-- the dial of the scale: 0 to 10 kg, and the exact weight in the little window
local dial_key, dial_left
function draw_dial()
  local kg = N and N.kg or 0; local key = math.floor(kg * 50 + .5); if key ~= dial_key then dial_key, dial_left = key, 3 end; if dial_left <= 0 then return end; dial_left = dial_left - 1
  local function hand_at(v, r0, r1, c, w) local a = math.rad(-225 + clamp(v, 0, 10.6) * 27); ui.line(256 + math.cos(a) * r0, 256 + math.sin(a) * r0, 256 + math.cos(a) * r1, 256 + math.sin(a) * r1, c, w) end
  ui.canvas("dial", 512, 512, {.86, .83, .72, 1})
  ui.circle(256, 256, 250, {.3, .26, .2, 1}, 6)
  for i = 0, 100 do hand_at(i / 10, i % 10 == 0 and 196 or i % 5 == 0 and 210 or 220, 238, INK, i % 10 == 0 and 6 or 2) end
  for i = 1, 9 do local a = math.rad(-225 + i * 27); ui.text(256 + math.cos(a) * 158, 256 + math.sin(a) * 158 - 26, 52, tostring(i), INK, FONT, "center") end
  ui.rect(134, 328, 244, 96, {.12, .11, .09, 1}, 8); ui.text(256, 344, 66, string.format("%.1f kg", kg), {.98, .93, .78, 1}, FONT, "center")
  hand_at(kg, -46, 206, {.7, .08, .05, 1}, 9); ui.circle(256, 256, 20, INK)
  ui.canvas()
  if not S.dial then S.dial = true; E.skin_part(E.find("Bascula"), "Bascula_Vidrio", "canvas:dial", 0) end
end

-- ------------------------------------------------------------------------- the HUD ---
local function plate(x, y, w, h, a) ui.rect(x, y, w, h, {.05, .045, .04, .74 * a}, 7) end
-- on a phone every hint is a button under the right thumb: {from the right edge, from the bottom, radius}. A finger on it can also look around
local PADS = {Mouse1 = {190, 430, 98}, E = {395, 250, 92}, F = {190, 205, 80}, Mouse2 = {420, 500, 78}, Q = {600, 160, 68}, D = {395, 250, 92}}
local pads = {}
local function pad_of(k) return k == T("click") and "Mouse1" or k == T("rclick") and "Mouse2" or PADS[k] and k end
function touch_draw(W)
  if not PHONE then return end
  if S.mode == "play" and not S.jump then
    pads.Escape = {"II", 84, 1080 - 330, 44}; if not (hand and S.inspect > 0) and not N.wheel then pads.C = {T("t_crouch"), W - 110, 110, 56} end
    for k, b in pairs(pads) do local x, y, r = W - b[2], 1080 - b[3], b[4]; local on = ui.touch(k, x - r, y - r, r * 2, r * 2, (k == "Mouse2" or k == "C") and "toggle" or ""); local words = b[1]; local size = math.min(31, 31 * (r * 1.72) / ui.measure(31, words, FONT)); local room = r * 1.6; if size < 25 and words:find(" ") then size = 25 end; if not words:find(" ") then room = 0 end; local _, high = ui.measure(size, words, FONT, room)
      ui.circle(x, y, r, on and {.95, .88, .7, .4} or {.05, .045, .04, .55}); ui.circle(x, y, r, {.95, .9, .76, on and 1 or .6}, 3); ui.text(x, y - high * .5, size, words, {1, .97, .88, 1}, FONT, "center", room) end
  end
  pads = {}
end
local function key_hint(x, y, k, s, a)
  if PHONE then local id = pad_of(k); if id then if not pads[id] then local p = PADS[id]; pads[id] = {s, p[1], p[2], p[3]} end; return 0 end; if k == T("mouse") then s = T(N.wheel and "t_wheel" or "t_turn") end; local w = ui.measure(28, s, FONT); plate(x - w / 2 - 16, y - 6, w + 32, 46, a); ui.text(x, y + 2, 28, s, {.96, .93, .85, a}, FONT, "center"); return w end
  local w = ui.measure(25, s, FONT); local kw = math.max(36, ui.measure(21, k, FONT) + 18); local x0 = x - (w + kw + 12) / 2
  plate(x0 - 8, y - 5, w + kw + 32, 44, a); ui.rect(x0, y, kw, 34, {.92, .88, .78, .95 * a}, 5); ui.text(x0 + kw / 2, y + 7, 21, k, {.08, .07, .06, a}, FONT, "center")
  ui.text(x0 + kw + 13, y + 5, 25, s, {.96, .93, .85, a}, FONT); return w + kw + 32
end
local function row_of_hints(W, y, list, a) local total = 0; for _, l in ipairs(list) do l.w = ui.measure(25, l[2], FONT) + math.max(36, ui.measure(21, l[1], FONT) + 18) + 44; total = total + l.w end; local x = W / 2 - total / 2; for _, l in ipairs(list) do key_hint(x + l.w / 2, y, l[1], l[2], a); x = x + l.w end end
function draw_hud(W)
  local L = S.look
  if S.place and hand then     -- where it will stand
    local it, p = hand, S.place.p; local w, d = it.dims and it.dims[1] or it.size[1], it.dims and it.dims[3] or it.size[3]; local low = it.low or 0
    if math.abs((S.place.yaw or 0) % 180) == 90 then w, d = d, w end
    local pts = {}; for i, c in ipairs({{-1, -1}, {1, -1}, {1, 1}, {-1, 1}}) do local x, y = E.on_screen(p[1] + c[1] * w / 2, p[2] + low + .004, p[3] + c[2] * d / 2, W); pts[i] = x and {x, y} end
    if #pts == 4 then for i = 1, 4 do local a, b = pts[i], pts[i % 4 + 1]; for _, e in ipairs({{a, b}, {b, a}}) do ui.line(e[1][1], e[1][2], mix(e[1][1], e[2][1], .28), mix(e[1][2], e[2][2], .28), {.95, .9, .75, .85}, 2.5) end end end
  end
  if S.mode ~= "play" then return end
  if S.inspect > 0 and hand then
    local a = smooth(S.inspect); ui.gradient(0, 640, W, 440, {0, 0, 0, 0}, {0, 0, 0, .9 * a}); ui.gradient(0, 0, W, 300, {0, 0, 0, .6 * a}, {0, 0, 0, 0})
    local u = use_of(hand); local hints = {{T("mouse"), T("v_turn")}}; if u then table.insert(hints, 1, {T("click"), T(u[3])}) end; if PHONE then hints[#hints + 1] = {T("rclick"), T("t_back")} end
    if hand.label then ui.text(W / 2, 838, 42, hand.label, {.95, .9, .78, a}, FONT, "center") end
    if hand.clue and hand.told then hand.told_t = (hand.told_t or 0) + 1 / math.max(S.fps or 60, 10); ui.text(W / 2, 900, 29, hand.clue, {.88, .85, .76, a * smooth((hand.told_t - .5) / .8)}, FONT, "center", 1200) end
    row_of_hints(W, 1010, hints, a); return
  end
  ui.circle(W / 2, 540, L and 4 or 2.5, {1, 1, 1, L and .95 or .45})
  if L and L.lines and not N.pulling then local x, y = E.on_screen(L.p[1], L.p[2], L.p[3], W); x, y = clamp(x or W / 2, W / 2 - 420, W / 2 + 420), clamp(y or 600, 420, 840) + 34
    if L.note then local w = ui.measure(25, L.note, FONT); plate(x - w / 2 - 14, y - 6, w + 28, 40, 1); ui.text(x, y, 25, L.note, {.96, .8, .62, 1}, FONT, "center"); y = y + 46 end
    if L.name then local w = ui.measure(26, L.name, FONT); plate(x - w / 2 - 14, y - 8, w + 28, 40, 1); ui.text(x, y - 1, 26, L.name, {.96, .92, .8, 1}, FONT, "center"); y = y + 46 end
    if not (hand and hand.kind ~= "tool") then for _, l in ipairs(L.lines) do key_hint(x, y, l[1], l[2], 1); y = y + 48 end end end
  if L and L.bar_text then ui.text(W / 2, 628, 23, L.bar_text, {.96, .93, .83, 1}, FONT, "center") end
  if L and L.bar then ui.rect(W / 2 - 110, 660, 220, 8, {0, 0, 0, .6}, 4); ui.rect(W / 2 - 110, 660, 220 * clamp(L.bar, 0, 1), 8, {.95, .9, .75, 1}, 4) end
  if hand and hand.kind ~= "tool" and hand.held and not N.wheel then     -- what the hands can do with it: below, so nothing covers it
    local list = {{T("rclick"), T("turnh")}, {"Q", T("letgo")}}; if L and L.lines and L.lines[1] then table.insert(list, 1, L.lines[1]) end; row_of_hints(W, 1020, list, .9) end
  if hand and hand.kind == "tool" and not N.wheel then key_hint(W - 190, 1020, "Q", T("drop"), .7) end
  if N.wheel then draw_wheel(W) end
  local gp, gn = nil, nil; if (N.sent == 0 or N.goal == "o_claim") and not N.wheel and N.peek ~= true then gp, gn = goal_place() end      -- the first time, a mark over the next place
  if gp then
    local x, y = E.on_screen(gp[1], gp[2], gp[3], W); local red = gn == "!"; local c = red and {.95, .25, .15} or {.95, .88, .68}; local bob = math.sin(E.time() * 3.2) * 6
    if x and x > 60 and x < W - 60 and y > 60 and y < 1000 then ui.circle(x, y + bob - 34, 23, {.05, .045, .04, .82}); ui.circle(x, y + bob - 34, 23, {c[1], c[2], c[3], .95}, 2.5); ui.text(x, y + bob - 50, 30, tostring(gn), {c[1], c[2], c[3], 1}, FONT, "center"); ui.line(x - 8, y + bob - 4, x, y + bob + 6, {c[1], c[2], c[3], .95}, 3.5); ui.line(x + 8, y + bob - 4, x, y + bob + 6, {c[1], c[2], c[3], .95}, 3.5)
    else side_arrow(W, gp, c, red and nil) end
  end
  if S.caption then local a = clamp(S.caption.left * 2, 0, 1); local w = ui.measure(28, S.caption.t, FONT); local x, y = E.on_screen(S.caption.at[1], S.caption.at[2], S.caption.at[3], W); local cx = W / 2; if not (x and x > 200 and x < W - 200) then cx = side_arrow(W, S.caption.at, {.95, .25, .15}, w, a) end
    plate(cx - w / 2 - 20, 400, w + 40, 50, a); ui.text(cx, 410, 28, S.caption.t, S.caption.soft and {.9, .86, .74, a * .9} or {.98, .55, .42, a}, FONT, "center") end
  if N.goal and N.peek ~= true then S.goal_t = (S.goal_t or 0); local quota = N.goal == "o_quota"; local a = S.goal_t < .6 and S.goal_t / .6 or quota and .8 or 1; local words = quota and T("o_quota") .. "  " .. N.good .. " / " .. DAY.quota or T(N.goal)
    local w = ui.measure(28, words, FONT); plate(44, 48, w + 52, 54, a * .8); ui.rect(56, 57, 3, 36, {.9, .84, .68, .9 * a}); ui.text(74, 61, 28, words, {.96, .93, .83, a}, FONT) end
  if N.side and not N.hunt then local y = N.goal and N.peek ~= true and 112 or 48; local words = T(N.side[1]); local w = ui.measure(26, words, FONT); plate(44, y, w + 52, 50, .8); ui.rect(56, y + 9, 3, 32, {.9, .3, .2, .9}); ui.text(74, y + 12, 26, words, {.98, .74, .62, 1}, FONT) end      -- something got away
  if S.ticket then
    local t, r = S.ticket.t, S.ticket.r; local x = W - 440 * out(t / .45) * (t > 5 and 1 - smooth((t - 5) / .5) or 1); local y = 226; local hs = {}; for i, w in ipairs(r.why) do local _, hh = ui.measure(21, w, FONT, 360); hs[i] = hh end; local h = 138; for _, v in ipairs(hs) do h = h + v + 10 end
    ui.rect(x + 8, 128, 420, h, {0, 0, 0, .4}); ui.rect(x, 120, 420, h, {.9, .87, .79, 1}); for i = 0, 420, 16 do ui.circle(x + i, 120 + h, 5, {.9, .87, .79, 1}) end
    ui.text(x + 26, 136, 24, r.code, INK, FONT); if not r.ok then ui.text(x + 394, 136, 24, T("plus"), {.65, .08, .05, 1}, FONT, "right") end; ui.text(x + 26, 174, 42, T(r.ok and "ok" or "bad"), r.ok and {.1, .32, .15, 1} or {.65, .08, .05, 1}, FONT)
    y = 232; for i, s in ipairs(r.why) do ui.text(x + 26, y, 21, s, INK, FONT, "left", 360); y = y + hs[i] + 10 end
  end
end
-- which way to turn to see a place that is not on the screen
function side_arrow(W, p, c, words, a)
  local cx, _, cz = E.camera(); local fx, _, fz = E.forward(); local right = (p[1] - cx) * -fz + (p[3] - cz) * fx > 0; local x = right and W - 64 or 64; local d = right and 1 or -1; a = a or 1; local k = math.sin(E.time() * 6) * 5
  for i = 0, 1 do local q = x + (i * 20 - 20 + k) * d; ui.line(q - 9 * d, 405, q + 9 * d, 425, {c[1], c[2], c[3], a * (.5 + .5 * i)}, 6); ui.line(q - 9 * d, 445, q + 9 * d, 425, {c[1], c[2], c[3], a * (.5 + .5 * i)}, 6) end
  return words and (right and W - 120 - words / 2 or 120 + words / 2) or x
end
-- the wheel of the red door: how far it is, the three bolts and what to do
function draw_wheel(W)
  local w = N.wheel; local x, y, r = W / 2 + 470, 560, 84; if N.peek ~= true then
    ui.circle(x, y, r, {0, 0, 0, .55}); ui.circle(x, y, r, {.9, .84, .68, .35}, 5)
    local n = math.floor(54 * (N.seal or 0)); for i = 0, n - 1 do local a0, a1 = math.rad(-90 + i * 360 / 54), math.rad(-90 + (i + 1.15) * 360 / 54); ui.line(x + math.cos(a0) * r, y + math.sin(a0) * r, x + math.cos(a1) * r, y + math.sin(a1) * r, {.95, .88, .68, 1}, 7) end
    for i = 1, 3 do local on = w.bolts >= i; ui.rect(x - 50 + (i - 1) * 36, y - 9, 28, 18, on and {.95, .88, .68, 1} or {.9, .84, .68, .22}, 4) end; ui.text(x, y + 18, 19, T("w_bolts"), {.9, .86, .75, .8}, FONT, "center")
    local a = E.time() * 3; ui.circle(x + math.cos(a) * (r + 20), y + math.sin(a) * (r + 20), 6, {1, .95, .8, .9})
  end
  if N.peek == true or (w.hold or 0) > 0 then local k = .75 + .25 * math.sin(E.time() * 16); ui.text(W / 2, 846, 60, T("w_hold"), {.98, .35, .22, k}, FONT, "center"); key_hint(W / 2, 940, T("click"), T("w_hold"), 1)
  else key_hint(W / 2, 940, T("mouse"), T("w_turn"), 1); row_of_hints(W, 1000, {{"D", T("w_key")}, {"Q", T("w_leave")}}, .7) end
end
function draw_words(W)
  if S.toast and S.inspect < .1 then local a = clamp(S.toast.left * 2, 0, 1); local w = ui.measure(32, S.toast.t, FONT); plate(W / 2 - w / 2 - 22, 232, w + 44, 58, a); ui.text(W / 2, 244, 32, S.toast.t, {.97, .93, .8, a}, FONT, "center") end
  if S.sub then local a = clamp(S.sub.left * 2, 0, 1); local w, h = ui.measure(27, S.sub.t, FONT, 1100); plate(W / 2 - w / 2 - 24, 984 - h, w + 48, h + 26, a); ui.text(W / 2, 996 - h, 27, S.sub.t, {.94, .93, .9, a}, FONT, "center", 1100) end
end

-- ------------------------------------------------------------------------- menus ---
function menu(x, y, list, c, size)
  local mx, my = ui.mouse(); if S.no_input then mx, my = -1e6, -1e6 end; S.hot = S.hot or {}
  if S.sel > #list then S.sel = 1 end; local step, reach = 1.85, 10; if PHONE then size = size * 1.25; step, reach = 1.78, size * .38 end      -- a finger is bigger than an arrow
  for i, it in ipairs(list) do
    local yy = y + (i - 1) * size * step; local w = ui.measure(size, it[1], FONT)
    if mx > x - 20 and mx < x + w + 60 and my > yy - reach and my < yy + size + reach then if S.sel ~= i then S.sel = i; play("Tecla_1", .25) end; if ui.clicked() then play("Tecla_2", .6); it[2](); return end end
    S.hot[i] = near(S.hot[i] or 0, S.sel == i and 1 or 0, 14, 1 / 60); local k = S.hot[i]
    ui.rect(x - 22, yy + 2, 4, size * .8 * k, {c[1], c[2], c[3], k}); ui.text(x + 10 * k, yy, size, it[1], {c[1], c[2], c[3], .5 + .5 * k}, FONT)
  end
  if S.no_input then return end
  if E.pressed("Down") then S.sel = S.sel % #list + 1; play("Tecla_1", .25) elseif E.pressed("Up") then S.sel = (S.sel - 2) % #list + 1; play("Tecla_1", .25) elseif E.pressed("Enter") then play("Tecla_2", .6); list[clamp(S.sel, 1, #list)][2]() end
end
function draw_title(W)
  S.flick = near(S.flick or 1, S.ghost_on and .35 or 1, 30, 1 / 60)
  ui.gradient(0, 0, W, 1080, {0, 0, 0, 0}, {0, 0, 0, .55}); ui.gradient(0, 420, W, 660, {0, 0, 0, 0}, {0, 0, 0, .35})
  ui.text(138, 560, 148, "PACKMARE", {.93, .88, .75, S.flick}, FONT); ui.text(146, 716, 27, T("sub"), {.93, .88, .75, .85}, FONT)
  local m = {}; if S.saved then m[1] = {T("continue"), function() begin(S.saved) end} end
  m[#m + 1] = {T("new"), function() S.mode, S.sign, S.t = "contract", 0, 0 end}; m[#m + 1] = {T("options"), E.settings}; m[#m + 1] = {T("quit"), E.quit}
  menu(150, 800, m, {.95, .9, .78}, 34)
end
function draw_contract(W, dt)
  ui.rect(0, 0, W, 1080, {.02, .018, .016, 1}); S.t = S.t + dt; local a = smooth(S.t / 1.2); local x = W / 2 - 430
  sheet(x, 56 + (1 - a) * 30, 860, 968, a); if a < .98 then return end
  ui.text(x + 70, 112, 40, T("c1"), INK, FONT); ui.text(x + 70, 168, 25, T("c2"), {.35, .28, .22, 1}, FONT); ui.line(x + 70, 212, x + 790, 212, INK, 2)
  local full = T("c3"); local n = math.max(0, math.floor((S.t - 1.2) * 60)); if E.pressed("Space") or ui.clicked() then S.t = S.t + 20 end
  local cut = n; while cut < #full and full:byte(cut + 1) and full:byte(cut + 1) >= 128 and full:byte(cut + 1) < 192 do cut = cut + 1 end
  ui.text(x + 70, 240, 27, full:sub(1, cut), INK, FONT, "left", 720); if n < #full and n % 5 == 0 and n ~= S.typed then S.typed = n; play("Tecla_1", .1) end
  if n >= #full then
    ui.line(x + 430, 930, x + 790, 930, INK, 2); if PHONE then ui.touch("E", x + 400, 830, 420, 170) end; ui.text(x + (PHONE and 790 or 430), 942, 23, T(PHONE and "t_sign" or "sign"), {.35, .28, .22, .7 + .3 * math.sin(E.time() * 4)}, FONT, PHONE and "right" or "left")
    if E.key("E") then S.sign = S.sign + dt / 1.5 else S.sign = math.max(0, S.sign - dt) end
    local px, py; for i = 0, math.floor(clamp(S.sign, 0, 1) * 90) do local u = i / 90; local qx, qy = x + 455 + u * 290, 902 + math.sin(u * 34) * 24 * (1 - u * .6) * (.4 + .6 * math.sin(u * 7 + 1)) - u * 8; if px then ui.line(px, py, qx, qy, {.08, .1, .3, 1}, 3.5) end; px, py = qx, qy end
    if S.sign >= 1 then play("Sello_Estampar", .9); S.fade = 1; intro() end
  end
end
function draw_pause(W)
  ui.rect(0, 0, W, 1080, {0, 0, 0, .7}); local x = W / 2 - 700; sheet(x, 70, 1400, 940, 1); ui.rect(x, 70, 1400, 9, {.45, .32, .2, 1})
  ui.text(x + 70, 116, 44, T("pause"), INK, FONT); ui.line(x + 70, 178, x + 1330, 178, INK, 2); ui.text(x + 70, 206, 27, T("rules"), INK, FONT, "left", 820)
  ui.line(x + 70, 796, x + 1330, 796, {INK[1], INK[2], INK[3], .4}, 1.5)
  for i, k in ipairs(TEXT[LANG][PHONE and "keys_touch" or "keys"]) do local cx, cy = x + 70 + ((i - 1) % 2) * 640, 816 + ((i - 1) // 2) * 44; local w = math.max(40, ui.measure(21, k[1], FONT) + 20); ui.rect(cx, cy, w, 34, {INK[1], INK[2], INK[3], .9}, 5); ui.text(cx + w / 2, cy + 7, 21, k[1], PAPER, FONT, "center"); ui.text(cx + 130, cy + 5, 25, k[2], INK, FONT) end
  menu(x + 980, 226, {{T("resume"), resume}, {T("options"), E.settings}, {T("restart"), function() E.delete_save("packmare"); intro() end}, {T("menu"), to_title}}, {INK[1], INK[2], INK[3]}, 28)
end
function draw_dead(W)      -- the label somebody printed in the meantime
  ui.rect(0, 0, W, 1080, {0, 0, 0, 1}); local x = W / 2 - 400
  ui.rect(x, 210, 800, 400, {.86, .84, .78, 1}, 3); ui.text(x + 40, 236, 34, "KESTREL-VANE", INK, FONT); ui.text(x + 760, 236, 34, "KV-0313", INK, FONT, "right"); ui.line(x + 36, 286, x + 764, 286, INK, 3)
  ui.text(W / 2, 318, fit(66, T("dead3"), 720), T("dead3"), {.62, .07, .05, 1}, FONT, "center"); ui.text(W / 2, 414, 29, T("dead2"), INK, FONT, "center", 700); bars(x + 40, 506, 720, 74, "KV-0313 KV-0313", INK)
  local m = {{T("retry"), function() local s = E.load("packmare"); if s then begin(s) else intro() end end}, {T("menu"), to_title}}; local w = ui.measure(34, m[1][1], FONT); menu(W / 2 - w / 2, 720, m, {.95, .9, .78}, 34)
end
function draw_report(W)
  S.rt = (S.rt or 0) + 1 / math.max(S.fps or 60, 10); local t = S.rt; local a = smooth(t / .8)
  local x, top, h = W / 2 - 760, 70 + (1 - a) * 24, 940
  ui.rect(0, 0, W, 1080, {.02, .018, .016, 1}); sheet(x, top, 1520, h, a); if a < .98 then return end
  ui.text(x + 70, top + 44, 50, T("end"), INK, FONT); ui.text(x + 1450, top + 58, 32, T("e_disc") .. ": " .. N.bad, N.bad > 0 and {.6, .08, .05, 1} or INK, FONT, "right"); ui.line(x + 70, top + 118, x + 1450, top + 118, INK, 2)
  local y = top + 146; local n = #N.results; local from = math.max(1, n - 13); local step = n > 11 and 40 or 48; local shown = math.floor((t - .9) / .16)
  for i = from, n do if i - from < shown then local r = N.results[i]
    if (S.rn or 0) < i then S.rn = i; play("Tecla_1", .25) end
    ui.text(x + 70, y, 27, r.code, INK, FONT); ui.text(x + 236, y, 27, T(r.state), INK, FONT); ui.text(x + 716, y, 27, T(r.ok and "ok" or "bad"), r.ok and {.1, .32, .15, 1} or {.65, .08, .05, 1}, FONT, "right"); y = y + step end end
  local late = t - 1.2 - (n - from + 1) * .16; if late < 0 then return end
  ui.line(x + 762, top + 146, x + 762, top + 730, {INK[1], INK[2], INK[3], .35}, 1.5); ui.text(x + 806, top + 144, 32, T("e_after"), INK, FONT); y = top + 204
  for i, k in ipairs({{"jar", "KV-0413"}, {"doll", "KV-0414"}, {"letter", "KV-0415"}}) do if N.after[k[1]] and late > i * 1.1 then local c = smooth((late - i * 1.1) / .8)
    ui.text(x + 806, y, 24, k[2], {.5, .1, .06, c}, FONT); y = y + 34 + ui.text(x + 806, y + 32, 28, T("a_" .. k[1] .. "_" .. N.after[k[1]]), {.2, .16, .13, c}, FONT, "left", 640) + 34 end end
  if late > 4.6 then ui.text(x + 70, top + 778, 36, (T("e_left"):gsub("{n}", tostring(6 + N.bad))), {.55, .1, .06, 1}, FONT); ui.text(x + 70, top + 836, 24, (T("e_next"):gsub("{n}", tostring(DAY.quotas[2]))), {.35, .28, .22, 1}, FONT); menu(x + 1210, top + 826, {{T("menu"), to_title}}, {INK[1], INK[2], INK[3]}, 30) end
end
function draw_jump(W)
  ui.rect(60, 130, 620, 760, {0, 0, 0, .88}, 6); ui.text(90, 150, 26, T("jump"), CRT, FONT); local m = {}
  for i, b in ipairs(DAY.boxes) do m[i] = {b.code .. "  " .. T(b.order), function() begin{i = i - 1, made = i - 1, sent = i - 1, good = i - 1, bad = 0, results = {}, after = {}, claimed = i > 5, hunted = i > 4, taught = {INTACT = i > 1, WET = true, BURNT = true, CRUSHED = true, heavy = i > 3}, test = true} end} end
  m[#m + 1] = {T("o_claim"), function() S.jump = false; E.free_mouse(false); N.test = true; local b = on_belt(); if b then claim_start(b) end end}; m[#m + 1] = {T("end"), function() S.jump = false; E.free_mouse(false); N.over, N.test = true, true; run(ending) end}
  menu(100, 200, m, {.5, 1, .62}, 22)
end
