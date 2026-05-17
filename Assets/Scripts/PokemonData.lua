-- PokemonData.lua — Species database, move database, type effectiveness, Pokemon instances
-- This is the game logic layer (Lua), NOT the engine (C++).

local PokemonData = {}

-- ═══ Type System ═════════════════════════════════════════════════════════════

PokemonData.Types = {
    Normal = 0, Fire = 1, Water = 2, Grass = 3,
    Electric = 4, Ground = 5, Flying = 6, Poison = 7, Bug = 8
}

-- Effectiveness table: [attacker][defender] = multiplier
local eff = {
    [0] = { [0]=1, [1]=1, [2]=1, [3]=1, [4]=1, [5]=1, [6]=1, [7]=1, [8]=1 }, -- Normal
    [1] = { [0]=1, [1]=0.5,[2]=0.5,[3]=2, [4]=1, [5]=1, [6]=1, [7]=1, [8]=2 }, -- Fire
    [2] = { [0]=1, [1]=2, [2]=0.5,[3]=0.5,[4]=1, [5]=2, [6]=1, [7]=1, [8]=1 }, -- Water
    [3] = { [0]=1, [1]=0.5,[2]=2, [3]=0.5,[4]=1, [5]=2, [6]=0.5,[7]=0.5,[8]=0.5}, -- Grass
    [4] = { [0]=1, [1]=1, [2]=2, [3]=0.5,[4]=0.5,[5]=0, [6]=2, [7]=1, [8]=1 }, -- Electric
    [5] = { [0]=1, [1]=2, [2]=1, [3]=0.5,[4]=2, [5]=1, [6]=0, [7]=2, [8]=0.5}, -- Ground
    [6] = { [0]=1, [1]=1, [2]=1, [3]=2, [4]=0.5,[5]=1, [6]=1, [7]=1, [8]=2 }, -- Flying
    [7] = { [0]=1, [1]=1, [2]=1, [3]=2, [4]=1, [5]=0.5,[6]=1, [7]=0.5,[8]=1 }, -- Poison
    [8] = { [0]=1, [1]=0.5,[2]=1, [3]=2, [4]=1, [5]=1, [6]=0.5,[7]=0.5,[8]=1 }, -- Bug
}

function PokemonData.GetEffectiveness(atkType, defType1, defType2)
    local e = eff[atkType] and eff[atkType][defType1] or 1.0
    if defType2 and defType2 ~= defType1 then
        e = e * (eff[atkType] and eff[atkType][defType2] or 1.0)
    end
    return e
end

-- ═══ Move Database ═══════════════════════════════════════════════════════════

PokemonData.Moves = {
    Tackle       = { type = 0, cat = "physical", power = 40, acc = 100, pp = 35 },
    Scratch      = { type = 0, cat = "physical", power = 40, acc = 100, pp = 35 },
    Growl        = { type = 0, cat = "status",   power = 0,  acc = 100, pp = 40 },
    Ember        = { type = 1, cat = "special",  power = 40, acc = 100, pp = 25 },
    Flamethrower = { type = 1, cat = "special",  power = 90, acc = 100, pp = 15 },
    ["Vine Whip"]= { type = 3, cat = "physical", power = 45, acc = 100, pp = 25 },
    ["Razor Leaf"]= { type = 3, cat = "physical", power = 55, acc = 95,  pp = 25 },
    ["Quick Attack"]= { type = 0, cat = "physical", power = 40, acc = 100, pp = 30 },
    Bite         = { type = 0, cat = "physical", power = 60, acc = 100, pp = 25 },
    ["Hyper Fang"]= { type = 0, cat = "physical", power = 80, acc = 90,  pp = 15 },
    Gust         = { type = 6, cat = "special",  power = 40, acc = 100, pp = 35 },
    ["Wing Attack"]= { type = 6, cat = "physical", power = 60, acc = 100, pp = 35 },
    Slash        = { type = 0, cat = "physical", power = 70, acc = 100, pp = 20 },
}

-- ═══ Species Database ════════════════════════════════════════════════════════

PokemonData.Species = {
    Charmander = {
        type1 = 1, type2 = 1, -- Fire
        hp = 39, atk = 52, def = 43, spAtk = 60, spDef = 50, spd = 65,
        learnset = { {1,"Scratch"}, {1,"Growl"}, {7,"Ember"}, {19,"Flamethrower"} },
        expYield = 62
    },
    Bulbasaur = {
        type1 = 3, type2 = 7, -- Grass/Poison
        hp = 45, atk = 49, def = 49, spAtk = 65, spDef = 65, spd = 45,
        learnset = { {1,"Tackle"}, {1,"Growl"}, {7,"Vine Whip"}, {20,"Razor Leaf"} },
        expYield = 64
    },
    Rattata = {
        type1 = 0, type2 = 0, -- Normal
        hp = 30, atk = 56, def = 35, spAtk = 25, spDef = 35, spd = 72,
        learnset = { {1,"Tackle"}, {4,"Quick Attack"}, {10,"Bite"}, {16,"Hyper Fang"} },
        expYield = 51
    },
    Pidgey = {
        type1 = 0, type2 = 6, -- Normal/Flying
        hp = 40, atk = 45, def = 40, spAtk = 35, spDef = 35, spd = 56,
        learnset = { {1,"Tackle"}, {5,"Gust"}, {12,"Quick Attack"}, {19,"Wing Attack"} },
        expYield = 50
    },
}

-- ═══ Pokemon Instance ════════════════════════════════════════════════════════

function PokemonData.CalcStat(base, iv, ev, level)
    return math.floor(((2 * base + iv + math.floor(ev / 4)) * level / 100) + 5)
end

function PokemonData.CalcHP(base, iv, ev, level)
    return math.floor(((2 * base + iv + math.floor(ev / 4)) * level / 100) + level + 10)
end

function PokemonData.CreatePokemon(speciesName, level)
    local sp = PokemonData.Species[speciesName]
    if not sp then return nil end

    local pokemon = {
        species = speciesName,
        nickname = "",
        level = level,
        iv = { hp = math.random(0,31), atk = math.random(0,31), def = math.random(0,31),
               spAtk = math.random(0,31), spDef = math.random(0,31), spd = math.random(0,31) },
        ev = { hp = 0, atk = 0, def = 0, spAtk = 0, spDef = 0, spd = 0 },
        moves = {},
        pp = {},
        exp = level * level * level,
    }

    -- Calculate stats
    pokemon.maxHP  = PokemonData.CalcHP(sp.hp, pokemon.iv.hp, pokemon.ev.hp, level)
    pokemon.atk    = PokemonData.CalcStat(sp.atk, pokemon.iv.atk, pokemon.ev.atk, level)
    pokemon.def    = PokemonData.CalcStat(sp.def, pokemon.iv.def, pokemon.ev.def, level)
    pokemon.spAtk  = PokemonData.CalcStat(sp.spAtk, pokemon.iv.spAtk, pokemon.ev.spAtk, level)
    pokemon.spDef  = PokemonData.CalcStat(sp.spDef, pokemon.iv.spDef, pokemon.ev.spDef, level)
    pokemon.spd    = PokemonData.CalcStat(sp.spd, pokemon.iv.spd, pokemon.ev.spd, level)
    pokemon.currentHP = pokemon.maxHP

    -- Learn moves for level
    local available = {}
    for _, entry in ipairs(sp.learnset) do
        if entry[1] <= level then table.insert(available, entry[2]) end
    end
    -- Take last 4
    local start = math.max(1, #available - 3)
    for i = start, #available do
        local moveName = available[i]
        table.insert(pokemon.moves, moveName)
        local moveData = PokemonData.Moves[moveName]
        table.insert(pokemon.pp, moveData and moveData.pp or 35)
    end

    return pokemon
end

function PokemonData.GetDisplayName(pokemon)
    if pokemon.nickname and pokemon.nickname ~= "" then return pokemon.nickname end
    return pokemon.species
end

return PokemonData
