-- Spinner: turns around and bobs up and down. Good for coins, gems, power-ups.
local speed = 120     -- degrees per second
local bob = 0.25      -- metres up and down
local base_y

function start()
  local x, y, z = ember.position()
  base_y = y
end

function update(dt)
  ember.rotate(0, speed * dt, 0)
  local x, y, z = ember.position()
  ember.set_position(x, base_y + math.sin(ember.time() * 3) * bob, z)
end
