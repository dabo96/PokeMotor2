#pragma once
#include <string>
#include <functional>
#include <unordered_map>
#include <vector>
#include <glm/glm.hpp>

union SDL_Event;

// Dialogue state bridge (C++ updates, Lua reads for rendering)
struct DialogueState {
    bool active = false;
    std::string speakerName;
    std::string currentLine;
    int lineIndex = 0;
    int lineCount = 0;
    bool nearbyNPC = false;
};

// In-game UI system exposed to Lua.
// Internally uses FluentUI renderer for drawing, but presents a game-focused API.
// All coordinates are in screen pixels (0,0 = top-left).

class GameUI {
public:
    static GameUI& Instance();

    // Per-frame lifecycle
    void BeginFrame(float deltaTime);
    void ProcessEvent(const SDL_Event& event);

    void SetScreenSize(int w, int h) { mWidth = w; mHeight = h; }
    int GetWidth() const { return mWidth; }
    int GetHeight() const { return mHeight; }

    // --- Original primitives ---

    void Rect(float x, float y, float w, float h,
              float r, float g, float b, float a = 0.95f, float radius = 0.0f);

    void RectOutline(float x, float y, float w, float h,
                     float r, float g, float b, float a = 1.0f, float thickness = 2.0f);

    void Text(float x, float y, const std::string& text,
              float fontSize, float r, float g, float b, float a = 1.0f);

    void ProgressBar(float x, float y, float w, float h,
                     float percent,
                     float fgR, float fgG, float fgB,
                     float bgR = 0.2f, float bgG = 0.2f, float bgB = 0.2f);

    bool Button(float x, float y, float w, float h,
                const std::string& label,
                float r, float g, float b);

    float MeasureTextWidth(const std::string& text, float fontSize);

    // --- Extended primitives (C2) ---

    void RectGradient(float x, float y, float w, float h,
                      float tlR, float tlG, float tlB, float tlA,
                      float trR, float trG, float trB, float trA,
                      float blR, float blG, float blB, float blA,
                      float brR, float brG, float brB, float brA);

    void RectElevated(float x, float y, float w, float h,
                      float r, float g, float b, float a = 0.95f,
                      float radius = 0.0f, float elevation = 4.0f);

    void Circle(float cx, float cy, float radius,
                float r, float g, float b, float a = 1.0f, bool filled = true);

    void Line(float x1, float y1, float x2, float y2,
              float r, float g, float b, float a = 1.0f, float width = 1.0f);

    void PushClip(float x, float y, float w, float h);
    void PopClip();

    int LoadTexture(const std::string& path);
    void Image(float x, float y, float w, float h, int textureHandle,
               float u0 = 0, float v0 = 0, float u1 = 1, float v1 = 1,
               float tintR = 1, float tintG = 1, float tintB = 1, float tintA = 1,
               float cornerRadius = 0);

    void TextWrapped(float x, float y, float maxWidth, const std::string& text,
                     float fontSize, float r, float g, float b, float a = 1.0f);

    // --- M6: Font loading ---

    bool LoadFont(const std::string& name, const std::string& path, int size = 16);
    void TextWithFont(float x, float y, const std::string& text, const std::string& fontName,
                      float fontSize, float r, float g, float b, float a = 1.0f);
    float MeasureTextWidthWithFont(const std::string& text, const std::string& fontName, float fontSize);

    // --- M6: TextInput ---

    struct TextInputResult {
        std::string text;
        bool submitted = false;
    };
    TextInputResult TextInput(const std::string& id, float x, float y, float w, float h,
                              const std::string& currentText, float fontSize = 15.0f,
                              const std::string& placeholder = "", int maxChars = 256);

    // --- M6: ScrollView ---

    float BeginScroll(const std::string& id, float x, float y, float w, float h, float contentHeight);
    void EndScroll();

    // --- M6: 9-slice ---

    void NineSlice(float x, float y, float w, float h, int textureHandle,
                   float cornerSize, float texW, float texH);

    // --- M6: Sprite frame ---

    void SpriteFrame(float x, float y, float w, float h, int textureHandle,
                     int frameIndex, int framesPerRow, int frameW, int frameH,
                     int texW, int texH);

    // Input state for UI (updated each frame by App)
    void SetMouseState(float mx, float my, bool clicked);

    // Dialogue state (App writes, Lua reads)
    DialogueState& GetDialogueState() { return mDialogue; }
    const DialogueState& GetDialogueState() const { return mDialogue; }

private:
    DialogueState mDialogue;
    GameUI() = default;
    int mWidth = 1280, mHeight = 720;
    float mMouseX = 0, mMouseY = 0;
    bool mMouseClicked = false;
    float mDeltaTime = 0.0f;

    // Texture handle mapping (int -> void* for FluentUI)
    std::unordered_map<int, void*> mTextureHandles;
    int mNextTextureHandle = 1;

    // TextInput state
    enum class TextCmd { Text, Backspace, Delete, Left, Right, Home, End, Enter };
    struct TextEditCmd {
        TextCmd type;
        std::string text;
    };
    std::vector<TextEditCmd> mTextEditCmds;

    struct TextInputState {
        std::string text;
        int cursorPos = 0;
        float caretTimer = 0.0f;
    };
    std::unordered_map<std::string, TextInputState> mTextInputStates;
    std::string mFocusedInput;

    // ScrollView state
    struct ScrollState {
        float scrollY = 0.0f;
    };
    std::unordered_map<std::string, ScrollState> mScrollStates;
    std::string mActiveScrollId;
    float mActiveScrollX = 0, mActiveScrollY = 0, mActiveScrollW = 0, mActiveScrollH = 0;
    float mActiveScrollContentH = 0;
    float mFrameScrollDelta = 0.0f;

    bool IsInside(float x, float y, float w, float h) const;
};
