-- BattleManager.lua — Global manager for wild encounters and battle flow
-- Manages: encounter detection, battle start/end, battle UI drawing
-- Called from C++ via ScriptEngine::RunGlobalScript + update each frame

local PokemonData = require("PokemonData")
local BattleSystem = require("BattleSystem")
local Theme = require("UITheme")
local Layout = require("UILayout")

local BM = {}
BM.active = false
BM.battle = nil
BM.phase = 0  -- 0=none, 1=fading out, 2=battle, 3=fading out to end
BM.fadeProgress = 0
BM.fadeDuration = 0.5

-- Player team (simple array of Pokemon)
BM.playerTeam = {}

-- Encounter state
BM.inGrass = false
BM.grassTimer = 0

-- Battle entities (stored to clean up later)
BM.battleEntities = {}

-- Camera state before battle
BM.savedCamPos = nil
BM.savedCamYaw = 0
BM.savedCamPitch = 0

-- Keyboard navigation cursor for battle menus
BM.cursor = 1          -- 1-based index of selected option
BM.cursorMax = 2       -- total options in current menu

function BM.Init()
    -- Give player a starter
    BM.playerTeam[1] = PokemonData.CreatePokemon("Charmander", 5)
    Debug.Log("BattleManager: Initialized with " .. BM.playerTeam[1].species .. " Lv." .. BM.playerTeam[1].level)
end

function BM.GetFirstAlive()
    for i, p in ipairs(BM.playerTeam) do
        if p.currentHP > 0 then return p, i end
    end
    return nil
end

function BM.SetInGrass(inGrass)
    BM.inGrass = inGrass
    if not inGrass then BM.grassTimer = 0 end
end

function BM.TryEncounter(dt)
    if BM.active or not BM.inGrass then return false end

    -- Check if player is moving
    local moving = Input.isHeld(Action.MoveForward) or Input.isHeld(Action.MoveBackward)
                or Input.isHeld(Action.MoveLeft) or Input.isHeld(Action.MoveRight)
    if not moving then return false end

    BM.grassTimer = BM.grassTimer + dt
    if BM.grassTimer < 0.5 then return false end
    BM.grassTimer = 0

    -- 20% chance
    if math.random(1, 100) > 20 then return false end

    -- Random wild Pokemon
    local species = math.random(1, 2) == 1 and "Rattata" or "Pidgey"
    local level = math.random(2, 5)
    local wild = PokemonData.CreatePokemon(species, level)

    BM.StartBattle(wild)
    return true
end

function BM.StartBattle(wildPokemon)
    if BM.active then return end

    local playerPkmn = BM.GetFirstAlive()
    if not playerPkmn then return end

    BM.active = true
    BM.phase = 1 -- fading out
    BM.fadeProgress = 0
    BM.wildPokemon = wildPokemon
    BM.cursor = 1

    -- Save camera
    BM.savedCamPos = Camera.getPosition()

    Debug.Log("Battle starting vs " .. wildPokemon.species .. " Lv." .. wildPokemon.level)
end

function BM.Update(dt)
    if not BM.active then return end

    -- Phase 1: Fade out
    if BM.phase == 1 then
        BM.fadeProgress = math.min(1.0, BM.fadeProgress + dt / BM.fadeDuration)
        if BM.fadeProgress >= 1.0 then
            -- Screen is black — set up battle
            local playerPkmn = BM.GetFirstAlive()
            BM.battle = BattleSystem.new()
            BM.battle:startWild(playerPkmn, BM.wildPokemon)
            BM.phase = 2
            -- Fade back in
            BM.fadeProgress = 1.0
        end
        return
    end

    -- Phase 2: Battle active (fade in then gameplay)
    if BM.phase == 2 then
        if BM.fadeProgress > 0 then
            BM.fadeProgress = math.max(0, BM.fadeProgress - dt / BM.fadeDuration)
        end

        -- Input handling
        if BM.battle then
            local s = BM.battle.state
            local confirm = Input.isPressed(Action.Interact) or Input.isPressed(Action.Confirm)

            if s == BattleSystem.STATE_INTRO or s == BattleSystem.STATE_MESSAGES
               or s == BattleSystem.STATE_WON or s == BattleSystem.STATE_LOST
               or s == BattleSystem.STATE_RAN then
                if confirm then
                    BM.battle:advance()
                end

            elseif s == BattleSystem.STATE_CHOOSE then
                -- Navigate: left/right or A/D between Fight(1) and Run(2)
                BM.cursorMax = 2
                if Input.isPressed(Action.MoveLeft) or Input.isPressed(Action.MoveRight) then
                    BM.cursor = BM.cursor == 1 and 2 or 1
                end
                if confirm then
                    if BM.cursor == 1 then
                        BM.battle:selectFight()
                        BM.cursor = 1
                    else
                        BM.battle:selectRun()
                    end
                end

            elseif s == BattleSystem.STATE_MOVE_SELECT then
                local moveCount = #BM.battle.playerPokemon.moves
                BM.cursorMax = moveCount
                -- Navigate moves in a 2-column grid
                if Input.isPressed(Action.MoveLeft) then
                    BM.cursor = math.max(1, BM.cursor - 1)
                elseif Input.isPressed(Action.MoveRight) then
                    BM.cursor = math.min(BM.cursorMax, BM.cursor + 1)
                elseif Input.isPressed(Action.MoveForward) then
                    -- Up: go to previous row (same column)
                    if BM.cursor > 2 then BM.cursor = BM.cursor - 2 end
                elseif Input.isPressed(Action.MoveBackward) then
                    -- Down: go to next row (same column)
                    if BM.cursor + 2 <= BM.cursorMax then BM.cursor = BM.cursor + 2 end
                end
                if confirm then
                    if BM.battle.playerPokemon.pp[BM.cursor] > 0 then
                        BM.battle:selectMove(BM.cursor)
                        BM.cursor = 1
                    end
                end
                -- Back with Cancel (ESC)
                if Input.isPressed(Action.Cancel) then
                    BM.battle.state = BattleSystem.STATE_CHOOSE
                    BM.cursor = 1
                end
            end

            -- Battle ended
            if BM.battle.state == BattleSystem.STATE_ENDED then
                BM.phase = 3
                BM.fadeProgress = 0
            end
        end
        return
    end

    -- Phase 3: Fade out to end
    if BM.phase == 3 then
        BM.fadeProgress = math.min(1.0, BM.fadeProgress + dt / BM.fadeDuration)
        if BM.fadeProgress >= 1.0 then
            -- Cleanup
            BM.battle = nil
            BM.active = false
            BM.phase = 0
            BM.inGrass = false
            BM.grassTimer = 0

            -- Heal if whited out
            if not BM.GetFirstAlive() then
                for _, p in ipairs(BM.playerTeam) do
                    p.currentHP = p.maxHP
                end
            end

            -- Fade back in
            BM.fadeProgress = 1.0
            BM.fadingIn = true
        end
        return
    end
end

-- Post-battle fade in (called when phase goes back to 0)
function BM.UpdateFadeIn(dt)
    if BM.fadingIn then
        BM.fadeProgress = math.max(0, BM.fadeProgress - dt / BM.fadeDuration)
        if BM.fadeProgress <= 0 then
            BM.fadingIn = false
            BM.fadeProgress = 0
        end
    end
end

function BM.GetFadeOpacity()
    if BM.fadingIn then return BM.fadeProgress end
    if not BM.active then return 0 end
    return BM.fadeProgress
end

function BM.DrawUI()
    if not BM.active or BM.phase ~= 2 or not BM.battle then return end
    if BM.fadeProgress > 0.5 then return end

    local sw = GameUI.screenWidth()
    local sh = GameUI.screenHeight()
    local b = BM.battle
    local pad = Theme.sizes.padding
    local fs = Theme.sizes.fontSize
    local tc = Theme.colors

    -- =====================================================================
    -- Wild Pokemon panel (top-left)
    -- =====================================================================
    local wildW, wildH = 280, 68
    local wildX, wildY = Layout.anchor(Layout.TOP_LEFT, wildW, wildH, 20, 45)

    Theme.drawPanel(wildX, wildY, wildW, wildH, {elevation = 3})

    -- Name + Level
    local wildName = PokemonData.GetDisplayName(b.wildPokemon)
    GameUI.text(wildX + pad, wildY + 8,
        wildName .. "  Lv." .. b.wildPokemon.level,
        fs.body, 1, 1, 1)

    -- HP label + bar
    local hpLbl = tc.hpLabel
    GameUI.text(wildX + pad, wildY + 30, "HP", fs.hpText, hpLbl[1], hpLbl[2], hpLbl[3])
    Theme.drawHPBar(wildX + pad + 25, wildY + 32, wildW - pad * 2 - 25, Theme.sizes.hpBarHeight,
        b:getWildHPPercent())

    -- Type tag
    local wildSpecies = PokemonData.Species[b.wildPokemon.species]
    if wildSpecies then
        Theme.drawTypeTag(wildX + pad, wildY + 48, wildSpecies.type1)
    end

    -- =====================================================================
    -- Player Pokemon panel (bottom-right)
    -- =====================================================================
    local playerW, playerH = 280, 82
    local playerX, playerY = Layout.anchor(Layout.BOTTOM_RIGHT, playerW, playerH, 20, 135)

    Theme.drawPanel(playerX, playerY, playerW, playerH, {elevation = 3})

    -- Name + Level
    local playerName = PokemonData.GetDisplayName(b.playerPokemon)
    GameUI.text(playerX + pad, playerY + 8,
        playerName .. "  Lv." .. b.playerPokemon.level,
        fs.body, 1, 1, 1)

    -- HP label + bar
    GameUI.text(playerX + pad, playerY + 30, "HP", fs.hpText, hpLbl[1], hpLbl[2], hpLbl[3])
    Theme.drawHPBar(playerX + pad + 25, playerY + 32, playerW - pad * 2 - 25, Theme.sizes.hpBarHeight,
        b:getPlayerHPPercent())

    -- HP numbers
    local hpText = b.playerPokemon.currentHP .. " / " .. b.playerPokemon.maxHP
    local sec = tc.textSecondary
    GameUI.text(playerX + pad, playerY + 48, hpText, fs.caption, sec[1], sec[2], sec[3])

    -- Type tag
    local playerSpecies = PokemonData.Species[b.playerPokemon.species]
    if playerSpecies then
        Theme.drawTypeTag(playerX + pad, playerY + 62, playerSpecies.type1)
    end

    -- =====================================================================
    -- Action box (bottom center)
    -- =====================================================================
    local boxW = Layout.scaleW(0.55)
    local boxH = 115
    local boxX, boxY = Layout.anchor(Layout.BOTTOM_CENTER, boxW, boxH, 0, 15)

    Theme.drawPanel(boxX, boxY, boxW, boxH, {elevation = 5})

    local s = b.state

    if s == BattleSystem.STATE_CHOOSE then
        -- Prompt
        GameUI.text(boxX + pad, boxY + 10,
            "What will " .. playerName .. " do?",
            fs.body, 1, 1, 1)

        -- Fight button (cursor == 1)
        local btnY = boxY + 40
        local btnW = 130
        local btnH = 36
        local fc = tc.buttonFight
        local fightSel = BM.cursor == 1
        if fightSel then
            GameUI.rectOutline(boxX + pad - 2, btnY - 2, btnW + 4, btnH + 4, 1, 1, 1, 0.9, 2)
        end
        if GameUI.button(boxX + pad, btnY, btnW, btnH, "Fight", fc[1], fc[2], fc[3]) then
            b:selectFight()
            BM.cursor = 1
        end

        -- Run button (cursor == 2)
        local rc = tc.buttonRun
        local runSel = BM.cursor == 2
        if runSel then
            GameUI.rectOutline(boxX + pad + btnW + 15 - 2, btnY - 2, btnW + 4, btnH + 4, 1, 1, 1, 0.9, 2)
        end
        if GameUI.button(boxX + pad + btnW + 15, btnY, btnW, btnH, "Run", rc[1], rc[2], rc[3]) then
            b:selectRun()
        end

        -- Navigation hint
        local hc = tc.textHint
        GameUI.text(boxX + pad, boxY + boxH - 22,
            "[A/D] Select   [F] Confirm", fs.caption, hc[1], hc[2], hc[3], hc[4])

    elseif s == BattleSystem.STATE_MOVE_SELECT then
        -- Header
        local sec2 = tc.textSecondary
        GameUI.text(boxX + pad, boxY + 8, "Choose a move:", fs.caption, sec2[1], sec2[2], sec2[3])

        -- Move buttons (colored by type, 2-column grid)
        local moveW = 140
        local moveH = 34
        local cols = 2
        for i = 1, #b.playerPokemon.moves do
            local moveName = b.playerPokemon.moves[i]
            local moveData = PokemonData.Moves[moveName]
            local moveType = moveData and moveData.type or 0
            local typeCol = Theme.getTypeColor(moveType)
            local hasPP = b.playerPokemon.pp[i] > 0

            local col = math.floor((i - 1) % cols)
            local row = math.floor((i - 1) / cols)
            local bx = boxX + pad + col * (moveW + 10)
            local by = boxY + 28 + row * (moveH + 6)

            -- Dim if no PP
            local brightness = hasPP and 1.0 or 0.4
            local btnR = typeCol[1] * brightness
            local btnG = typeCol[2] * brightness
            local btnB = typeCol[3] * brightness

            -- Cursor highlight
            if BM.cursor == i then
                GameUI.rectOutline(bx - 2, by - 2, moveW + 4, moveH + 4, 1, 1, 1, 0.9, 2)
            end

            -- Button label with PP
            local pp = b.playerPokemon.pp[i]
            local maxPP = moveData and moveData.pp or "?"
            local label = moveName .. " " .. pp .. "/" .. maxPP

            if GameUI.button(bx, by, moveW, moveH, label, btnR, btnG, btnB) then
                if hasPP then
                    b:selectMove(i)
                    BM.cursor = 1
                end
            end
        end

        -- Navigation hint + Back
        local hc = tc.textHint
        GameUI.text(boxX + pad, boxY + boxH - 22,
            "[WASD] Select   [F] Confirm   [ESC] Back", fs.caption, hc[1], hc[2], hc[3], hc[4])

    else
        -- Message display
        local msg = b.currentMsg or ""
        GameUI.textWrapped(boxX + pad, boxY + pad, boxW - pad * 2,
            msg, fs.body, 1, 1, 1)

        -- Continue hint
        local hint = tc.textHint
        GameUI.text(boxX + pad, boxY + boxH - 25,
            "[F] Continue...", fs.caption, hint[1], hint[2], hint[3], hint[4])
    end
end

return BM
