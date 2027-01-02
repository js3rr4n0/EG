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
local function key_hint(x, y, k, s, a)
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
    local u = use_of(hand); local hints = {{T("mouse"), T("v_turn")}}; if u then table.insert(hints, 1, {T("click"), T(u[3])}) end
    if hand.label then ui.text(W / 2, 838, 42, hand.label, {.95, .9, .78, a}, FONT, "center") end
    if hand.clue and hand.told then hand.told_t = (hand.told_t or 0) + 1 / math.max(S.fps or 60, 10); ui.text(W / 2, 900, 29, hand.clue, {.88, .85, .76, a * smooth((hand.told_t - .5) / .8)}, FONT, "center", 1200) end
    row_of_hints(W, 1010, hints, a); return
  end
  ui.circle(W / 2, 540, L and 4 or 2.5, {1, 1, 1, L and .95 or .45})
  if L and L.lines and H.pose ~= "open" and H.pose ~= "lever" then local x, y = E.on_screen(L.p[1], L.p[2], L.p[3], W); x, y = clamp(x or W / 2, W / 2 - 420, W / 2 + 420), clamp(y or 600, 420, 840) + 34
    if L.note then local w = ui.measure(25, L.note, FONT); plate(x - w / 2 - 14, y - 6, w + 28, 40, 1); ui.text(x, y, 25, L.note, {.96, .8, .62, 1}, FONT, "center"); y = y + 46 end
    if L.name then local w = ui.measure(26, L.name, FONT); plate(x - w / 2 - 14, y - 8, w + 28, 40, 1); ui.text(x, y - 1, 26, L.name, {.96, .92, .8, 1}, FONT, "center"); y = y + 46 end
    for _, l in ipairs(L.lines) do key_hint(x, y, l[1], l[2], 1); y = y + 48 end end
  if L and L.bar and L.bar > 0 then ui.rect(W / 2 - 110, 660, 220, 8, {0, 0, 0, .6}, 4); ui.rect(W / 2 - 110, 660, 220 * clamp(L.bar, 0, 1), 8, {.95, .9, .75, 1}, 4) end
  if hand and hand.kind ~= "tool" then row_of_hints(W, 1020, {{T("rclick"), T("turnh")}, {"Q", T("letgo")}}, .8) end
  if hand and hand.kind == "tool" then key_hint(W - 190, 1020, "Q", T("drop"), .7) end
  if N.goal and N.peek ~= true then S.goal_t = (S.goal_t or 0); local quota = N.goal == "o_quota"; local a = S.goal_t < .6 and S.goal_t / .6 or quota and .8 or 1; local words = quota and T("o_quota") .. "  " .. N.good .. " / " .. DAY.quota or T(N.goal)
    local w = ui.measure(28, words, FONT); plate(44, 48, w + 52, 54, a * .8); ui.rect(56, 57, 3, 36, {.9, .84, .68, .9 * a}); ui.text(74, 61, 28, words, {.96, .93, .83, a}, FONT) end
  if S.ticket then
    local t, r = S.ticket.t, S.ticket.r; local x = W - 440 * out(t / .45) * (t > 5 and 1 - smooth((t - 5) / .5) or 1); local y = 226; local hs = {}; for i, w in ipairs(r.why) do local _, hh = ui.measure(21, w, FONT, 360); hs[i] = hh end; local h = 138; for _, v in ipairs(hs) do h = h + v + 10 end
    ui.rect(x + 8, 128, 420, h, {0, 0, 0, .4}); ui.rect(x, 120, 420, h, {.9, .87, .79, 1}); for i = 0, 420, 16 do ui.circle(x + i, 120 + h, 5, {.9, .87, .79, 1}) end
    ui.text(x + 26, 136, 24, r.code, INK, FONT); if not r.ok then ui.text(x + 394, 136, 24, T("plus"), {.65, .08, .05, 1}, FONT, "right") end; ui.text(x + 26, 174, 42, T(r.ok and "ok" or "bad"), r.ok and {.1, .32, .15, 1} or {.65, .08, .05, 1}, FONT)
    y = 232; for i, s in ipairs(r.why) do ui.text(x + 26, y, 21, s, INK, FONT, "left", 360); y = y + hs[i] + 10 end
  end
end
function draw_words(W)
  if S.toast and S.inspect < .1 then local a = clamp(S.toast.left * 2, 0, 1); local w = ui.measure(32, S.toast.t, FONT); plate(W / 2 - w / 2 - 22, 232, w + 44, 58, a); ui.text(W / 2, 244, 32, S.toast.t, {.97, .93, .8, a}, FONT, "center") end
  if S.sub then local a = clamp(S.sub.left * 2, 0, 1); local w, h = ui.measure(27, S.sub.t, FONT, 1100); plate(W / 2 - w / 2 - 24, 984 - h, w + 48, h + 26, a); ui.text(W / 2, 996 - h, 27, S.sub.t, {.94, .93, .9, a}, FONT, "center", 1100) end
end

-- ------------------------------------------------------------------------- menus ---
function menu(x, y, list, c, size)
  local mx, my = ui.mouse(); if S.no_input then mx, my = -1e6, -1e6 end; S.hot = S.hot or {}
  if S.sel > #list then S.sel = 1 end
  for i, it in ipairs(list) do
    local yy = y + (i - 1) * size * 1.85; local w = ui.measure(size, it[1], FONT)
    if mx > x - 20 and mx < x + w + 60 and my > yy - 10 and my < yy + size + 10 then if S.sel ~= i then S.sel = i; play("Tecla_1", .25) end; if ui.clicked() then play("Tecla_2", .6); it[2](); return end end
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
  local full = T("c3"); local n = math.floor((S.t - 1.2) * 60); if E.pressed("Space") or ui.clicked() then S.t = S.t + 20 end
  local cut = n; while cut < #full and full:byte(cut + 1) and full:byte(cut + 1) >= 128 and full:byte(cut + 1) < 192 do cut = cut + 1 end
  ui.text(x + 70, 240, 27, full:sub(1, cut), INK, FONT, "left", 720); if n < #full and n % 5 == 0 and n ~= S.typed then S.typed = n; play("Tecla_1", .1) end
  if n >= #full then
    ui.line(x + 430, 930, x + 790, 930, INK, 2); ui.text(x + 430, 942, 23, T("sign"), {.35, .28, .22, .7 + .3 * math.sin(E.time() * 4)}, FONT)
    if E.key("E") then S.sign = S.sign + dt / 1.5 else S.sign = math.max(0, S.sign - dt) end
    local px, py; for i = 0, math.floor(clamp(S.sign, 0, 1) * 90) do local u = i / 90; local qx, qy = x + 455 + u * 290, 902 + math.sin(u * 34) * 24 * (1 - u * .6) * (.4 + .6 * math.sin(u * 7 + 1)) - u * 8; if px then ui.line(px, py, qx, qy, {.08, .1, .3, 1}, 3.5) end; px, py = qx, qy end
    if S.sign >= 1 then play("Sello_Estampar", .9); S.fade = 1; intro() end
  end
end
function draw_pause(W)
  ui.rect(0, 0, W, 1080, {0, 0, 0, .7}); local x = W / 2 - 700; sheet(x, 70, 1400, 940, 1); ui.rect(x, 70, 1400, 9, {.45, .32, .2, 1})
  ui.text(x + 70, 116, 44, T("pause"), INK, FONT); ui.line(x + 70, 178, x + 1330, 178, INK, 2); ui.text(x + 70, 206, 27, T("rules"), INK, FONT, "left", 820)
  ui.line(x + 70, 796, x + 1330, 796, {INK[1], INK[2], INK[3], .4}, 1.5)
  for i, k in ipairs(TEXT[LANG].keys) do local cx, cy = x + 70 + ((i - 1) % 2) * 640, 816 + ((i - 1) // 2) * 44; local w = math.max(40, ui.measure(21, k[1], FONT) + 20); ui.rect(cx, cy, w, 34, {INK[1], INK[2], INK[3], .9}, 5); ui.text(cx + w / 2, cy + 7, 21, k[1], PAPER, FONT, "center"); ui.text(cx + 130, cy + 5, 25, k[2], INK, FONT) end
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
  for i, k in ipairs({{"letter", "KV-0416"}, {"radio", "KV-0417"}, {"tape", "KV-0419"}}) do if N.after[k[1]] and late > i * 1.1 then local c = smooth((late - i * 1.1) / .8)
    ui.text(x + 806, y, 24, k[2], {.5, .1, .06, c}, FONT); y = y + 34 + ui.text(x + 806, y + 32, 28, T("a_" .. k[1] .. "_" .. N.after[k[1]]), {.2, .16, .13, c}, FONT, "left", 640) + 34 end end
  if late > 4.6 then ui.text(x + 70, top + 778, 36, (T("e_left"):gsub("{n}", tostring(6 + N.bad))), {.55, .1, .06, 1}, FONT); ui.text(x + 70, top + 836, 24, T("e_next"), {.35, .28, .22, 1}, FONT); menu(x + 1210, top + 826, {{T("menu"), to_title}}, {INK[1], INK[2], INK[3]}, 30) end
end
function draw_jump(W)
  ui.rect(60, 130, 620, 760, {0, 0, 0, .88}, 6); ui.text(90, 150, 26, T("jump"), CRT, FONT); local m = {}
  for i, b in ipairs(DAY.boxes) do m[i] = {b.code .. "  " .. T(b.order), function() begin{i = i - 1, made = i - 1, sent = i - 1, good = i - 1, bad = 0, results = {}, after = {}, claimed = i > 6, taught = {INTACT = true, WET = true, BURNT = true, CRUSHED = true, heavy = i > 4}, test = true} end} end
  m[#m + 1] = {T("o_claim"), function() S.jump = false; E.free_mouse(false); N.test = true; local b = on_belt(); if b then claim_start(b) end end}; m[#m + 1] = {T("end"), function() S.jump = false; E.free_mouse(false); N.over, N.test = true, true; run(ending) end}
  menu(100, 200, m, {.5, 1, .62}, 22)
end
