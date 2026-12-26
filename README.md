<img width="1000" height="500" alt="Cthulhu Engine" src="https://github.com/user-attachments/assets/6eb22c1a-5b1a-4fed-8f5c-548693e3a9f9" />

![GitHub top language](https://img.shields.io/github/languages/top/Jlthepig/CthulhuEngine?color=green) ![GitHub License](https://img.shields.io/github/license/Jlthepig/CthulhuEngine?color=dark%20green) ![GitHub Repo stars](https://img.shields.io/github/stars/Jlthepig/CthulhuEngine?style=flat&color=%2339FF14)

# What is Cthulhu?

Cthulhu is a custom 3D game engine written in **C++** for the sole purpose of building **first-person shooter games**.

The ultimate vision is to create a serious, editor-driven FPS engine with a focused scope rather than a general-purpose engine.  
This will allow Cthulhu to excel at its job.

I plan to work on this until my last breath.

Cthulhu will ultimately pave the way for making my greatest masterpiece! 

I'm currently 16 years old.

## It's the first year of making Cthulhu, so let's see if I can work on this for 60 more years!

<img width="1919" height="1079" alt="image" src="https://github.com/user-attachments/assets/30c71eb4-20f8-4ac2-ba46-d0a1d91bb42e" />


---

## Current Status

Cthulhu is in active early development. with Phases 1–3 finally being complete, Phase 4 (FPS & game systems) is underway through checkpoint 4.12, and development is currently taking a scoped rendering pass (**Phase 4b — Kraken**, Cthulhu's Forward+ pipeline) before continuing with FPS systems. Contributions are not open yet.

**Engine**
- OpenGL 4.3 PBR rendering (Cook-Torrance, normal mapping, HDR skybox/IBL, directional & point shadows, debug rendering)
- FastGLTF model loading, Jolt Physics with an FPS character controller, Flecs ECS, and Miniaudio
- Independent `project.cthulhu` projects (`res://` paths), stable entity/asset IDs, descriptor-driven scene serialization, and a generic `CthulhuRuntime`
- **Scribe** command layer (undo/redo, merged edits, asset import/move/rename/delete with reference tracking) and isolated Edit/Play mode restoration

**Editor (powered by OctoGUI)**
- Multi-tab scenes with save/unsaved prompts, central shortcuts, menus, and saved panel layouts
- Hierarchy (multi-selection, reparenting, grouped clipboard), descriptor-driven Inspector, and Viewport gizmos (Move/Rotate/Scale + snapping + outlines)
- Content Browser (import, creation, in-tile rename, drag-and-drop placement, missing-asset repair) and a shared tabbed **Asset Editor** window
- Project Settings window (startup main scene, custom project input actions & bindings) and Play / Play Current Scene / Pause controls

**FPS Foundations (Phase 4 so far)**
- Fixed-tick gameplay input delivery, `Create → FPS → Player` placement, gameplay camera & mouse look, and fixed-tick WASD/Jump movement
- Shared `.weapon` definition assets with a dedicated Weapon Asset Editor and live derived stats

---

## Cthulhu Projects

Cthulhu takes the godot approach.

A minimal Cthulhu project looks like:

```text
MyGame/
├── project.cthulhu
└── .cthulhu/
```

The entire project directory acts as the project's resource root.

For example:

```text
res://assets/models/weapon.glb
res://maps/level01.scene
```

A project can define settings such as its name, window resolution, and optional startup scene inside `project.cthulhu`.

Example:

```text
name = "My Game"

windowWidth = 1920
windowHeight = 1080

mainScene = "res://maps/level01.scene"
```

Open a project in the editor:

```text
CthulhuEngine.exe path/to/project.cthulhu
```

Run a project through the standalone runtime:

```
CthulhuRuntime.exe path/to/project.cthulhu
```

---

## Project Structure

```text
Cthulhu/
├── src/                 # Engine source files
├── include/             # Engine headers
├── EditorApp/           # Cthulhu editor application
├── RuntimeApp/          # Generic Cthulhu project runtime
├── CthulhuTests/        # Automated engine & Scribe test suite
├── EngineResources/     # Engine-owned shaders and internal resources
├── Libraries/           # Third-party dependencies (including OctoGUI)
└── build/               # Build output
```

---

## Development Roadmap

```text
Phase 1  — Project Foundation                    COMPLETE
Phase 2  — Scene, Asset & Editor Architecture    COMPLETE
Phase 3  — Editor powered by OctoGUI             COMPLETE
Phase 4  — FPS / Game Systems Expansion          IN PROGRESS (paused at 4.12)
Phase 4b — Kraken Rendering Pipeline (Forward+)  IN PROGRESS
```

- **Phases 1–3** established the project/runtime lifecycle, ECS/asset/Scribe architecture, and the OctoGUI editor.
- **Phase 4** builds the native FPS workflow (project input, player movement/camera, weapon definitions, combat, targets, rules, and late scripting).
- **Phase 4b (Kraken)** upgrades the renderer to a modular Tiled Forward+ pipeline with `SceneEnvironment`, 4 light types (including LTC area lights), CSM, `.material` assets, Bloom, SSAO, SSR, viewmodel pass, decals, and particles.
  
---

## Acknowledgements

**[KalaMake](https://github.com/KalaKit/KalaMake)** — the build system used for Cthulhu, developed by Lost Empire Entertainment.

A very big thanks for making a great alternative to CMake. It has saved me a lot of time and headaches.

**[Lost Empire Entertainment](https://github.com/Lost-Empire-Entertainment)** — if you want to explore their broader ecosystem of tools and engines, check out their GitHub.

Note: their Elypso Engine is currently being reworked.

---

## AI Usage

I want to be honest and transparent that AI is used as a development assistant on this project — for architecture discussion, debugging, and code generation. Most code is reviewed and typed by hand so I understand how everything works, but I do  occasionally let AI edit files directly for tedious or boilerplate tasks (such as test updates). I'm not gonna lie and pretend otherwise Cheers!
