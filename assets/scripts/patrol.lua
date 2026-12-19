-- Patrol: walks between this spot and another, and chases the player who comes close.
local other_spot = { 8, 0, 0 }   -- metres from where it starts
local speed, chase, sight = 2.0, 4.0, 8
local home_x, home_z, going_out = 0, 0, true

function start()
  local x, y, z = ember.position()
  home_x, home_z = x, z
  ember.anim("Walk")
end

local function walk_to(tx, tz, s, dt)
  local x, y, z = ember.position()
  local dx, dz = tx - x, tz - z
  local d = math.sqrt(dx * dx + dz * dz)
  if d < 0.3 then return true end
  ember.move(dx / d * s * dt, 0, dz / d * s * dt)
  ember.set_rotation(0, math.deg(math.atan(-dx, -dz)), 0)
  return false
end

function update(dt)
  if ember.distance() < sight then
    local px, py, pz = ember.position(ember.player())
    ember.anim("Run")
    if ember.distance() < 1.2 then ember.hurt(ember.player(), 10) end   -- a hit (the player is safe for a moment after each)
    walk_to(px, pz, chase, dt)
    return
  end
  ember.anim("Walk")
  local tx = going_out and home_x + other_spot[1] or home_x
  local tz = going_out and home_z + other_spot[3] or home_z
  if walk_to(tx, tz, speed, dt) then going_out = not going_out end
end
