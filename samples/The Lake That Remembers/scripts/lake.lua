-- The lake's own logic: quest progress the story needs, the night, and small things that make it feel alive.
local check = 0
local splash = 12
local night = nil

local function is_night()
  local h = ember.hour()
  return h >= 20 or h < 5
end

function update(dt)
  check = check - dt
  splash = splash - dt
  if check <= 0 then
    check = 0.5
    -- four stones: the last step of the main quest
    if ember.count("Memory stone") >= 4 and ember.quest_step("lake") == 2 and ember.flag("finale") == 0 then
      ember.quest("lake", "step")
      ember.message("Four memory stones. Take them to the shrine at the end of the pier.", 6)
    end
    -- five bones for Maren
    if ember.quest_step("charm") == 1 and ember.count("Old bones") >= 5 then ember.set_flag("bones5", 1)
    else ember.set_flag("bones5", 0) end
    -- night and day: the owls and crickets, or the birds
    local n = is_night()
    if n ~= night then
      night = n
      for _, o in ipairs(ember.find_all("Night")) do ember.enable(o, n) end
      for _, o in ipairs(ember.find_all("Day")) do ember.enable(o, not n) end
      if n and ember.flag("finale") == 0 then
        for _, o in ipairs(ember.find_all("NightDead")) do ember.enable(o, true) end
        ember.message("Night falls. The dead of Ashmere are restless.", 5)
      end
    end
  end
  -- now and then a fish jumps somewhere on the lake
  if splash <= 0 then
    splash = ember.random(10, 26)
    local a, d = ember.random(0, 6.28), ember.random(8, 45)
    local x, z = math.cos(a) * d, math.sin(a) * d
    ember.effect("Splash", x, 0.05, z, 0.6)
  end
end
