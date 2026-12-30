"""
Blueprint tools - Blueprint creation, components, compilation, and properties.
"""

import asyncio
import json
from typing import Any
from mcp.types import Tool, TextContent

from ..connection import get_connection


def _send_command_sync(command_type: str, params: dict | None = None) -> list[TextContent]:
    """Helper to send command and format response (synchronous)."""
    conn = get_connection()
    if not conn.is_connected:
        conn.connect()
    result = conn.send_command(command_type, params)
    return [TextContent(type="text", text=json.dumps(result.to_dict(), indent=2))]


async def _send_command(command_type: str, params: dict | None = None) -> list[TextContent]:
    """Helper to send command and format response (async-safe)."""
    return await asyncio.to_thread(_send_command_sync, command_type, params)


def get_tools() -> list[Tool]:
    """Get all blueprint tools."""
    return [
        # Blueprint creation and management
        Tool(
            name="create_blueprint",
            description="Create a new Blueprint class.",
            inputSchema={
                "type": "object",
                "properties": {
                    "name": {"type": "string", "description": "Plain name (created in /Game/Blueprints/) or full asset path (e.g. /Game/Folder/BP_Name)"},
                    "parent_class": {"type": "string", "description": "Parent class: native name (Actor, Pawn, GameStateBase, ...), class path (/Script/Module.Class), or Blueprint short name / asset path (e.g. BP_Base or /Game/Folder/BP_Base)"}
                },
                "required": ["name", "parent_class"]
            }
        ),
        Tool(
            name="compile_blueprint",
            description="Compile a Blueprint. Returns error details if compilation fails.",
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint to compile"}
                },
                "required": ["blueprint_name"]
            }
        ),
        Tool(
            name="get_blueprint_info",
            description=(
                "Read-only introspection of a Blueprint: parent class chain, interfaces, graph index, "
                "variables (type, default value, flags, replication), functions (inputs/outputs/locals), "
                "macros, event dispatchers, events/custom events, components (hierarchy + changed properties), "
                "class defaults, timelines (length/loop/autoplay and every float/vector/color/event track with its "
                "curve keys) and widget tree. Use it to document a Blueprint or to find out whether a "
                "called function is local, a custom event, or inherited. Graph names returned here can be "
                "passed as graph_name to find_blueprint_nodes / get_node_pins (works for functions, macros, "
                "dispatcher signatures and collapsed graphs). A map's Level Blueprint is addressed as "
                "'level:<Map>' (map short name or full path, e.g. 'level:<MapName>' or 'level:/Game/<Path>/<MapName>'; 'level:' = the open map)."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Blueprint name or full asset path (e.g. /Game/Folder/BP_Name), or 'level:<Map>' for a Level Blueprint"},
                    "sections": {
                        "type": "array",
                        "items": {
                            "type": "string",
                            "enum": [
                                "parents", "interfaces", "graphs", "variables", "functions", "macros",
                                "dispatchers", "events", "components", "class_defaults", "timelines", "widgets"
                            ]
                        },
                        "description": "Sections to include (default: all). Summary fields are always returned."
                    },
                    "include_component_properties": {
                        "type": "boolean",
                        "description": "Include component properties that differ from class defaults (default true)"
                    }
                },
                "required": ["blueprint_name"]
            }
        ),
        Tool(
            name="get_behavior_tree_info",
            description=(
                "Read-only introspection of a Behavior Tree or Blackboard asset. For a Behavior Tree returns the "
                "Blackboard (keys with types), root decorators and the full node tree: each node has class, name, "
                "static description (human readable, e.g. the blackboard condition), changed properties, services, "
                "and ordered children (left to right = execution order). Decorators sit on the connection to a "
                "child and include inverse_condition, flow_abort_mode and decorator_logic (And/Or/Not). Passing a "
                "Blackboard asset name returns only its keys. Blueprint-based tasks/decorators/services include a "
                "'blueprint' path; inspect them with get_blueprint_info."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "asset_name": {"type": "string", "description": "Behavior Tree or Blackboard name, or full asset path (e.g. /Game/AI/BT_Enemy)"},
                    "include_properties": {
                        "type": "boolean",
                        "description": "Include node/key properties that differ from class defaults (default true)"
                    }
                },
                "required": ["asset_name"]
            }
        ),
        Tool(
            name="get_enum_info",
            description=(
                "Read-only introspection of an Enum: a User Defined Enum asset (e.g. /Game/Data/E_State) or a "
                "native enum (e.g. ECollisionChannel). Returns every entry with index, internal name, "
                "display_name (the name authored in the editor), numeric value, tooltip and hidden flag. "
                "The auto-generated _MAX entry is omitted."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "enum_name": {"type": "string", "description": "Enum asset name or full path, or native enum name"}
                },
                "required": ["enum_name"]
            }
        ),
        Tool(
            name="get_curve_info",
            description=(
                "Read-only introspection of a Curve asset: CurveFloat, CurveVector (x/y/z), CurveLinearColor "
                "(r/g/b/a) or CurveTable (one curve per row). Each curve lists its keys (time, value, interp, "
                "tangents for cubic keys) and the pre/post extrapolation modes."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "curve_name": {"type": "string", "description": "Curve asset name or full path (e.g. /Game/Curves/C_Speed)"}
                },
                "required": ["curve_name"]
            }
        ),
        Tool(
            name="get_data_table_info",
            description=(
                "Read-only introspection of a Data Table asset. Returns the row struct, its columns (authored "
                "name + type) and the rows in table order. Values of User Defined Structs use authored field "
                "names and User Defined Enums use their display names. Rows are paginated (default 200)."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "table_name": {"type": "string", "description": "Data Table name or full path (e.g. /Game/Data/DT_Items)"},
                    "include_rows": {"type": "boolean", "description": "Include row values (default true). When false only row_names are returned"},
                    "row_names": {"type": "array", "items": {"type": "string"}, "description": "Only return these rows"},
                    "offset": {"type": "integer", "description": "Rows to skip (default 0)"},
                    "limit": {"type": "integer", "description": "Max rows to return (default 200)"}
                },
                "required": ["table_name"]
            }
        ),
        Tool(
            name="create_data_table",
            description=(
                "Create an empty Data Table asset. Pass 'columns' (e.g. [{\"name\": \"Value\", \"type\": \"Float\"}]) "
                "to also create a User Defined Struct S_<Name without DT_> (DT_Example -> S_Example) with those "
                "fields and use it as the row struct, or pass 'row_struct' to use an existing struct (exactly one "
                "of the two). Column types: Boolean, Integer, Int64, Float, String, Name, Text, Vector, Vector2D, "
                "Rotator, Transform, an enum or struct name; prefix 'Array of ' for arrays. Existing assets are not "
                "overwritten. Add rows afterwards with set_data_table_row (create_if_missing=true). Rejected while "
                "PIE runs."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "name": {"type": "string", "description": "Asset name, e.g. DT_Example (letters, digits, underscores)"},
                    "path": {"type": "string", "description": "Content folder for the table (default /Game/Data)"},
                    "columns": {
                        "type": "array",
                        "items": {
                            "type": "object",
                            "properties": {
                                "name": {"type": "string", "description": "Column name"},
                                "type": {"type": "string", "description": "Column type, e.g. Float"}
                            },
                            "required": ["name", "type"]
                        },
                        "description": "Columns of the new row struct (creates S_<Name>)"
                    },
                    "row_struct": {"type": "string", "description": "Existing row struct name or path (e.g. /Game/Data/S_Item)"}
                },
                "required": ["name"]
            }
        ),
        Tool(
            name="set_data_table_row",
            description=(
                "Edit a Data Table row (counterpart of get_data_table_info): update some columns, add a row or "
                "delete it. Only the columns listed in 'values' change. Column names are the authored names "
                "returned by get_data_table_info. Text/String columns take a JSON string (Text gets a proper "
                "localization key), numbers/bools their JSON type, enums an entry name or display name, "
                "structs a (partial) nested object, arrays a JSON array that replaces the array. Values are "
                "validated on a copy first, so a failing column leaves the row untouched. For a Composite Data "
                "Table the row is edited in the parent table that stores it (reported as 'edited_table'); "
                "new rows must target a parent table directly. Rejected while PIE runs."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "table_name": {"type": "string", "description": "Data Table name or full path (e.g. /Game/Data/CDT_Example)"},
                    "row_name": {"type": "string", "description": "Row to edit"},
                    "values": {"type": "object", "description": "Column name -> new value, e.g. {\"DisplayName\": \"New Display Name\"}"},
                    "create_if_missing": {"type": "boolean", "description": "Add the row (default values + 'values') when it does not exist (default false)"},
                    "delete_row": {"type": "boolean", "description": "Remove the row instead of editing it (default false)"}
                },
                "required": ["table_name", "row_name"]
            }
        ),
        Tool(
            name="edit_user_struct_members",
            description=(
                "Edit the members of an existing User Defined Struct (e.g. the row struct of a Data Table, S_Item). "
                "operations run in order: add {name, type, default_value?} appends a member; "
                "rename {member, name} renames one; remove {member} deletes one; "
                "set_type {member, type} changes its type and clears the default; "
                "set_default {member, default_value} sets the default (empty string resets it). "
                "Member names are case-insensitive. Types are the same as create_data_table. "
                "Every operation is checked before anything changes; the struct is compiled once at the end. "
                "Renaming or removing a member can break Blueprint nodes and Data Table cells that use it. "
                "Rejected while PIE is running."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "struct_name": {"type": "string", "description": "User Defined Struct: short name (S_Item) or path (/Game/Data/S_Item)"},
                    "operations": {
                        "type": "array",
                        "description": "Operations applied in order",
                        "items": {
                            "type": "object",
                            "properties": {
                                "op": {"type": "string", "enum": ["add", "rename", "remove", "set_type", "set_default"], "description": "Operation to perform"},
                                "member": {"type": "string", "description": "Existing member name (rename, remove, set_type, set_default)"},
                                "name": {"type": "string", "description": "add: new member name; rename: new name"},
                                "type": {"type": "string", "description": "Member type (add, set_type): Boolean, Integer, Int64, Float, String, Name, Text, Vector, Vector2D, Rotator, Transform, an enum or struct name; prefix 'Array of ' for arrays"},
                                "default_value": {"type": "string", "description": "Default as text. add: optional; set_default: required (empty string resets it)"}
                            },
                            "required": ["op"]
                        }
                    }
                },
                "required": ["struct_name", "operations"]
            }
        ),
        Tool(
            name="get_object_properties",
            description=(
                "Read-only export of EVERY reflected property (UPROPERTY) of an object as Export Text, like the "
                "editor's Details panel copy. Getter counterpart of set_actor_property / set_blueprint_property. "
                "Targets (exactly one): object_path (full path, e.g. /Script/EngineSettings.Default__GameMapsSettings "
                "or an asset path; the shortcut 'world_settings' is the open level's World Settings with "
                "DefaultGameMode etc.), actor_name (placed actor, optionally component_name) or blueprint_name "
                "(class default object, optionally a component template via component_name; accepts 'level:<MapName>'). "
                "Use property_names to fetch only some properties."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "object_path": {"type": "string", "description": "Full object path, or 'world_settings'"},
                    "actor_name": {"type": "string", "description": "Actor in the open level (or in the PIE world with world='pie'; also accepts @player_pawn, @player_controller, @player_state, @hud, @game_mode, @game_state, @level_script)"},
                    "world": {"type": "string", "enum": ["editor", "pie", "auto"], "description": "Level to read actor_name / world_settings from (default editor). 'pie' reads the live values of the running game"},
                    "blueprint_name": {"type": "string", "description": "Blueprint name/path or 'level:<Map>'; exports its class defaults"},
                    "component_name": {"type": "string", "description": "Component of actor_name / blueprint_name"},
                    "property_names": {"type": "array", "items": {"type": "string"}, "description": "Only these properties (case-insensitive)"},
                    "editable_only": {"type": "boolean", "description": "Only editor-exposed properties (default false)"}
                }
            }
        ),
        Tool(
            name="get_project_config",
            description=(
                "Read-only access to the project's ini configuration. Example: default map = file 'Engine', "
                "section '/Script/EngineSettings.GameMapsSettings', key 'GameDefaultMap' (also EditorStartupMap, "
                "GlobalDefaultGameMode). Without 'section' lists the section names (filter with 'contains'); without "
                "'key' returns every key of the section; repeated keys (+Array=...) are returned as arrays. "
                "layer 'merged' (default) is the config as the editor sees it; 'project_default' is the raw "
                "Config/Default<File>.ini with its +/-/. operators."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "file": {
                        "type": "string",
                        "enum": ["Engine", "Game", "Input", "Editor", "EditorPerProjectUserSettings", "GameUserSettings", "Scalability"],
                        "description": "Config file (Engine = DefaultEngine.ini, ...)"
                    },
                    "section": {"type": "string", "description": "Section name, e.g. /Script/EngineSettings.GameMapsSettings"},
                    "key": {"type": "string", "description": "Key inside the section, e.g. GameDefaultMap"},
                    "layer": {"type": "string", "enum": ["merged", "project_default"], "description": "Default merged"},
                    "contains": {"type": "string", "description": "When listing sections, only names containing this text"}
                },
                "required": ["file"]
            }
        ),
        Tool(
            name="set_blueprint_property",
            description=(
                "Set a property on a Blueprint class default object and/or reparent the Blueprint. "
                "Pass parent_class to change the parent (the Blueprint is refreshed and compiled); "
                "property_name/property_value are then optional."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name or full asset path of the Blueprint"},
                    "property_name": {"type": "string", "description": "Name of the property (required unless parent_class is given)"},
                    "property_value": {"type": "string", "description": "Value to set (required with property_name)"},
                    "parent_class": {"type": "string", "description": "New parent: native name (Actor, Pawn, ...), class path (/Script/Module.Class), or Blueprint short name / asset path (e.g. BP_Base or /Game/Folder/BP_Base)"}
                },
                "required": ["blueprint_name"]
            }
        ),

        # Components
        Tool(
            name="add_component_to_blueprint",
            description="Add a component to a Blueprint.",
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "component_type": {"type": "string", "description": "Type of component (StaticMeshComponent, BoxComponent, etc.)"},
                    "component_name": {"type": "string", "description": "Name for the component"},
                    "location": {"type": "array", "items": {"type": "number"}, "description": "[x, y, z]"},
                    "rotation": {"type": "array", "items": {"type": "number"}, "description": "[pitch, yaw, roll]"},
                    "scale": {"type": "array", "items": {"type": "number"}, "description": "[x, y, z]"},
                    "component_properties": {"type": "object", "description": "Additional properties to set"}
                },
                "required": ["blueprint_name", "component_type", "component_name"]
            }
        ),
        Tool(
            name="set_static_mesh_properties",
            description="Set static mesh, material, and overlay material on a StaticMeshComponent.",
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "component_name": {"type": "string", "description": "Name of the component"},
                    "static_mesh": {"type": "string", "description": "Path to static mesh asset"},
                    "material": {"type": "string", "description": "Path to material asset"},
                    "overlay_material": {"type": "string", "description": "Path to overlay material (for outline effects)"}
                },
                "required": ["blueprint_name", "component_name"]
            }
        ),
        Tool(
            name="set_component_property",
            description=(
                "Set a property on a component in a Blueprint, or on a widget in a Widget Blueprint "
                "(component_name = widget name). For widgets this is the Designer Details panel: PREFER it over "
                "variables + Set nodes in Construct for any static value (Text, ColorAndOpacity, Font.Size, "
                "Justification, Visibility, RenderTransform.Scale/Translation/Angle, RenderTransformPivot, "
                "Slot.Padding, Slot.LayoutData.*, Brush.ResourceObject...). property_name may be a dotted path through "
                "nested structs and sub-objects (e.g. 'RenderTransform.Scale', 'Font.Size', 'Slot.LayoutData.Offsets'). "
                "Use set_text_block_binding for values that change at runtime. property_name 'bIsVariable' with value "
                "'true' ticks 'Is Variable' (only needed when a graph must reference the widget). Value formats: "
                "bool/number/string/enum name; Text and Name as a string; Vector/Rotator/Vector2D as [x, y, (z)]; "
                "FMargin as [L, T, R, B]; FLinearColor and FSlateColor (e.g. TextBlock ColorAndOpacity) as [R, G, B] or "
                "[R, G, B, A] with 0..1 channels (a JSON string such as \"[1,0,0,1]\" also works); asset references "
                "(Font.FontObject, Brush.ResourceObject) as an asset path, empty string clears; other structs as a JSON "
                "object or as Unreal export text, e.g. \"(R=1,G=0,B=0,A=1)\"."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "component_name": {"type": "string", "description": "Name of the component"},
                    "property_name": {"type": "string", "description": "Name of the property"},
                    "property_value": {"type": ["string", "number", "boolean", "array", "object"], "description": "Value to set (see tool description for formats)"}
                },
                "required": ["blueprint_name", "component_name", "property_name", "property_value"]
            }
        ),
        Tool(
            name="set_physics_properties",
            description="Set physics properties on a component.",
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "component_name": {"type": "string", "description": "Name of the component"},
                    "simulate_physics": {"type": "boolean", "description": "Enable physics simulation"},
                    "gravity_enabled": {"type": "boolean", "description": "Enable gravity"},
                    "mass": {"type": "number", "description": "Mass in kg"},
                    "linear_damping": {"type": "number", "description": "Linear damping"},
                    "angular_damping": {"type": "number", "description": "Angular damping"}
                },
                "required": ["blueprint_name", "component_name"]
            }
        ),

        # Materials
        Tool(
            name="create_colored_material",
            description="Create a simple colored material asset.",
            inputSchema={
                "type": "object",
                "properties": {
                    "material_name": {"type": "string", "description": "Name for the material"},
                    "color": {"type": "array", "items": {"type": "number"}, "description": "[R, G, B] values 0.0-1.0"}
                },
                "required": ["material_name"]
            }
        ),
    ]


TOOL_HANDLERS = {
    "create_blueprint": "create_blueprint",
    "compile_blueprint": "compile_blueprint",
    "get_blueprint_info": "get_blueprint_info",
    "get_behavior_tree_info": "get_behavior_tree_info",
    "get_enum_info": "get_enum_info",
    "get_curve_info": "get_curve_info",
    "get_data_table_info": "get_data_table_info",
    "create_data_table": "create_data_table",
    "set_data_table_row": "set_data_table_row",
    "edit_user_struct_members": "edit_user_struct_members",
    "get_object_properties": "get_object_properties",
    "get_project_config": "get_project_config",
    "set_blueprint_property": "set_blueprint_property",
    "add_component_to_blueprint": "add_component_to_blueprint",
    "set_static_mesh_properties": "set_static_mesh_properties",
    "set_component_property": "set_component_property",
    "set_physics_properties": "set_physics_properties",
    "create_colored_material": "create_colored_material",
}


async def handle_tool(name: str, arguments: dict[str, Any]) -> list[TextContent]:
    """Handle a blueprint tool call."""
    command_type = TOOL_HANDLERS.get(name)
    if not command_type:
        return [TextContent(type="text", text=f'{{"success": false, "error": "Unknown tool: {name}"}}')]

    return await _send_command(command_type, arguments if arguments else None)
