-- A door that opens with a key: press E next to it (set "Prompt (E)" to "Open").
local key = "Gold key"
local opened = false

function interact(user, action)
  if opened then return end
  if ember.take(key, 1) then
    opened = true
    ember.message("The door opens", 2)
    ember.sound("sounds/land.wav")
  else
    ember.message("You need the " .. key, 2)
  end
end

function update(dt)
  if opened then
    local x, y, z = ember.position()
    if y < 3 then ember.move(0, 2 * dt, 0) end   -- slides up
  end
end
