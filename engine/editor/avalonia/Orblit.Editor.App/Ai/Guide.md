## workflow

Start with `project_info`. It names the open scene, the scenes, the scripts, the graph scripts and the autoloads.

Then read the scene with `scene_outline`. Open another with `scene_open`, or write a new one with `scene_create`.

Build with `entity_add`, `entity_set`, `entity_move` and `entity_script`. Read an entity back with `entity_get` to see what it holds.

Check scripts after a run of edits. `script_check` builds the C# and names each problem with its file and line. `graph_check` does the same for a graph script.

Save with `scene_save`. Nothing in a scene reaches the disk before it.

Look at the result with `render_scene`. It draws the saved scene, 2D or 3D, and answers a picture. The answer says `saved: false` when the open scene has edits the picture lacks. Call `scene_save`, or pass `save: true`. A machine with no display cannot draw.

Tools answer with JSON. A failed call has an `error` code and a `message`. The codes are `no_scene`, `not_found`, `bad_argument`, `unknown_tool`, `refused`, `io` and `internal`. An `internal` error is a fault in the editor, not in the call. The message says what to change.

## scenes

A scene file ends in `.oscn` and sits under `res://`. One scene is open at a time.

An entity is named by its path from the scene root. The root is a dot. Its child Field is `Field`, and that one's child Lamp is `Field/Lamp`. A path is never a handle, so it stays true after an edit.

For a 3D scene use an `Entity3D` root. Add a `Camera3D` and a light such as `DirectionalLight3D`. Put geometry under it. For a 2D scene use an `Entity2D` root and add a `Camera2D`.

`entity_set` takes a map of property names to values. A vector is an array such as `[1, 2, 3]`. A colour is `[r, g, b, a]` with each part from 0 to 1. A flag is true or false. Nothing is set when one value is wrong.

`entity_get` shows each property with its type. A property with `settable` false cannot be changed with `entity_set`. Resource properties such as a mesh or a texture are among them. Place a scene file that holds one with `entity_instance`.

`entity_instance` places a scene file as a scene of its own, not a copy. Use `entity_duplicate` for a copy.

Connect a signal with `signal_connect`. The connection is saved with the scene.

Several scene edits can go in one `batch` call. It runs them in order. File tools and graph tools cannot go in a batch.

Each scene edit is one undo step in the editor, labeled `AI: ` and the tool's name.

## scripts

A C# script ends in `.cs` and sits under `res://`. The file's name is the class's name.

`script_create` writes a new script that extends a class, with `OnStart` and `OnFrame`. `script_read` shows the text. `script_patch` replaces one exact piece and fails unless the piece is in the file once. `script_write` replaces the whole text.

Attach a script with `entity_script`. An empty script clears it.

A script write goes to the disk at once and is not an undo step. Call `script_check` after it.

`project_settings` lists, reads, sets and resets project settings. A set reaches `project.orblit` at once.

## graphs

A graph script ends in `.ograph` and sits under `res://`. It is the visual form of a script. Each function is a set of steps joined by wires.

`graph_create` writes an empty script. `graph_function` adds a function. A new function has an entry step with id 1.

A function's arguments, locals, returns and description are the parameters of its entry step. There is no separate signature. Change them with `graph_step` and the action `set` on that step.

`graph_steps_find` lists the steps a function can have. Give a text to search by label. Say which side of a wire you hold, and the type it carries, to list only steps that fit.

`graph_step` with the action `add` takes a kind from that list. It answers the step with its ports. A port has a name, an index, a sort and a type. A flow port sets the order steps run in. A data port carries a value.

`graph_wire` joins an output port to an input port. A port is its name or its index, as `graph_read` shows them. An input takes one wire.

Step parameters and variable defaults are Variant text such as `2.5` or `Vector2(1, 2)`. Plain text for a parameter that holds text is quoted for you. It may also be given already quoted.

`graph_variable` and `graph_signal` declare the variables and signals of the script.

`graph_read` shows the script. Give a function to read its steps and wires. An edit the engine refuses is `refused` with the engine's code and words, and the script is as it was.

Graph edits stay in memory until `graph_save`, or until an edit sets `save` to true. A graph script has its own undo history. Graph tools cannot go in a batch.

## saving

`scene_save` writes the open scene. Opening another scene drops the undo history of the one that was open, so save before it.

`graph_save` writes a graph script. A script written with `script_write`, `script_patch` or `script_create` is already on the disk. A project setting is on the disk when it is set.

## rollback

A `RollbackSync` entity keeps a fixed step game in step across peers. Each peer sends its inputs only. Use it for a game where every peer must see the same result, such as a fighting game. Use remote calls for the rest.

The rules go in a `StepRequested` handler. They read inputs with `GetInput(player)` and read and write the state with `GetState(slot)` and `SetState(slot, value)`. The state is a row of integers, `SlotCount` long. A node, a float or the clock is not part of it, so a rule must not read them. Use `NextRandom(slot)` for random numbers, `StepTimer(slot)` for timers and `FixedPoint` for positions and speeds. Physics is not rolled back.

Each tick the sync emits `InputRequested`. Call `SetLocalInput(bits)` there. Shots and other records live in a pool from `AddPool(base, capacity, fields)`, used with `Spawn`, `Despawn`, `IsAlive` and `GetPoolSlot`. Seed the generators and timers with `SetState` after `Start` and before the first tick, the same on every peer.

Set `Players` to the same peer ids in the same order on every peer. Set `SlotCount`, `RollbackWindow` and `InputDelay` the same on every peer too. A mismatch shows as `DesyncDetected`. Call `Start()` and check the error code it returns. A `RollbackSync` needs a `SceneMultiplayer` that something polls.

`DeltaLimit` above 0 keeps only the slots each tick changed, which costs far less memory for a large state. It may differ from peer to peer. Run once with a high limit, read `GetPeakChanges()`, then set the limit a little above it. `IsFaulted()` is true when a tick changed more than the limit.

A peer id of 0 in `Players` is an empty seat. It plays 0 and nobody waits for it. To let someone join late, call `OpenSeat(seat, peer, tick)` on every peer with the same arguments, a few ticks ahead of all of them. When `HasJoinState()` is true, send `GetJoinTick()` and `GetJoinState()` to the joiner. The joiner lists every seat in `Players`, calls `Start()`, then `JoinFrom(tick, state)` before its first tick.

A peer that leaves stops the game for everyone. Call `Stop()` when `PeerDisconnected` fires. To find a desync, call `SetLogPath` on every peer and compare the two logs with `RollbackSync.FirstDifference`.

## classes

`entity_add` creates these classes. The same list is the `classes` tool's answer.
