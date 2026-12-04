# Orblit editor on Avalonia

This editor opens a project, draws its scene in a viewport and edits the
scene. It runs on macOS. On Linux and Windows only the release smoke test
has started it.

## What works

- The outliner shows the open scene as a tree. The scenes list shows the
  project's `.oscn` files. A new scene, a closed scene tab and an instanced
  scene file are all done from the editor. Opening a scene saves the open one
  first, if it has edits.
- A placed scene is one row, and a click on any part of it selects the whole
  copy. Change its parts in the original scene. A copy that already has
  editable children lists them.
- The viewport draws the scene through a windowed engine. A left drag orbits
  the editor camera and the wheel zooms. A click selects the entity whose
  pivot lands nearest. The editor camera is never saved. Frame keeps the
  angles and the distance.
- The gizmo has Transform, Move, Rotate and Scale modes. Move and Scale
  drag along an axis, and Scale has a center handle for all three axes.
  Rotate has rings, an outer ring about the view and a trackball. Snap, local
  space, Lock, Group, hide and Keep child transforms are on the toolbar.
- The inspector edits the transform of an `Entity3D`, the metadata of any
  entity and the script attached to it. The Transform and Mesh menus act on
  the selection.
- The tools add, duplicate, rename, remove, reorder and move an entity, and
  add a new parent over one.
- Save writes the scene file. Play saves edits, then runs the project in a
  second window. A star in the window title marks edits that no save holds.
  A scene with no edits is not saved by Play or by opening another scene,
  because its scripts run while it is open and a save would write what they
  changed.
- Closing the window with unsaved edits keeps it open and asks in the Save
  changes dialog: Save and close, Close without saving, or Keep editing.
- Command+S saves and Command+D duplicates. Command is Control on Windows and
  Linux. F frames the selected entity, except while a box has the typing
  focus. Q, W, E and R pick Select, Move, Rotate and Scale. A shortcut acts only when its
  button is on.
- The Output panel shows what the engine and the games it runs log, read from
  their `--log-file`. It filters by words and by level, and counts each level.
- Command+K opens Search: scenes, scripts, things, actions, settings and
  the guide's pages in one list. Shift+Command+O opens it on scenes.
- New Scene and New Graph Script are dialogs. Toasts stack at the bottom
  right.
- The workspace tabs are 2D, 3D, Script, Graph and Game. 2D
  pans, zooms, picks and moves an `Entity2D`, with rulers and a zoom pill.
  Script edits a project `.cs` file with syntax colors and an outline. Graph
  edits a `.ograph` graph script. Game runs the project and shows whether it
  runs.
- Graph reads each start back as numbered sentences on a card over the
  canvas, and reads them again after each edit. A number picks its step.
- With no `--project` a launcher opens. It lists recent projects, opens a
  project folder and makes a new project from a template. Each card's menu
  opens, renames, shows or forgets its project. A listed folder that lost its
  `project.orblit` is hidden. Settings holds the folder new projects go in,
  and every key.
- Undo and redo cover scene edits, and History lists them.
- The inspector lists each class's properties and scrubs a number when its
  label is dragged. Copy and Paste Properties and Make Unique are in its
  tools.
- Command click and Shift click in the outliner pick several entities. The
  inspector then shows the classes they all have. A value they differ in
  shows Mixed, and an edit writes each of them as one undo step. The gizmo
  stays on the entity picked last.
- The Signals tab lists an entity's signals and connects them. The Import
  tab shows import options and reimports on a change.
- The class list comes from the engine.
- Script completes C# at the caret on Ctrl+Space or a typed dot. Its status
  line shows C# build problems, and Roslyn's errors after a pause in typing.
- 2D has Rotate, Scale, Pan, Snap and a grid. The 3D viewport has a
  ruler, Select from a list and the preview lights.
- A panel moves by its tab. The dock menu places it, or floats it in its own
  window. Lock layout stops moves. The layout is saved in
  `editor_settings.cfg`.
- Project > Export opens a window with a list of platforms at the left and a
  pane for the one you pick at the right. The list groups Desktop, Web and
  Mobile platforms, then Steam and the consoles, then Build parts. Each
  platform shows its state under its name, either Not set up or the file it
  saves. Set up makes a preset for macOS, Windows Desktop, Linux, Web,
  Android, iOS or visionOS. New setup makes another setup for the platform
  with the options of the one shown, under a name no other setup has. Its app
  goes to a folder of its own. The pane also holds the scenes the setup
  includes, one box for each scene file, and the app id on macOS, Android,
  iOS and visionOS. Each edit changes only that key in `export_presets.cfg`
  and leaves every other line as it was. A setup that picks files with a
  filter keeps it, and its scene boxes stay off. Debug build asks the engine
  for a debug export, with the debugger and the console on. The choice is kept
  for each setup in `editor_settings.cfg`, and All builds follows it. Export
  builds the setup you picked. All builds
  exports every preset into its own folder inside a folder you pick, carries
  on when one fails and lists each failure. Zip each build also packs every
  build that worked into a zip beside its folder. Build parts downloads the
  export templates from the first https mirror in the release's list on
  orblitengine.com, or installs them from a `.tpz` on disk.
- Steam and the consoles, in the same window, take the builds All builds
  saved. Steam writes a build script and runs `steamcmd` on it. The app id
  and depot ids go in a `steam` section of `project.orblit`. The `steamcmd`
  path and the account name go in `editor_settings.cfg`. No password is read
  or stored, so log in once with `steamcmd` in a terminal first. Switch,
  PlayStation and Xbox each keep an SDK folder, a license file, a packager
  command and a build folder, per user. An empty build folder means the
  folder All builds made for the console. The command runs with no shell.
  `{content}`, `{sdk}` and `{license}` stand for the build folder, the SDK
  folder and the license file. The editor checks that each exists and
  reports the exit code and the last lines the command printed. It does not
  know what the command does.
- File > Project settings lists the engine's settings by section. The basic
  ones show until All settings is ticked, and a search finds any. A change
  writes that one key to `project.orblit`, and Reset takes it out. A setting
  that needs a restart says so. A few kinds show read only, such as a list or
  a whole number vector.
- File > Always loaded lists the scripts and scenes that load with every game,
  in load order. A script finds one at `/root/` and its name. Add, Up, Down
  and Remove write the `[globals]` lines of `project.orblit` and no others.
- File > Keys and buttons lists the names a game asks for, such as jump, with
  the keys and buttons that answer to each. Add an action, rename it, set its
  dead zone, and add or remove a key, mouse button, joypad button or joypad
  axis. A change writes the `[input]` lines of `project.orblit` and no
  others. An action nobody touched is written back as it was.
- Game passes its run settings to the game as engine flags, and shows the
  running game's monitors and live scene tree. It runs one to four copies,
  and brings the game window to the front on macOS and Windows. The Debugger panel shows the
  game's process id for an outside IDE to attach to.
- A C# game plays under netcoredbg when `ORBLIT_NETCOREDBG` names it or it
  is on `PATH`. A click in the Script gutter sets a breakpoint. A stop opens
  the script on the paused line, and the Debugger tab shows the stack and
  locals with pause, continue and the steps.

## AI

An AI assistant can read and change a project through the editor's tools.
There are three ways in. They share one set of tools.

- The chat. The AI icon in the status bar opens it as a popover over the
  editor. A second click on the icon, a click outside the popover or Escape
  closes it. The header has two icon buttons at the right. The sliders button
  swaps the chat for the link and back. The dock button moves the chat into
  the dock as the Assistant tab beside the Inspector. That tab is an ordinary
  panel, so it moves, docks on either side, floats in a window and shows or
  hides from the Panels menu like the others. The panel has the same header,
  and its button hides the panel and opens the popover again. While the chat is
  docked, the icon shows and hides the panel. The chat starts as a popover. It
  talks to Claude, Gemini or OpenAI with your own key. Enter sends and
  Shift+Enter adds a line. Stop ends a reply. A chat lives in memory and ends
  with the editor.
- The live link. A switch in the link view, behind the sliders button, lets an
  outside assistant edit the scene that is open. It is off until you turn it on, and the choice is kept
  per user. The link listens on the loopback address only, behind a token.
  The token sits in a file in the engine's data folder. On macOS and Linux
  only its owner can read it. Each edit runs on the interface thread and
  undoes as one step.
- The headless server. `Orblit --mcp --project <folder>` serves the tools as
  an MCP server on standard input and output. It opens no window and works on
  the project's files. `--mcp --attach --project <folder>` passes the calls to
  the editor that has the project open, when its link is on.

The link view writes the entry an assistant needs. One button each writes
the config file of Claude Desktop, Cursor and VS Code, and keeps its other
entries. Claude Code and Codex show a command to paste. The entry holds the
command and no token.

The tools cover:

- Scenes: outline, add, duplicate, move, rename, remove, instance, set a
  property, attach a script, connect a signal, create, open and save.
- Graph scripts: create, list, read, save and check. Edit functions, steps,
  wires, variables and signals. A check gives the engine's own error codes.
- C# scripts: list, read, write, patch, create and check.
- Project: its info and its settings. The settings tool never shows a key.
- `render_scene` returns a picture of a saved scene, 2D or 3D. A second engine
  process draws it from the file. The answer says `saved: false` when the open
  scene has edits the picture lacks, and `save: true` saves first.
- `guide` returns the class catalog, the scene format and the graph step
  catalog. A new project holds an `AGENTS.md` that tells an assistant to start
  there.
- `batch` runs several scene edits as one undo step. When one fails, it takes
  back the ones before. A graph script has its own undo history, so a batch
  refuses graph tools.

A script write, a new script, a new scene or graph file and a change to a
project setting cannot be undone. The chat asks for a yes before each one.
Scene and graph edits go straight in, and undo takes them back.

Keys are typed in Project settings, AI, one for each service. They are kept
per user in the `[ai]` section of `editor_settings.cfg` in the engine's data
folder. On macOS and Linux only the owner can read that file. A key is never
written to `project.orblit`, which holds the service and the model. With no
typed key, the editor reads `ANTHROPIC_API_KEY`, `GEMINI_API_KEY` or
`OPENAI_API_KEY`. No key shows in a message, an error or a tool result.

What is sent, and where:

- A chat request goes over https to the one service you chose. It holds the
  instructions, your messages, the tool list and the tool results. A result
  can hold scene text, script text or a picture from `render_scene`.
- The AI features send nothing else. The editor keeps no usage count and no
  install id, and it logs nothing you type. The log in the link view keeps each
  call's tool name and whether it worked, in memory.
- The live link and the headless server stay on this machine. An MCP client
  sends what it reads to its own model, and that is its own choice.
- Build parts in the Export window is the one other download. When you ask,
  it reads the mirror list for your release on orblitengine.com, then
  fetches the templates from the first https mirror in it.
- `NoTelemetryTests` fails when a source file outside its list opens a
  connection, when a package reports usage, or when a chat request goes to a
  host other than its service.

## What is not built

A part that is not built does not show. A control that shows but is off
says why on hover.

- A copy of netcoredbg in the download. The person installs it. C#
  breakpoints last while the editor is open, and there are no conditions,
  watches or exception stops.
- Template mirror lists before 1.1.0. An older release says no templates are
  published for it.
- Drag to reparent in the outliner, and a pick by mesh bounds. A big mesh is
  hard to hit away from its pivot.
- Picking several entities in the viewport. Move, Remove and Duplicate act
  on the selected entity alone, and only it is outlined.
- The Audio, Animation and Shader Editor bottom panels.
- Localization, shader globals, global groups, import defaults, new settings,
  new platform overrides and undo in Project settings.
- Screens for editor plugins.
- In Keys and buttons: the built-in `ui_*` actions, pressing a key to pick it,
  a device other than all devices, a key location, and undo.
- Undo in Always loaded, and its Global variable tick. C# and graph scripts
  both ignore the tick.
- Save as, Save all, Reopen closed scene and Find in files.
- New C# script, New folder, Rename, Duplicate, Move to and Delete in the
  Files menus.
- Game has no live copy of the game window and no Pause. It plays the main
  scene or the open one, not a scene picked from a list. Update while
  playing, a video of the game and Test on a device.
- The Help menu's links. Search finds the guide's pages.
- Windows and Linux use. The release starts the packaged editor on both
  with a headless engine, and nothing more has run there.

## Look

Each panel is an island on a near-black window. One orange accent marks the choice and the focus.

- `Orblit.Editor.App/Theme/EditorColors.cs` holds the shell's colors.
  `EditorBrushes.cs` beside it makes the brushes. The graph keeps its pin
  and step tints in `Orblit.Editor.App/Graph`.
- `EditorTheme.cs` holds the sizes and corners, and the styles that dress the
  Fluent controls.
- Words are set in Geist and values, paths and keys in Geist Mono. The font
  files ship in the app.

The editor is written for a person who has never used an engine, and stays
quick for one who has. Eight rules hold everywhere:

1. Every button has a word.
2. The key sits on the button, in dim mono, as on a menu item.
3. Hover gives a card: a plain title, a line on what it does, the key, and
   the engine's name when it differs. `HoverCard` in `Shell` draws it.
4. Menu items have a note under the name. An item that opens a window ends
   in "…". On the macOS menu bar the note is the item's tip.
5. A control that is off says why, and what to do first.
   `HoverCard.SaysWhyOff` gives the reason while the control is off.
6. An empty place says what goes there and offers the first step.
7. A part that is not built is not in the editor at all.
8. The plain name comes first. The engine's name follows in dim mono, so a
   person who knows it can still find it. Search matches either.

## Run it

1. Build the engine library once, from the repo root:

   ```
   scons -f build_engine.py platform=macos target=editor dev_build=yes library_type=shared_library
   ```

   It writes `bin/liborblit.macos.editor.dev.arm64.dylib`. Set
   `ORBLIT_ENGINE_LIBRARY` to use a library elsewhere. Play starts the
   program `bin/orblit.macos.editor.dev.arm64`, which sits beside the
   library.

2. Install the .NET 10 SDK.

3. Copy a fixture project, because Save writes into the project:

   ```
   cp -R Orblit.Editor.Bridge.Checks/Fixtures/view_demo ~/view_demo
   dotnet run --project Orblit.Editor.App -- --project ~/view_demo
   ```

   Run both commands from this folder. The options are `--project <folder>`,
   `--scene <res:// path>` and `--headless`. The scene defaults to
   `res://main.oscn`. `--headless` runs the engine with no window, so the
   viewport is empty. `--mcp` and `--attach` are under AI.

   With no `--project` the launcher opens. It lists the projects in the
   engine's `projects.cfg`, opens a project folder from disk and makes a new
   project from a template. The chosen project opens in the editor.

The engine window opens beside the editor and takes the foreground when it
starts. One process holds one engine.

A release zip holds the published app, named `Orblit`, beside the engine
library, the engine program and `OrblitSharp`. The app finds the library in
its own folder. On macOS that folder is `Orblit Engine.app/Contents/MacOS`, and
`OrblitSharp` stays in `Contents/Resources`, where the engine looks next.
`.github/workflows/release.yml` builds it.

The app needs the .NET 10 runtime, because the engine's C# module shares
the runtime the app starts. Without it the app does not open. Windows shows
a dialog that says so. macOS and Linux say so only in a terminal.

## Test it

From this folder:

```
dotnet test Orblit.Editor.App.Tests
dotnet run --project Orblit.Editor.Bridge.Checks
dotnet run --project Orblit.Editor.Bridge.Checks -- --windowed
dotnet run --project Orblit.Editor.Bridge.Checks -- --csharp
dotnet run --project Orblit.Editor.Layout.Checks
```

The window tests run on a scene held in memory, with no engine. The layout
checks draw every workspace, panel and dialog with the real fonts, at the
smallest window and a large one. A part that is cut, spills out of its box,
sits on another or touches one fails the view. The run first checks that each
of these rules finds a broken layout made for it. Pass `--shots <folder>` to
save a picture of each. The headless checks run a real engine with no window
and read the scene back from the file. The windowed checks open their own
window and read frames back.

The `--csharp` checks attach a script through the bridge with the C# module on.
They need a library built with `module_csharp_enabled=yes` and `dotnet` on the
path. The C# library has the same file name as the plain one, so building one
overwrites the other. The plain checks need the library without the module.
Build the checks project again after a mutant run, because the last mutant's
build stays in `bin`.

The headless engine prints `ERROR: Parameter "t" is null` on each save. The
message comes from thumbnail creation and is harmless.

## Live run

A live run copies the `view_demo` fixture twice, runs the editor with a real
engine window, then runs the sample game UI in a second engine window. Run it
with no other engine process open.

- The editor run has 23 steps. It selects, frames, drags the Move arrow,
  drags the Scale center handle, turns a ring, drags with snap in local space,
  opens the other workspaces and saves with Command+S. Each step reads the
  result back from the engine.
- The game run has eight steps. The engine draws the UI layer over the scene.
  Each picture is the engine's own readback.
- The editor's input is injected at the window's platform input callback, the
  place a real mouse reaches Avalonia. The operating system sees no mouse and
  needs no Accessibility grant.
- The game's input is injected at `UiInputRouter`, the call the engine's input
  events make. The scene side is a recorder.
- The last step of each run takes a picture of the OS window by its window id.
  That step needs the Screen Recording grant and is skipped without it.

One process cannot hold both the editor and the game UI. The editor uses the
native platform and the game UI uses the headless one, so they run apart.

A headless `UiLayer` must make its first capture in the call that made the
window. A later first capture draws every glyph wrong. The `UiLayer`
constructor makes that capture, and `GameUiTests` holds a test for it.

The headless frame keeps the same pixels when the pointer is over a Fluent
button. `IsPointerOver` is true, so the run checks that and not the colour.
The cause is not known.

## Layout

- `Orblit.Editor.Bridge` is the C# side of the engine's call table. The file
  `calls.json` lists the engine calls the editor uses. `EngineCalls.g.cs`
  holds the matching call table.
- `Orblit.Editor.App` is the Avalonia window and its panels.
- `Orblit.Editor.App.Tests`, `Orblit.Editor.Bridge.Checks` and
  `Orblit.Editor.Layout.Checks` hold the tests and the checks.
