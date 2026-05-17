-- BattleSystem.lua — Turn-based battle logic
-- All game logic runs in Lua. C++ only provides rendering and input.

local PokemonData = require("PokemonData")

local Battle = {}
Battle.__index = Battle

-- States
Battle.STATE_NONE       = 0
Battle.STATE_INTRO      = 1
Battle.STATE_CHOOSE     = 2
Battle.STATE_MOVE_SELECT = 3
Battle.STATE_MESSAGES   = 4
Battle.STATE_WON        = 5
Battle.STATE_LOST       = 6
Battle.STATE_RAN        = 7
Battle.STATE_ENDED      = 8

function Battle.new()
    return setmetatable({
        state = Battle.STATE_NONE,
        playerPokemon = nil,
        wildPokemon = nil,
        messages = {},
        msgIndex = 0,
        currentMsg = "",
    }, Battle)
end

function Battle:startWild(playerPkmn, wildPkmn)
    self.playerPokemon = playerPkmn
    self.wildPokemon = wildPkmn
    self.messages = {}
    self.msgIndex = 0

    self:pushMsg("A wild " .. PokemonData.GetDisplayName(wildPkmn) .. " appeared!")
    self:pushMsg("Go, " .. PokemonData.GetDisplayName(playerPkmn) .. "!")
    self.state = Battle.STATE_INTRO
    self:showNextMsg()
end

function Battle:pushMsg(msg)
    table.insert(self.messages, msg)
end

function Battle:showNextMsg()
    self.msgIndex = self.msgIndex + 1
    if self.msgIndex <= #self.messages then
        self.currentMsg = self.messages[self.msgIndex]
    end
end

function Battle:advance()
    if self.state == Battle.STATE_ENDED then return end

    if self.msgIndex < #self.messages then
        self:showNextMsg()
    else
        self.messages = {}
        self.msgIndex = 0

        if self.state == Battle.STATE_WON or self.state == Battle.STATE_LOST or self.state == Battle.STATE_RAN then
            self.state = Battle.STATE_ENDED
        elseif self.state == Battle.STATE_INTRO then
            self.state = Battle.STATE_CHOOSE
        elseif self.state == Battle.STATE_MESSAGES then
            self:checkBattleEnd()
            if self.state == Battle.STATE_MESSAGES then
                self.state = Battle.STATE_CHOOSE
            end
        end
    end
end

function Battle:selectFight()
    if self.state ~= Battle.STATE_CHOOSE then return end
    self.state = Battle.STATE_MOVE_SELECT
end

function Battle:selectMove(moveIndex)
    if self.state ~= Battle.STATE_MOVE_SELECT then return end
    local pkmn = self.playerPokemon
    if not pkmn.moves[moveIndex] or pkmn.pp[moveIndex] <= 0 then return end
    self:executeTurn(moveIndex)
end

function Battle:selectRun()
    if self.state ~= Battle.STATE_CHOOSE then return end
    self.messages = {}
    self.msgIndex = 0

    local chance = math.floor(self.playerPokemon.spd * 128 / math.max(1, self.wildPokemon.spd)) + 30
    if math.random(0, 255) < chance then
        self:pushMsg("Got away safely!")
        self.state = Battle.STATE_RAN
    else
        self:pushMsg("Can't escape!")
        self:wildAttack()
        self.state = Battle.STATE_MESSAGES
    end
    self:showNextMsg()
end

function Battle:executeTurn(playerMoveIdx)
    self.messages = {}
    self.msgIndex = 0

    local p = self.playerPokemon
    local w = self.wildPokemon
    local pSp = PokemonData.Species[p.species]
    local wSp = PokemonData.Species[w.species]

    -- Pick wild move
    local wildMoveIdx = nil
    for i = 1, #w.moves do
        if w.pp[i] > 0 then wildMoveIdx = i; break end
    end

    local playerFirst = p.spd >= w.spd

    local function doAttack(attacker, defender, moveIdx, isPlayer, atkSp, defSp)
        if not moveIdx then return end
        if attacker.currentHP <= 0 or defender.currentHP <= 0 then return end

        local moveName = attacker.moves[moveIdx]
        local move = PokemonData.Moves[moveName]
        if not move then return end

        local prefix = isPlayer and (PokemonData.GetDisplayName(attacker) .. " used ")
                                 or ("Wild " .. PokemonData.GetDisplayName(attacker) .. " used ")
        self:pushMsg(prefix .. moveName .. "!")

        if move.power > 0 then
            -- Accuracy check
            if math.random(1, 100) > move.acc then
                self:pushMsg("It missed!")
                return
            end

            local dmg = self:calcDamage(attacker, defender, move, atkSp, defSp)
            defender.currentHP = math.max(0, defender.currentHP - dmg)
            attacker.pp[moveIdx] = attacker.pp[moveIdx] - 1

            -- Effectiveness
            local e = PokemonData.GetEffectiveness(move.type, defSp.type1, defSp.type2)
            if e >= 2.0 then self:pushMsg("It's super effective!")
            elseif e > 0 and e <= 0.5 then self:pushMsg("It's not very effective...")
            elseif e == 0 then self:pushMsg("It had no effect!") end

            if defender.currentHP <= 0 then
                if isPlayer then
                    self:pushMsg("Wild " .. PokemonData.GetDisplayName(defender) .. " fainted!")
                else
                    self:pushMsg(PokemonData.GetDisplayName(defender) .. " fainted!")
                end
            end
        else
            self:pushMsg("But nothing happened!")
        end
    end

    if playerFirst then
        doAttack(p, w, playerMoveIdx, true, pSp, wSp)
        doAttack(w, p, wildMoveIdx, false, wSp, pSp)
    else
        doAttack(w, p, wildMoveIdx, false, wSp, pSp)
        doAttack(p, w, playerMoveIdx, true, pSp, wSp)
    end

    self.state = Battle.STATE_MESSAGES
    self:showNextMsg()
end

function Battle:wildAttack()
    local w = self.wildPokemon
    local wSp = PokemonData.Species[w.species]
    local pSp = PokemonData.Species[self.playerPokemon.species]
    for i = 1, #w.moves do
        if w.pp[i] > 0 then
            local moveName = w.moves[i]
            local move = PokemonData.Moves[moveName]
            if move and move.power > 0 then
                self:pushMsg("Wild " .. PokemonData.GetDisplayName(w) .. " used " .. moveName .. "!")
                local dmg = self:calcDamage(w, self.playerPokemon, move, wSp, pSp)
                self.playerPokemon.currentHP = math.max(0, self.playerPokemon.currentHP - dmg)
            end
            return
        end
    end
end

function Battle:calcDamage(attacker, defender, move, atkSp, defSp)
    local atkStat = move.cat == "physical" and attacker.atk or attacker.spAtk
    local defStat = move.cat == "physical" and defender.def or defender.spDef

    local base = ((2 * attacker.level / 5 + 2) * move.power * atkStat / defStat) / 50 + 2

    -- STAB
    if move.type == atkSp.type1 or move.type == atkSp.type2 then
        base = base * 1.5
    end

    -- Type effectiveness
    base = base * PokemonData.GetEffectiveness(move.type, defSp.type1, defSp.type2)

    -- Critical (1/16)
    if math.random(1, 16) == 1 then base = base * 1.5 end

    -- Random 85-100%
    base = base * math.random(85, 100) / 100

    return math.max(1, math.floor(base))
end

function Battle:checkBattleEnd()
    if self.wildPokemon.currentHP <= 0 then
        local wSp = PokemonData.Species[self.wildPokemon.species]
        if wSp and self.playerPokemon.currentHP > 0 then
            local expGain = math.floor(wSp.expYield * self.wildPokemon.level / 7)
            self.playerPokemon.exp = self.playerPokemon.exp + expGain
            self:pushMsg(PokemonData.GetDisplayName(self.playerPokemon) .. " gained " .. expGain .. " EXP!")

            -- Level up check
            local nextLvExp = (self.playerPokemon.level + 1)^3
            while self.playerPokemon.exp >= nextLvExp and self.playerPokemon.level < 100 do
                self.playerPokemon.level = self.playerPokemon.level + 1
                local sp = PokemonData.Species[self.playerPokemon.species]
                if sp then
                    local oldMaxHP = self.playerPokemon.maxHP
                    self.playerPokemon.maxHP = PokemonData.CalcHP(sp.hp, self.playerPokemon.iv.hp, self.playerPokemon.ev.hp, self.playerPokemon.level)
                    self.playerPokemon.atk = PokemonData.CalcStat(sp.atk, self.playerPokemon.iv.atk, self.playerPokemon.ev.atk, self.playerPokemon.level)
                    self.playerPokemon.def = PokemonData.CalcStat(sp.def, self.playerPokemon.iv.def, self.playerPokemon.ev.def, self.playerPokemon.level)
                    self.playerPokemon.spAtk = PokemonData.CalcStat(sp.spAtk, self.playerPokemon.iv.spAtk, self.playerPokemon.ev.spAtk, self.playerPokemon.level)
                    self.playerPokemon.spDef = PokemonData.CalcStat(sp.spDef, self.playerPokemon.iv.spDef, self.playerPokemon.ev.spDef, self.playerPokemon.level)
                    self.playerPokemon.spd = PokemonData.CalcStat(sp.spd, self.playerPokemon.iv.spd, self.playerPokemon.ev.spd, self.playerPokemon.level)
                    self.playerPokemon.currentHP = self.playerPokemon.currentHP + (self.playerPokemon.maxHP - oldMaxHP)
                end
                self:pushMsg(PokemonData.GetDisplayName(self.playerPokemon) .. " grew to level " .. self.playerPokemon.level .. "!")
                nextLvExp = (self.playerPokemon.level + 1)^3
            end
        end
        self.state = Battle.STATE_WON
        self:showNextMsg()
    elseif self.playerPokemon.currentHP <= 0 then
        self:pushMsg("You blacked out!")
        self.state = Battle.STATE_LOST
        self:showNextMsg()
    end
end

function Battle:getPlayerHPPercent()
    if not self.playerPokemon or self.playerPokemon.maxHP == 0 then return 0 end
    return self.playerPokemon.currentHP / self.playerPokemon.maxHP
end

function Battle:getWildHPPercent()
    if not self.wildPokemon or self.wildPokemon.maxHP == 0 then return 0 end
    return self.wildPokemon.currentHP / self.wildPokemon.maxHP
end

return Battle
