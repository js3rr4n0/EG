-- The lever in the crypt: pulling it raises the iron gate (the object named "Iron gate") over three seconds.
local t = -1
local gate, gy
function interact(user, action)
  if t >= 0 then return end
  gate = ember.find("Iron gate")
  if not gate then return end
  local _, y = ember.position(gate)
  gy = y
  t = 0
  ember.rotate(0, 0, 70)
  ember.sound("sounds/crypt/stone_scrape.ogg", 1, gate)
  ember.message("Somewhere, chains rattle. A gate is rising.", 3)
end
function update(dt)
  if t < 0 or not gate then return end
  t = t + dt
  local k = math.min(t / 3, 1)
  local x, _, z = ember.position(gate)
  ember.set_position(gate, x, gy + k * 3.2, z)
  if k >= 1 then
    t = -2
    ember.bake_navigation()   -- the dead can walk through now
  end
end
