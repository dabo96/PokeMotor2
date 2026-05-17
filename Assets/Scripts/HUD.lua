-- HUD.lua — Exploration HUD (party health, zone name)
-- Called from C++ App::RenderUI() when in Playing mode and not in battle/dialogue.

local Theme = require("UITheme")
local Layout = require("UILayout")

local HUD = {}

-- Optional: zone name display with fade
HUD.zoneName = ""
HUD.zoneAlpha = 0
HUD.zoneFadeTimer = 0

function HUD.SetZone(name)
    if name and name ~= HUD.zoneName then
        HUD.zoneName = name
        HUD.zoneAlpha = 1.0
        HUD.zoneFadeTimer = 3.0  -- show for 3 seconds then fade
    end
end

function HUD.Draw(playerTeam, dt)
    dt = dt or 0
    local sw = GameUI.screenWidth()
    local sh = GameUI.screenHeight()
    local tc = Theme.colors
    local fs = Theme.sizes.fontSize

    -- =====================================================================
    -- Party health dots (top-right)
    -- =====================================================================
    if playerTeam then
        local count = #playerTeam
        if count > 0 then
            local dotR = 5
            local spacing = 14
            local totalW = count * spacing
            local startX = sw - 20 - totalW
            local y = 15

            -- Small background pill
            GameUI.rect(startX - 6, y - 8, totalW + 12, 16, 0.08, 0.08, 0.12, 0.5, 8)

            for i = 1, count do
                local p = playerTeam[i]
                local pct = p.currentHP / p.maxHP
                local fg
                if pct > 0.5 then fg = tc.hpHigh
                elseif pct > 0.2 then fg = tc.hpMedium
                elseif pct > 0 then fg = tc.hpLow
                else fg = {0.3, 0.3, 0.3} end

                local cx = startX + (i - 1) * spacing
                GameUI.circle(cx, y, dotR, fg[1], fg[2], fg[3], 0.9, true)
            end
        end
    end

    -- =====================================================================
    -- Zone name (top center, fades out after appearing)
    -- =====================================================================
    if HUD.zoneAlpha > 0.01 then
        -- Fade out after timer expires
        if HUD.zoneFadeTimer > 0 then
            HUD.zoneFadeTimer = HUD.zoneFadeTimer - dt
        else
            HUD.zoneAlpha = math.max(0, HUD.zoneAlpha - dt * 0.8)
        end

        local tw = GameUI.measureText(HUD.zoneName, fs.title)
        local zx = (sw - tw) / 2
        local zy = 18

        -- Background pill
        GameUI.rect(zx - 15, zy - 6, tw + 30, fs.title + 12,
            0.08, 0.08, 0.12, 0.5 * HUD.zoneAlpha, 10)

        GameUI.text(zx, zy, HUD.zoneName, fs.title, 1, 1, 1, HUD.zoneAlpha)
    end
end

return HUD
