-- UILayout.lua — Screen anchoring and responsive positioning system

local Layout = {}

-- Anchor constants (vertical prefix + horizontal suffix)
Layout.TOP_LEFT      = "tl"
Layout.TOP_CENTER    = "tc"
Layout.TOP_RIGHT     = "tr"
Layout.CENTER_LEFT   = "cl"
Layout.CENTER        = "cc"
Layout.CENTER_RIGHT  = "cr"
Layout.BOTTOM_LEFT   = "bl"
Layout.BOTTOM_CENTER = "bc"
Layout.BOTTOM_RIGHT  = "br"

-- Returns x,y position for a widget of size (w,h) anchored to the given edge/corner.
-- marginX/marginY push the widget inward from the anchor edge.
function Layout.anchor(anchor, w, h, marginX, marginY)
    marginX = marginX or 0
    marginY = marginY or 0
    local sw = GameUI.screenWidth()
    local sh = GameUI.screenHeight()

    local x, y = 0, 0

    -- Horizontal
    local hAnchor = anchor:sub(2, 2)
    if hAnchor == "l" then
        x = marginX
    elseif hAnchor == "c" then
        x = (sw - w) / 2 + marginX
    elseif hAnchor == "r" then
        x = sw - w - marginX
    end

    -- Vertical
    local vAnchor = anchor:sub(1, 1)
    if vAnchor == "t" then
        y = marginY
    elseif vAnchor == "c" then
        y = (sh - h) / 2 + marginY
    elseif vAnchor == "b" then
        y = sh - h - marginY
    end

    return x, y
end

-- Scale a fraction (0-1) to screen width
function Layout.scaleW(fraction)
    return GameUI.screenWidth() * fraction
end

-- Scale a fraction (0-1) to screen height
function Layout.scaleH(fraction)
    return GameUI.screenHeight() * fraction
end

return Layout
