#pragma once
#include <FluentGUI.h>

/// Lucide icon font integration for the editor UI.
/// Icons are rendered as font glyphs from Assets/Fonts/lucide.ttf.
namespace EditorIcons {

    // Lucide codepoints (from lucide-static font)
    namespace Codepoint {
        constexpr uint32_t Camera      = 0xe064;
        constexpr uint32_t Video       = 0xe1a5;
        constexpr uint32_t Sun         = 0xe178;
        constexpr uint32_t Lightbulb   = 0xe1c2;
        constexpr uint32_t Box         = 0xe061;  // cube/mesh
        constexpr uint32_t Image       = 0xe0f6;  // sprite
        constexpr uint32_t Grid2x2     = 0xe4ff;
        constexpr uint32_t Sparkles    = 0xe412;  // particle
        constexpr uint32_t Zap         = 0xe1b4;
        constexpr uint32_t FileCode    = 0xe0c3;  // script
        constexpr uint32_t Code        = 0xe093;
        constexpr uint32_t Volume2     = 0xe1ab;  // audio
        constexpr uint32_t Speaker     = 0xe166;
        constexpr uint32_t Circle      = 0xe076;  // generic
        constexpr uint32_t Square      = 0xe167;
        constexpr uint32_t Play        = 0xe13c;
        constexpr uint32_t Pause       = 0xe12e;
        constexpr uint32_t StopCircle  = 0xe083;
        constexpr uint32_t Move        = 0xe121;
        constexpr uint32_t RotateCcw   = 0xe148;
        constexpr uint32_t Maximize2   = 0xe113;  // scale
        constexpr uint32_t Folder      = 0xe0d7;
        constexpr uint32_t Eye         = 0xe0ba;
        constexpr uint32_t Maximize    = 0xe112;
        constexpr uint32_t File        = 0xe0c0;
        constexpr uint32_t Pencil      = 0xe172;  // edit
        constexpr uint32_t Settings    = 0xe154;
        constexpr uint32_t HelpCircle  = 0xe082;
        constexpr uint32_t Layout      = 0xe12c;
        constexpr uint32_t ChevronDown = 0xe06d;
        constexpr uint32_t ChevronRight= 0xe06f;
        constexpr uint32_t Plus        = 0xe13d;
        constexpr uint32_t Trash2      = 0xe18e;
        constexpr uint32_t Save        = 0xe14d;
        constexpr uint32_t Upload      = 0xe19e;
    }

    /// High-level icon types mapped to Lucide codepoints
    enum class Type {
        Camera, Light, SpotLight, Mesh, Sprite, Particle,
        Script, Audio, Object,
        Play, Stop, Pause, Move, Rotate, Scale, Folder
    };

    inline uint32_t GetCodepoint(Type type) {
        switch (type) {
            case Type::Camera:    return Codepoint::Camera;
            case Type::Light:     return Codepoint::Sun;
            case Type::SpotLight: return Codepoint::Lightbulb;
            case Type::Mesh:      return Codepoint::Box;
            case Type::Sprite:    return Codepoint::Image;
            case Type::Particle:  return Codepoint::Sparkles;
            case Type::Script:    return Codepoint::FileCode;
            case Type::Audio:     return Codepoint::Volume2;
            case Type::Object:    return Codepoint::Circle;
            case Type::Play:      return Codepoint::Play;
            case Type::Stop:      return Codepoint::StopCircle;
            case Type::Pause:     return Codepoint::Pause;
            case Type::Move:      return Codepoint::Move;
            case Type::Rotate:    return Codepoint::RotateCcw;
            case Type::Scale:     return Codepoint::Maximize2;
            case Type::Folder:    return Codepoint::Folder;
            default:              return Codepoint::Circle;
        }
    }

    /// Load the Lucide icon font (call once at startup)
    inline bool Init(FluentUI::Renderer& renderer) {
        return renderer.LoadIconFont("Assets/Fonts/lucide.ttf", 24);
    }

    /// Draw an icon by type at the given position
    inline void Draw(FluentUI::Renderer& r, Type type, FluentUI::Vec2 pos, float size, FluentUI::Color color) {
        r.DrawIconGlyph(pos, GetCodepoint(type), color, size);
    }

    /// Draw an icon by codepoint at the given position
    inline void DrawCP(FluentUI::Renderer& r, uint32_t codepoint, FluentUI::Vec2 pos, float size, FluentUI::Color color) {
        r.DrawIconGlyph(pos, codepoint, color, size);
    }

} // namespace EditorIcons
