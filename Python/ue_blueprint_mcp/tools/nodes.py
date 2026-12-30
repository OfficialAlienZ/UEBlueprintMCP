"""
Blueprint graph node tools - Events, functions, variables, and graph operations.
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
    """Get all blueprint node tools."""
    return [
        # =====================================================================
        # Event Nodes
        # =====================================================================
        Tool(
            name="add_blueprint_event_node",
            description="Add an event node (ReceiveBeginPlay, ReceiveTick, etc.) to a Blueprint's event graph.",
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "event_name": {"type": "string", "description": "Event name (ReceiveBeginPlay, ReceiveTick, etc.)"},
                    "node_position": {"type": "string", "description": "[X, Y] position (as JSON string). Omit to auto-place (nodes added without it are laid out left to right and re-flowed when wired)"}
                },
                "required": ["blueprint_name", "event_name"]
            }
        ),
        Tool(
            name="add_blueprint_custom_event",
            description="Add a Custom Event node with optional parameters and replication flags. If an event with this name already exists in the graph and replication/reliable is given, its flags are updated instead of creating a duplicate.",
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "event_name": {"type": "string", "description": "Name for the custom event"},
                    "node_position": {"type": "string", "description": "[X, Y] position. Omit to auto-place (nodes added without it are laid out left to right and re-flowed when wired)"},
                    "parameters": {
                        "type": "array",
                        "items": {"type": "object"},
                        "description": "Parameters with 'name' and 'type' keys (Float, Boolean, Integer, Vector, String)"
                    },
                    "replication": {"type": "string", "enum": ["none", "server", "client", "multicast"], "description": "Replication mode: server = Run on Server, client = Run on owning Client, multicast = Multicast"},
                    "reliable": {"type": "boolean", "description": "Reliable replication (only meaningful with replication server/client/multicast)"},
                    "graph_name": {"type": "string", "description": "Graph to use (default: event graph)"}
                },
                "required": ["blueprint_name", "event_name"]
            }
        ),
        Tool(
            name="add_blueprint_input_action_node",
            description="Add an input action event node (legacy input system).",
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "action_name": {"type": "string", "description": "Name of the input action"},
                    "node_position": {"type": "string", "description": "[X, Y] position. Omit to auto-place (nodes added without it are laid out left to right and re-flowed when wired)"}
                },
                "required": ["blueprint_name", "action_name"]
            }
        ),
        Tool(
            name="add_enhanced_input_action_node",
            description="Add an Enhanced Input Action event node with Started/Triggered/Completed exec pins. Requires Enhanced Input to be enabled in the plugin build.",
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "action_name": {"type": "string", "description": "Name of the Input Action asset (e.g., IA_Move)"},
                    "action_path": {"type": "string", "description": "Content path to the asset (default: /Game/Input)"},
                    "node_position": {"type": "string", "description": "[X, Y] position. Omit to auto-place (nodes added without it are laid out left to right and re-flowed when wired)"}
                },
                "required": ["blueprint_name", "action_name"]
            }
        ),

        # =====================================================================
        # Event Dispatchers
        # =====================================================================
        Tool(
            name="add_event_dispatcher",
            description="Add an Event Dispatcher (multicast delegate) to a Blueprint.",
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "dispatcher_name": {"type": "string", "description": "Name for the dispatcher"},
                    "parameters": {
                        "type": "array",
                        "items": {"type": "object"},
                        "description": "Parameters with 'name' and 'type' keys"
                    }
                },
                "required": ["blueprint_name", "dispatcher_name"]
            }
        ),
        Tool(
            name="call_event_dispatcher",
            description="Add a Call node for an Event Dispatcher (broadcasts the event).",
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "dispatcher_name": {"type": "string", "description": "Name of the dispatcher to call"},
                    "node_position": {"type": "array", "items": {"type": "number"}, "description": "[X, Y] position. Omit to auto-place (nodes added without it are laid out left to right and re-flowed when wired)"},
                    "graph_name": {"type": "string", "description": "Optional function graph name (defaults to event graph)"}
                },
                "required": ["blueprint_name", "dispatcher_name"]
            }
        ),
        Tool(
            name="bind_event_dispatcher",
            description="Add a Bind node for an Event Dispatcher (creates bind node + matching custom event).",
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Blueprint where to add the bind node"},
                    "dispatcher_name": {"type": "string", "description": "Name of the dispatcher to bind to"},
                    "target_blueprint": {"type": "string", "description": "Blueprint that owns the dispatcher"},
                    "node_position": {"type": "array", "items": {"type": "number"}, "description": "[X, Y] position. Omit to auto-place (nodes added without it are laid out left to right and re-flowed when wired)"},
                    "graph_name": {"type": "string", "description": "Optional function graph name (defaults to event graph)"}
                },
                "required": ["blueprint_name", "dispatcher_name"]
            }
        ),

        # =====================================================================
        # Function Nodes
        # =====================================================================
        Tool(
            name="add_blueprint_function_node",
            description="Add a function call node to a Blueprint graph.",
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "target": {"type": "string", "description": "Target: 'self', a class name for static functions (e.g. 'GameplayStatics', 'VaRestJsonObject', or a full path like '/Script/VaRest.VaRestJsonObject'). Static WorldContext functions (e.g. GetGameInstance) get self wired automatically"},
                    "function_name": {"type": "string", "description": "Name of the function to call"},
                    "params": {"type": "string", "description": "Parameters as JSON string"},
                    "node_position": {"type": "string", "description": "[X, Y] position. Omit to auto-place (nodes added without it are laid out left to right and re-flowed when wired)"},
                    "graph_name": {"type": "string", "description": "Optional function graph name (defaults to event graph)"}
                },
                "required": ["blueprint_name", "target", "function_name"]
            }
        ),
        Tool(
            name="add_blueprint_get_subsystem_node",
            description=(
                "Add a Get Subsystem node to a Blueprint graph. Engine subsystems (UEngineSubsystem, e.g. VaRestSubsystem) "
                "use Get Engine Subsystem; other subsystems use Get Subsystem from PlayerController."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "subsystem_class": {"type": "string", "description": "Subsystem class name (e.g. 'VaRestSubsystem') or full path (e.g. '/Script/VaRest.VaRestSubsystem')"},
                    "node_position": {"type": "string", "description": "[X, Y] position. Omit to auto-place"}
                },
                "required": ["blueprint_name", "subsystem_class"]
            }
        ),
        Tool(
            name="create_blueprint_function",
            description=(
                "Create a new function graph in a Blueprint with inputs/outputs. Parameter types: Float, Boolean, "
                "Integer, String, Name, Text, Vector, Rotator, Transform, Object / Class (with a 'class' key), or a "
                "class / Blueprint name directly as the type (e.g. 'Actor', 'Character' = object reference), or an enum / "
                "struct name directly (e.g. 'E_Example', 'S_Example'; or type 'Enum' / 'Struct' with a 'class' key). "
                "Unknown types are rejected."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "function_name": {"type": "string", "description": "Name of the function"},
                    "inputs": {
                        "type": "array",
                        "items": {"type": "object"},
                        "description": "Input parameters: {'name', 'type', optional 'class'}, e.g. {'name': 'Target', 'type': 'Object', 'class': 'Actor'} or {'name': 'Target', 'type': 'Character'}"
                    },
                    "outputs": {
                        "type": "array",
                        "items": {"type": "object"},
                        "description": "Output parameters, same format as inputs"
                    },
                    "is_pure": {"type": "boolean", "description": "Create as pure function (no exec pins)"}
                },
                "required": ["blueprint_name", "function_name"]
            }
        ),
        Tool(
            name="delete_blueprint_function",
            description="Delete a function graph from a Blueprint (recompiles; call nodes of it elsewhere become compile errors).",
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "function_name": {"type": "string", "description": "Name of the function graph to delete"}
                },
                "required": ["blueprint_name", "function_name"]
            }
        ),
        Tool(
            name="call_blueprint_function",
            description="Add a node that calls a custom Blueprint function.",
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Blueprint where to add the node"},
                    "target_blueprint": {"type": "string", "description": "Blueprint containing the function"},
                    "function_name": {"type": "string", "description": "Name of the function to call"},
                    "node_position": {"type": "array", "items": {"type": "number"}, "description": "[X, Y] position. Omit to auto-place (nodes added without it are laid out left to right and re-flowed when wired)"},
                    "graph_name": {"type": "string", "description": "Optional function graph name"}
                },
                "required": ["blueprint_name", "target_blueprint", "function_name"]
            }
        ),

        # =====================================================================
        # Variable Nodes
        # =====================================================================
        Tool(
            name="add_blueprint_variable",
            description="Add a variable to a Blueprint. If the variable already exists, its flags (is_exposed, replicated, replication_condition) are updated instead.",
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "variable_name": {"type": "string", "description": "Name of the variable"},
                    "variable_type": {"type": "string", "description": "Type (Boolean, Integer, Float, String, Name, Text, Vector, Vector2D, EventDispatcher, Texture, Object:<Class>, etc.). Texture = Texture Object Reference (UTexture2D). Object:<Class> = object reference to any class (Object:StaticMesh, Object:/Script/Engine.Material, Object:BP_Example). Wrap in an array container for an Array variable: 'Array of String', 'String[]', 'Array<String>' or 'String Array'"},
                    "is_exposed": {"type": "boolean", "description": "Expose to editor"},
                    "replicated": {"type": "boolean", "description": "Tick the Replicated checkbox (false clears it)"},
                    "replication_condition": {"type": "string", "description": "Replication condition, e.g. None, InitialOnly, OwnerOnly, SkipOwner, SimulatedOnly, AutonomousOnly, Custom. Implies replicated=true"}
                },
                "required": ["blueprint_name", "variable_name", "variable_type"]
            }
        ),
        Tool(
            name="add_blueprint_variable_get",
            description=(
                "Add a Variable Get node to a Blueprint graph. By default it reads a variable of the Blueprint "
                "being edited. With owner_class it reads a variable of ANOTHER object instead: the node gets a "
                "Target ('self') input pin, connect it to the object reference (e.g. owner_class BP_Example, "
                "variable_name 'MyVariable')."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "variable_name": {"type": "string", "description": "Name of the variable"},
                    "owner_class": {"type": "string", "description": "Optional. Class that owns the variable when it belongs to another object: Blueprint name/path (BP_Example), class path or native class name. Omit for the Blueprint's own variables."},
                    "node_position": {"type": "string", "description": "[X, Y] position. Omit to auto-place (nodes added without it are laid out left to right and re-flowed when wired)"},
                    "graph_name": {"type": "string", "description": "Optional function graph name"}
                },
                "required": ["blueprint_name", "variable_name"]
            }
        ),
        Tool(
            name="add_blueprint_variable_set",
            description=(
                "Add a Variable Set node to a Blueprint graph. By default it sets a variable of the Blueprint "
                "being edited. With owner_class (alias target) it sets a variable of ANOTHER object instead: the "
                "node gets a Target ('self') input pin, connect it to the object reference (e.g. owner_class "
                "CharacterMovementComponent, variable_name bOrientRotationToMovement)."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "variable_name": {"type": "string", "description": "Name of the variable"},
                    "owner_class": {"type": "string", "description": "Optional (alias: target). Class that owns the variable when it belongs to another object: Blueprint name/path, class path or native class name. Omit for the Blueprint's own variables."},
                    "node_position": {"type": "string", "description": "[X, Y] position. Omit to auto-place (nodes added without it are laid out left to right and re-flowed when wired)"},
                    "graph_name": {"type": "string", "description": "Optional function graph name"}
                },
                "required": ["blueprint_name", "variable_name"]
            }
        ),
        Tool(
            name="set_node_pin_default",
            description="Set the default value of a pin on an existing node.",
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "node_id": {"type": "string", "description": "GUID of the node"},
                    "pin_name": {"type": "string", "description": "Name of the pin"},
                    "default_value": {"type": "string", "description": "Default value as string"},
                    "graph_name": {"type": "string", "description": "Optional function graph name"}
                },
                "required": ["blueprint_name", "node_id", "pin_name", "default_value"]
            }
        ),
        Tool(
            name="set_object_property",
            description="Create a Set Property node for an external object (e.g., bShowMouseCursor on PlayerController).",
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "owner_class": {"type": "string", "description": "Class that owns the property (e.g., PlayerController)"},
                    "property_name": {"type": "string", "description": "Property to set (e.g., bShowMouseCursor)"},
                    "node_position": {"type": "array", "items": {"type": "number"}, "description": "[X, Y] position. Omit to auto-place (nodes added without it are laid out left to right and re-flowed when wired)"},
                    "graph_name": {"type": "string", "description": "Optional function graph name"}
                },
                "required": ["blueprint_name", "owner_class", "property_name"]
            }
        ),

        # =====================================================================
        # Reference Nodes
        # =====================================================================
        Tool(
            name="add_blueprint_get_self_component_reference",
            description="Add a node that gets a reference to a component owned by the Blueprint.",
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "component_name": {"type": "string", "description": "Name of the component"},
                    "graph_name": {"type": "string", "description": "Optional function graph name (defaults to event graph)"},
                    "node_position": {"type": "string", "description": "[X, Y] position. Omit to auto-place (nodes added without it are laid out left to right and re-flowed when wired)"}
                },
                "required": ["blueprint_name", "component_name"]
            }
        ),
        Tool(
            name="add_blueprint_self_reference",
            description="Add a 'Get Self' node that returns a reference to this actor.",
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "graph_name": {"type": "string", "description": "Optional function graph name (defaults to event graph)"},
                    "node_position": {"type": "string", "description": "[X, Y] position. Omit to auto-place (nodes added without it are laid out left to right and re-flowed when wired)"}
                },
                "required": ["blueprint_name"]
            }
        ),
        Tool(
            name="add_blueprint_cast_node",
            description="Add a Cast node for type casting (e.g., GameStateBase to BP_MyGameState).",
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "target_class": {"type": "string", "description": "Class to cast to"},
                    "pure_cast": {"type": "boolean", "description": "Create as pure cast (no exec pins)"},
                    "graph_name": {"type": "string", "description": "Optional function graph name (defaults to event graph)"},
                    "node_position": {"type": "array", "items": {"type": "number"}, "description": "[X, Y] position. Omit to auto-place (nodes added without it are laid out left to right and re-flowed when wired)"}
                },
                "required": ["blueprint_name", "target_class"]
            }
        ),

        Tool(
            name="add_array_get_node",
            description=(
                "Add an array Get node (GET a copy). Pins: TargetArray (input array; connecting it sets the element type), "
                "Dimension (index), Output (element). Wire TargetArray first so Output takes the element type."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "graph_name": {"type": "string", "description": "Optional function graph name (defaults to event graph)"},
                    "node_position": {"type": "array", "items": {"type": "number"}, "description": "[X, Y] position. Omit to auto-place (nodes added without it are laid out left to right and re-flowed when wired)"}
                },
                "required": ["blueprint_name"]
            }
        ),
        Tool(
            name="add_switch_string_case",
            description=(
                "Add a case to an existing Switch on String node (node_id). The case_value becomes a new exec output pin "
                "(returned as case_pin). Existing cases and their wires are kept. Fails if the case already exists."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "node_id": {"type": "string", "description": "GUID of the Switch on String node"},
                    "case_value": {"type": "string", "description": "Case string. Must match the value the switch receives"},
                    "graph_name": {"type": "string", "description": "Optional function graph name (defaults to event graph)"}
                },
                "required": ["blueprint_name", "node_id", "case_value"]
            }
        ),
        Tool(
            name="add_return_node",
            description=(
                "Add a Return Node to a function graph. Its inputs are the function outputs: set them "
                "with set_node_pin_default (object pins take an asset path) and wire the exec input from a case or "
                "branch with connect_blueprint_nodes. Returns node_id and the input pin names."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "graph_name": {"type": "string", "description": "Function graph name (required: Return nodes only exist in function graphs)"},
                    "node_position": {"type": "array", "items": {"type": "number"}, "description": "[X, Y] position. Omit to auto-place"}
                },
                "required": ["blueprint_name", "graph_name"]
            }
        ),
        Tool(
            name="add_select_node",
            description=(
                "Add a Select node (value picker, like a ternary or switch on an index). Output = the option pin "
                "chosen by the index. Default: integer index with num_options option pins (2-32). Pass enum_name to "
                "switch on an enum instead (one option per enum entry). Returns node_id, index_pin, option_pins "
                "(in order), output_pin and index_type. Wire values with connect_blueprint_nodes or set_node_pin_default."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "graph_name": {"type": "string", "description": "Optional graph name (defaults to event graph)"},
                    "num_options": {"type": "integer", "minimum": 2, "maximum": 32, "description": "Number of integer option pins (default 2). Not allowed with enum_name"},
                    "enum_name": {"type": "string", "description": "Enum to switch on (name or asset path). One option per enum entry"},
                    "node_position": {"type": "array", "items": {"type": "number"}, "description": "[X, Y] position. Omit to auto-place"}
                },
                "required": ["blueprint_name"]
            }
        ),
        Tool(
            name="add_struct_node",
            description=(
                "Add a Break Struct or Make Struct node (special nodes; add_blueprint_function_node cannot create them). "
                "Returns node_id and the pins; User Defined Struct pin names carry a GUID suffix, use the returned 'name' "
                "values when connecting. Structs with a native Break/Make function (Vector, Transform...) are rejected: use the function node."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "struct_type": {"type": "string", "description": "User Defined Struct name or path (S_Item, /Game/Data/S_Item) or native struct (/Script/Engine.HitResult)"},
                    "mode": {"type": "string", "enum": ["break", "make"], "description": "'break' (default) splits a struct into members, 'make' builds one"},
                    "graph_name": {"type": "string", "description": "Optional function graph name (defaults to event graph)"},
                    "node_position": {"type": "array", "items": {"type": "number"}, "description": "[X, Y] position. Omit to auto-place"}
                },
                "required": ["blueprint_name", "struct_type"]
            }
        ),
        Tool(
            name="add_get_data_table_row_node",
            description=(
                "Add a 'Get Data Table Row' node (special node; add_blueprint_function_node cannot create it). "
                "Pass data_table to set the DataTable pin so the output row pin takes the table's row struct; then wire it "
                "into add_struct_node (break) to read columns. Pins: execute, DataTable, RowName, then, RowNotFound, OutRow."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "data_table": {"type": "string", "description": "Optional Data Table asset name or path (/Game/Data/DT_Items). Omit to wire the DataTable pin yourself"},
                    "row_name": {"type": "string", "description": "Optional row name (must exist in data_table). Defaults to the first row"},
                    "graph_name": {"type": "string", "description": "Optional function graph name (defaults to event graph)"},
                    "node_position": {"type": "array", "items": {"type": "number"}, "description": "[X, Y] position. Omit to auto-place"}
                },
                "required": ["blueprint_name"]
            }
        ),

        # =====================================================================
        # Flow Control
        # =====================================================================
        Tool(
            name="add_blueprint_branch_node",
            description="Add a Branch (If/Then/Else) node.",
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "graph_name": {"type": "string", "description": "Optional function graph name (defaults to event graph)"},
                    "node_position": {"type": "string", "description": "[X, Y] position. Omit to auto-place (nodes added without it are laid out left to right and re-flowed when wired)"}
                },
                "required": ["blueprint_name"]
            }
        ),
        Tool(
            name="add_macro_instance_node",
            description="Add a macro instance node (ForEachLoop, ForLoop, WhileLoop, DoOnce, Gate, etc.) to a Blueprint graph.",
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "macro_name": {"type": "string", "description": "Name of the macro (ForEachLoop, ForLoop, WhileLoop, DoOnce, Gate, etc.)"},
                    "graph_name": {"type": "string", "description": "Optional function graph name (defaults to event graph)"},
                    "node_position": {"type": "array", "items": {"type": "number"}, "description": "[X, Y] position. Omit to auto-place (nodes added without it are laid out left to right and re-flowed when wired)"}
                },
                "required": ["blueprint_name", "macro_name"]
            }
        ),

        # =====================================================================
        # Spawning
        # =====================================================================
        Tool(
            name="add_spawn_actor_from_class_node",
            description="Add a SpawnActorFromClass node for runtime actor spawning.",
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "class_to_spawn": {"type": "string", "description": "Class to spawn (e.g., BP_Enemy)"},
                    "node_position": {"type": "array", "items": {"type": "number"}, "description": "[X, Y] position. Omit to auto-place (nodes added without it are laid out left to right and re-flowed when wired)"},
                    "graph_name": {"type": "string", "description": "Optional function graph name"}
                },
                "required": ["blueprint_name", "class_to_spawn"]
            }
        ),
        Tool(
            name="add_create_widget_node",
            description="Add a Create Widget node for a Widget Blueprint class (runtime widget creation). With variable_name, also adds a Set node for that variable, wired from the Create Widget exec and return value. The variable must already exist; a type mismatch is reported in the response as value_connected: false.",
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint that contains the graph"},
                    "widget_class": {"type": "string", "description": "Widget Blueprint to create, e.g. WBP_Picker or /Game/UI/WBP_Picker"},
                    "variable_name": {"type": "string", "description": "Optional existing variable to assign the created widget to"},
                    "node_position": {"type": "array", "items": {"type": "number"}, "description": "[X, Y] position. Omit to auto-place"},
                    "graph_name": {"type": "string", "description": "Optional function graph name"}
                },
                "required": ["blueprint_name", "widget_class"]
            }
        ),

        # =====================================================================
        # Graph Operations
        # =====================================================================
        Tool(
            name="connect_blueprint_nodes",
            description=(
                "Connect two nodes in a Blueprint graph. To wire several pins, pass them all in one call via "
                "'connections' (one save/compile instead of one per pin; much safer on Widget Blueprints than "
                "many separate calls). Either give the four single-connection fields or 'connections'."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "source_node_id": {"type": "string", "description": "GUID of the source node"},
                    "source_pin": {"type": "string", "description": "Name of the output pin"},
                    "target_node_id": {"type": "string", "description": "GUID of the target node"},
                    "target_pin": {"type": "string", "description": "Name of the input pin"},
                    "connections": {
                        "type": "array",
                        "description": "Batch mode: list of connections applied in order",
                        "items": {
                            "type": "object",
                            "properties": {
                                "source_node_id": {"type": "string"},
                                "source_pin": {"type": "string"},
                                "target_node_id": {"type": "string"},
                                "target_pin": {"type": "string"}
                            },
                            "required": ["source_node_id", "source_pin", "target_node_id", "target_pin"]
                        }
                    },
                    "graph_name": {"type": "string", "description": "Optional function graph name"}
                },
                "required": ["blueprint_name"]
            }
        ),
        Tool(
            name="disconnect_blueprint_nodes",
            description=(
                "Remove a single wire between two pins (the inverse of connect_blueprint_nodes). Give "
                "source_node_id, source_pin, target_node_id and target_pin (source = output pin, target = input pin, "
                "same as connect). To remove several wires, pass them via 'connections' (array of those four fields) "
                "in one call. Pins that are not linked to each other are reported as errors."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "source_node_id": {"type": "string", "description": "GUID of the output-side node"},
                    "source_pin": {"type": "string", "description": "Name of the output pin"},
                    "target_node_id": {"type": "string", "description": "GUID of the input-side node"},
                    "target_pin": {"type": "string", "description": "Name of the input pin"},
                    "connections": {
                        "type": "array",
                        "description": "Batch mode: list of wires to remove, applied in order",
                        "items": {
                            "type": "object",
                            "properties": {
                                "source_node_id": {"type": "string"},
                                "source_pin": {"type": "string"},
                                "target_node_id": {"type": "string"},
                                "target_pin": {"type": "string"}
                            },
                            "required": ["source_node_id", "source_pin", "target_node_id", "target_pin"]
                        }
                    },
                    "graph_name": {"type": "string", "description": "Optional function graph name"}
                },
                "required": ["blueprint_name"]
            }
        ),
        Tool(
            name="find_blueprint_nodes",
            description=(
                "Find nodes in a graph (event graph, function, macro, dispatcher signature or collapsed graph). "
                "Basic detail returns guid, class, title, position, comment and function/variable/event/macro info "
                "(function_owner shows where a called function lives). detail='full' also returns every pin with "
                "default values and linked_to connections, which is enough to trace execution flow. "
                "Nodes with class pins (Get Actor Of Class, Spawn Actor From Class, Create Widget) report "
                "class_pins: pin name -> class / class_path (the pin's default class) and is_linked. "
                "blueprint_name 'level:<Map>' (any map name or path, 'level:' = open map) targets the map's Level Blueprint."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Blueprint name/path, or 'level:<Map>' for a Level Blueprint"},
                    "graph_name": {"type": "string", "description": "Graph name (defaults to event graph). See get_blueprint_info 'graphs'."},
                    "node_type": {"type": "string", "description": "Filter: Event, Function, Variable, Macro, Cast, Comment, All (default All)"},
                    "event_name": {"type": "string", "description": "With node_type=Event: specific event (ReceiveBeginPlay, custom event name, ...)"},
                    "detail": {"type": "string", "enum": ["basic", "full"], "description": "'full' adds pins with defaults and connections (default basic)"},
                    "limit": {"type": "integer", "description": "Max nodes to return (0 = no limit)"},
                    "offset": {"type": "integer", "description": "Skip this many matching nodes (for paging)"}
                },
                "required": ["blueprint_name"]
            }
        ),
        Tool(
            name="find_in_blueprints",
            description=(
                "Text search across ALL Blueprint assets (like the editor's global 'Find in Blueprints'). "
                "Case-insensitive substring match on node titles (e.g. 'Set Health'), function / variable / event / "
                "macro / cast-target names and their owner classes, node comments, default values of unlinked input "
                "pins (e.g. log strings, class refs), Blueprint variables and graph names. Results are grouped per "
                "Blueprint; node matches include node_guid, graph and matched_on, ready for get_node_pins / "
                "find_blueprint_nodes. Blueprints are loaded on demand, so the scan is bounded by a time budget: "
                "if the response has complete=false, call again with offset=next_offset. Narrow with 'path' to be fast."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "query": {"type": "string", "description": "Text to find (substring)"},
                    "path": {"type": "string", "description": "Package path prefix, recursive (default /Game), e.g. /Game/Blueprints"},
                    "scope": {
                        "type": "array",
                        "items": {"type": "string", "enum": ["nodes", "pin_defaults", "pins", "variables", "graphs"]},
                        "description": "What to search (default nodes, pin_defaults, variables, graphs). 'pins' matches pin names / pin type classes (noisy)"
                    },
                    "case_sensitive": {"type": "boolean", "description": "Default false"},
                    "limit": {"type": "integer", "description": "Stop starting new Blueprints once this many matches are found (default 50)"},
                    "offset": {"type": "integer", "description": "Index of the first Blueprint to scan; use next_offset from the previous response"},
                    "time_budget_seconds": {"type": "number", "description": "Scan time budget per call (default 10, max 18)"}
                },
                "required": ["query"]
            }
        ),
        Tool(
            name="delete_blueprint_node",
            description="Delete a node from a Blueprint's graph.",
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "node_id": {"type": "string", "description": "GUID of the node to delete"},
                    "graph_name": {"type": "string", "description": "Optional function graph name (defaults to event graph)"}
                },
                "required": ["blueprint_name", "node_id"]
            }
        ),
        Tool(
            name="get_node_pins",
            description="Get all pins on a node: type, default value and linked_to connections (node guid, title, pin).",
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "node_id": {"type": "string", "description": "GUID of the node"},
                    "graph_name": {"type": "string", "description": "Optional function graph name (defaults to event graph)"}
                },
                "required": ["blueprint_name", "node_id"]
            }
        ),
        Tool(
            name="set_node_position",
            description="Set the position of a node in a Blueprint's graph.",
            inputSchema={
                "type": "object",
                "properties": {
                    "blueprint_name": {"type": "string", "description": "Name of the Blueprint"},
                    "node_id": {"type": "string", "description": "GUID of the node"},
                    "node_position": {"type": "array", "items": {"type": "number"}, "description": "[X, Y] position. Setting it by hand excludes the node from automatic layout"},
                    "graph_name": {"type": "string", "description": "Optional function graph name (defaults to event graph)"}
                },
                "required": ["blueprint_name", "node_id", "node_position"]
            }
        ),
    ]


TOOL_HANDLERS = {
    # Events
    "add_blueprint_event_node": "add_blueprint_event_node",
    "add_blueprint_custom_event": "add_blueprint_custom_event",
    "add_blueprint_input_action_node": "add_blueprint_input_action_node",
    "add_enhanced_input_action_node": "add_enhanced_input_action_node",
    # Event Dispatchers
    "add_event_dispatcher": "add_event_dispatcher",
    "call_event_dispatcher": "call_event_dispatcher",
    "bind_event_dispatcher": "bind_event_dispatcher",
    # Functions
    "add_blueprint_function_node": "add_blueprint_function_node",
    "add_blueprint_get_subsystem_node": "add_blueprint_get_subsystem_node",
    "create_blueprint_function": "create_blueprint_function",
    "delete_blueprint_function": "delete_blueprint_function",
    "call_blueprint_function": "call_blueprint_function",
    # Variables
    "add_blueprint_variable": "add_blueprint_variable",
    "add_blueprint_variable_get": "add_blueprint_variable_get",
    "add_blueprint_variable_set": "add_blueprint_variable_set",
    "set_node_pin_default": "set_node_pin_default",
    "set_object_property": "set_object_property",
    # References
    "add_blueprint_get_self_component_reference": "add_blueprint_get_self_component_reference",
    "add_blueprint_self_reference": "add_blueprint_self_reference",
    "add_blueprint_cast_node": "add_blueprint_cast_node",
    "add_array_get_node": "add_array_get_node",
    "add_switch_string_case": "add_switch_string_case",
    "add_return_node": "add_return_node",
    "add_select_node": "add_select_node",
    "add_struct_node": "add_struct_node",
    "add_get_data_table_row_node": "add_get_data_table_row_node",
    # Flow Control
    "add_blueprint_branch_node": "add_blueprint_branch_node",
    "add_macro_instance_node": "add_macro_instance_node",
    # Spawning
    "add_spawn_actor_from_class_node": "add_spawn_actor_from_class_node",
    "add_create_widget_node": "add_create_widget_node",
    # Graph Operations
    "connect_blueprint_nodes": "connect_blueprint_nodes",
    "disconnect_blueprint_nodes": "disconnect_blueprint_nodes",
    "find_blueprint_nodes": "find_blueprint_nodes",
    "find_in_blueprints": "find_in_blueprints",
    "delete_blueprint_node": "delete_blueprint_node",
    "get_node_pins": "get_node_pins",
    "set_node_position": "set_node_position",
}


async def handle_tool(name: str, arguments: dict[str, Any]) -> list[TextContent]:
    """Handle a node tool call."""
    command_type = TOOL_HANDLERS.get(name)
    if not command_type:
        return [TextContent(type="text", text=f'{{"success": false, "error": "Unknown tool: {name}"}}')]

    return await _send_command(command_type, arguments if arguments else None)
