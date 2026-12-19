-- Soft earth: the player digs it with E (the "Dig" action of this object).
-- What comes out depends on the spot's name and on luck. Change the table to hide other things.

local SPECIAL = {
  ["Soft earth by the old house"]       = { stone = true, memory = "memory_house" },
  ["Soft earth at the foot of the pier"] = { stone = true, memory = "memory_pier" },
  ["Soft earth under the dead tree"]     = { stone = true, memory = "memory_tree" },
  ["The keeper's grave"]                 = { key = true },
}

local dug = false

-- wakes n of the drowned dead around x, z (copies of the hidden "Restless dead" object)
local function wake(x, z, n)
  local template = ember.find("Restless dead")
  if not template then return end
  for i = 1, n do
    local sx, sz = x + ember.random(-3, 3), z + ember.random(-3, 3)
    local sy = ember.ground(sx, sz) or 0
    local s = ember.copy(template, sx, sy, sz)
    ember.enable(s, true)
    ember.brain(s, "Rise")
    ember.effect("Debris Dust", sx, sy + 0.4, sz, 1.0)
    ember.sound("sounds/undead/bones.ogg", 1, s)
  end
end

function interact(user, action)
  if dug or action ~= "Dig" then return end
  dug = true
  local me = ember.self()
  local x, y, z = ember.position(me)
  ember.effect("Debris Dust", x, y + 0.3, z, 1.3)
  -- the mound becomes a hole
  local hole = ember.find("Dug hole")
  if hole then
    local h = ember.copy(hole, x, y - 0.02, z)
    ember.enable(h, true)
  end
  ember.enable(me, false)
  local spot = SPECIAL[ember.name(me)]
  if spot and spot.stone then
    ember.give("Memory stone", 1)
    ember.sound("sounds/shrine/memory.ogg", 0.9)
    ember.effect("Fireflies", x, y + 1, z, 1.6)
    local wisp = ember.find(ember.name(me) .. " light")
    if wisp then ember.destroy(wisp) end
    ember.talk(spot.memory)
    return
  end
  if spot and spot.key then
    ember.give("Crypt key", 1)
    ember.give("Old bones", 1)
    ember.quest("keeper", "done")
    ember.message("A rusted key, still in the keeper's hand. The crypt is open to you now.", 5)
    wake(x, z, 2)
    return
  end
  if ember.tag(me) == "Grave" then        -- graves always hold their dead
    ember.give("Old bones", 1)
    ember.message("Bones... and they are moving.", 3)
    wake(x, z, 1)
    return
  end
  local r = ember.random()
  if r < 0.3 then
    ember.give("Old coin", 1)
    ember.sound("sounds/items/coin.ogg", 0.8)
    ember.message("An old coin, green with age.", 3)
  elseif r < 0.55 then
    ember.give("Wild herbs", 1)
    ember.message("Roots and wild herbs. Maren can cook with these.", 3)
  elseif r < 0.75 then
    ember.give("Old bones", 1)
    ember.message("Old bones. The lake has many.", 3)
  else
    ember.message("Something stirs under the earth...", 3)
    wake(x, z, 1)
  end
end
