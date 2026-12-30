---
name: unreal-bp
description: "Use this skill when working with Unreal Engine via MCP, including: blueprint creation, node manipulation, spawning actors, connecting pins, graph operations, viewport control, editor automation, widget UMG, shader/material creation, post-process effects, component setup, variable management, event handling, function calls, or dispatcher setup. Also use when the user mentions blueprint, node, spawn, connect, actor, graph, viewport, editor, widget, shader, material, post-process, designer, or component in relation to Unreal Engine."
---

# Unreal Engine 4.27 / 5.x Blueprint Node Skill

This skill provides specialized knowledge for working with Unreal Engine Blueprint nodes via **UEBlueprintMCP** - a Model Context Protocol plugin with persistent TCP connection and modular action-based architecture.

**Key Features:**
- Persistent socket connection (no reconnect overhead per command)
- Central command handler with unified validation/execution pipeline
- Auto-save after successful actions
- String-based class resolution (accepts blueprint names, paths, or engine class names)

## MCP Tools Available for Blueprint Manipulation

### Blueprint Creation & Management
- `create_blueprint` - Create new Blueprint class. `name` is a plain name (created in `/Game/Blueprints/`) or a full asset path (`/Game/Folder/BP_Name`, created there). `parent_class`: native name (Actor, Pawn, PlayerController, GameModeBase, GameStateBase, ...), class path (`/Script/Module.Class`) or a Blueprint (short name or `/Game/Folder/BP_Base`). Invalid names/paths return `validation_failed`; an unresolvable parent returns `invalid_parent_class` (no silent fallback to Actor). To fix a wrong parent use `set_blueprint_property` with `parent_class`.
- `compile_blueprint` - Compile and auto-save; returns error_count, warning_count, detailed errors with node IDs
- `find_in_blueprints` - Global text search across all Blueprint assets (like the editor's "Find in Blueprints"): node titles (e.g. `Set Health`), function/variable/event/macro/cast-target names and owner classes, node comments, unlinked input-pin default values, Blueprint variables and graph names. Results are grouped per Blueprint; node matches carry `node_guid`, `graph`, `matched_on` (usable with `get_node_pins` / `find_blueprint_nodes`). Params: `query`, `path` (default `/Game`), `scope` (`nodes`, `pin_defaults`, `pins`, `variables`, `graphs`), `case_sensitive`, `limit` (default 50), `time_budget_seconds` (default 10). Blueprints are loaded on demand; if `complete=false`, repeat with `offset=next_offset`. Narrow `path` for speed.
- `find_blueprint_nodes` - List nodes in a graph (guid, class, title, position, comment, plus function_name/function_owner, variable_name, event_name, macro_name, cast_target). `detail="full"` adds every pin with defaults and `linked_to` connections (enough to trace execution flow). Filters: `node_type` (Event/Function/Variable/Macro/Cast/Comment), `event_name`; paging: `limit`/`offset`. `graph_name` accepts function, macro, event dispatcher signature, interface and collapsed graphs
- `delete_blueprint_node` - Remove a node by GUID; supports `graph_name` for function graphs
- `get_node_pins` - List all pins on a node with type, default value and `linked_to` connections; supports `graph_name`

### Introspection (read-only, for documenting Blueprints)
- `get_behavior_tree_info` - Behavior Tree (or Blackboard) introspection: Blackboard keys with types, root decorators, and the full node tree (class, name, static description, changed properties, services, ordered children). Decorators sit on the connection to a child and report `inverse_condition`, `flow_abort_mode` and `decorator_logic`. Blueprint-based nodes include a `blueprint` path for `get_blueprint_info`. Params: `asset_name` (name or path), `include_properties` (default true).
- `get_enum_info` - Enum introspection (User Defined Enum asset or native enum): entries with `index`, `name`, `display_name`, `value`, `tooltip`, `hidden`. Params: `enum_name` (name or path).
- `get_curve_info` - Curve asset introspection: CurveFloat (`curve`), CurveVector (`curves.x/y/z`), CurveLinearColor (`curves.r/g/b/a`) or CurveTable (`rows`). Keys carry time/value/interp (+ tangents for cubic), plus pre/post extrapolation. Params: `curve_name` (name or path).
- `check_docs_freshness` - Detect Markdown docs older than the asset they describe (Python-side tool; asset times come from the plugin command `get_asset_timestamps`: .uasset/.umap mtime in UTC + `dirty` for unsaved editor edits). Compares absolute UTC instants, so timezones do not matter. Doc time = front matter `asset_modified` (asset mtime the doc was last verified against; survives git checkouts) else the doc file mtime. Front matter: `asset: /Game/...` and `asset_modified: <ISO 8601>`. Params: `items` (doc paths or `{doc, asset}`) and/or `scan_dir`, `docs_root` (default env `UEBLUEPRINTMCP_DOCS_ROOT`, else cwd), `tolerance_seconds` (default 2), `mark_synced` (after re-verifying a stale doc against the asset, stamps the front matter). Status: `fresh`, `stale` (re-check the asset, update the doc, then `mark_synced`), `doc_missing`, `asset_not_found`, `no_asset`. Run it before trusting a doc.
- `get_data_table_info` - Data Table introspection: row struct, `columns` (authored name + type) and `rows` in table order (User Defined Struct fields use authored names, User Defined Enums use display names). Params: `table_name`, `include_rows` (default true; false returns only `row_names`), `row_names`, `offset`, `limit` (default 200).
- `create_data_table` - Create an empty Data Table asset. Params: `name` (e.g. `DT_Example`), `path` (default `/Game/Data`), `columns` (`[{"name": "Value", "type": "Float"}]`; creates a User Defined Struct `S_Example` with these fields as the row struct) or `row_struct` (existing struct name/path). Exactly one of `columns` / `row_struct`. Column types: Boolean, Integer, Int64, Float, String, Name, Text, Vector, Vector2D, Rotator, Transform, enum or struct name; `Array of X` for arrays. Existing assets are not overwritten. Rows are added afterwards with `set_data_table_row` (`create_if_missing: true`). Example: `{"name": "DT_Example", "columns": [{"name": "Value", "type": "Float"}]}`.
- `set_data_table_row` - Edit a Data Table row (write counterpart of `get_data_table_info`, same column names/value formats). Params: `table_name`, `row_name`, `values` (column -> value; only listed columns change; Text gets a localization key, enums accept name or display name, structs take partial nested objects, arrays replace), `create_if_missing` (default false), `delete_row` (default false). Validated on a copy first. Composite Data Tables: an existing row is edited in the parent table that stores it (`edited_table` in the response); new rows must target a parent table directly. Example: `{"table_name": "CDT_Example", "row_name": "Row_A", "values": {"DisplayName": "New Display Name"}}`.
- `edit_user_struct_members` - Edit the members of an existing User Defined Struct (e.g. a Data Table row struct such as `S_Item`). Params: `struct_name` (short name or path), `operations` (applied in order): `{"op": "add", "name", "type", "default_value"}` (default optional), `{"op": "rename", "member", "name"}`, `{"op": "remove", "member"}`, `{"op": "set_type", "member", "type"}` (clears the default), `{"op": "set_default", "member", "default_value"}` (`""` resets it). Member names are case-insensitive; types are the same as `create_data_table`. All operations are checked before anything changes; the struct is compiled once at the end (a compile error is returned and the struct stays in error state until fixed). If an operation is refused while applying, the error says how many were applied. Renaming or removing a member can break Blueprint nodes and Data Table cells that use it. Example: `{"struct_name": "S_Item", "operations": [{"op": "add", "name": "Weight", "type": "Float", "default_value": "1.0"}]}`.
- `get_actor_properties` / `get_actors_in_level` / `find_actors_by_name` - level placement details: label, level, folder, tags, attachment, components (class, creation method, attachment, relative transform, changed properties) and actor overrides. `get_actor_properties` has `include_properties` (default true); the list commands take `include_details` (default false). `get_actor_properties` also takes `include_all_properties` / `property_names` / `editable_only` to return `all_properties`: every UPROPERTY as Export Text (e.g. `name="WorldSettings"` for `DefaultGameMode`).
- `get_object_properties` - Getter counterpart of the property setters: every reflected property of any object as Export Text. One target: `object_path` (full path such as `/Script/EngineSettings.Default__GameMapsSettings` or an asset path; `world_settings` = open level's World Settings), `actor_name` (+ `component_name`) or `blueprint_name` (class defaults, or a component template with `component_name`). Optional `property_names`, `editable_only`. Unknown names are listed in `unknown_properties`.
- `get_project_config` - Read ini config (not assets): `file` (Engine/Game/Input/Editor/EditorPerProjectUserSettings/GameUserSettings/Scalability), `section`, `key`, `layer` (`merged` = what the editor sees, `project_default` = raw `Config/Default<File>.ini`). Without `section` lists section names (`contains` filter). Default map: `file=Engine`, `section=/Script/EngineSettings.GameMapsSettings`, `key=GameDefaultMap` (also `EditorStartupMap`, `GlobalDefaultGameMode`). Repeated keys are returned as arrays.
- Level Blueprints: pass `blueprint_name="level:<Map>"` (map short name `level:<MapName>`, full path `level:/Game/<Path>/<MapName>`, or `level:` for the open map) to any Blueprint/graph command (`get_blueprint_info`, `find_blueprint_nodes`, `get_node_pins`, node creation...). Works for loaded levels (including streaming sub-levels) and map assets not currently open; the map must already have a Level Blueprint.
- `find_blueprint_nodes` / `get_node_pins` nodes with class pins (Get Actor Of Class, Spawn Actor From Class, Create Widget) report `class_pins`: pin name -> `class`, `class_path`, `base_class`, `is_linked`; pins also expose `default_object`.
- `get_blueprint_info` sections `widgets` for Widget Blueprints now also return `property_bindings` (designer bindings: widget, property, kind Function/Property, function) and `widget_animations`; the widget tree is in hierarchy order with slot settings and changed properties (`include_component_properties`).
- `find_blueprint_nodes` / `get_node_pins` report `component_name` / `delegate_name` for component-bound events (e.g. OnComponentBeginOverlap).
- `get_blueprint_info` - Parent class chain, interfaces, graph index, variables (type, default value, instance editable, replication, tooltip), functions (inputs/outputs/locals), macros, event dispatchers, events and custom events (custom events are callable like functions), components (hierarchy + properties changed from defaults, plus inherited), class defaults, timelines (length, loop, autoplay, float/vector/linear-color/event tracks with curve keys, tangents and extrapolation; Timeline nodes report `timeline_name` in `find_blueprint_nodes`), widget tree. Use `sections` to limit output, e.g. `["variables", "functions"]`. A called function whose `function_owner` (from `find_blueprint_nodes`) is a parent class is inherited, not local. Macros defined in a Macro Library Blueprint can be inspected by passing that Blueprint's name.

### Play-In-Editor & Runtime Feedback
- `start_pie` - Start Play-In-Editor (`simulate`, `clear_log`). Asynchronous: returns `state: starting` and a `log_cursor`; poll `get_pie_status` until `running`. If any loaded Blueprint has compile errors, it is refused with `validation_failed` listing them (PIE would otherwise open a blocking dialog); fix them with `compile_blueprint` first.
- `stop_pie` / `get_pie_status` - Stop PIE; report `stopped` / `starting` / `running` (+ world, net mode, game time, paused, actor count, `player` controller/pawn name, class and location) and `log_cursor`.
- `get_output_log` - Read the captured Output Log (last 5000 lines). Params: `since_id` (use returned `next_id` for incremental reads), `limit`, `min_verbosity` (Error/Warning/Display/Log/Verbose), `categories`, `contains`, `include_mcp`, `clear`. `dropped` = lines lost since `since_id`; `truncated` = more matches than `limit`.
- `execute_console_command` - Run a console command in the PIE world (or editor world). Params: `command`, `world` (auto/pie/editor). Output often goes to the Output Log; `quit`/`exit`/`crash`/`py` are rejected. `slomo` is reported unhandled and has no effect; use `set_time_dilation`.
- `set_time_dilation` - Set the global game speed of the running PIE session (`WorldSettings.TimeDilation`). Param: `value` (>= 0, 1.0 = normal). Returns the applied `time_dilation` and `clamped`. Requires `start_pie`; reset to 1.0 afterwards.
- While PIE is running or starting, asset-modifying commands (including `compile_blueprint` and `save_all`) fail with `error_type: pie_active`; call `stop_pie` first. Read-only commands still work.
- Runtime inspection: `get_actors_in_level`, `find_actors_by_name`, `get_actor_properties` and `get_object_properties` take `world` (`editor` default, `pie`, `auto`). With `world="pie"` they read the live game (current variable values, positions, spawned actors). Actor names also accept the runtime aliases `@player_pawn`, `@player_controller`, `@player_state`, `@hud`, `@game_mode`, `@game_state`, `@level_script`. `set_actor_property` / `set_actor_transform` with `world="pie"` change live state (cheats / scenario setup, lost when PIE ends); without it they are rejected during PIE.
- `call_actor_function` - Call a Blueprint function or custom event on a PIE actor (or its `component_name`): `actor_name`, `function_name`, `args` (name -> value; vectors as `[x,y,z]`, actors by name/alias). Returns `outputs` (`return_value` + out params). Omitted args are zero, not the Blueprint defaults. An unknown name returns the class's Blueprint functions/events.
- `inject_input` - Key/axis input to the PIE player controller: `key` (Unreal FKey name: `W`, `SpaceBar`, `LeftMouseButton`, `MouseX`, `Gamepad_LeftX`...), `action` (`tap` default, `press`, `release`, `release_all`), `value`, `duration` (game seconds), `player_index`. Goes through the controller's input stack (Input Actions/Axes fire) but not Slate, so UMG buttons need `call_actor_function` instead. Timed inputs return immediately; compare `get_pie_status` `time_seconds`. If the game seems to ignore time, disable Editor Preferences > Performance > "Use Less CPU when in Background".
- `check_condition` - One-shot assertion on the running PIE game, never blocks: `type` = `game_time` (`seconds`), `actor_exists`, `actor_property` (`actor_name`, `component_name`, `property_name` incl. dotted paths, `operator`, `value`), `actor_distance` (`target_actor_name` or `location`, `value`, `operator`), `log_contains` (`text`, `since_id`, `categories`), `pie_stopped`; `negate` inverts. Returns `met` + evaluated values. Errors if PIE is not running or the property does not exist; a missing actor is `met: false`.
- `wait_for_condition` - Polls `check_condition` (`condition`, `timeout_seconds` real time, `poll_interval`, `abort_conditions`); `game_time` accepts `elapsed` (game seconds from now). Returns the last check + `waited_seconds`, `timed_out`, `aborted_by`. Use it instead of sleeping.
- `take_screenshot` - Returns the PIE game view (or editor viewport) as an image and saves a PNG in `<Project>/Saved/MCP/Screenshots`. PIE captures include UMG widgets and HUD (`ui_included: true`); the editor viewport does not. Works for embedded PIE, New Editor Window and Standalone Game. Params: `target` (auto/pie/editor), `pie_instance` (0-based, for multiplayer clients, default 0), `max_width` (default 960), `label`. Needs a visible, non-minimised window.
- `list_automation_tests` / `run_automation_tests` / `get_automation_results` - Unreal Automation Framework (Window > Test Automation): list tests (`filter`; `Project.Functional Tests.*` are AFunctionalTest actors placed in maps, no C++ needed), start a batch asynchronously (`tests` and/or `filter`, `timeout_seconds`, `cancel`; PIE must be stopped), poll results (state, passed/failed, per-test errors/warnings with message/context/file/line, `log_cursor` for `get_output_log`).
- For autonomous play-testing and bug reporting, follow `docs/PLAYTEST.md`.

### Performance & Optimization
Follow `docs/OPTIMIZE.md` (measure -> classify bottleneck -> audit -> fix -> re-measure -> confirm in a packaged build). Never optimize before measuring.
- `get_performance_stats` - fps, game/render/RHI/GPU thread ms and bottleneck, memory, RHI, cvars, project/saved/engine paths. Thread times can be 0 until `stat unit` ran once.
- `capture_performance` - CSV Profiler capture of `seconds` (default 10) analysed into avg/p50/p95/p99/max for frame/game/render/RHI/GPU time, draw calls, top stats, worst hitches, `bottleneck` (game/render/gpu/frame_cap) and recommendations. `analyze_performance_csv` (`path`) analyses an existing CSV. Editor numbers are not packaged numbers.
- `profile_gpu` (GPU pass hierarchy from `profilegpu`), `dump_cpu_stats` (`mode` average/frame/hitches, `root`; raw stat output), `capture_viewmode` (PIE only: `modes` such as shadercomplexity/quadoverdraw/lodcoloration as screenshots), `get_memory_report` (`memreport -full`, `sections` filter), `trace_control` (Trace.Start/Stop), `analyze_trace` (UE 5.1+ with UnrealInsights: headless `TimingInsights.Export*` to CSV, aggregated into per-thread busy time, top exclusive/inclusive timers and the slowest frames; args `trace`, `insights_path`, `threads`, `start_time`, `end_time`, `top_n`; unavailable on 4.27).
- `audit_assets` - `asset_type` texture/static_mesh/skeletal_mesh/material/blueprint, `path`, `name_contains`, `limit`, `max_scan`: worst assets first with `issues`. `audit_level` (`world`, `instancing_threshold`): ticking actors, instancing candidates, movable meshes, lights/shadows, navmesh, streaming, issues.
- `optimize_texture` (`texture`/`textures`, `max_texture_size`, `lod_group`, `compression`, `mip_gen`, `never_stream`, `srgb`, `lod_bias`) and `optimize_static_mesh` (`mesh`/`meshes`, `lods` [{percent_triangles}], `remove_lods`, `lod_group`, `collision`, `collision_complexity`, `lightmap_resolution`, `generate_lightmap_uvs`, `distance_field`, `min_lod`; UE 4.27 only): max 25 assets per call, blocked during PIE, return before/after.
- `set_project_config` - persistent edit of `Config/Default<File>.ini` (`file`, `section`, `key`+`value` or `values`, `operation` set/add/remove, `apply_live`); keeps comments, writes `.mcpbak`. Read first with `get_project_config`.
- `manage_level_streaming` (`action` list/add/remove/set, `level`, `streaming_class`, `should_be_loaded`, `should_be_visible`) and `build_level` (`what` lighting/navmesh/hlod/geometry/status, `quality`; lighting is async: poll `what=status`). Both reject edits while PIE runs.
- `package_project` (`action` start/status/cancel; RunUAT BuildCookRun in the background, Development by default) and `profile_packaged_build` (`action` start/status/cancel; runs the packaged game with `-csvCaptureFrames` and returns the same analysis).
- `compare_performance` (`before`, `after` CSV paths, `label_before`/`label_after`): deltas + verdict for before/after a fix or editor vs packaged. `profile_physics` (`roots`, `frames`): physics stat dumps + PhysicsSettings + checklist. `scan_project_cpp` (`names`, `patterns`, `source_dir`): heuristic scan of the project's C++ for costly patterns (Tick-like functions first) and symbol lookup; read-only, cannot edit or build code.
- Collision Analyzer (UE 4.27 editor only): guide the user step by step. Check `get_collision_analyzer_status`, then use `open_collision_analyzer` to open the window. If not already recording, warn that starting a new recording clears the previous capture; inspect it first or confirm before starting again. Ask the user to click the Record icon (hover for "Start/stop recording collision data"), reproduce the issue in the editor or PIE, click the same icon to stop, and tell you when done. The MCP cannot start or stop recording; check status and use `query_collision_analyzer` to inspect the capture. If nothing matches, broaden the filters before recording again. The analyzer captures scene queries, not every physics contact or hit event. `query_collision_analyzer` supports `type` raycast/geom_sweep/geom_overlap, `channel`, `actor` substring, `has_hits`, `min_cpu_ms`, `frame_min`/`frame_max`, `limit` (max 500), `offset`, `max_hits` per query, and `summary` for aggregate counts and CPU totals. Save/load remain in the window.
- For autonomous play-testing and bug reporting, follow `docs/PLAYTEST.md`.

### Components
- `add_component_to_blueprint` - Add StaticMeshComponent, BoxComponent, SphereComponent, SceneComponent, CameraComponent
- `set_component_property` - Set properties on components. On Widget Blueprints `component_name` is a widget in the tree; `property_name=bIsVariable`, `property_value=true` ticks "Is Variable" (needed before a graph can reference the widget). `property_name` may be a dotted path into nested structs and sub-objects (see "Widget styling: Designer first" below). Value formats: Text/Name as string; Vector/Rotator/Vector2D as `[x,y,(z)]`; FMargin as `[L,T,R,B]`; FLinearColor and FSlateColor (e.g. TextBlock `ColorAndOpacity`) as `[R,G,B,(A)]` 0..1 (a JSON string like `"[1,0,0,1]"` also works); asset references (`Font.FontObject`, `Brush.ResourceObject`) as an asset path, empty string clears; other structs as JSON object or Unreal export text, e.g. `"(R=1,G=0,B=0,A=1)"`.
- `set_static_mesh_properties` - Set mesh, material, and overlay_material on StaticMeshComponent
- `set_physics_properties` - Configure physics simulation

### Variables
- `add_blueprint_variable` - Add variable (Boolean, Integer, Float, Vector, String, Texture, Object:<Class>). `Texture` is a Texture Object Reference (UTexture2D); `Object:<Class>` is an object reference to any class (e.g. `Object:StaticMesh`, `Object:BP_Example`). Array variables: `variable_type` `Array of String` (also `String[]`, `Array<String>`, `String Array`). Optional `is_exposed`, `replicated`, `replication_condition` (e.g. OwnerOnly); if the variable already exists, its flags are updated instead
- `add_blueprint_variable_get` - Create getter node for variable. Optional `owner_class` (Blueprint name/path, class path or native class) reads a variable of another object: the node gets a Target (`self`) pin to wire to the object reference (e.g. `owner_class: BP_Example`, `variable_name: MyVariable`)
- `add_blueprint_variable_set` - Create setter node for variable. Optional `owner_class` (alias `target`, same formats as the getter) sets a variable of another object: the node gets a Target (`self`) pin (e.g. `owner_class: CharacterMovementComponent`, `variable_name: bOrientRotationToMovement`)

### Event Nodes
- `add_blueprint_event_node` - Standard events (ReceiveBeginPlay, ReceiveTick)
- `add_blueprint_custom_event` - Custom event with optional parameters [{name, type}] and replication: `replication` (`none`/`server`/`client`/`multicast`) + `reliable` (bool). If an event with that name already exists, only its flags are updated (e.g. `event_name: "SRV EventName"`, `replication: server`, `reliable: true`)
- `add_blueprint_input_action_node` - Legacy input action events
- `add_enhanced_input_action_node` - Enhanced Input events (Started/Triggered/Ongoing/Canceled/Completed pins + ActionValue)

### Function Nodes
- `add_blueprint_function_node` - Call function on target (use class name for static functions, e.g. `GameplayStatics` for `GetGameInstance`, or a plugin class like `VaRestJsonObject`; full `/Script/Module.Class` paths also work). Static functions with a WorldContext pin get self wired automatically
- `add_blueprint_self_reference` - Get reference to self
- `add_blueprint_get_self_component_reference` - Get reference to owned component
- `add_array_get_node` - Array GET (a copy) node; pins `TargetArray`, `Dimension` (index), `Output`. Connect `TargetArray` first so the element type propagates
- `add_get_data_table_row_node` - Get Data Table Row (special node, not a function). `data_table` (+ optional `row_name`) types the `OutRow` pin; pins `execute`, `DataTable`, `RowName`, `then`, `RowNotFound`, `OutRow`
- `add_struct_node` - Break (default) or Make Struct node (`mode`), for User Defined Structs (`S_Item`) or native structs (`/Script/Engine.HitResult`). Returns the pins; use the returned `name` values (GUID suffix) with `connect_blueprint_nodes`. Structs with native Break/Make (Vector, Transform) are rejected: use the function node
- `add_blueprint_get_subsystem_node` - Get a subsystem. Engine subsystems (`UEngineSubsystem`, e.g. `VaRestSubsystem`) use K2Node_GetEngineSubsystem; other subsystems use K2Node_GetSubsystemFromPC
- `add_blueprint_cast_node` - Dynamic cast to Blueprint or Engine class (`graph_name` places it in a function graph; also supported by branch, self-reference and component-reference nodes)
- `add_blueprint_branch_node` - If/Then/Else branch
- `add_switch_string_case` - Add a case (`case_value`) to an existing Switch on String node (`node_id`). Returns `case_pin`; existing cases and wires are kept
- `add_return_node` - Return Node in a function graph (`graph_name` required). Set outputs with `set_node_pin_default` (object pins take an asset path, e.g. a Texture) and wire `execute` with `connect_blueprint_nodes`
- `add_select_node` - Select node (value picker). Default integer index with `num_options` option pins (2-32); pass `enum_name` to switch on an enum (one option per entry). Returns `node_id`, `index_pin`, `option_pins` (in order), `output_pin`, `index_type`. Wire values with `connect_blueprint_nodes` or `set_node_pin_default`
- `add_spawn_actor_from_class_node` - Spawn actor at runtime (accepts blueprint name like 'BP_Enemy' or class name)
- `add_create_widget_node` - Create Widget node for a Widget Blueprint class (`blueprint_name`, `widget_class`, optional `graph_name`, `node_position`). With `variable_name` (an existing variable), also adds a Set node wired from the Create Widget exec and return value. The response reports `value_connected`/`exec_connected`; a type mismatch leaves the value unwired and sets a warning
- `call_blueprint_function` - Call custom Blueprint function (target_blueprint must be compiled)

### Blueprint Function Graphs
- `create_blueprint_function` - Create function graph with inputs/outputs, returns entry_node_id and result_node_id. Param types: Float, Boolean, Integer, String, Name, Text, Vector, Rotator, Transform, `Object`/`Class` + `class` key, or a class/Blueprint name as the type (object reference, e.g. `Actor`), or a User Defined/native enum or struct name (`E_Example`, `S_Example`; or `Enum`/`Struct` + `class` key). Unknown types are rejected
- `delete_blueprint_function` - Delete a function graph by `function_name` (recompiles; call nodes elsewhere become compile errors)
- All node commands support `graph_name` parameter to add nodes to function graphs instead of event graph

### Pin & Connection Management
- `add_image_to_widget` / `duplicate_widget` / `rename_widget` / `remove_widget` - Widget Blueprint tree edits. `rename_widget`: `widget_name`, `target_widget`, `new_name` (sets name and designer label). `add_image_to_widget`: `image_name`, `parent_widget` (default root), `brush_path` (Texture2D/Material), `color`, `position`, `size`. `add_user_widget_to_widget`: `widget_name`, `user_widget` (the compiled Widget Blueprint to embed, by name or path), optional `child_name`, `parent_widget`, `position`, `size`. Rejects self or circular embedding. Pair it with `add_create_widget_node` and a variable to create the embedded widget at runtime. `duplicate_widget`: `source_widget`, `new_name`, optional `parent_widget`/`position`/`size`; copies properties and slot layout, leaf widgets only. `remove_widget`: `target_widget` plus descendants (not the root); graph nodes referencing it will fail to compile. `create_umg_widget_blueprint` accepts `duplicate_from` to copy an existing Widget Blueprint (use `path` for the destination folder). Tick "Is Variable" afterwards with `set_component_property`.
- UMG layout and animation: `check_widget_overlap` (read-only overlap report for Canvas children), `reparent_widget` (`target_widget`, `new_parent`; keeps children), `reorder_widget_children` (index, or before/after a sibling), `apply_widget_layout` (`entries` of `{target_widget, position?, size?}`, validated then applied in one compile). `remove_widget` takes `confirm_delete`: `false` returns a preview (`would_remove`) and changes nothing. `create_widget_animation`: `animation_name`, `length` (seconds), `tracks` of `{target_widget, property, keys: [{time, value}]}` for float properties (untested in a live editor). `widget_name` may be omitted on widget tools to reuse the last Widget Blueprint used in the session.
- `build_widget_from_spec` (`widget_name`, `widgets`): builds a whole widget tree in one call from an ordered list of nodes `{name, type, parent?, text?, font_size?, justify?, color?, brush_path?, content_padding?, padding?, horizontal_align?, vertical_align?, position?, size?}`. Types: VerticalBox, HorizontalBox, Overlay, CanvasPanel, Border, Button, TextBlock, Image. Use it for layouts drafted as an HTML/CSS or other mockup: convert the mockup to this spec, then call it once. The spec is validated before anything is created, and the Blueprint compiles once at the end. Options that do not fit the node's type or parent are rejected. Static styling only; add logic with the event and binding tools afterwards (untested in a live editor).
- `localize_widget_text` (`widget_name`, optional `namespace`, `overwrite`): converts the non-empty TextBlock texts of a Widget Blueprint into localized FText (key = TextBlock name, namespace = Widget Blueprint name by default). Texts that already have a key are skipped unless `overwrite` is true. Run it before the Localization pipeline below.
- `connect_blueprint_nodes` - Wire two nodes together (source_node_id, source_pin, target_node_id, target_pin); supports `graph_name`. Pass `connections` (array of those four fields) to wire many pins in ONE call: preferred over repeated calls, especially on Widget Blueprints. A partial failure reports how many were applied and which indices failed.
- `disconnect_blueprint_nodes` - Remove a single wire (source_node_id, source_pin, target_node_id, target_pin; same direction as connect); supports `graph_name`. Pass `connections` (array of those four fields) to remove many wires in one call. An unlinked pair is reported as an error.
- `set_node_pin_default` - Set default value; handles object pins by loading assets with StaticLoadObject

### Localization (translation pipeline, Python-side)

Runs the engine's GatherText commandlet headless. Requires the project to be closed in the editor, because commandlets cannot open a locked project. Unverified in a live run (see the next item).

- `setup_localization` (`target`=Game, `native_culture`=en, `cultures`): writes `Config/Localization/<target>.ini`. Target `Game` matches the runtime path `Content/Localization/Game`, so the translations load in PIE and packaged builds.
- `run_localization` (`target`): gathers text from Content, imports the PO files, compiles `<target>.locres` per culture, and re-exports the PO files under `Content/Localization/<target>/<culture>/<target>.po`. Save open assets first. Takes minutes on big projects.
- `get_translation_status` (`target`): total, translated, untranslated and fuzzy counts per culture.
- `get_untranslated_texts` (`target`, `culture`, `limit`=200): entries with `id` (the PO msgctxt identity) and `source`.
- `set_translations` (`target`, `culture`, `translations`: id -> translated text): writes msgstr and clears the fuzzy flag. Then run `run_localization` to compile.

Workflow: `setup_localization` -> `localize_widget_text` / save the project -> close the editor -> `run_localization` -> `get_untranslated_texts` for each culture -> translate -> `set_translations` -> `run_localization` again. The optional `project_file` and `engine_dir` arguments let these tools run without a connected editor. Culture choice at runtime follows the project's `DefaultCulture` (`BaseGame.ini`) and `CulturesToStage` for packaged builds; change them with `set_project_config`.

### Event Dispatchers

- `add_event_dispatcher` - Create multicast delegate with optional parameters
- `call_event_dispatcher` - Create broadcast node
- `bind_event_dispatcher` - Create bind node + matching custom event automatically

### Enhanced Input System
- `create_input_action` - Create IA asset (Boolean, Axis1D, Axis2D, Axis3D)
- `create_input_mapping_context` - Create IMC asset
- `add_key_mapping_to_context` - Map key to action with modifiers (Negate, SwizzleYXZ, etc.)

### Materials & Post-Process
- `create_material` - Create Material asset with domain (Surface, PostProcess, DeferredDecal, LightFunction, UI) and blend mode
- `set_material_property` - Set material-level properties (ShadingModel, TwoSided, BlendMode, OpacityMaskClipValue, etc.)
- `add_material_expression` - Add expression node (40+ types: SceneTexture, Noise, Time, Add, Multiply, Lerp, Constant, ScalarParameter, VectorParameter, Custom HLSL, etc.)
- `connect_material_expressions` - Wire expression inputs (A, B, Alpha, Input, Position, etc.)
- `disconnect_material_expressions` - Remove the wire on an expression input (`target_node`, `target_input`; same names as connect)
- `connect_to_material_output` - Connect to material outputs (BaseColor, EmissiveColor, Metallic, Roughness, Normal, Opacity, etc.)
- `set_material_expression_property` - Set properties on expression nodes
- `compile_material` - Force material recompilation
- `get_material_graph` - Read a material's graph: every expression with its full UPROPERTY dump, all expression connections, and material output connections (defaults to the current material)
- `create_material_instance` - Create Material Instance with scalar/vector parameter overrides
- `create_post_process_volume` - Spawn Post Process Volume actor with materials assigned

## UE5.7 API Quirks

### Function Name Suffixes
- Math functions use `_DoubleDouble` suffix (not `_FloatFloat`):
  - `Add_DoubleDouble`, `Subtract_DoubleDouble`, `Multiply_DoubleDouble`, `GreaterEqual_DoubleDouble`
- Movement functions use `K2_` prefix:
  - `K2_AddActorWorldOffset`, `K2_SetActorLocation`, `K2_GetActorLocation`

### Static Class Targets for Functions
When calling static functions, use the class name as target:
- `KismetMathLibrary` - Math operations
- `KismetSystemLibrary` - System utilities, printing
- `GameplayStatics` - Actor spawning, player access
- `EnhancedInputLocalPlayerSubsystem` - Enhanced Input functions

### Node Types
- `K2Node_Event` - Standard and custom events
- `K2Node_CallFunction` - Function calls
- `K2Node_VariableGet` / `K2Node_VariableSet` - Variable access
- `K2Node_IfThenElse` - Branch node
- `K2Node_DynamicCast` - Type casting
- `K2Node_GetSubsystemFromPC` - Get subsystem with typed return value
- `K2Node_EnhancedInputAction` - Enhanced Input events
- `K2Node_Self` - Self reference
- `K2Node_CustomEvent` - Custom events

### Pin Names by Node Type

**K2Node_Event (BeginPlay/Tick):**
- `then` (exec output)
- `Delta Seconds` (float output, Tick only)

**K2Node_CallFunction:**
- `execute` (exec input)
- `then` (exec output)
- `self` (target object)
- `ReturnValue` (if function returns value)
- Parameter names match function signature

**K2Node_IfThenElse (Branch):**
- `Execute` (exec input)
- `Condition` (bool input)
- `Then` (exec output, true branch)
- `Else` (exec output, false branch)

**K2Node_VariableSet:**
- `execute` (exec input)
- `then` (exec output)
- Variable name (input)
- `Output_Get` (output, returns set value)

**K2Node_VariableGet:**
- Variable name (output)

**K2Node_EnhancedInputAction:**
- `Started` (exec output)
- `Triggered` (exec output)
- `Ongoing` (exec output)
- `Canceled` (exec output)
- `Completed` (exec output)
- `ActionValue` (FInputActionValue output)

**K2Node_GetSubsystemFromPC:**
- `PlayerController` (object input)
- `ReturnValue` (typed subsystem output)

**K2Node_DynamicCast:**
- `execute` (exec input)
- `then` (exec output, success)
- `CastFailed` (exec output, failure)
- `Object` (input to cast)
- `As [ClassName]` (output, casted reference)

**K2Node_SpawnActorFromClass:**
- `execute` (exec input)
- `then` (exec output)
- `Class` (class input - set via TrySetDefaultObject)
- `Spawn Transform` (Transform input)
- `Collision Handling Override` (enum input)
- `Owner` (Actor input, optional)
- `ReturnValue` (spawned actor output)

**K2Node_CallFunction (Custom Blueprint Function):**
- `execute` (exec input, if not pure)
- `then` (exec output, if not pure)
- `self` (target object - the BP instance containing the function)
- Input parameter pins match function signature
- Output/return pins match function signature

## Common Patterns

### Enhanced Input Setup in PlayerController
```
1. BeginPlay event
2. Self reference → K2Node_GetSubsystemFromPC (EnhancedInputLocalPlayerSubsystem)
3. GetSubsystem.ReturnValue → AddMappingContext.self
4. Set MappingContext pin to /Game/Input/IMC_YourContext.IMC_YourContext
5. BeginPlay.then → AddMappingContext.execute
```

### Fixed Timestep Pattern
```
GameState:
1. Tick → accumulate time
2. When accumulated >= FixedDelta → broadcast EventDispatcher

Subscribers:
1. BeginPlay → Get GameState → Bind to EventDispatcher
2. Custom Event handler → process fixed-timestep logic
```

### Casting Pattern
```
1. Get reference (e.g., GetGameState returns GameStateBase)
2. Cast node to specific Blueprint class
3. Connect success exec to downstream logic
4. Use "As [ClassName]" output for typed access
```

### Spawning Actors at Runtime
```
1. add_spawn_actor_from_class_node (class_to_spawn: "BP_Enemy")
2. Set Spawn Transform via MakeTransform or variable
3. Connect exec pins to control when spawn happens
4. Use ReturnValue for reference to spawned actor
```

### Calling Custom Blueprint Functions
```
1. Create function in target BP: create_blueprint_function
2. Compile target BP: compile_blueprint (REQUIRED before calling)
3. In caller BP: call_blueprint_function(target_blueprint, function_name)
4. Wire self pin to instance of target BP class
5. Connect exec and data pins as needed
```

## Object Pin Default Values

For object reference pins (InputMappingContext, Materials, Meshes, etc.):
- Use asset path format: `/Game/Path/AssetName.AssetName`
- The `set_node_pin_default` command will call `StaticLoadObject` automatically
- Example: `/Game/Input/IMC_Default.IMC_Default`

## Debugging Tips

1. **Use `get_node_pins`** to inspect available pins when connection fails
2. **Check `compile_blueprint` errors** - includes node_id for problematic nodes
3. **Use `find_blueprint_nodes`** to get current state before modifications
4. **Interface pins** (like EnhancedInputSubsystemInterface) need properly-typed inputs - use K2Node_GetSubsystemFromPC instead of generic function calls

## Best Practices

1. **Always compile after changes** - catches errors early, auto-saves
2. **Delete old nodes before recreating** - avoids duplicates
3. **Use typed subsystem nodes** - K2Node_GetSubsystemFromPC returns correct type for interface compatibility
4. **Check pin categories** - exec, object, interface, struct, etc. have different connection rules
5. **Wire exec pins first** - establishes flow, then wire data pins

## UEBlueprintMCP Architecture

The MCP plugin uses a **persistent socket connection** and **modular action-based architecture** for reliable Blueprint manipulation.

### Connection Model
```
Python MCP Server (persistent connection)
    ↓ JSON over TCP (port 55558, stays open)
MCPBridge.cpp (central command router)
    ↓ dispatches to registered FEditorAction handlers
Action Classes (BlueprintActions, NodeActions, etc.)
    ↓ unified Execute() pipeline
Validation → Execution → Post-Validation → Auto-Save
```

**Key Features:**
- **Persistent socket** - Connection stays open between commands (no reconnect overhead)
- **Central handler** - All commands flow through `MCPBridge::ExecuteCommand()`
- **Auto-save** - Dirty packages are saved ~2s after the last successful action (debounced, max 15s), so command bursts share one save; `save_all` and `start_pie` flush/save immediately
- **Crash protection** - Actions validate inputs before execution

### Action Class Hierarchy
```
FEditorAction (base)
├── FBlueprintAction (Blueprint operations)
│   └── FBlueprintNodeAction (graph node operations)
├── FViewportAction (camera, viewport)
├── FLevelAction (actors in level)
├── FProjectAction (input settings)
└── FUMGAction (widget blueprints)
```

### Existing Action Files
| File | Purpose |
|------|---------|
| `BlueprintActions.cpp` | create_blueprint, compile_blueprint, components, materials |
| `EditorActions.cpp` | Actor manipulation, viewport, save_all |
| `NodeActions.cpp` | 40+ node types: events, variables, functions, dispatchers, spawn |
| `ProjectActions.cpp` | Enhanced Input: actions, mapping contexts, key bindings |
| `UMGActions.cpp` | Widget blueprints, text blocks, buttons, images, widget duplicate/remove |
| `UMGBindingActions.cpp` | Designer property bindings (`set_text_block_binding`) |

## Extending the MCP (Adding New Commands)

When a Blueprint or Editor manipulation feature is missing, extend the plugin rather than asking the user to do it manually.

### Adding a New Action

**1. Declare the action class (Public/Actions/[Category]Actions.h):**
```cpp
class UEBLUEPRINTMCP_API FMyNewAction : public FBlueprintNodeAction
{
public:
    virtual TSharedPtr<FJsonObject> ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context) override;
protected:
    virtual bool Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError) override;
    virtual FString GetActionName() const override { return TEXT("my_new_command"); }
};
```

**2. Implement the action (Private/Actions/[Category]Actions.cpp):**
```cpp
bool FMyNewAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
    FString RequiredParam;
    if (!GetRequiredString(Params, TEXT("required_param"), RequiredParam, OutError)) return false;
    return ValidateBlueprint(Params, Context, OutError);  // or ValidateGraph for node actions
}

TSharedPtr<FJsonObject> FMyNewAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
    UBlueprint* Blueprint = GetTargetBlueprint(Params, Context);
    UEdGraph* Graph = GetTargetGraph(Params, Context);
    FVector2D Position = GetNodePosition(Params);

    // ... your logic here ...

    MarkBlueprintModified(Blueprint, Context);
    RegisterCreatedNode(Node, Context);  // if creating a node

    TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
    ResultData->SetStringField(TEXT("node_id"), Node->NodeGuid.ToString());
    return CreateSuccessResponse(ResultData);
}
```

**3. Register in MCPBridge.cpp:**
```cpp
// In RegisterActions():
ActionHandlers.Add(TEXT("my_new_command"), MakeShared<FMyNewAction>());
```

**4. Add Python tool (Python/ue_blueprint_mcp/tools/*.py):**
```python
@mcp.tool()
async def my_new_command(
    ctx: Context,
    blueprint_name: str,
    required_param: str,
    node_position: Optional[List[float]] = None
) -> str:
    """Docstring for MCP clients."""
    return await send_command_async("my_new_command", {
        "blueprint_name": blueprint_name,
        "required_param": required_param,
        "node_position": node_position
    })
```

### Creating Blueprint Nodes (Use Editor's API)

**Use `FEdGraphSchemaAction_K2NewNode::SpawnNode<T>()` instead of manual boilerplate:**
```cpp
#include "EdGraphSchema_K2_Actions.h"

// Simple node (no initialization needed):
UK2Node_IfThenElse* BranchNode = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_IfThenElse>(
    TargetGraph, Position, EK2NewNodeFlags::None
);

// Node with initialization (lambda runs BEFORE pin allocation):
UK2Node_DynamicCast* CastNode = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_DynamicCast>(
    EventGraph, Position, EK2NewNodeFlags::None,
    [TargetClass, bPureCast](UK2Node_DynamicCast* Node) {
        Node->TargetType = TargetClass;
        Node->SetPurity(bPureCast);
    }
);

// This single call handles: NewObject, position, AddNode, CreateNewGuid, PostPlacedNewNode, AllocateDefaultPins
```

### String-Based Class Resolution

The MCP accepts user-friendly string inputs and resolves them automatically:

**Blueprint names:** `"BP_Enemy"` → searches asset registry
**Content paths:** `"/Game/Blueprints/BP_Enemy"` → loads directly
**Engine classes:** `"Actor"` → tries `/Script/Engine.Actor`
**Subsystems:** `"EnhancedInputLocalPlayerSubsystem"` → searches common modules

Example from `FAddBlueprintCastNodeAction`:
```cpp
// Try blueprint name first
UBlueprint* TargetBP = FMCPCommonUtils::FindBlueprint(TargetClassName);
if (TargetBP && TargetBP->GeneratedClass) {
    TargetClass = TargetBP->GeneratedClass;
}

// Try engine classes
if (!TargetClass) {
    static const FString ModulePaths[] = { TEXT("/Script/Engine"), TEXT("/Script/CoreUObject") };
    for (const FString& ModulePath : ModulePaths) {
        FString FullPath = FString::Printf(TEXT("%s.%s"), *ModulePath, *TargetClassName);
        TargetClass = LoadClass<UObject>(nullptr, *FullPath);
        if (TargetClass) break;
    }
}
```

### Helper Methods (FEditorAction base class)

```cpp
// Parameter extraction
GetRequiredString(Params, TEXT("key"), OutValue, OutError)  // returns false if missing
GetOptionalString(Params, TEXT("key"))                       // returns empty if missing
GetOptionalBool(Params, TEXT("key"), DefaultValue)
GetOptionalArray(Params, TEXT("key"))
GetNodePosition(Params)                                      // returns FVector2D from "node_position"

// Blueprint/Graph access
GetTargetBlueprint(Params, Context)    // uses "blueprint_name" or context
GetTargetGraph(Params, Context)        // uses "graph_name" or event graph

// State management
MarkBlueprintModified(Blueprint, Context)   // marks dirty, adds to save queue
RegisterCreatedNode(Node, Context)          // stores in Context.LastCreatedNodeId

// Response helpers
CreateSuccessResponse(ResultData)
CreateErrorResponse(TEXT("Error message"))
```

## UMG Widget Styling: Designer First

Static widget values (text, colour, font, scale, translation, rotation, padding, anchors, visibility) belong in the Designer Details panel, not in graph nodes. Do NOT make a variable plus Set nodes in Construct/Pre Construct for them, and do not add "Is Variable" just to style a widget. Use `set_component_property` on the widget instead; it edits the same properties as the Details panel:

| Details panel | `property_name` | `property_value` |
|---|---|---|
| TextBlock > Text | `Text` | `"Hello"` |
| Color and Opacity | `ColorAndOpacity` | `[1,0.8,0,1]` |
| Font size / font asset | `Font.Size` / `Font.FontObject` | `24` / `"/Game/UI/MyFont"` |
| Justification | `Justification` | `"Center"` |
| Render Transform > Scale / Translation / Angle / Shear | `RenderTransform.Scale` / `.Translation` / `.Angle` / `.Shear` | `[1.5,1.5]` / `[10,0]` / `15` / `[0,0]` |
| Render Transform Pivot | `RenderTransformPivot` | `[0.5,0.5]` |
| Visibility | `Visibility` | `"Collapsed"` |
| Image > Brush image / size | `Brush.ResourceObject` / `Brush.ImageSize` | `"/Game/UI/T_Icon"` / `[64,64]` |
| Slot padding (box/overlay/...) | `Slot.Padding` | `[8,4,8,4]` |
| Slot alignment | `Slot.HorizontalAlignment` / `Slot.VerticalAlignment` | `"HAlign_Center"` / `"VAlign_Fill"` |
| Canvas slot anchors | `Slot.LayoutData.Anchors.Minimum` / `.Maximum` | `[0.5,0.5]` |
| Canvas slot offsets (Left,Top,Right,Bottom = X,Y,Width,Height when anchored to a point) | `Slot.LayoutData.Offsets` | `[0,0,200,50]` |
| Canvas slot alignment (pivot) | `Slot.LayoutData.Alignment` | `[0.5,0.5]` |

Dotted paths walk through struct members and sub-objects (the widget's `Slot`); a failing segment is reported in the error. Use `get_blueprint_info` with `include_widgets` to read the current values and names first.

Dynamic values (change at runtime) use a Designer binding, not a variable plus per-frame Set nodes: `set_text_block_binding` (`widget_name`, `text_block_name` = any widget, `binding_type` = property such as `Text`, `Visibility`, `ColorAndOpacity`, optional `function_name`, `source_property` (direct binding to a Widget Blueprint variable of the same type, no function is created; mutually exclusive with `function_name`), `remove`) creates a pure `Get_<Widget>_<Property>` function with the right return type when no `function_name`/`source_property` is given, registers the binding (Details panel > Bind) and returns `entry_node_id` / `result_node_id`; then build the body with the node commands using `graph_name` and wire it into `ReturnValue`. The `source_property` mode returns only `kind: "Property"`. Reserve Construct/Event Graph nodes for logic that cannot be expressed as a static value or binding (creating widgets, reacting to events).

## UMG Widget Event Binding

The MCP `bind_widget_event` command creates a `UK2Node_ComponentBoundEvent` node in the widget's event graph. The widget component must be marked as a variable ("Is Variable" = true in designer) for the binding to resolve correctly.

### Warning: UE4 Widget Blueprints sometimes do not refresh (editor bug)

On UE 4.27, Widget Blueprint changes can stay invisible in the Designer or at runtime until the project is restarted. If a UMG change looks missing after a tool call, check the asset compiled and saved (`compile_blueprint`, `get_blueprint_info`) and restart the editor before concluding the tool failed.

### Warning: UE4 UMG single-child containers (editor bug)

In the UE4 Designer, pasting a widget onto a single-child container (Button, Border, SizeBox, ScaleBox, etc.) that already has a child prompts "replace existing content?". Answering **No still deletes the existing child**. This is an engine bug, not an MCP bug. The MCP only calls `AddChild` on freshly created (empty) widgets or on the multi-child root Canvas Panel, so it is not affected. When extending UMG commands, never add a child to a single-child container that may already be occupied without checking `UPanelWidget::CanAddMoreChildren()`/`GetChildrenCount()` first, and tell users not to copy/paste into occupied single-child slots in the editor (drag in or use the hierarchy instead), since a wrongly-trashed child is only recoverable via undo.

## Material Expression Types

### Available Expression Classes
- **Scene/Texture:** SceneTexture, SceneDepth, ScreenPosition, TextureCoordinate, TextureSample, PixelDepth, WorldPosition, CameraPosition, VertexNormalWS, TwoSidedSign
- **Math:** Add, Subtract, Multiply, Divide, Power, SquareRoot, Abs, Min, Max, Clamp, Saturate, Floor, Ceil, Frac, OneMinus, Step, SmoothStep
- **Trig:** Sin, Cos
- **Vector:** DotProduct, CrossProduct, Normalize, AppendVector, ComponentMask
- **Constants:** Constant, Constant2Vector, Constant3Vector, Constant4Vector
- **Parameters:** ScalarParameter, VectorParameter
- **Procedural:** Noise, Time, Panner
- **Derivatives:** DDX, DDY
- **Control:** If, Lerp/LinearInterpolate
- **Custom:** Custom (HLSL code)

### Expression Input Pin Names
| Expression Type | Input Pins |
|-----------------|------------|
| Add, Subtract, Multiply, Divide, DotProduct, Min, Max | A, B |
| Power | Base, Exponent |
| Lerp | A, B, Alpha |
| Clamp | Input, Min, Max |
| If | A, B, AGreaterThanB, AEqualsB, ALessThanB |
| ComponentMask, SquareRoot, Abs | Input |
| Noise | Position, FilterWidth |
| Panner | Coordinate, Time, Speed |
| AppendVector | A, B |
| Custom | Dynamic (matches input names in Inputs array) |

### Material Output Properties
BaseColor, EmissiveColor, Metallic, Roughness, Specular, Normal, Opacity, OpacityMask, AmbientOcclusion, WorldPositionOffset, Refraction

### Material Properties (set_material_property)
- **ShadingModel:** Unlit, DefaultLit, Subsurface, PreintegratedSkin, ClearCoat, SubsurfaceProfile, TwoSidedFoliage, Hair, Cloth, Eye
- **TwoSided:** true/false
- **BlendMode:** Opaque, Masked, Translucent, Additive, Modulate, AlphaComposite, AlphaHoldout
- **OpacityMaskClipValue:** float (0.0-1.0)
- **DitheredLODTransition:** true/false
- **AllowNegativeEmissiveColor:** true/false

### Material Context Tracking
The MCP tracks `CurrentMaterial` and `MaterialNodeMap` in `FMCPEditorContext`. After creating expressions with `add_material_expression`, they can be referenced by name in subsequent `connect_material_expressions` calls. Use `$last` or `$last_node` to reference the most recently created expression. `get_material_graph` reports `node_name` only for expressions in this map; the map is not saved with the asset, so expressions from earlier sessions appear with their UObject `name` only. Connect, connect_to_material_output, set_material_expression_property and disconnect_material_expressions also accept those UObject names for expressions already in the asset (the session map is checked first).
