-- A pale light floating over a place worth digging: it bobs and drifts a little around where it started.
local x0, y0, z0
local t = 0
function start()
  x0, y0, z0 = ember.position()
  t = ember.random(0, 6)
end
function update(dt)
  t = t + dt
  ember.set_position(x0 + math.sin(t * 0.7) * 0.35, y0 + math.sin(t * 1.3) * 0.25, z0 + math.cos(t * 0.5) * 0.35)
end
