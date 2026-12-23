-- Engine-authored MIT fixture. Top-level setup stays side-effect free for reload.
count = 0
entity = nil
function update(dt)
    if entity == nil then entity = engine.create(1, 2, 3) end
    local position = engine.position(entity)
    local value, down, pressed = engine.input(0)
    engine.set_position(entity, position.x + dt * value, position.y, position.z)
    count = count + 1
end
