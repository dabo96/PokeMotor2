# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Build

CMake 3.25+ with C++20, targeting Windows x64 / OpenGL 4.6. Dependencies via vcpkg + vendored libraries.

```bash
# Configure (from repo root)
cmake -B build -S . -DCMAKE_TOOLCHAIN_FILE="[vcpkg-root]/scripts/buildsystems/vcpkg.cmake"

# Build
cmake --build build --config Debug    # or Release
```

Post-build automatically copies DLLs (SDL3, assimp, lua) and the `Shaders/` directory to the output folder. The executable is `PokeMotor.exe`.

No test framework is configured — there are no automated tests.

## Architecture

**PokeMotor2** is a custom 3D game engine (Pokemon-themed) built on SDL3 + OpenGL 4.6 with Lua scripting.

### Entry Point & App Loop

`main.cpp` → `App` (`src/App.h/cpp`) — owns the window, camera, renderer, scene manager, audio, UI, and runs the main update/render loop.

### ECS (`Core/ECS/`)

- **Generational entity IDs**: 20-bit index + 12-bit generation packed in uint32. Prevents stale references.
- **Sparse-set component pools**: O(1) add/remove/get, cache-friendly iteration.
- **Registry**: Central store. Query with `registry.View<Transform, Render>()` for type-safe iteration.
- **Transform hierarchy**: `ParentComponent` / `ChildrenComponent` with world-matrix propagation.
- Key components: `TransformComponent`, `RenderComponent`, `PointLightComponent`, `SpotLightComponent`, `SDFComponent`, `EmissiveComponent`, `AnimationComponent`, `ParticleEmitterComponent`, `SpriteComponent`, `AudioSourceComponent`, `ScriptComponent`.

### Rendering Pipeline (`Rendering/`)

The `Renderer` class (`Renderer.h/cpp`) orchestrates a multi-pass deferred pipeline:

1. **Depth Prepass** → early Z
2. **G-Buffer** → position, normal, albedo, emissive, motion vectors (`geometry_pass.*`)
3. **Shadow Mapping** → 3-cascade CSM (`shadow_depth.*`)
4. **Voxel GI (VXGI)** → 2-cascade voxelization + anisotropic radiance injection + bounce (`VoxelGI.h/cpp`)
5. **Hi-Z Generation** → for screen-space tracing (`hiz_generate.comp`)
6. **SSR** → sorted ray tracing with SVGF denoising (`ssr_*.comp`)
7. **IBL** → irradiance + prefiltered environment maps
8. **Lighting Composition** → combines all light sources (`lighting_pass.frag` — the largest/most complex shader)
9. **Post-Processing** → TAA, bloom, DoF, volumetric fog, color grading, cel shading
10. **Particles** → compute-shader physics + billboard rendering (`particle_update.comp`)

### Voxel GI System (`Rendering/VoxelGI.h/cpp`)

Two-cascade architecture with per-cascade textures (albedo, normals, 6-direction anisotropic radiance, opacity, emissive). Pipeline: clear → voxelize → resolve atomics → inject lights → bounce → temporal filter.

### Shaders (`Shaders/`)

37 GLSL files (4.6). Compute shaders (`.comp`) for GI, SSR, particles, Hi-Z. Vertex/fragment for geometry, lighting, post-processing, IBL. Shaders are copied to output dir at build time — edits require rebuild or manual copy.

### Scene & Resources

- **SceneManager** (singleton): registers/switches scenes, deferred transitions.
- **ResourceManager** (singleton): caches models (Assimp), shaders (OpenGL programs), textures. Supports LOD.

### Scripting (`Core/Scripting/`)

Lua via sol2. `ScriptEngine` exposes modules: ECS, Input, Events, Physics, Rendering, Audio, Math, Animation, Debug. Per-entity `ScriptComponent`.

### Other Core Systems

- **Events** (`Core/Events/`): Type-safe EventBus singleton, immediate + deferred dispatch.
- **Physics** (`Core/Physics/`): Collision shapes, terrain collider.
- **Input** (`Core/Input/`): SDL3-based input system.
- **Audio** (`Core/Audio/`): AudioManager singleton, per-entity AudioSourceComponent.
- **Debug** (`Core/Debug/`): Console, debug draw, transform gizmo.
- **UI** (`Game/`): EditorUI, DebugUI, RendererUI panels. FluentUI (WinUI3) framework in `Libraries/WinUI3/`.

### Key Dependencies

| Library | Purpose |
|---------|---------|
| SDL3 | Window, input, context |
| OpenGL 4.6 (glad) | Graphics API |
| GLM | Math |
| Assimp | Model loading |
| sol2 + Lua | Scripting |
| nlohmann/json | Serialization |
| stb_image | Image loading |
| FluentUI/WinUI3 | Editor UI |

## Conventions

- Singletons for managers (ResourceManager, SceneManager, AudioManager, EventBus).
- New rendering features should be **disabled by default** with a toggle in RendererUI.
- Include paths are flat per-module (e.g. `#include "Registry.h"` not `#include "Core/ECS/Registry.h"`).
