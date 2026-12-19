-- A lamp that glows at night and is dark by day (give it a Light too, then turn it on and off).
function update(dt)
  local h = ember.hour()
  local night = h < 6 or h > 19
  ember.color(night and 1.0 or 0.3, night and 0.85 or 0.3, night and 0.5 or 0.3)
end
