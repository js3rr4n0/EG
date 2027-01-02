-- What changes from one shift to the next: the dress and the state of the doll, what lives in the jar, who comes to the door and how it
-- looks. It is drawn by lot when the shift begins (data/variants.json), it is never the same twice in a row, and it is kept in the save.
LOOK = E.data("data/variants.json")
local r = math.random
local function hex(c) return tonumber(c:sub(2, 3), 16) / 255, tonumber(c:sub(4, 5), 16) / 255, tonumber(c:sub(6, 7), 16) / 255 end
local function draw(list, last) local names, all = {}, 0; for k, v in pairs(list) do if v > 0 then names[#names + 1] = k end end; table.sort(names); if #names > 1 then for i = #names, 1, -1 do if names[i] == last then table.remove(names, i) end end end
  for _, k in ipairs(names) do all = all + list[k] end; local x = r() * all; for _, k in ipairs(names) do x = x - list[k]; if x <= 0 then return k end end; return names[#names] end
function draw_looks()
  local was = E.load("looks") or {}; local w = function(a, b) return (was[a] or {})[b] end
  local L = {doll = {dress = draw(LOOK.doll.dress, w("doll", "dress")), state = draw(LOOK.doll.state, w("doll", "state")), hair = draw(LOOK.doll.hair)},
    jar = {what = draw(LOOK.jar, w("jar", "what"))}, visitor = {who = draw(LOOK.visitor, w("visitor", "who")), state = draw(LOOK.monster, w("visitor", "state")), wood = draw(LOOK.wood, w("visitor", "wood")), tall = .95 + r() * .1}}
  E.save("looks", L); return L
end
-- the doll: t is the thing, or just {id = object}
function dress_doll(t, L)
  t.look = L; t.clue = T("doll_" .. L.state) .. " " .. T("dress_" .. L.dress) .. (L.hair == "sin" and " " .. T("doll_bald") or ""); local a, b, c = hex(LOOK.dress[L.dress]); local cr, cg, cb, rough = a, b, c, nil
  E.part(t.id); E.hide_parts(t.id, L.hair == "sin" and {"Muneca_Pelo"} or {})
  if L.state == "quemada" then t.scorch = .46; E.burnt(t.id, -t.scorch); for _, p in ipairs{"Muneca_Cara", "Muneca_Cuerpo"} do E.part(t.id, p, .78, .68, .6) end; cr, cg, cb = a * .8, b * .72, c * .64; E.part(t.id, "Muneca_Pelo", .4, .34, .3)
  elseif L.state == "mojada" then t.soak = 1; E.soaked(t.id, 1); for _, p in ipairs{"Muneca_Cara", "Muneca_Cuerpo"} do E.part(t.id, p, 1.5, 1.7, 1.75, 1, .12) end; cr, cg, cb = a * 1.25, b * 1.4, c * 1.5; rough = .2; E.part(t.id, "Muneca_Pelo", .8, .85, .9, 1, .15)
  elseif L.state == "sangre" then for _, p in ipairs{{0, .1, .07, .06}, {.03, .15, .05, .045}, {-.03, .04, .14, .065}, {.012, .205, .05, .026}, {.02, .235, .05, .016}} do E.mark(t.id, p[1], p[2], p[3], p[4], "blood", .9) end end
  E.part(t.id, "Muneca_Ropa", cr, cg, cb, 1, rough); t.rest = L.state == "rota" and "Respirar" or "Quieta"; t.awake = L.state == "rota"
end
-- once her face is broken it stays broken: the clips of the whole doll give way to those of the other one
local BROKEN = {Quieta = "Respirar", Ladear = "Respirar", Girar_Cabeza = "Alcanzar", Despertar = "Grito"}
function doll_clip(t, clip) return t.name == "Muneca_Porcelana" and t.awake and BROKEN[clip] or clip end
function doll_wakes(t) t.awake, t.rest = true, "Respirar" end
function doll_rest(t) E.play(t.id, t.rest or "Quieta", t.rest == "Respirar", 1, 0, 0) end
-- a monster, standing anywhere: the same model, another life
local PARTS = {Enemigo = {"Enemigo_Real_Brazos", "Enemigo_Real_Cabeza", "Enemigo_Real_Piernas", "Enemigo_Real_Torso"}, Maniqui = {"Maniqui_Cuerpo", "Maniqui_Carne", "Maniqui_Detalle"}, Silueta = {"Silueta_Pasillo_Raiz"}}
-- mesh; walk, hear, run: its clips; back: it walks towards its back; pace: metres per second of its walk at normal speed; eye: how high its face is
CREATURE = {
  Enemigo = {mesh = "Enemigo_Real", walk = "Andar", hear = "Escuchar", stand = "Erguido", pace = 1, back = 0, breath = "Enemigo_Respira", listen = "Enemigo_Escuchar"},
  Maniqui = {mesh = "Maniqui_Articulado", walk = "Caminar", hear = "Cuatro_Patas", stand = "Acecho", pace = .8, back = 180, breath = "Maniqui_Acecho", listen = "Maniqui_Abrir_Pecho", step = "Maniqui_Caminar"},
  Silueta = {mesh = "Silueta_Pasillo", walk = "Avanzar", hear = "Mirar", stand = "Quieto", pace = .8, back = 0}}
function dress_monster(id, who, L)
  E.part(id); local tr, tg, tb = 1, 1, 1; if who == "Maniqui" then tr, tg, tb = hex(LOOK.woods[L.wood or "Nogal"]) end; local rough, s = nil, L.state
  if s == "quemado" then E.burnt(id, -.45); tr, tg, tb = tr * .8, tg * .7, tb * .62 elseif s == "mojado" then E.soaked(id, 1); tr, tg, tb = tr * 1.3, tg * 1.5, tb * 1.55; rough = .12
  elseif s == "palido" then tr, tg, tb = tr * 1.25, tg * 1.34, tb * 1.42 elseif s == "desollado" then tr, tg, tb = tr * 1.05, tg * .42, tb * .36; rough = .3 end
  for i, p in ipairs(PARTS[who]) do local k = who == "Maniqui" and i > 1; E.part(id, p, k and mix(1, tr, .5) or tr, k and mix(1, tg, .5) or tg, k and mix(1, tb, .5) or tb, 1, rough) end
  local h = L.tall or 1; E.set_scale(id, h, h, h)
end
function monster(who, L, name, p, yaw, clip) local C = CREATURE[who]; local id = E.create{name = name, mesh = MODEL[C.mesh], front = 1, position = p, rotation = {0, yaw + ((clip == C.walk or clip == C.hear) and C.back or 0), 0}, clip = clip or C.stand}; dress_monster(id, who, L); return id end
function looks_ahead(L)      -- only what this shift will show is read from the disk
  E.preload(MODEL["Frasco_" .. L.jar.what]); E.preload(MODEL[L.jar.what .. "_Suelto"]); E.preload(MODEL[CREATURE[L.visitor.who].mesh])
end
function dress_jar(t, what)
  t.what = what; local a, b, c = hex(LOOK.liquid[what]); E.part(t.id, "Frasco_" .. what .. "_Vidrio", a, b, c); E.play(t.id, "Flotar", true); t.size, t.mid, t.radius, t.low = {.13, .23, .13}, {0, .115, 0}, .12, 0
  t.clue = T("jar_" .. what)
end
function any_ghost() local who = draw(LOOK.ghost); return who, {state = draw(LOOK.monster), wood = draw(LOOK.wood), tall = .95 + r() * .1} end
-- models: Frasco_Mano Frasco_Cabeza Frasco_Parasito Mano_Suelto Cabeza_Suelto Parasito_Suelto Maniqui_Articulado Silueta_Pasillo
