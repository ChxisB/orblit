/**************************************************************************/
/*  editor_color_map.cpp                                                  */

#include "editor_color_map.h"

HashMap<Color, Color> EditorColorMap::color_conversion_map;
HashSet<StringName> EditorColorMap::color_conversion_exceptions;

namespace {

struct ColorPair {
	const char *from;
	const char *to;
};

// What each icon color becomes in the light theme. A color that stays the same
// is listed so that nobody adds it with a change.
const ColorPair COLOR_PAIRS[] = {
	{ "#478cbf", "#478cbf" }, // Orblit Blue
	{ "#414042", "#414042" }, // Orblit Gray

	{ "#ffffff", "#414141" }, // Pure white
	{ "#fefefe", "#fefefe" }, // Forced light color
	{ "#000000", "#bfbfbf" }, // Pure black
	{ "#010101", "#010101" }, // Forced dark color

	// Keep pure RGB colors as is, but list them for explicitness.
	{ "#ff0000", "#ff0000" }, // Pure red
	{ "#00ff00", "#00ff00" }, // Pure green
	{ "#0000ff", "#0000ff" }, // Pure blue

	// GUI Colors
	{ "#e0e0e0", "#5a5a5a" }, // Common icon color
	{ "#808080", "#808080" }, // GUI disabled color
	{ "#b3b3b3", "#363636" }, // GUI disabled light color
	{ "#699ce8", "#699ce8" }, // GUI highlight color
	{ "#f9f9f9", "#606060" }, // Scrollbar grabber highlight color

	{ "#5fb2ff", "#0079f0" }, // Selection (blue)
	{ "#003e7a", "#2b74bb" }, // Selection (darker blue)
	{ "#f7f5cf", "#615f3a" }, // Gizmo (yellow)

	{ "#c38ef1", "#a85de9" }, // Animation
	{ "#8da5f3", "#3d64dd" }, // 2D Entity
	{ "#7582a8", "#6d83c8" }, // 2D Entity Abstract
	{ "#fc7f7f", "#cd3838" }, // 3D Entity
	{ "#b56d6d", "#be6a6a" }, // 3D Entity Abstract
	{ "#99c4ff", "#4589e6" }, // 2D Non-Entity
	{ "#869ebf", "#7097cd" }, // 2D Non-Entity Abstract
	{ "#ffa6bd", "#e65c7f" }, // 3D Non-Entity
	{ "#bf909c", "#cd8b9c" }, // 3D Non-Entity Abstract
	{ "#8eef97", "#2fa139" }, // GUI Control
	{ "#76ad7b", "#64a66a" }, // GUI Control Abstract
	{ "#f0caa0", "#844b0e" }, // Editor-only

	// Rainbow
	{ "#ff4545", "#ff2929" }, // Red
	{ "#ffe345", "#ffe337" }, // Yellow
	{ "#80ff45", "#74ff34" }, // Green
	{ "#45ffa2", "#2cff98" }, // Aqua
	{ "#45d7ff", "#22ccff" }, // Blue
	{ "#8045ff", "#702aff" }, // Purple
	{ "#ff4596", "#ff2781" }, // Pink

	// Audio gradients
	{ "#e1da5b", "#d6cf4b" }, // Yellow

	{ "#62aeff", "#1678e0" }, // Frozen gradient top
	{ "#75d1e6", "#41acc5" }, // Frozen gradient middle
	{ "#84ffee", "#49ccba" }, // Frozen gradient bottom

	{ "#f70000", "#c91616" }, // Color track red
	{ "#eec315", "#d58c0b" }, // Color track orange
	{ "#dbee15", "#b7d10a" }, // Color track yellow
	{ "#288027", "#218309" }, // Color track green

	// Other objects
	{ "#ffca5f", "#fea900" }, // Mesh resource (orange)
	{ "#2998ff", "#68b6ff" }, // Shape resource (blue)
	{ "#a2d2ff", "#4998e3" }, // Shape resource (light blue)
	{ "#69c4d4", "#29a3cc" }, // Input event highlight (light blue)

	// Animation editor tracks
	// The property track icon color is set by the common icon color.
	{ "#ea7940", "#bd5e2c" }, // 3D Position track
	{ "#ff2b88", "#bd165f" }, // 3D Rotation track
	{ "#eac840", "#bd9d1f" }, // 3D Scale track
	{ "#3cf34e", "#16a827" }, // Call Method track
	{ "#2877f6", "#236be6" }, // Bezier Curve track
	{ "#eae440", "#9f9722" }, // Audio Playback track
	{ "#a448f0", "#9853ce" }, // Animation Playback track
	{ "#5ad5c4", "#0a9c88" }, // Blend Shape track

	// Control layouts
	{ "#d6d6d6", "#474747" }, // Highlighted part
	{ "#474747", "#d6d6d6" }, // Background part
	{ "#919191", "#6e6e6e" }, // Border part

	// TileSet editor icons
	{ "#fce00e", "#aa8d24" }, // New Single Tile
	{ "#0e71fc", "#0350bd" }, // New Autotile
	{ "#c6ced4", "#828f9b" }, // New Atlas

	// Variant types
	{ "#41ecad", "#25e3a0" }, // Variant
	{ "#6f91f0", "#6d8eeb" }, // bool
	{ "#5abbef", "#4fb2e9" }, // int/uint
	{ "#35d4f4", "#27ccf0" }, // float
	{ "#4593ec", "#4690e7" }, // String
	{ "#ee5677", "#ee7991" }, // AABB
	{ "#e0e0e0", "#5a5a5a" }, // Array
	{ "#e1ec41", "#b2bb19" }, // Basis
	{ "#54ed9e", "#57e99f" }, // Dictionary
	{ "#417aec", "#6993ec" }, // EntityPath
	{ "#55f3e3", "#12d5c3" }, // Object
	{ "#f74949", "#f77070" }, // Plane
	{ "#44bd44", "#46b946" }, // Projection
	{ "#ec418e", "#ec69a3" }, // Quaternion
	{ "#f1738f", "#ee758e" }, // Rect2
	{ "#41ec80", "#2ce573" }, // RID
	{ "#b9ec41", "#96ce1a" }, // Transform2D
	{ "#f68f45", "#f49047" }, // Transform3D
	{ "#ac73f1", "#ad76ee" }, // Vector2
	{ "#de66f0", "#dc6aed" }, // Vector3
	{ "#f066bd", "#ed6abd" }, // Vector4

	// Visual shaders
	{ "#77ce57", "#67c046" }, // Vector funcs
	{ "#ea686c", "#d95256" }, // Vector transforms
	{ "#eac968", "#d9b64f" }, // Textures and cubemaps
	{ "#cf68ea", "#c050dd" }, // Functions and expressions
};

// These icons keep their own colors.
const char *const UNCONVERTED_ICONS[] = {
	"EditorPivot",
	"EditorHandle",
	"EditorHandleDisabled",
	"EditorHandleAdd",
	"EditorCurveHandle",
	"EditorPathSharpHandle",
	"EditorPathSmoothHandle",
	"EditorBoneHandle",
	"Editor3DHandle",
	"Orblit",
	"Sky",
	"EditorControlAnchor",
	"DefaultProjectIcon",
	"ZoomMore",
	"ZoomLess",
	"ZoomReset",
	"LockViewport",
	"GroupViewport",
	"StatusSuccess",
	"OverbrightIndicator",
	"MaterialPreviewCube",
	"MaterialPreviewSphere",
	"MaterialPreviewQuad",

	// 3D editor icons (always on a dark background, even in light theme).
	"Camera3DDarkBackground",
	"GuiTabMenuHlDarkBackground",
	"ViewportSpeed",
	"ViewportZoom",

	"MaterialPreviewLight1",
	"MaterialPreviewLight2",

	// Gizmo icons displayed in the 3D editor.
	"Gizmo3DSamplePlayer",
	"GizmoAreaLight",
	"GizmoAudioListener3D",
	"GizmoCamera3D",
	"GizmoCPUParticles3D",
	"GizmoDecal",
	"GizmoDirectionalLight",
	"GizmoFogVolume",
	"GizmoGPUParticles3D",
	"GizmoLight",
	"GizmoLightmapGI",
	"GizmoLightmapProbe",
	"GizmoReflectionProbe",
	"GizmoSpotLight",
	"GizmoVoxelGI",

	// GUI
	"GuiChecked",
	"GuiMenuChecked",
	"GuiRadioChecked",
	"GuiIndeterminate",
	"GuiCloseCustomizable",
	"GuiGraphNodePort",
	"GuiResizer",
	"GuiSliderKnob",
	"GuiSliderKnobHl",
	"GuiMiniCheckerboard",
	"PickerCursorBg",
	"CenterView",

	/// Code Editor.
	"GuiTab",
	"GuiSpace",
	"CodeFoldedRightArrow",
	"CodeFoldDownArrow",
	"CodeRegionFoldedRightArrow",
	"CodeRegionFoldDownArrow",
	"TextEditorPlay",
	"Breakpoint",
};

} // namespace

void EditorColorMap::add_conversion_color_pair(const String &in_from_color, const String &in_to_color) {
	color_conversion_map[Color::html(in_from_color)] = Color::html(in_to_color);
}

void EditorColorMap::add_conversion_exception(const StringName &in_icon_name) {
	color_conversion_exceptions.insert(in_icon_name);
}

void EditorColorMap::create() {
	for (const ColorPair &pair : COLOR_PAIRS) {
		add_conversion_color_pair(pair.from, pair.to);
	}
	for (const char *icon : UNCONVERTED_ICONS) {
		add_conversion_exception(icon);
	}
}

void EditorColorMap::finish() {
	color_conversion_map.clear();
	color_conversion_exceptions.clear();
}
