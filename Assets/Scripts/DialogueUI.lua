-- DialogueUI.lua — Renders NPC dialogue and interaction hints using GameUI + Theme

local Theme = require("UITheme")
local Layout = require("UILayout")

local DialogueUI = {}

function DialogueUI.Draw()
    local pad = Theme.sizes.padding
    local fs = Theme.sizes.fontSize
    local tc = Theme.colors

    -- When not in dialogue, show interaction hint if near an NPC
    if not Dialogue.isActive() then
        if Dialogue.hasNearbyNPC() then
            local hint = "[F] Talk"
            local hw = GameUI.measureText(hint, fs.body)
            local sw = GameUI.screenWidth()
            local sh = GameUI.screenHeight()
            -- Small pill behind the hint text
            local pillW = hw + 20
            local pillH = 28
            local pillX = (sw - pillW) / 2
            local pillY = sh - 62
            GameUI.rect(pillX, pillY, pillW, pillH, 0.08, 0.08, 0.12, 0.7, 6)
            GameUI.text(pillX + 10, pillY + 6, hint, fs.body, 0.8, 0.8, 0.9)
        end
        return
    end

    -- Dialogue box
    local boxW = Layout.scaleW(0.65)
    local boxH = 120
    local boxX, boxY = Layout.anchor(Layout.BOTTOM_CENTER, boxW, boxH, 0, 30)

    Theme.drawPanel(boxX, boxY, boxW, boxH)

    -- Speaker name
    local speaker = Dialogue.getSpeakerName()
    local sc = tc.textSpeaker
    GameUI.text(boxX + pad, boxY + pad, speaker, fs.body, sc[1], sc[2], sc[3])

    -- Separator line under speaker name
    local lineY = boxY + pad + fs.body + 4
    GameUI.line(boxX + pad, lineY, boxX + boxW - pad, lineY,
        tc.panelBorder[1], tc.panelBorder[2], tc.panelBorder[3], 0.3, 1)

    -- Dialogue text (word-wrapped)
    local textY = lineY + 6
    GameUI.textWrapped(boxX + pad, textY, boxW - pad * 2,
        Dialogue.getCurrentLine(), fs.body, 1, 1, 1)

    -- Continue/close hint
    local isLast = Dialogue.isLastLine()
    local hintText = isLast and "[F] Close" or "[F] Continue..."
    local hc = tc.textHint
    GameUI.text(boxX + pad, boxY + boxH - 22,
        hintText, fs.caption, hc[1], hc[2], hc[3], hc[4])
end

return DialogueUI
