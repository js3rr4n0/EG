-- The Warden of the crypt: the old keeper of Ashmere's bell. Half way down he calls the drowned to help;
-- when he falls, the last memory stone is his.
local called = false
function update(dt)
  if called then return end
  local hp, max = ember.health()
  if hp and max and hp < max * 0.5 then
    called = true
    ember.message("The Warden calls the drowned!", 3)
    ember.sound("sounds/undead/moan_2.ogg", 1, ember.self())
    local template = ember.find("Crypt dead")
    local x, y, z = ember.position()
    for i = 1, 2 do
      local s = ember.copy(template, x + (i == 1 and 3 or -3), y, z + 2)
      ember.enable(s, true)
      ember.brain(s, "Rise")
    end
  end
end
function death()
  local x, y, z = ember.position()
  ember.give("Memory stone", 1)
  ember.set_flag("warden_down", 1)
  ember.effect("Fireflies", x, y + 1.2, z, 2)
  ember.sound("sounds/shrine/memory.ogg", 1)
  ember.music("music/deeper.ogg", 0.6)
  ember.talk("memory_crypt")
end
