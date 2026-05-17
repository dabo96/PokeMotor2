-- UITheme.lua — Pokemon Sword/Shield inspired visual theme
-- Provides color palette, sizes, and reusable drawing helpers.

local Theme = {}

-- ============================================================================
-- Color Palette
-- ============================================================================
Theme.colors = {
    -- Panel backgrounds (dark semi-transparent)
    panelBg     = {0.12, 0.12, 0.18, 0.92},
    panelBorder = {0.35, 0.40, 0.55, 0.6},

    -- Gradient corners for panels (subtle dark gradient)
    panelGradTL = {0.16, 0.16, 0.24, 0.95},
    panelGradTR = {0.13, 0.13, 0.20, 0.95},
    panelGradBL = {0.10, 0.10, 0.16, 0.95},
    panelGradBR = {0.08, 0.08, 0.13, 0.95},

    -- Text
    textPrimary   = {1.0, 1.0, 1.0, 1.0},
    textSecondary = {0.7, 0.7, 0.8, 1.0},
    textHint      = {0.5, 0.5, 0.6, 0.8},
    textSpeaker   = {0.4, 0.85, 1.0, 1.0},

    -- HP bar (by percentage thresholds)
    hpHigh   = {0.2, 0.85, 0.3},
    hpMedium = {1.0, 0.8, 0.15},
    hpLow    = {0.9, 0.2, 0.15},
    hpBg     = {0.15, 0.15, 0.2},

    -- HP label text
    hpLabel = {0.95, 0.75, 0.2},

    -- Type colors (indices match PokemonData.Types)
    typeColors = {
        [0] = {0.66, 0.66, 0.47},  -- Normal
        [1] = {0.93, 0.51, 0.19},  -- Fire
        [2] = {0.39, 0.56, 0.94},  -- Water
        [3] = {0.47, 0.78, 0.30},  -- Grass
        [4] = {0.97, 0.82, 0.17},  -- Electric
        [5] = {0.88, 0.75, 0.40},  -- Ground
        [6] = {0.66, 0.56, 0.95},  -- Flying
        [7] = {0.64, 0.24, 0.64},  -- Poison
        [8] = {0.66, 0.73, 0.10},  -- Bug
    },

    -- Type names (for display)
    typeNames = {
        [0] = "Normal", [1] = "Fire", [2] = "Water", [3] = "Grass",
        [4] = "Electric", [5] = "Ground", [6] = "Flying", [7] = "Poison", [8] = "Bug",
    },

    -- Buttons
    buttonFight = {0.18, 0.35, 0.55},
    buttonRun   = {0.50, 0.22, 0.22},
    buttonBack  = {0.30, 0.22, 0.22},
}

-- ============================================================================
-- Standard Sizes
-- ============================================================================
Theme.sizes = {
    panelRadius   = 12,
    buttonRadius  = 8,
    panelBorder   = 1.5,
    elevation     = 4,
    padding       = 12,
    hpBarHeight   = 10,
    fontSize = {
        title   = 20,
        body    = 15,
        caption = 12,
        hpText  = 11,
        button  = 14,
    },
}

-- ============================================================================
-- Helper: unpack color table into r,g,b,a
-- ============================================================================
local function uc(c)
    return c[1], c[2], c[3], c[4] or 1.0
end

-- ============================================================================
-- drawPanel — gradient panel with elevation shadow and border
-- ============================================================================
function Theme.drawPanel(x, y, w, h, opts)
    opts = opts or {}
    local r = opts.radius or Theme.sizes.panelRadius
    local elev = opts.elevation or Theme.sizes.elevation
    local c = Theme.colors

    -- Elevation shadow (drawn first, behind everything)
    if elev > 0 then
        GameUI.rectElevated(x, y, w, h,
            c.panelBg[1], c.panelBg[2], c.panelBg[3], c.panelBg[4],
            r, elev)
    end

    -- Gradient fill (clipped to panel area)
    GameUI.pushClip(x, y, w, h)
    local tl = opts.gradTL or c.panelGradTL
    local tr = opts.gradTR or c.panelGradTR
    local bl = opts.gradBL or c.panelGradBL
    local br = opts.gradBR or c.panelGradBR
    GameUI.rectGradient(x, y, w, h,
        tl[1], tl[2], tl[3], tl[4] or 0.95,
        tr[1], tr[2], tr[3], tr[4] or 0.95,
        bl[1], bl[2], bl[3], bl[4] or 0.95,
        br[1], br[2], br[3], br[4] or 0.95)
    GameUI.popClip()

    -- Border
    local bc = opts.borderColor or c.panelBorder
    GameUI.rectOutline(x, y, w, h, bc[1], bc[2], bc[3], bc[4] or 0.6, Theme.sizes.panelBorder)
end

-- ============================================================================
-- drawHPBar — HP bar with color based on percentage (green/yellow/red)
-- ============================================================================
function Theme.drawHPBar(x, y, w, h, percent)
    local c = Theme.colors
    percent = math.max(0, math.min(1, percent))

    -- Background
    GameUI.rect(x, y, w, h, c.hpBg[1], c.hpBg[2], c.hpBg[3], 1.0, 3)

    if percent > 0.001 then
        -- Choose color based on HP %
        local fg
        if percent > 0.5 then fg = c.hpHigh
        elseif percent > 0.2 then fg = c.hpMedium
        else fg = c.hpLow end

        -- Gradient fill (brighter top to darker bottom)
        local fillW = (w - 2) * percent
        GameUI.pushClip(x + 1, y + 1, fillW, h - 2)
        GameUI.rectGradient(x + 1, y + 1, fillW, h - 2,
            fg[1] * 1.2, fg[2] * 1.2, fg[3] * 1.2, 1,
            fg[1] * 1.2, fg[2] * 1.2, fg[3] * 1.2, 1,
            fg[1] * 0.8, fg[2] * 0.8, fg[3] * 0.8, 1,
            fg[1] * 0.8, fg[2] * 0.8, fg[3] * 0.8, 1)
        GameUI.popClip()
    end
end

-- ============================================================================
-- drawTypeTag — small colored tag showing a Pokemon type
-- ============================================================================
function Theme.drawTypeTag(x, y, typeId)
    local c = Theme.colors
    local tc = c.typeColors[typeId] or c.typeColors[0]
    local name = c.typeNames[typeId] or "???"
    local tagW = GameUI.measureText(name, Theme.sizes.fontSize.caption) + 16
    local tagH = 20

    GameUI.rect(x, y, tagW, tagH, tc[1], tc[2], tc[3], 0.9, 4)
    GameUI.text(x + 8, y + 3, name, Theme.sizes.fontSize.caption, 1, 1, 1)
    return tagW
end

-- ============================================================================
-- drawButton — themed button (delegates to GameUI.button for click detection)
-- ============================================================================
function Theme.drawButton(x, y, w, h, label, opts)
    opts = opts or {}
    local bg = opts.color or Theme.colors.buttonFight
    return GameUI.button(x, y, w, h, label, bg[1], bg[2], bg[3])
end

-- ============================================================================
-- getTypeColor — returns color table for a type ID
-- ============================================================================
function Theme.getTypeColor(typeId)
    return Theme.colors.typeColors[typeId] or Theme.colors.typeColors[0]
end

return Theme
