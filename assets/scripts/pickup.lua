-- Pickup: walk into it to get an item and some score (the object needs a trigger collider).
local item = "Gem"
local points = 10

function enter(other)
  if other ~= ember.player() then return end
  ember.give(item, 1)
  ember.add_score(points)
  ember.effect("Sparks")
  ember.sound("sounds/coin.wav", 0.7)
  ember.message("+1 " .. item, 1.5)
  ember.destroy()
end
