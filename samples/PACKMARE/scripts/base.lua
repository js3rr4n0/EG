-- Small tools used everywhere: numbers, turns, things that take time, words and sounds.
E = ember
PHONE = ember.touch_screen()      -- buttons on the screen in place of keys
MODEL, TEXT, DAY = E.data("data/models.json"), E.data("data/texts.json"), E.data("data/day1.json")
LANG = (E.language():sub(1, 2) == "en" or E.language() == "English") and "en" or "es"
function T(k) return TEXT[LANG][k] or k end
function snd(n) return "sounds/" .. n .. ".ogg" end
function clamp(v, a, b) return v < a and a or v > b and b or v end
function mix(a, b, k) return a + (b - a) * k end
function smooth(k) k = clamp(k, 0, 1); return k * k * (3 - 2 * k) end
function out(k) k = 1 - clamp(k, 0, 1); return 1 - k * k * k end           -- starts fast, lands softly
function near(a, b, rate, dt) return a + (b - a) * (1 - math.exp(-rate * dt)) end
function play(name, v, o) if o and E.exists(o) then E.sound(snd(name), v or .7, o) else E.sound(snd(name), v or .7) end end
-- a voice can be cut: leaving to the title must not leave somebody talking
function hush() if S.voice then E.stop_loop(S.voice, .2); S.voice = nil end end
function voice(name, v, t) hush(); local h = E.loop(snd(name), v, "effects"); S.voice = h; run(function() wait(t); if S.voice == h then hush() end end) end
function any(name, n, v, o) play(name .. "_" .. math.random(1, n), v, o) end

-- turns (quaternions: w, x, y, z), in the same order the engine uses
Q = {}
function Q.mul(a, b) return {a[1]*b[1]-a[2]*b[2]-a[3]*b[3]-a[4]*b[4], a[1]*b[2]+a[2]*b[1]+a[3]*b[4]-a[4]*b[3], a[1]*b[3]-a[2]*b[4]+a[3]*b[1]+a[4]*b[2], a[1]*b[4]+a[2]*b[3]-a[3]*b[2]+a[4]*b[1]} end
function Q.inv(a) return {a[1], -a[2], -a[3], -a[4]} end
function Q.axis(x, y, z, deg) local a = math.rad(deg) / 2; local s = math.sin(a); return {math.cos(a), x * s, y * s, z * s} end
function Q.from(rx, ry, rz) return Q.mul(Q.mul(Q.axis(0, 0, 1, rz or 0), Q.axis(0, 1, 0, ry or 0)), Q.axis(1, 0, 0, rx or 0)) end
function Q.rot(q, v) local r = Q.mul(Q.mul(q, {0, v[1], v[2], v[3]}), Q.inv(q)); return {r[2], r[3], r[4]} end
function Q.euler(q)
  local w, x, y, z = q[1], q[2], q[3], q[4]
  return math.deg(math.atan(2 * (y * z + w * x), w * w - x * x - y * y + z * z)), math.deg(math.asin(clamp(-2 * (x * z - w * y), -1, 1))), math.deg(math.atan(2 * (x * y + w * z), w * w + x * x - y * y - z * z))
end
function Q.slerp(a, b, k)
  local d = a[1]*b[1] + a[2]*b[2] + a[3]*b[3] + a[4]*b[4]; local s = d < 0 and -1 or 1; d = math.abs(d)
  local p, q = 1 - k, k
  if d < .9995 then local t = math.acos(d); p, q = math.sin((1 - k) * t) / math.sin(t), math.sin(k * t) / math.sin(t) end
  local r, n = {}, 0
  for i = 1, 4 do r[i] = a[i] * p + b[i] * q * s; n = n + r[i] * r[i] end
  n = math.sqrt(n); for i = 1, 4 do r[i] = r[i] / n end
  return r
end
function add(a, b) return {a[1] + b[1], a[2] + b[2], a[3] + b[3]} end
function sub(a, b) return {a[1] - b[1], a[2] - b[2], a[3] - b[3]} end
function scaled(a, s) return {a[1] * s, a[2] * s, a[3] * s} end
function len(a) return math.sqrt(a[1] * a[1] + a[2] * a[2] + a[3] * a[3]) end
function mix3(a, b, k) return {mix(a[1], b[1], k), mix(a[2], b[2], k), mix(a[3], b[3], k)} end

-- things that take time: run(function() ... wait(1) ... end)
local tasks = {}
function run(f) tasks[#tasks + 1] = coroutine.create(f) end
function wait(t) while t > 0 do t = t - coroutine.yield() end end
function over(t, f) local at = 0; while at < t do at = at + coroutine.yield(); f(clamp(at / t, 0, 1)) end end   -- f(0..1) during t seconds
function step_tasks(dt)
  for i = #tasks, 1, -1 do
    local ok, err = coroutine.resume(tasks[i], dt)
    if not ok then E.log("ERROR " .. tostring(err)) end
    if tasks[i] and coroutine.status(tasks[i]) == "dead" then table.remove(tasks, i) end
  end
end
function stop_tasks() tasks = {} end
