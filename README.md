<p align="center">
  <a href="https://orblitengine.com"><img src="dist/logo/logo.svg" alt="Orblit logo, an orange planet with a ring" width="340"></a>
</p>

<h1 align="center">Orblit</h1>

<p align="center">
  <b>A 2D and 3D game engine and its editor, in one download.</b><br>
  Clustered forward rendering, its own physics, graph scripts and C++.
</p>

<p align="center">
  <a href="https://github.com/ChxisB/orblit/releases/latest"><img src="https://img.shields.io/github/v/release/ChxisB/orblit?label=release&color=ff8200" alt="Latest release"></a>
  <a href="https://github.com/ChxisB/orblit/actions/workflows/ci.yml"><img src="https://github.com/ChxisB/orblit/actions/workflows/ci.yml/badge.svg?branch=main" alt="CI status"></a>
  <a href="LICENSE.md"><img src="https://img.shields.io/badge/license-Shield%201.0.0-ff8200" alt="License: Shield 1.0.0"></a>
  <a href="https://discord.gg/8J37a3vNXv"><img src="https://img.shields.io/badge/chat-Discord-5865f2?logo=discord&logoColor=white" alt="Chat on Discord"></a>
</p>

<p align="center">
  <a href="https://orblitengine.com"><b>Website</b></a> ·
  <a href="https://orblitengine.com/download/"><b>Download</b></a> ·
  <a href="https://orblitengine.com/docs/"><b>Docs</b></a> ·
  <a href="https://orblitengine.com/engine/"><b>How it works</b></a> ·
  <a href="https://orblitengine.com/demo/"><b>Demo games</b></a> ·
  <a href="https://orblitengine.com/news/"><b>News</b></a> ·
  <a href="https://discord.gg/8J37a3vNXv"><b>Discord</b></a>
</p>

<p align="center">
  <img src=".github/readme/editor.webp" alt="The Orblit editor with a Paris street scene open in the World view" width="100%">
</p>

You build scenes in the World view, wire their logic in the Logic view and press
Play. The game runs inside the editor, in the Game view. The editor runs on
Linux, Windows and macOS.

## At a glance

These are the questions teams ask before they choose an engine. The answers
describe Orblit 2.9.0.

| Question | Answer |
| --- | --- |
| What is it written in? | C++23, built with SCons |
| How do I write game logic? | [Graph scripts](https://orblitengine.com/docs/manual/graph-scripts/), or [C and C++](https://orblitengine.com/docs/manual/code/) in a native extension |
| Which graphics APIs? | Vulkan, Direct3D 12, Metal, OpenGL 3.3, OpenGL ES 3.0, WebGL 2 and WebGPU |
| Forward or deferred? | [Clustered forward](#rendering) by default. Forward on phones. There is no deferred renderer |
| How is a scene structured? | [A tree of entities](#scene-structure), with an archetype ECS beside it for crowds |
| What runs the physics? | [Orblit's own engines](#physics), one for 2D and one for 3D |
| What is the collider limit? | No fixed limit. Memory and CPU time decide |
| How does the update loop work? | [A fixed physics step, then one frame step, then drawing](#the-frame-loop) |
| Where do games run? | Linux, Windows, macOS, Android, iOS, visionOS and the web |
| What does it cost? | Nothing, and you owe no share of your sales. The [license](#license) is source-available |

## Rendering

You pick one of three renderers for each project. Scene files work in all three.

| Renderer | Technique | Graphics APIs | Lights | Made for |
| --- | --- | --- | --- | --- |
| **Forward+** | Clustered forward | Vulkan, Direct3D 12, Metal | 512 clustered elements in view by default, up to 8192. No limit per mesh | Desktop games and large 3D scenes |
| **Mobile** | Forward | Vulkan, Direct3D 12, Metal, WebGPU | 8 omni and 8 spot lights per mesh | Phones, tablets and headsets |
| **Compatibility** | Forward | OpenGL 3.3, OpenGL ES 3.0, WebGL 2 | 8 omni and 8 spot lights per mesh, 32 in view, by default | Older hardware and the web |

A clustered element is an omni light, a spot light, a decal or a reflection
probe. Each renderer also takes up to 8 directional lights.

| Effect | Forward+ | Mobile | Compatibility |
| --- | :---: | :---: | :---: |
| Baked lightmaps, MSAA up to 8× | Yes | Yes | Yes |
| SMAA and FXAA | Yes | Yes | No |
| Your own compositor passes | Yes | Yes | No |
| Ambient occlusion (SSAO) | Yes | No | Yes |
| Real-time global illumination (SDFGI, VoxelGI) | Yes | No | No |
| Screen-space reflections and indirect light | Yes | No | No |
| Volumetric fog | Yes | No | As depth fog |
| TAA, FSR 1 and FSR 2 | Yes | No | No |

Every effect in the table is off until you turn it on. Shaders are written in a
shading language or wired in the visual shader editor.

<details>
<summary><b>Graphics API on each system</b></summary>

<br>

| System | Forward+ and Mobile | Compatibility |
| --- | --- | --- |
| Linux | Vulkan | OpenGL 3.3 or OpenGL ES 3.0 |
| Windows | Vulkan or Direct3D 12 | OpenGL 3.3, or ANGLE over Direct3D 11 |
| macOS on Apple silicon | Metal or Vulkan | OpenGL 3.3, or ANGLE over Metal |
| macOS on Intel | Vulkan through MoltenVK | OpenGL 3.3, or ANGLE over Metal |
| Android | Vulkan | OpenGL ES 3.0 |
| iOS | Metal or Vulkan | OpenGL ES 3.0 |
| visionOS | Metal | None |
| Web | WebGPU, Mobile renderer only | WebGL 2 |

The minimum is Vulkan 1.0, Direct3D 12 at feature level 11_0, or OpenGL 3.3.
When one API is missing, the engine tries the next one.

</details>

<details>
<summary><b>One Forward+ frame, pass by pass</b></summary>

<br>

1. Update SDFGI and the sky.
2. Depth pre-pass.
3. The half size sky, such as `SkyCycle` clouds. It skips what solid things hide,
   except in stereo.
4. Shadow maps. Omni lights go first, then directional and spot lights.
5. SSAO, SSIL, contact shadows and SSR, then volumetric fog.
6. Opaque meshes, lit from the clusters.
7. Motion vectors, when TAA or FSR 2 needs them.
8. Sky, MSAA resolve and subsurface scattering.
9. Transparent meshes, back to front.
10. TAA or FSR 2, then tone mapping.

A pass that nothing uses is skipped.

</details>

## The frame loop

Every frame runs in this order. Physics runs at a fixed 60 steps a second by
default, so a frame can hold no physics step, one, or several.

```mermaid
flowchart LR
    clock(["Read the clock"]) --> fixed
    subgraph fixed["Physics step, 0 to 8 times a frame"]
        direction TB
        sync["Read physics results"] --> scripts["Physics callbacks of every entity"]
        scripts --> nav["Navigation"]
        nav --> solve["Solve 3D physics, then 2D"]
    end
    fixed --> once
    subgraph once["Once a frame"]
        direction TB
        frame["Frame callbacks of every entity"] --> timers["Timers and tweens"]
        timers --> draw["Cull and draw"]
        draw --> audio["Mix audio"]
    end
```

- **Your physics code runs before the solver.** A force you add in a physics
  callback acts in the same step.
- **Rendering can interpolate** between two physics steps, so motion stays smooth
  when the screen is faster than the physics. This is off by default.
- **Order is yours to set.** Entities run by group order, then by process
  priority. A group can run on worker threads.

The [engine page](https://orblitengine.com/engine/) lists every stage inside the
two callbacks.

## Scene structure

A scene is a tree of entities, and each entity has one job. A `MeshInstance3D`
draws a mesh. A `Camera3D` looks at the world. Children move with their parent.
A saved scene can sit inside another scene as one entity, which is how you make
prefabs.

```text
Object
└── Entity              lifetime, tree, signals, frame and physics callbacks
    ├── CanvasItem      anything drawn in 2D
    │   ├── Entity2D    sprites, 2D bodies, tile maps
    │   └── Control     buttons, containers, text
    └── Entity3D        meshes, lights, cameras, 3D bodies
```

Rendering, physics, audio and navigation do not live in the tree. Each is a
separate system that entities talk to through handles.

**Swarm** is the second way to structure a game. It is an archetype ECS for
thousands of similar things, such as a crowd, bullets or a flock. Components sit
in packed columns, and a system runs once per matching table. A swarm draws
through one `MultiMesh`.

## Physics

Orblit has its own 2D and 3D physics engines.

| | 3D | 2D |
| --- | --- | --- |
| **Broad phase** | Two dynamic box trees, one for static bodies and one for moving bodies | Bounding volume hierarchy |
| **Narrow phase** | SAT, with GJK and EPA | SAT |
| **Solver** | Soft step with substeps, warm start and graph coloring. Runs on worker threads with SIMD | Iterative, one island per task on worker threads |
| **Shapes** | Sphere, box, capsule, cylinder, convex, triangle mesh, height map, plane, separation ray | Circle, rectangle, capsule, segment, convex, concave, plane, separation ray |
| **Joints** | Pin, hinge, slider, cone twist, six degrees of freedom | Pin, groove, damped spring |
| **Also** | Soft bodies, areas, character bodies, continuous collision detection | Areas, character bodies, continuous collision detection |

**There is no fixed collider limit.** Bodies, shapes and contact pairs sit in
arrays that grow. A body can hold any number of shapes. These limits do exist:

- 32 collision layers.
- 4 contact points for each pair of 3D shapes.
- 2048 candidates for one 3D space query.

Bodies at rest go to sleep and leave the solver.

## Large scenes

"AAA" means many different things, so here is what the engine does and what it
does not do.

| Technique | What it does | Default |
| --- | --- | --- |
| Clustered lights | Shades each pixel with only the lights near it | On |
| Automatic batching | Draws copies of one mesh and material together | On |
| `MultiMesh` | Draws thousands of copies in one call, with indirect draws if you want them | Opt in |
| Mesh LOD | Drops triangles as a mesh gets smaller on screen. Far trees also draw fewer twigs and leaves | On |
| GPU culling | The graphics card skips unseen copies in a `MultiMesh` of 1,024 or more. Forward+ and Mobile only | On |
| Visibility ranges | Swaps far groups for a simple stand-in | Opt in |
| Frustum culling | Skips what is off screen, on several threads in big scenes | On |
| Occlusion culling | Skips what is behind walls. Runs on the CPU | Opt in |
| Texture compression | Keeps textures small in GPU memory | On for 3D |
| Texture streaming | Loads only the detail in view, within a memory budget | Opt in |
| Pipeline precompile | Builds shaders at load and draws with a general one until they are ready | On |
| Upscaling | FSR 1, FSR 2 and MetalFX, plus variable rate shading | Opt in |
| Quality tiers | Five tiers from Potato to Ultra set the render costs to suit the machine | Opt in |
| Dynamic resolution | Lowers and raises the 3D render scale to hold a target frame rate | Opt in |
| Swarm | Keeps thousands of objects in packed tables. C++ systems can run on worker threads | Opt in |
| Process groups | Run the callbacks of a group of entities on worker threads | Opt in |

**Not in the engine:** a deferred renderer, virtual geometry, mesh shaders, DLSS,
and hardware ray tracing in any of the three renderers.

Scene cost without rendering, from the
[performance baselines](docs/performance_baselines.md). The machine is an Apple
M4 Pro, and the build is older than 2.3.0.

| Entities | Start, load and quit | The same with 600 frames |
| --- | --- | --- |
| 10,000 | 0.257 s | 0.261 s |
| 50,000 | 0.554 s | 0.555 s |
| 200,000 | 1.657 s | 1.660 s |

Loading costs about 7 µs for each entity. An entity with no callback costs almost
nothing in a frame.

## What else is in it

- **World building:** terrain with grass, voxels, tile maps, block-out shapes and
  a day and night sky.
- **Clouds:** volumetric cumulus that a camera can fly through, with thin high
  cloud above.
- **Water:** lakes, rivers and an ocean to the horizon, with reflections, ripples
  and floating bodies. Forward+ reflections mirror far shores and cut-out plants.
- **Weather:** rain, snow, wet ground and lightning. One wind moves trees, grass,
  water and clouds. A material with `wind` on sways branches with `wind_sway`.
- **Destruction:** `Destructible3D` blasts a wall, roof or crate apart, along the
  pieces you model.
- **Buildings:** flat windows that show rooms behind them.
- **Gameplay:** first and third person controllers, camera shots, quests,
  inventory, attributes, interaction and input rebinding.
- **Networking:** sessions with host and join over ENet or WebSocket,
  replication, rollback, host migration and WebRTC peers. There is also a Photon
  transport. It needs the Photon SDK and has not run against a real Photon server.
- **Animation:** players, blend trees and state machines.
- **Audio:** buses, effects and positional sound.
- **Interface:** containers, controls, rich text and themes.
- **Import:** glTF, FBX, Blend, Collada, OBJ, SVG, common image formats, WAV, MP3
  and Ogg.
- **XR:** OpenXR, WebXR and visionOS.
- **AI assistants:** an MCP server in the editor. An assistant can edit the
  project, run the game and take screenshots. It is off until you turn it on.

## Platforms

| | Runs on | How you get it |
| --- | --- | --- |
| **Editor** | Linux x86_64, Windows 10 or later, macOS 13 on Apple silicon, macOS 11 on Intel | [Download](https://orblitengine.com/download/) |
| **Desktop games** | The same systems | Export templates in the release |
| **Phone, headset and web games** | Android 7 or later, iOS 15 or later, visionOS, web | Build the template from this source |

Xbox, PlayStation and Switch need the maker's license and tools, so none of that
code is here. [Platform support](https://orblitengine.com/docs/reference/platform-support/)
and [system requirements](https://orblitengine.com/docs/about/system-requirements/)
have the details.

## Get started

1. [Download Orblit](https://orblitengine.com/download/) and unzip it. There is
   no installer and no account.
2. Follow [Installing](https://orblitengine.com/docs/start/installing/) for the
   first launch. The builds are not code signed, so Windows and macOS show a
   warning.
3. Choose **New project** and start from an empty scene or a
   [demo game](https://orblitengine.com/docs/start/demo-games/).

## Demo games

Six finished games, each with its own repository. The New project page downloads
any of them for you. Turndown also has ready to play builds in its repository.

<table>
  <tr>
    <td width="33%"><a href="https://github.com/ChxisB/block-wilds"><img src=".github/readme/blocks.webp" alt="Block Wilds"></a><br><b><a href="https://github.com/ChxisB/block-wilds">Block Wilds</a></b><br>Dig, craft and build in an endless cube world.</td>
    <td width="33%"><a href="https://github.com/ChxisB/turndown"><img src=".github/readme/turndown.webp" alt="Turndown"></a><br><b><a href="https://github.com/ChxisB/turndown">Turndown</a></b><br>Horror. A night shift in a hotel with eight rooms to make up.</td>
    <td width="33%"><a href="https://github.com/ChxisB/quay-clash"><img src=".github/readme/quay.webp" alt="Quay Clash"></a><br><b><a href="https://github.com/ChxisB/quay-clash">Quay Clash</a></b><br>An arena shooter for up to eight players, with bots.</td>
  </tr>
  <tr>
    <td width="33%"><a href="https://github.com/ChxisB/drone-yard"><img src=".github/readme/yard.webp" alt="Drone Yard"></a><br><b><a href="https://github.com/ChxisB/drone-yard">Drone Yard</a></b><br>A wave shooter in first or third person.</td>
    <td width="33%"><a href="https://github.com/ChxisB/drone-yard-touch"><img src=".github/readme/touch.webp" alt="Drone Yard Touch"></a><br><b><a href="https://github.com/ChxisB/drone-yard-touch">Drone Yard Touch</a></b><br>The same game for phones and tablets.</td>
    <td width="33%"><a href="https://github.com/ChxisB/apex-garage"><img src=".github/readme/garage.webp" alt="Apex Garage"></a><br><b><a href="https://github.com/ChxisB/apex-garage">Apex Garage</a></b><br>An underground showroom of 24 cars.</td>
  </tr>
</table>

## Build from source

You need Python 3.10 or later, SCons 4.4 or later, and a compiler:
GCC 14, Clang 18, Xcode 16.3 or Visual Studio 2026, or later.

```sh
git clone https://github.com/ChxisB/orblit.git
cd orblit

# Linux
scons platform=linuxbsd target=editor

# Windows
python ./dist/scripts/install_d3d12_sdk_windows.py
scons platform=windows target=editor

# macOS on Apple silicon
sh ./dist/scripts/install_vulkan_sdk_macos.sh
scons platform=macos target=editor arch=arm64
```

The editor lands in `bin/`. Add `production=yes` for a build like the released
one. On macOS, `vulkan=no` builds without the Vulkan SDK and draws with Metal.

Swap the target to build an export template, for example
`scons platform=web target=template_release`. Web needs Emscripten. iOS and
visionOS need a Mac.

<details>
<summary><b>Find your way around the source</b></summary>

<br>

| Folder | What it holds |
| --- | --- |
| `core` | Objects, variants, math, files and threads |
| `backends` | Vulkan, Direct3D 12, Metal, OpenGL, WebGPU, audio and OS drivers |
| `systems` | Rendering, physics, audio, navigation and display |
| `scene` | Entities, resources and the interface toolkit |
| `modules` | Optional features, such as physics, terrain, networking and importers |
| `editor` | The editor |
| `platform` | One folder per target system |
| `startup` | Start up, the main loop and shutdown |
| `tests` | Unit tests and benchmarks |

</details>

## Community

- **Questions and help:** the [Discord](https://discord.gg/8J37a3vNXv).
- **Bugs and feature requests:** the
  [issue tracker](https://github.com/ChxisB/orblit/issues).
- **Code:** open a pull request against `main`. The template asks what you
  tested, and whether you used AI.

## License

Orblit is under [Shield 1.0.0](LICENSE.md), a source-available license.

| You may | You may not |
| --- | --- |
| Make, ship and sell games and interactive apps | Ship Orblit as another engine, editor, framework or tool |
| Change the engine for your game | Sell a tool built from it for others to make games |
| Add level and mod tools for your players | |
| Fork it to send a pull request | |

This table is a summary, and [LICENSE.md](LICENSE.md) is the license.
[COPYRIGHT.md](COPYRIGHT.md) lists the libraries that Orblit includes.

<sub>The street scene is the Amazon Lumberyard Bistro, released by Amazon through
NVIDIA ORCA under <a href="https://creativecommons.org/licenses/by/4.0/">CC BY 4.0</a>.
Block Wilds uses textures from the Faithful 32x pack.</sub>
