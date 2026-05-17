#pragma once

/// Defines the three operational modes of the engine editor.
/// Controls which systems run each frame and how input is routed.
///
/// Transitions:
///   Editor --(F5)--> Playing --(F6)--> Paused --(F6)--> Playing
///   Playing/Paused --(F5/ESC)--> Editor (restores scene snapshot)
enum class EditorMode {
    Editor,   ///< Default. No game logic runs. Full editor control (gizmo, picking, camera).
    Playing,  ///< Game is running. Scripts, physics, encounters active. Mouse captured for gameplay.
    Paused    ///< Game frozen (dt=0 for all game systems). Editor tools work. Mouse free.
};
