local PlayerController = {}

-- Editable properties (shown in Editor Inspector)
PlayerController.Properties = {
    moveSpeed = { type = "float", default = 8.0, min = 0, max = 50, tooltip = "Movement speed" },
    jumpForce = { type = "float", default = 12.0, min = 0, max = 30, tooltip = "Jump impulse" },
    runMultiplier = { type = "float", default = 1.8, min = 1, max = 3, tooltip = "Speed multiplier when running" },
}

function PlayerController:OnCreate()
    -- Properties are auto-set before OnCreate via the Properties table above

    -- Ensure components exist
    if not world:hasRigidBody(self.entity) then
        world:addRigidBody(self.entity)
    end
    local rb = world:getRigidBody(self.entity)
    rb.useGravity = true

    Debug.Log("PlayerController: initialized on entity " .. self.entity)
end

function PlayerController:OnUpdate(dt)
    local transform = world:getTransform(self.entity)
    local rb = world:getRigidBody(self.entity)
    if not transform or not rb then return end

    -- Camera-relative movement directions (flatten to XZ plane)
    local camFront = Camera.getFront()
    local camRight = Camera.getRight()
    local forward = Vec3(camFront.x, 0, camFront.z):normalize()
    local right = Vec3(camRight.x, 0, camRight.z):normalize()

    -- Read input
    local moveDir = Vec3(0, 0, 0)
    if Input.isHeld(Action.MoveForward)  then moveDir = moveDir + forward end
    if Input.isHeld(Action.MoveBackward) then moveDir = moveDir - forward end
    if Input.isHeld(Action.MoveRight)    then moveDir = moveDir + right end
    if Input.isHeld(Action.MoveLeft)     then moveDir = moveDir - right end

    -- Apply horizontal movement
    if moveDir:length() > 0.01 then
        moveDir = moveDir:normalize()
        local speed = self.moveSpeed
        if Input.isHeld(Action.Run) then speed = speed * self.runMultiplier end

        rb.velocity = Vec3(
            moveDir.x * speed,
            rb.velocity.y,
            moveDir.z * speed
        )
    else
        -- Friction: slow down when no input
        rb.velocity = Vec3(
            rb.velocity.x * 0.85,
            rb.velocity.y,
            rb.velocity.z * 0.85
        )
    end

    -- Jump
    if Input.isPressed(Action.Jump) and rb.grounded then
        rb.velocity = Vec3(rb.velocity.x, self.jumpForce, rb.velocity.z)
    end
end

return PlayerController
