#include "GameUI.h"
#include "ResourceManager.h"
#include <FluentGUI.h>
#include <SDL3/SDL_events.h>
#include <sstream>
#include <algorithm>
#include <cmath>

GameUI& GameUI::Instance() {
    static GameUI instance;
    return instance;
}

// ─────────────────────────────────────────────────────────────────────────────
// Per-frame lifecycle
// ─────────────────────────────────────────────────────────────────────────────

void GameUI::BeginFrame(float deltaTime) {
    mDeltaTime = deltaTime;
    mTextEditCmds.clear();
    mFrameScrollDelta = 0.0f;
}

void GameUI::ProcessEvent(const SDL_Event& event) {
    switch (event.type) {
        case SDL_EVENT_TEXT_INPUT:
            if (!mFocusedInput.empty())
                mTextEditCmds.push_back({TextCmd::Text, event.text.text});
            break;

        case SDL_EVENT_KEY_DOWN:
            if (!mFocusedInput.empty()) {
                switch (event.key.key) {
                    case SDLK_BACKSPACE:  mTextEditCmds.push_back({TextCmd::Backspace}); break;
                    case SDLK_DELETE:     mTextEditCmds.push_back({TextCmd::Delete}); break;
                    case SDLK_LEFT:       mTextEditCmds.push_back({TextCmd::Left}); break;
                    case SDLK_RIGHT:      mTextEditCmds.push_back({TextCmd::Right}); break;
                    case SDLK_HOME:       mTextEditCmds.push_back({TextCmd::Home}); break;
                    case SDLK_END:        mTextEditCmds.push_back({TextCmd::End}); break;
                    case SDLK_RETURN: case SDLK_KP_ENTER:
                        mTextEditCmds.push_back({TextCmd::Enter}); break;
                    case SDLK_ESCAPE:
                        mFocusedInput.clear(); break;
                    default: break;
                }
            }
            break;

        case SDL_EVENT_MOUSE_WHEEL:
            mFrameScrollDelta += event.wheel.y;
            break;

        default: break;
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Original primitives
// ─────────────────────────────────────────────────────────────────────────────

void GameUI::Rect(float x, float y, float w, float h,
                  float r, float g, float b, float a, float radius) {
    auto* ctx = FluentUI::GetContext();
    if (!ctx) return;
    ctx->renderer.DrawRectFilled(
        FluentUI::Vec2(x, y), FluentUI::Vec2(w, h),
        FluentUI::Color(r, g, b, a), radius);
}

void GameUI::RectOutline(float x, float y, float w, float h,
                         float r, float g, float b, float a, float thickness) {
    auto* ctx = FluentUI::GetContext();
    if (!ctx) return;
    FluentUI::Color col(r, g, b, a);
    auto& rend = ctx->renderer;
    rend.DrawRectFilled(FluentUI::Vec2(x, y), FluentUI::Vec2(w, thickness), col);
    rend.DrawRectFilled(FluentUI::Vec2(x, y + h - thickness), FluentUI::Vec2(w, thickness), col);
    rend.DrawRectFilled(FluentUI::Vec2(x, y + thickness), FluentUI::Vec2(thickness, h - thickness * 2), col);
    rend.DrawRectFilled(FluentUI::Vec2(x + w - thickness, y + thickness), FluentUI::Vec2(thickness, h - thickness * 2), col);
}

void GameUI::Text(float x, float y, const std::string& text,
                  float fontSize, float r, float g, float b, float a) {
    auto* ctx = FluentUI::GetContext();
    if (!ctx) return;
    ctx->renderer.DrawText(
        FluentUI::Vec2(x, y), text,
        FluentUI::Color(r, g, b, a), fontSize);
}

void GameUI::ProgressBar(float x, float y, float w, float h, float percent,
                         float fgR, float fgG, float fgB,
                         float bgR, float bgG, float bgB) {
    percent = std::max(0.0f, std::min(1.0f, percent));
    Rect(x, y, w, h, bgR, bgG, bgB, 1.0f, 3.0f);
    if (percent > 0.001f) {
        Rect(x + 1, y + 1, (w - 2) * percent, h - 2, fgR, fgG, fgB, 1.0f, 2.0f);
    }
}

bool GameUI::Button(float x, float y, float w, float h,
                    const std::string& label, float r, float g, float b) {
    bool hover = IsInside(x, y, w, h);
    float bright = hover ? 0.15f : 0.0f;

    Rect(x, y, w, h, r + bright, g + bright, b + bright, 0.95f, 4.0f);
    RectOutline(x, y, w, h, r + 0.2f, g + 0.2f, b + 0.2f, 0.8f, 1.0f);

    float textW = MeasureTextWidth(label, 14.0f);
    Text(x + (w - textW) * 0.5f, y + (h - 14.0f) * 0.5f,
         label, 14.0f, 1.0f, 1.0f, 1.0f);

    return hover && mMouseClicked;
}

float GameUI::MeasureTextWidth(const std::string& text, float fontSize) {
    auto* ctx = FluentUI::GetContext();
    if (!ctx) return text.size() * fontSize * 0.6f;
    return ctx->renderer.MeasureText(text, fontSize).x;
}

// ─────────────────────────────────────────────────────────────────────────────
// Extended primitives (C2)
// ─────────────────────────────────────────────────────────────────────────────

void GameUI::RectGradient(float x, float y, float w, float h,
                          float tlR, float tlG, float tlB, float tlA,
                          float trR, float trG, float trB, float trA,
                          float blR, float blG, float blB, float blA,
                          float brR, float brG, float brB, float brA) {
    auto* ctx = FluentUI::GetContext();
    if (!ctx) return;
    ctx->renderer.DrawRectGradient(
        FluentUI::Vec2(x, y), FluentUI::Vec2(w, h),
        FluentUI::Color(tlR, tlG, tlB, tlA),
        FluentUI::Color(trR, trG, trB, trA),
        FluentUI::Color(blR, blG, blB, blA),
        FluentUI::Color(brR, brG, brB, brA));
}

void GameUI::RectElevated(float x, float y, float w, float h,
                          float r, float g, float b, float a,
                          float radius, float elevation) {
    auto* ctx = FluentUI::GetContext();
    if (!ctx) return;
    ctx->renderer.DrawRectWithElevation(
        FluentUI::Vec2(x, y), FluentUI::Vec2(w, h),
        FluentUI::Color(r, g, b, a), radius, elevation);
}

void GameUI::Circle(float cx, float cy, float radius,
                    float r, float g, float b, float a, bool filled) {
    auto* ctx = FluentUI::GetContext();
    if (!ctx) return;
    ctx->renderer.DrawCircle(
        FluentUI::Vec2(cx, cy), radius,
        FluentUI::Color(r, g, b, a), filled);
}

void GameUI::Line(float x1, float y1, float x2, float y2,
                  float r, float g, float b, float a, float width) {
    auto* ctx = FluentUI::GetContext();
    if (!ctx) return;
    ctx->renderer.DrawLine(
        FluentUI::Vec2(x1, y1), FluentUI::Vec2(x2, y2),
        FluentUI::Color(r, g, b, a), width);
}

void GameUI::PushClip(float x, float y, float w, float h) {
    auto* ctx = FluentUI::GetContext();
    if (!ctx) return;
    ctx->renderer.PushClipRect(FluentUI::Vec2(x, y), FluentUI::Vec2(w, h));
}

void GameUI::PopClip() {
    auto* ctx = FluentUI::GetContext();
    if (!ctx) return;
    ctx->renderer.PopClipRect();
}

int GameUI::LoadTexture(const std::string& path) {
    unsigned int glId = ResourceManager::Instance().LoadTexture(path, false);
    if (glId == 0) return 0;

    int handle = mNextTextureHandle++;
    mTextureHandles[handle] = reinterpret_cast<void*>(static_cast<uintptr_t>(glId));
    return handle;
}

void GameUI::Image(float x, float y, float w, float h, int textureHandle,
                   float u0, float v0, float u1, float v1,
                   float tintR, float tintG, float tintB, float tintA,
                   float cornerRadius) {
    auto* ctx = FluentUI::GetContext();
    if (!ctx) return;

    auto it = mTextureHandles.find(textureHandle);
    if (it == mTextureHandles.end()) return;

    ctx->renderer.DrawImage(
        FluentUI::Vec2(x, y), FluentUI::Vec2(w, h),
        it->second,
        FluentUI::Vec2(u0, v0), FluentUI::Vec2(u1, v1),
        FluentUI::Color(tintR, tintG, tintB, tintA),
        cornerRadius);
}

void GameUI::TextWrapped(float x, float y, float maxWidth, const std::string& text,
                         float fontSize, float r, float g, float b, float a) {
    auto* ctx = FluentUI::GetContext();
    if (!ctx) return;

    float lineHeight = fontSize * 1.3f;
    float curY = 0;

    std::istringstream stream(text);
    std::string word;
    std::string currentLine;

    while (stream >> word) {
        std::string testLine = currentLine.empty() ? word : currentLine + " " + word;
        float testWidth = ctx->renderer.MeasureText(testLine, fontSize).x;

        if (testWidth > maxWidth && !currentLine.empty()) {
            ctx->renderer.DrawText(
                FluentUI::Vec2(x, y + curY), currentLine,
                FluentUI::Color(r, g, b, a), fontSize);
            curY += lineHeight;
            currentLine = word;
        } else {
            currentLine = testLine;
        }
    }

    if (!currentLine.empty()) {
        ctx->renderer.DrawText(
            FluentUI::Vec2(x, y + curY), currentLine,
            FluentUI::Color(r, g, b, a), fontSize);
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// M6: Font loading
// ─────────────────────────────────────────────────────────────────────────────

bool GameUI::LoadFont(const std::string& name, const std::string& path, int size) {
    auto* ctx = FluentUI::GetContext();
    if (!ctx) return false;
    return ctx->renderer.GetFontManager().LoadFont(name, path, size);
}

void GameUI::TextWithFont(float x, float y, const std::string& text, const std::string& fontName,
                          float fontSize, float r, float g, float b, float a) {
    auto* ctx = FluentUI::GetContext();
    if (!ctx) return;
    ctx->renderer.DrawTextWithFont(
        FluentUI::Vec2(x, y), text,
        FluentUI::Color(r, g, b, a), fontName, fontSize);
}

float GameUI::MeasureTextWidthWithFont(const std::string& text, const std::string& fontName, float fontSize) {
    auto* ctx = FluentUI::GetContext();
    if (!ctx) return text.size() * fontSize * 0.6f;
    return ctx->renderer.MeasureTextWithFont(text, fontName, fontSize).x;
}

// ─────────────────────────────────────────────────────────────────────────────
// M6: TextInput
// ─────────────────────────────────────────────────────────────────────────────

GameUI::TextInputResult GameUI::TextInput(const std::string& id, float x, float y, float w, float h,
                                           const std::string& currentText, float fontSize,
                                           const std::string& placeholder, int maxChars) {
    auto& state = mTextInputStates[id];
    bool focused = (mFocusedInput == id);

    // Click to focus / unfocus
    if (mMouseClicked) {
        if (IsInside(x, y, w, h)) {
            if (!focused) {
                mFocusedInput = id;
                state.text = currentText;
                state.cursorPos = static_cast<int>(currentText.size());
                state.caretTimer = 0.0f;
                focused = true;
            }
        } else if (focused) {
            mFocusedInput.clear();
            focused = false;
        }
    }

    bool submitted = false;

    // Process buffered text events
    if (focused) {
        for (auto& cmd : mTextEditCmds) {
            switch (cmd.type) {
                case TextCmd::Text:
                    if (static_cast<int>(state.text.size() + cmd.text.size()) <= maxChars) {
                        state.text.insert(state.cursorPos, cmd.text);
                        state.cursorPos += static_cast<int>(cmd.text.size());
                    }
                    break;
                case TextCmd::Backspace:
                    if (state.cursorPos > 0) {
                        state.text.erase(state.cursorPos - 1, 1);
                        state.cursorPos--;
                    }
                    break;
                case TextCmd::Delete:
                    if (state.cursorPos < static_cast<int>(state.text.size()))
                        state.text.erase(state.cursorPos, 1);
                    break;
                case TextCmd::Left:
                    if (state.cursorPos > 0) state.cursorPos--;
                    break;
                case TextCmd::Right:
                    if (state.cursorPos < static_cast<int>(state.text.size())) state.cursorPos++;
                    break;
                case TextCmd::Home:
                    state.cursorPos = 0;
                    break;
                case TextCmd::End:
                    state.cursorPos = static_cast<int>(state.text.size());
                    break;
                case TextCmd::Enter:
                    submitted = true;
                    break;
            }
        }
        state.caretTimer += mDeltaTime;
    }

    // Draw background
    float bgBright = focused ? 0.18f : 0.12f;
    Rect(x, y, w, h, bgBright, bgBright, bgBright + 0.04f, 0.95f, 4.0f);

    // Draw border
    float borderA = focused ? 0.7f : 0.3f;
    RectOutline(x, y, w, h, 0.4f, 0.4f, 0.5f, borderA, 1.0f);

    float textX = x + 8.0f;
    float textY = y + (h - fontSize) * 0.5f;
    const std::string& displayText = focused ? state.text : currentText;

    if (displayText.empty() && !placeholder.empty()) {
        Text(textX, textY, placeholder, fontSize, 0.5f, 0.5f, 0.5f, 0.5f);
    } else {
        PushClip(x + 4, y, w - 8, h);
        Text(textX, textY, displayText, fontSize, 1.0f, 1.0f, 1.0f, 1.0f);

        // Caret
        if (focused) {
            bool caretVisible = (static_cast<int>(state.caretTimer * 2.0f) % 2 == 0);
            if (caretVisible) {
                std::string beforeCaret = state.text.substr(0, state.cursorPos);
                float caretX = textX + MeasureTextWidth(beforeCaret, fontSize);
                Line(caretX, y + 4, caretX, y + h - 4, 1.0f, 1.0f, 1.0f, 0.9f, 1.5f);
            }
        }
        PopClip();
    }

    return {focused ? state.text : currentText, submitted};
}

// ─────────────────────────────────────────────────────────────────────────────
// M6: ScrollView
// ─────────────────────────────────────────────────────────────────────────────

float GameUI::BeginScroll(const std::string& id, float x, float y, float w, float h, float contentHeight) {
    auto& state = mScrollStates[id];

    // Scroll wheel input when mouse is inside
    if (IsInside(x, y, w, h) && mFrameScrollDelta != 0.0f) {
        state.scrollY -= mFrameScrollDelta * 40.0f;
    }

    float maxScroll = std::max(0.0f, contentHeight - h);
    state.scrollY = std::clamp(state.scrollY, 0.0f, maxScroll);

    PushClip(x, y, w, h);

    mActiveScrollId = id;
    mActiveScrollX = x;
    mActiveScrollY = y;
    mActiveScrollW = w;
    mActiveScrollH = h;
    mActiveScrollContentH = contentHeight;

    return state.scrollY;
}

void GameUI::EndScroll() {
    PopClip();

    // Draw scrollbar if content overflows
    auto it = mScrollStates.find(mActiveScrollId);
    if (it != mScrollStates.end() && mActiveScrollContentH > mActiveScrollH) {
        float ratio = mActiveScrollH / mActiveScrollContentH;
        float barH = std::max(ratio * mActiveScrollH, 20.0f);
        float maxScroll = mActiveScrollContentH - mActiveScrollH;
        float barY = mActiveScrollY + (it->second.scrollY / maxScroll) * (mActiveScrollH - barH);
        float barX = mActiveScrollX + mActiveScrollW - 5.0f;
        Rect(barX, barY, 4.0f, barH, 0.5f, 0.5f, 0.5f, 0.4f, 2.0f);
    }

    mActiveScrollId.clear();
}

// ─────────────────────────────────────────────────────────────────────────────
// M6: 9-slice
// ─────────────────────────────────────────────────────────────────────────────

void GameUI::NineSlice(float x, float y, float w, float h, int textureHandle,
                       float cornerSize, float texW, float texH) {
    float cs = cornerSize;
    float cu = cs / texW;
    float cv = cs / texH;
    float innerW = w - cs * 2;
    float innerH = h - cs * 2;

    // Top row
    Image(x,             y,          cs,     cs,     textureHandle, 0,        0,        cu,       cv);
    Image(x + cs,        y,          innerW, cs,     textureHandle, cu,       0,        1.f - cu, cv);
    Image(x + w - cs,    y,          cs,     cs,     textureHandle, 1.f - cu, 0,        1.f,      cv);
    // Middle row
    Image(x,             y + cs,     cs,     innerH, textureHandle, 0,        cv,       cu,       1.f - cv);
    Image(x + cs,        y + cs,     innerW, innerH, textureHandle, cu,       cv,       1.f - cu, 1.f - cv);
    Image(x + w - cs,    y + cs,     cs,     innerH, textureHandle, 1.f - cu, cv,       1.f,      1.f - cv);
    // Bottom row
    Image(x,             y + h - cs, cs,     cs,     textureHandle, 0,        1.f - cv, cu,       1.f);
    Image(x + cs,        y + h - cs, innerW, cs,     textureHandle, cu,       1.f - cv, 1.f - cu, 1.f);
    Image(x + w - cs,    y + h - cs, cs,     cs,     textureHandle, 1.f - cu, 1.f - cv, 1.f,      1.f);
}

// ─────────────────────────────────────────────────────────────────────────────
// M6: Sprite frame
// ─────────────────────────────────────────────────────────────────────────────

void GameUI::SpriteFrame(float x, float y, float w, float h, int textureHandle,
                         int frameIndex, int framesPerRow, int frameW, int frameH,
                         int texW, int texH) {
    int col = frameIndex % framesPerRow;
    int row = frameIndex / framesPerRow;

    float u0 = static_cast<float>(col * frameW) / texW;
    float v0 = static_cast<float>(row * frameH) / texH;
    float u1 = static_cast<float>((col + 1) * frameW) / texW;
    float v1 = static_cast<float>((row + 1) * frameH) / texH;

    Image(x, y, w, h, textureHandle, u0, v0, u1, v1);
}

// ─────────────────────────────────────────────────────────────────────────────
// Input
// ─────────────────────────────────────────────────────────────────────────────

void GameUI::SetMouseState(float mx, float my, bool clicked) {
    mMouseX = mx;
    mMouseY = my;
    mMouseClicked = clicked;
}

bool GameUI::IsInside(float x, float y, float w, float h) const {
    return mMouseX >= x && mMouseX <= x + w && mMouseY >= y && mMouseY <= y + h;
}
