-- The shrine at the end of the pier: four hollows for the memory stones. When they are all in, the drowned bell
-- rings, the mist lifts and the dead can rest.
local t = -1
local placed = 0
local rang, freed, ended = false, false, false
local fog0, fall0, sat0, exp0, warm0

function interact(user, action)
  if action ~= "Place the memory stones" or t >= 0 then return end
  if ember.count("Memory stone") < 4 then
    ember.message("Four hollows in the old stone. You need all four memory stones.", 4)
    return
  end
  ember.take("Memory stone", 4)
  ember.set_flag("finale", 1)
  ember.music("", 0)
  ember.objective("")
  fog0, fall0, sat0 = ember.env("fogDensity"), ember.env("fogHeightFalloff"), ember.env("saturation")
  exp0, warm0 = ember.env("exposure"), ember.env("temperature")
  t = 0
end

local function lerp(a, b, k) return a + (b - a) * math.max(0, math.min(1, k)) end

function update(dt)
  if t < 0 then return end
  t = t + dt
  for i = 1, 4 do
    if placed < i and t > i * 1.1 then
      placed = i
      local s = ember.find("Shrine stone " .. i)
      if s then
        ember.enable(s, true)
        local x, y, z = ember.position(s)
        ember.effect("Fireflies", x, y + 0.4, z, 0.8)
      end
      ember.sound("sounds/shrine/memory.ogg", 0.5)
    end
  end
  if t > 5.5 and not rang then
    rang = true
    ember.sound("sounds/shrine/bells.ogg", 1)
    ember.music("music/daybreak.ogg", 0.8)
    local x, y, z = ember.position()
    ember.effect("Fireflies", x, y + 2, z, 3)
  end
  if t > 6 then   -- the mist lifts and the light warms
    local k = (t - 6) / 16
    ember.set_env("fogDensity", lerp(fog0, 0.0004, k))
    ember.set_env("fogHeightFalloff", lerp(fall0, 0.0, k))
    ember.set_env("saturation", lerp(sat0, 1.2, k))
    ember.set_env("exposure", lerp(exp0, 1.15, k))
    ember.set_env("temperature", lerp(warm0, 0.2, k))
  end
  if t > 9 and not freed then   -- the dead of Ashmere lie down to rest
    freed = true
    for _, s in ipairs(ember.find_all("Drowned")) do
      if ember.exists(s) then ember.hurt(s, 9999, "Holy") end
    end
  end
  if t > 22 and not ended then
    ended = true
    ember.quest("lake", "done")
    ember.talk("ending")
  end
end
