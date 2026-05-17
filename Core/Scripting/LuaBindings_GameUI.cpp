#include "LuaBindings_GameUI.h"
#include "GameUI.h"

namespace scripting {

void RegisterGameUIBindings(sol::state& lua) {
    auto ui = lua.create_named_table("GameUI");

    // --- Original bindings ---

    ui["rect"] = [](float x, float y, float w, float h,
                    float r, float g, float b, sol::optional<float> a, sol::optional<float> radius) {
        GameUI::Instance().Rect(x, y, w, h, r, g, b, a.value_or(0.95f), radius.value_or(0.0f));
    };

    ui["rectOutline"] = [](float x, float y, float w, float h,
                           float r, float g, float b, sol::optional<float> a, sol::optional<float> thickness) {
        GameUI::Instance().RectOutline(x, y, w, h, r, g, b, a.value_or(1.0f), thickness.value_or(2.0f));
    };

    ui["text"] = [](float x, float y, const std::string& text, float fontSize,
                    float r, float g, float b, sol::optional<float> a) {
        GameUI::Instance().Text(x, y, text, fontSize, r, g, b, a.value_or(1.0f));
    };

    ui["progressBar"] = [](float x, float y, float w, float h, float percent,
                           float fgR, float fgG, float fgB,
                           sol::optional<float> bgR, sol::optional<float> bgG, sol::optional<float> bgB) {
        GameUI::Instance().ProgressBar(x, y, w, h, percent, fgR, fgG, fgB,
            bgR.value_or(0.2f), bgG.value_or(0.2f), bgB.value_or(0.2f));
    };

    ui["button"] = [](float x, float y, float w, float h,
                      const std::string& label, float r, float g, float b) -> bool {
        return GameUI::Instance().Button(x, y, w, h, label, r, g, b);
    };

    ui["measureText"] = [](const std::string& text, float fontSize) -> float {
        return GameUI::Instance().MeasureTextWidth(text, fontSize);
    };

    ui["screenWidth"] = []() -> int { return GameUI::Instance().GetWidth(); };
    ui["screenHeight"] = []() -> int { return GameUI::Instance().GetHeight(); };

    // --- Extended bindings (C2) ---

    ui["rectGradient"] = [](float x, float y, float w, float h,
                            float tlR, float tlG, float tlB, float tlA,
                            float trR, float trG, float trB, float trA,
                            float blR, float blG, float blB, float blA,
                            float brR, float brG, float brB, float brA) {
        GameUI::Instance().RectGradient(x, y, w, h,
            tlR, tlG, tlB, tlA, trR, trG, trB, trA,
            blR, blG, blB, blA, brR, brG, brB, brA);
    };

    ui["rectElevated"] = [](float x, float y, float w, float h,
                            float r, float g, float b,
                            sol::optional<float> a, sol::optional<float> radius, sol::optional<float> elevation) {
        GameUI::Instance().RectElevated(x, y, w, h, r, g, b,
            a.value_or(0.95f), radius.value_or(0.0f), elevation.value_or(4.0f));
    };

    ui["circle"] = [](float cx, float cy, float radius,
                      float r, float g, float b,
                      sol::optional<float> a, sol::optional<bool> filled) {
        GameUI::Instance().Circle(cx, cy, radius, r, g, b,
            a.value_or(1.0f), filled.value_or(true));
    };

    ui["line"] = [](float x1, float y1, float x2, float y2,
                    float r, float g, float b,
                    sol::optional<float> a, sol::optional<float> width) {
        GameUI::Instance().Line(x1, y1, x2, y2, r, g, b,
            a.value_or(1.0f), width.value_or(1.0f));
    };

    ui["pushClip"] = [](float x, float y, float w, float h) {
        GameUI::Instance().PushClip(x, y, w, h);
    };

    ui["popClip"] = []() {
        GameUI::Instance().PopClip();
    };

    ui["loadTexture"] = [](const std::string& path) -> int {
        return GameUI::Instance().LoadTexture(path);
    };

    ui["image"] = [](float x, float y, float w, float h, int handle,
                     sol::optional<float> u0, sol::optional<float> v0,
                     sol::optional<float> u1, sol::optional<float> v1,
                     sol::optional<float> tintR, sol::optional<float> tintG,
                     sol::optional<float> tintB, sol::optional<float> tintA,
                     sol::optional<float> cornerRadius) {
        GameUI::Instance().Image(x, y, w, h, handle,
            u0.value_or(0), v0.value_or(0), u1.value_or(1), v1.value_or(1),
            tintR.value_or(1), tintG.value_or(1), tintB.value_or(1), tintA.value_or(1),
            cornerRadius.value_or(0));
    };

    ui["textWrapped"] = [](float x, float y, float maxWidth, const std::string& text,
                           float fontSize, float r, float g, float b, sol::optional<float> a) {
        GameUI::Instance().TextWrapped(x, y, maxWidth, text, fontSize, r, g, b, a.value_or(1.0f));
    };

    // --- M6: Font loading ---

    ui["loadFont"] = [](const std::string& name, const std::string& path, sol::optional<int> size) -> bool {
        return GameUI::Instance().LoadFont(name, path, size.value_or(16));
    };

    ui["textFont"] = [](float x, float y, const std::string& text, const std::string& fontName,
                        float fontSize, float r, float g, float b, sol::optional<float> a) {
        GameUI::Instance().TextWithFont(x, y, text, fontName, fontSize, r, g, b, a.value_or(1.0f));
    };

    ui["measureTextFont"] = [](const std::string& text, const std::string& fontName, float fontSize) -> float {
        return GameUI::Instance().MeasureTextWidthWithFont(text, fontName, fontSize);
    };

    // --- M6: TextInput ---

    ui["textInput"] = [](const std::string& id, float x, float y, float w, float h,
                         const std::string& currentText,
                         sol::optional<float> fontSize,
                         sol::optional<std::string> placeholder,
                         sol::optional<int> maxChars) -> std::tuple<std::string, bool> {
        auto result = GameUI::Instance().TextInput(id, x, y, w, h, currentText,
            fontSize.value_or(15.0f),
            placeholder.value_or(""),
            maxChars.value_or(256));
        return std::make_tuple(result.text, result.submitted);
    };

    // --- M6: ScrollView ---

    ui["beginScroll"] = [](const std::string& id, float x, float y, float w, float h, float contentHeight) -> float {
        return GameUI::Instance().BeginScroll(id, x, y, w, h, contentHeight);
    };

    ui["endScroll"] = []() {
        GameUI::Instance().EndScroll();
    };

    // --- M6: 9-slice ---

    ui["nineSlice"] = [](float x, float y, float w, float h, int handle,
                         float cornerSize, float texW, float texH) {
        GameUI::Instance().NineSlice(x, y, w, h, handle, cornerSize, texW, texH);
    };

    // --- M6: Sprite frame ---

    ui["spriteFrame"] = [](float x, float y, float w, float h, int handle,
                           int frameIndex, int framesPerRow, int frameW, int frameH,
                           int texW, int texH) {
        GameUI::Instance().SpriteFrame(x, y, w, h, handle, frameIndex, framesPerRow, frameW, frameH, texW, texH);
    };

    // --- Dialogue state (read-only from Lua) ---
    auto dlg = lua.create_named_table("Dialogue");

    dlg["isActive"] = []() -> bool {
        return GameUI::Instance().GetDialogueState().active;
    };
    dlg["getSpeakerName"] = []() -> std::string {
        return GameUI::Instance().GetDialogueState().speakerName;
    };
    dlg["getCurrentLine"] = []() -> std::string {
        return GameUI::Instance().GetDialogueState().currentLine;
    };
    dlg["getLineIndex"] = []() -> int {
        return GameUI::Instance().GetDialogueState().lineIndex;
    };
    dlg["getLineCount"] = []() -> int {
        return GameUI::Instance().GetDialogueState().lineCount;
    };
    dlg["isLastLine"] = []() -> bool {
        auto& s = GameUI::Instance().GetDialogueState();
        return s.lineIndex >= s.lineCount - 1;
    };
    dlg["hasNearbyNPC"] = []() -> bool {
        return GameUI::Instance().GetDialogueState().nearbyNPC;
    };
}

} // namespace scripting
