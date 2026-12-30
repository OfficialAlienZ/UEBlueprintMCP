"""
UMG tools - Widget Blueprint creation and manipulation.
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


def _build_tools() -> list[Tool]:
    """Build the UMG tool definitions."""
    return [
        Tool(
            name="create_umg_widget_blueprint",
            description="Create a new UMG Widget Blueprint, or duplicate an existing one with duplicate_from.",
            inputSchema={
                "type": "object",
                "properties": {
                    "widget_name": {"type": "string", "description": "Name of the widget blueprint"},
                    "duplicate_from": {"type": "string", "description": "Existing Widget Blueprint to duplicate (name, path relative to /Game, or /Game/... path). Fails if the destination already exists."},
                    "parent_class": {"type": "string", "description": "Parent class (default: UserWidget)"},
                    "path": {"type": "string", "description": "Content browser path (default: /Game/UI)"}
                },
                "required": ["widget_name"]
            }
        ),
        Tool(
            name="add_text_block_to_widget",
            description="Add a Text Block widget to a UMG Widget Blueprint.",
            inputSchema={
                "type": "object",
                "properties": {
                    "widget_name": {"type": "string", "description": "Name of the Widget Blueprint"},
                    "text_block_name": {"type": "string", "description": "Name for the Text Block"},
                    "text": {"type": "string", "description": "Initial text content"},
                    "position": {"type": "array", "items": {"type": "number"}, "description": "[X, Y] position"},
                    "size": {"type": "array", "items": {"type": "number"}, "description": "[Width, Height]"},
                    "font_size": {"type": "integer", "description": "Font size in points"},
                    "color": {"type": "array", "items": {"type": "number"}, "description": "[R, G, B, A] values 0.0-1.0"}
                },
                "required": ["widget_name", "text_block_name"]
            }
        ),
        Tool(
            name="add_editable_text_box_to_widget",
            description="Add an Editable Text Box (text input field) to a UMG Widget Blueprint (root Canvas Panel by default, or inside parent_widget). Supports text, hint_text, is_password and is_read_only.",
            inputSchema={
                "type": "object",
                "properties": {
                    "widget_name": {"type": "string", "description": "Name of the Widget Blueprint"},
                    "text_box_name": {"type": "string", "description": "Name for the Editable Text Box"},
                    "parent_widget": {"type": "string", "description": "Name of an existing panel widget to add the text box to (default: root)"},
                    "text": {"type": "string", "description": "Initial text content"},
                    "hint_text": {"type": "string", "description": "Hint text shown while empty"},
                    "is_password": {"type": "boolean", "description": "Mask the input as a password"},
                    "is_read_only": {"type": "boolean", "description": "Make the text box read-only"},
                    "position": {"type": "array", "items": {"type": "number"}, "description": "[X, Y] (Canvas Panel parents only)"},
                    "size": {"type": "array", "items": {"type": "number"}, "description": "[Width, Height] (Canvas Panel parents only)"}
                },
                "required": ["widget_name", "text_box_name"]
            }
        ),
        Tool(
            name="add_button_to_widget",
            description="Add a Button widget to a UMG Widget Blueprint.",
            inputSchema={
                "type": "object",
                "properties": {
                    "widget_name": {"type": "string", "description": "Name of the Widget Blueprint"},
                    "button_name": {"type": "string", "description": "Name for the Button"},
                    "text": {"type": "string", "description": "Button text"},
                    "position": {"type": "array", "items": {"type": "number"}, "description": "[X, Y] position"},
                    "size": {"type": "array", "items": {"type": "number"}, "description": "[Width, Height]"},
                    "font_size": {"type": "integer", "description": "Font size"},
                    "color": {"type": "array", "items": {"type": "number"}, "description": "[R, G, B, A] text color"},
                    "background_color": {"type": "array", "items": {"type": "number"}, "description": "[R, G, B, A] background"}
                },
                "required": ["widget_name", "button_name"]
            }
        ),
        Tool(
            name="add_image_to_widget",
            description="Add an Image widget to a UMG Widget Blueprint (root Canvas Panel by default, or inside parent_widget). Optionally set the brush from a Texture2D/Material asset and a tint.",
            inputSchema={
                "type": "object",
                "properties": {
                    "widget_name": {"type": "string", "description": "Name of the Widget Blueprint"},
                    "image_name": {"type": "string", "description": "Name for the Image"},
                    "parent_widget": {"type": "string", "description": "Name of an existing panel widget to add the image to (default: root)"},
                    "brush_path": {"type": "string", "description": "Texture2D or Material asset path, e.g. /Game/UI/T_Circle"},
                    "color": {"type": "array", "items": {"type": "number"}, "description": "[R, G, B, A] tint 0.0-1.0"},
                    "position": {"type": "array", "items": {"type": "number"}, "description": "[X, Y] (Canvas Panel parents only)"},
                    "size": {"type": "array", "items": {"type": "number"}, "description": "[Width, Height] (Canvas Panel parents only)"}
                },
                "required": ["widget_name", "image_name"]
            }
        ),
        Tool(
            name="add_user_widget_to_widget",
            description="Embed another Widget Blueprint (user widget) as a child in a UMG Widget Blueprint's widget tree (root Canvas Panel by default, or inside parent_widget). Use this to place a reusable widget such as a picker or HUD element. The child must be compiled. Self or circular embedding is rejected.",
            inputSchema={
                "type": "object",
                "properties": {
                    "widget_name": {"type": "string", "description": "Name of the Widget Blueprint to add the child to"},
                    "user_widget": {"type": "string", "description": "Name or path of the Widget Blueprint to embed, e.g. WBP_Picker or /Game/UI/WBP_Picker"},
                    "child_name": {"type": "string", "description": "Name for the child widget inside the tree (default: the embedded Widget Blueprint's name)"},
                    "parent_widget": {"type": "string", "description": "Name of an existing panel widget to add the child to (default: root)"},
                    "position": {"type": "array", "items": {"type": "number"}, "description": "[X, Y] (Canvas Panel parents only)"},
                    "size": {"type": "array", "items": {"type": "number"}, "description": "[Width, Height] (Canvas Panel parents only)"}
                },
                "required": ["widget_name", "user_widget"]
            }
        ),
        Tool(
            name="duplicate_widget",
            description="Duplicate a leaf widget (Image, TextBlock, ProgressBar...) inside a Widget Blueprint, copying its properties and slot layout. Widgets with children are rejected.",
            inputSchema={
                "type": "object",
                "properties": {
                    "widget_name": {"type": "string", "description": "Name of the Widget Blueprint"},
                    "source_widget": {"type": "string", "description": "Widget to copy (e.g., CooldownCircle)"},
                    "new_name": {"type": "string", "description": "Name of the copy"},
                    "parent_widget": {"type": "string", "description": "Panel to put the copy in (default: same parent as the source)"},
                    "position": {"type": "array", "items": {"type": "number"}, "description": "[X, Y] override (Canvas Panel parents only)"},
                    "size": {"type": "array", "items": {"type": "number"}, "description": "[Width, Height] override (Canvas Panel parents only)"}
                },
                "required": ["widget_name", "source_widget", "new_name"]
            }
        ),
        Tool(
            name="rename_widget",
            description="Rename a widget inside a Widget Blueprint. Updates the widget name and the designer label (duplicate_widget copies the source label, so use this to fix a copy shown with the old name). Compiles the Blueprint. Renaming a variable widget does not rewire graph nodes that used the old name.",
            inputSchema={
                "type": "object",
                "properties": {
                    "widget_name": {"type": "string", "description": "Name of the Widget Blueprint"},
                    "target_widget": {"type": "string", "description": "Current name of the widget"},
                    "new_name": {"type": "string", "description": "New name for the widget"}
                },
                "required": ["widget_name", "target_widget", "new_name"]
            }
        ),
        Tool(
            name="remove_widget",
            description="Remove a widget and all its children from a Widget Blueprint (root cannot be removed). Graph nodes referencing removed widgets will cause compile errors. Pass confirm_delete=false to preview what would be removed without changing anything.",
            inputSchema={
                "type": "object",
                "properties": {
                    "widget_name": {"type": "string", "description": "Name of the Widget Blueprint"},
                    "target_widget": {"type": "string", "description": "Name of the widget to remove"},
                    "confirm_delete": {"type": "boolean", "description": "Optional. Omit or true to remove. false = dry run: returns would_remove without changing the Blueprint"}
                },
                "required": ["widget_name", "target_widget"]
            }
        ),
        Tool(
            name="check_widget_overlap",
            description="Read-only. Find sibling widgets whose canvas rectangles overlap inside a Canvas Panel. Scans every Canvas Panel, or only the children of parent_widget when given. Pairs with different anchors are skipped and counted in pairs_skipped_mixed_anchors.",
            inputSchema={
                "type": "object",
                "properties": {
                    "widget_name": {"type": "string", "description": "Name of the Widget Blueprint"},
                    "parent_widget": {"type": "string", "description": "Optional. Only check the children of this panel"}
                },
                "required": ["widget_name"]
            }
        ),
        Tool(
            name="reparent_widget",
            description="Move a widget into a different panel. Empty new_parent moves it to the root. Rejects moving the root, moving a widget into itself or its own descendants, and full containers. Compiles the Blueprint.",
            inputSchema={
                "type": "object",
                "properties": {
                    "widget_name": {"type": "string", "description": "Name of the Widget Blueprint"},
                    "target_widget": {"type": "string", "description": "Widget to move"},
                    "new_parent": {"type": "string", "description": "Destination panel. Empty or omitted = root"},
                    "index": {"type": "integer", "description": "Optional. Child index in the new parent"},
                    "position": {"type": "array", "items": {"type": "number"}, "description": "Optional. [X, Y] for Canvas Panel destinations"},
                    "size": {"type": "array", "items": {"type": "number"}, "description": "Optional. [Width, Height] for Canvas Panel destinations"}
                },
                "required": ["widget_name", "target_widget"]
            }
        ),
        Tool(
            name="reorder_widget_children",
            description="Change the child order of a widget within its parent (draw order for overlays). Provide exactly one of index, before_widget, or after_widget. Returns changed=false when the widget is already in place. Compiles the Blueprint.",
            inputSchema={
                "type": "object",
                "properties": {
                    "widget_name": {"type": "string", "description": "Name of the Widget Blueprint"},
                    "target_widget": {"type": "string", "description": "Widget to reorder"},
                    "index": {"type": "integer", "description": "Target child index"},
                    "before_widget": {"type": "string", "description": "Place the widget directly before this sibling"},
                    "after_widget": {"type": "string", "description": "Place the widget directly after this sibling"}
                },
                "required": ["widget_name", "target_widget"]
            }
        ),
        Tool(
            name="apply_widget_layout",
            description="Set canvas position and/or size for several widgets in one call. entries is a list of {target_widget, position?, size?}. All entries are validated before any change is made, then the Blueprint is compiled once. Canvas Panel children only.",
            inputSchema={
                "type": "object",
                "properties": {
                    "widget_name": {"type": "string", "description": "Name of the Widget Blueprint"},
                    "entries": {
                        "type": "array",
                        "description": "Layout changes to apply",
                        "items": {
                            "type": "object",
                            "properties": {
                                "target_widget": {"type": "string", "description": "Widget to change"},
                                "position": {"type": "array", "items": {"type": "number"}, "description": "[X, Y]"},
                                "size": {"type": "array", "items": {"type": "number"}, "description": "[Width, Height]"}
                            },
                            "required": ["target_widget"]
                        }
                    }
                },
                "required": ["widget_name", "entries"]
            }
        ),
        Tool(
            name="create_widget_animation",
            description="Create a UMG widget animation with float property tracks and linear keyframes. Each track animates one float property (e.g. RenderOpacity, or a widget's own float UPROPERTY) of a widget in the Blueprint. Keys are {time (seconds, 0..length), value}. Fails if an animation with the same name already exists. Validation runs before any change, then the Blueprint is compiled and saved.",
            inputSchema={
                "type": "object",
                "properties": {
                    "widget_name": {"type": "string", "description": "Name of the Widget Blueprint"},
                    "animation_name": {"type": "string", "description": "Name of the new animation"},
                    "length": {"type": "number", "description": "Animation length in seconds (default 1.0)"},
                    "tracks": {
                        "type": "array",
                        "description": "Property tracks to animate",
                        "items": {
                            "type": "object",
                            "properties": {
                                "target_widget": {"type": "string", "description": "Widget to animate (the root widget is allowed)"},
                                "property": {"type": "string", "description": "Float property name, e.g. RenderOpacity"},
                                "keys": {
                                    "type": "array",
                                    "description": "Keyframes for this property",
                                    "items": {
                                        "type": "object",
                                        "properties": {
                                            "time": {"type": "number", "description": "Time in seconds"},
                                            "value": {"type": "number", "description": "Property value at this time"}
                                        },
                                        "required": ["time", "value"]
                                    }
                                }
                            },
                            "required": ["target_widget", "property", "keys"]
                        }
                    }
                },
                "required": ["widget_name", "animation_name", "tracks"]
            }
        ),
        Tool(
            name="build_widget_from_spec",
            description=(
                "Build a widget tree in one call from an ordered list of nodes (a declarative layout spec, e.g. converted from an HTML/CSS mockup). "
                "Each node has a unique name, a type, and an optional parent (an existing widget, or a node listed earlier in the list; default: root). "
                "Types: VerticalBox, HorizontalBox, Overlay, CanvasPanel, Border, Button, TextBlock, Image. "
                "Options: text, font_size, justify (TextBlock/Button label); color [r,g,b(,a)] (TextBlock text, Image tint, Border brush, Button background); "
                "brush_path (Image: Texture2D or Material asset); content_padding (Border); padding (number or [l,t,r,b]), horizontal_align, vertical_align "
                "(children of VerticalBox, HorizontalBox, Overlay); position and size (children of CanvasPanel). "
                "A Button with text gets a child TextBlock named '<name>_Label'. Border and Button hold one child. "
                "Options that do not apply to the node's type or parent are rejected. The whole spec is validated before anything is created; "
                "the Blueprint is compiled and saved once at the end."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "widget_name": {"type": "string", "description": "Name of the Widget Blueprint"},
                    "widgets": {
                        "type": "array",
                        "description": "Widget nodes in creation order (a parent must appear before its children). Max 200.",
                        "items": {
                            "type": "object",
                            "properties": {
                                "name": {"type": "string", "description": "Unique widget name"},
                                "type": {"type": "string", "enum": ["VerticalBox", "HorizontalBox", "Overlay", "CanvasPanel", "Border", "Button", "TextBlock", "Image"]},
                                "parent": {"type": "string", "description": "Parent widget name (existing or earlier in this list). Omit for the root."},
                                "text": {"type": "string", "description": "Text for TextBlock, or label for Button"},
                                "font_size": {"type": "number", "description": "Font size for TextBlock or Button label"},
                                "justify": {"type": "string", "enum": ["left", "center", "right"]},
                                "color": {"type": "array", "items": {"type": "number"}, "description": "[r, g, b] or [r, g, b, a], 0..1 linear"},
                                "brush_path": {"type": "string", "description": "Image only: content path of a Texture2D or Material"},
                                "content_padding": {"description": "Border only: number or [left, top, right, bottom]"},
                                "padding": {"description": "Child of VerticalBox, HorizontalBox or Overlay: number or [left, top, right, bottom]"},
                                "horizontal_align": {"type": "string", "enum": ["fill", "left", "center", "right"]},
                                "vertical_align": {"type": "string", "enum": ["fill", "top", "center", "bottom"]},
                                "position": {"type": "array", "items": {"type": "number"}, "description": "Child of CanvasPanel: [x, y]"},
                                "size": {"type": "array", "items": {"type": "number"}, "description": "Child of CanvasPanel: [width, height]"}
                            },
                            "required": ["name", "type"]
                        }
                    }
                },
                "required": ["widget_name", "widgets"]
            }
        ),
        Tool(
            name="localize_widget_text",
            description=(
                "Give every literal TextBlock (including Button labels) in a Widget Blueprint a localization namespace and key, "
                "so its text can be gathered and translated. Key = TextBlock name; namespace defaults to the Widget Blueprint name. "
                "TextBlocks that already have a key are skipped unless overwrite is true. Returns localized and skipped lists."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "widget_name": {"type": "string", "description": "Name of the Widget Blueprint"},
                    "namespace": {"type": "string", "description": "Localization namespace (default: Widget Blueprint name)"},
                    "overwrite": {"type": "boolean", "description": "Re-key TextBlocks that already have a localization key (default: false)"}
                },
                "required": ["widget_name"]
            }
        ),
        Tool(
            name="bind_widget_event",
            description="Bind an event on a widget component (e.g., button OnClicked). Creates a Component Bound Event node in the graph that fires when the event occurs.",
            inputSchema={
                "type": "object",
                "properties": {
                    "widget_name": {"type": "string", "description": "Name of the Widget Blueprint"},
                    "widget_component_name": {"type": "string", "description": "Name of the widget component (e.g., RestartButton)"},
                    "event_name": {"type": "string", "description": "Event to bind (OnClicked, OnPressed, OnReleased, etc.)"}
                },
                "required": ["widget_name", "widget_component_name", "event_name"]
            }
        ),
        Tool(
            name="add_widget_to_viewport",
            description="Add a Widget Blueprint instance to the viewport.",
            inputSchema={
                "type": "object",
                "properties": {
                    "widget_name": {"type": "string", "description": "Name of the Widget Blueprint"},
                    "z_order": {"type": "integer", "description": "Z-order (higher = on top)"}
                },
                "required": ["widget_name"]
            }
        ),
        Tool(
            name="set_text_block_binding",
            description=(
                "Bind a widget property to a Designer binding, like the 'Bind' dropdown. Two modes: "
                "(1) default: creates a pure function 'Get_<Widget>_<Property>' with the correct return type, registers "
                "the binding and returns function_name plus entry_node_id/result_node_id so the body can be built with "
                "the node commands (graph_name = function_name) and wired into the result node's ReturnValue pin. "
                "(2) source_property: binds directly to a Widget Blueprint variable of the same type (no function). "
                "Use this for values that change at runtime; for static values use set_component_property instead."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "widget_name": {"type": "string", "description": "Name of the Widget Blueprint"},
                    "text_block_name": {"type": "string", "description": "Name of the widget to bind (any widget with a bindable property, not only Text Blocks)"},
                    "binding_type": {"type": "string", "description": "Widget property to bind: Text (default), Visibility, ColorAndOpacity, IsEnabled, ToolTipText, Percent... Lists the bindable ones on error."},
                    "function_name": {"type": "string", "description": "Optional. Existing function to bind (must match the signature), or the name for the new function. Default: Get_<Widget>_<Property>. Not allowed together with source_property."},
                    "source_property": {"type": "string", "description": "Optional. Name of a Widget Blueprint variable to bind the property to directly (the variable type must match the property). Not allowed together with function_name."},
                    "remove": {"type": "boolean", "description": "Remove the binding for this widget property instead of adding one"}
                },
                "required": ["widget_name", "text_block_name"]
            }
        ),
    ]


# Widget Blueprint used by the last successful UMG call in this server process.
# Fills in widget_name for widget-scoped tools that omit it. create_umg_widget_blueprint always needs it explicitly.
_NO_WIDGET_DEFAULT = {"create_umg_widget_blueprint"}
_last_widget_name: str | None = None
_WIDGET_DEFAULT_NOTE = " widget_name may be omitted to use the last Widget Blueprint used in this session."
_WIDGET_SCOPED_TOOLS = {t.name for t in _build_tools() if "widget_name" in t.inputSchema.get("properties", {})}


def get_tools() -> list[Tool]:
    """Get all UMG tools."""
    tools = _build_tools()
    for tool in tools:
        if tool.name in _WIDGET_SCOPED_TOOLS and tool.name not in _NO_WIDGET_DEFAULT:
            tool.inputSchema["required"] = [r for r in tool.inputSchema.get("required", []) if r != "widget_name"]
            tool.description += _WIDGET_DEFAULT_NOTE
    return tools


TOOL_HANDLERS = {
    "create_umg_widget_blueprint": "create_umg_widget_blueprint",
    "add_text_block_to_widget": "add_text_block_to_widget",
    "add_button_to_widget": "add_button_to_widget",
    "add_editable_text_box_to_widget": "add_editable_text_box_to_widget",
    "add_image_to_widget": "add_image_to_widget",
    "add_user_widget_to_widget": "add_user_widget_to_widget",
    "duplicate_widget": "duplicate_widget",
    "remove_widget": "remove_widget",
    "rename_widget": "rename_widget",
    "check_widget_overlap": "check_widget_overlap",
    "reparent_widget": "reparent_widget",
    "reorder_widget_children": "reorder_widget_children",
    "apply_widget_layout": "apply_widget_layout",
    "create_widget_animation": "create_widget_animation",
    "build_widget_from_spec": "build_widget_from_spec",
    "localize_widget_text": "localize_widget_text",
    "bind_widget_event": "bind_widget_event",
    "add_widget_to_viewport": "add_widget_to_viewport",
    "set_text_block_binding": "set_text_block_binding",
}


async def handle_tool(name: str, arguments: dict[str, Any]) -> list[TextContent]:
    """Handle a UMG tool call."""
    global _last_widget_name
    command_type = TOOL_HANDLERS.get(name)
    if not command_type:
        return [TextContent(type="text", text=f'{{"success": false, "error": "Unknown tool: {name}"}}')]

    params = dict(arguments or {})
    if name in _WIDGET_SCOPED_TOOLS and name not in _NO_WIDGET_DEFAULT and not params.get("widget_name") and _last_widget_name:
        params["widget_name"] = _last_widget_name

    response = await _send_command(command_type, params or None)
    if name in _WIDGET_SCOPED_TOOLS and params.get("widget_name") and _is_success(response):
        _last_widget_name = params["widget_name"]
    return response


def _is_success(response: list[TextContent]) -> bool:
    """True when the bridge response reports success."""
    try:
        return bool(json.loads(response[0].text).get("success"))
    except (ValueError, IndexError, AttributeError):
        return False
