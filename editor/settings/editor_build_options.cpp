/**************************************************************************/
/*  editor_build_options.cpp                                              */

#include "editor/settings/editor_build_profile.h"
#include "systems/physics_spatial/physics_system_spatial_manager.h"

namespace {

using Profile = EditorBuildProfile;
using SettingRules = HashMap<String, LocalVector<Variant>>;

struct BuildOptionText {
	const char *identifier; // The SCons option.
	const char *name;
	const char *description;
};

// clang-format off
// One entry for each BuildOption, in the same order.
const BuildOptionText OPTION_TEXT[] = {
	{ "disable_planar", TTRC("2D Engine"),
			TTRC("2D Nodes for 2D games. Does not include Control nodes, which are always available.") },
	{ "disable_spatial", TTRC("3D Engine"),
			TTRC("3D Nodes as well as RenderingServer access to 3D features.\nNote that the Geometry3D singleton remains available even with this item disabled.") },
	{ "disable_navigation_planar", TTRC("Navigation (2D)"),
			TTRC("NavigationServer and capabilities for 2D.") },
	{ "disable_navigation_spatial", TTRC("Navigation (3D)"),
			TTRC("NavigationServer and capabilities for 3D.") },
	{ "accesskit", TTRC("Accessibility Support (AccessKit)"),
			TTRC("Support for screen readers using the AccessKit library.") },
	{ "sdl", TTRC("Improved Gamepad Support (SDL)"),
			TTRC("Improved gamepad support on Windows, macOS, and Linux using the SDL library.\nIf disabled, built-in custom code is used for gamepad support instead, which may be less reliable for certain controller models.") },
	{ "disable_xr", TTRC("XR"),
			TTRC("XR (AR and VR).") },
	{ "module_openxr_enabled", TTRC("OpenXR"),
			TTRC("OpenXR standard implementation (requires XR to be enabled).") },
	{ "wayland", TTRC("Wayland"),
			TTRC("Wayland display server support (Linux only).") },
	{ "x11", TTRC("X11"),
			TTRC("X11 display server support (Linux only).") },
	{ "pulseaudio", TTRC("PulseAudio"),
			TTRC("PulseAudio audio driver (Linux only).") },
	{ "alsa", TTRC("ALSA"),
			TTRC("ALSA audio driver (Linux only).") },
	{ "rendering_device", TTRC("RenderingDevice"),
			TTRC("RenderingDevice-based rendering (if disabled, the OpenGL backend is required).") },
	{ "forward_plus_renderer", TTRC("Forward+ Renderer"),
			TTRC("Forward+ renderer for advanced 3D graphics.") },
	{ "forward_mobile_renderer", TTRC("Mobile Renderer"),
			TTRC("Mobile renderer for less advanced 3D graphics.") },
	{ "vulkan", TTRC("Vulkan"),
			TTRC("Vulkan backend of RenderingDevice.") },
	{ "d3d12", TTRC("D3D12"),
			TTRC("Direct3D 12 backend of RenderingDevice.") },
	{ "metal", TTRC("Metal"),
			TTRC("Metal backend of RenderingDevice (Apple arm64 only).") },
	{ "opengl3", TTRC("OpenGL"),
			TTRC("OpenGL backend (if disabled, the RenderingDevice backend is required).") },
	{ "disable_physics_planar", TTRC("Physics Server (2D)"),
			TTRC("PhysicsServer and capabilities for 2D.") },
	{ "module_physics_planar_enabled", TTRC("Orblit Physics (2D)"),
			TTRC("Orblit Physics backend (2D).") },
	{ "disable_physics_spatial", TTRC("Physics Server (3D)"),
			TTRC("PhysicsServer and capabilities for 3D.") },
	{ "module_physics_spatial_enabled", TTRC("Orblit Physics (3D)"),
			TTRC("Orblit Physics backend (3D).") },
	{ "module_text_system_fallback_enabled", TTRC("Text Server: Fallback"),
			TTRC("Fallback implementation of Text Server\nSupports basic text layouts.") },
	{ "module_text_system_advanced_enabled", TTRC("Text Server: Advanced"),
			TTRC("Text Server implementation powered by ICU and HarfBuzz libraries.\nSupports complex text layouts, BiDi, and contextual OpenType font features.") },
	{ "module_freetype_enabled", TTRC("TTF, OTF, Type 1, WOFF1 Fonts"),
			TTRC("TrueType, OpenType, Type 1, and WOFF1 font format support using FreeType library (if disabled, WOFF2 support is also disabled).") },
	{ "brotli", TTRC("WOFF2 Fonts"),
			TTRC("WOFF2 font format support using FreeType and Brotli libraries.") },
	{ "graphite", TTRC("SIL Graphite Fonts"),
			TTRC("SIL Graphite smart font technology support (supported by Advanced Text Server only).") },
	{ "module_msdfgen_enabled", TTRC("Multi-channel Signed Distance Field Font Rendering"),
			TTRC("Multi-channel signed distance field font rendering support using msdfgen library (pre-rendered MSDF fonts can be used even if this option is disabled).") },
};
// clang-format on
static_assert(sizeof(OPTION_TEXT) / sizeof(OPTION_TEXT[0]) == Profile::BUILD_OPTION_MAX);

// An option is pointless once every option it is listed with here is off.
const struct {
	Profile::BuildOption option;
	Profile::BuildOption needs;
} OPTION_DEPENDENCIES[] = {
	{ Profile::BUILD_OPTION_OPENXR, Profile::BUILD_OPTION_XR },
	{ Profile::BUILD_OPTION_FORWARD_RENDERER, Profile::BUILD_OPTION_RENDERING_DEVICE },
	{ Profile::BUILD_OPTION_MOBILE_RENDERER, Profile::BUILD_OPTION_RENDERING_DEVICE },
	{ Profile::BUILD_OPTION_VULKAN, Profile::BUILD_OPTION_FORWARD_RENDERER },
	{ Profile::BUILD_OPTION_VULKAN, Profile::BUILD_OPTION_MOBILE_RENDERER },
	{ Profile::BUILD_OPTION_D3D12, Profile::BUILD_OPTION_FORWARD_RENDERER },
	{ Profile::BUILD_OPTION_D3D12, Profile::BUILD_OPTION_MOBILE_RENDERER },
	{ Profile::BUILD_OPTION_METAL, Profile::BUILD_OPTION_FORWARD_RENDERER },
	{ Profile::BUILD_OPTION_METAL, Profile::BUILD_OPTION_MOBILE_RENDERER },
	{ Profile::BUILD_OPTION_PHYSICS_ORBLIT_PLANAR, Profile::BUILD_OPTION_PHYSICS_PLANAR },
	{ Profile::BUILD_OPTION_PHYSICS_ORBLIT_SPATIAL, Profile::BUILD_OPTION_PHYSICS_SPATIAL },
	{ Profile::BUILD_OPTION_DYNAMIC_FONTS, Profile::BUILD_OPTION_TEXT_SYSTEM_ADVANCED },
	{ Profile::BUILD_OPTION_WOFF2_FONTS, Profile::BUILD_OPTION_TEXT_SYSTEM_ADVANCED },
	{ Profile::BUILD_OPTION_GRAPHITE_FONTS, Profile::BUILD_OPTION_TEXT_SYSTEM_ADVANCED },
};

// clang-format off
// The classes that only work while their option is on. Some are neither resources nor entities.
const struct {
	Profile::BuildOption option;
	const char *classes[17]; // Ends at the first empty slot.
} OPTION_CLASSES[] = {
	{ Profile::BUILD_OPTION_PLANAR, { "Entity2D", "OccluderPolygon2D", "SkeletonModificationStack2D", "SkeletonModification2D" } },
	{ Profile::BUILD_OPTION_SPATIAL, { "Entity3D" } },
	{ Profile::BUILD_OPTION_NAVIGATION_PLANAR, { "NavigationAgent2D", "NavigationLink2D", "NavigationMeshSourceGeometryData2D",
			"NavigationObstacle2D", "NavigationPolygon", "NavigationRegion2D" } },
	{ Profile::BUILD_OPTION_NAVIGATION_SPATIAL, { "NavigationAgent3D", "NavigationLink3D", "NavigationMeshSourceGeometryData3D",
			"NavigationObstacle3D", "NavigationRegion3D" } },
	{ Profile::BUILD_OPTION_XR, { "XRBodyModifier3D", "XRBodyTracker", "XRControllerTracker", "XRFaceModifier3D", "XRFaceTracker",
			"XRHandModifier3D", "XRHandTracker", "XRInterface", "XRInterfaceExtension", "XREntity3D", "XROrigin3D", "XRPose",
			"XRPositionalTracker", "XRSystem", "XRTracker", "XRVRS" } },
	{ Profile::BUILD_OPTION_RENDERING_DEVICE, { "RenderingDevice" } },
	{ Profile::BUILD_OPTION_PHYSICS_PLANAR, { "CollisionObject2D", "CollisionPolygon2D", "CollisionShape2D", "Joint2D",
			"PhysicsSystem2D", "PhysicsSystem2DManager", "ShapeCast2D", "RayCast2D", "TouchScreenButton" } },
	{ Profile::BUILD_OPTION_PHYSICS_SPATIAL, { "CollisionObject3D", "CollisionPolygon3D", "CollisionShape3D", "CSGShape3D",
			"GPUParticlesAttractor3D", "GPUParticlesCollision3D", "Joint3D", "PhysicalBoneSimulator3D", "PhysicsSystem3D",
			"PhysicsSystem3DManager", "PhysicsSystem3DRenderingSystemHandler", "RayCast3D", "SoftBody3D", "SpringArm3D",
			"VehicleWheel3D" } },
	{ Profile::BUILD_OPTION_TEXT_SYSTEM_ADVANCED, { "CanvasItem", "Label3D", "TextSystemAdvanced" } },
};
// clang-format on

// Naming a graphics driver for any one platform is enough to need it.
void add_driver_rules(SettingRules &r_rules, const char *in_driver, std::initializer_list<const char *> in_platforms) {
	for (const char *platform : in_platforms) {
		r_rules.insert(String("rendering/rendering_device/driver") + platform, { in_driver });
	}
}

void add_method_rules(SettingRules &r_rules, const LocalVector<Variant> &in_methods) {
	for (const char *platform : { "", ".mobile", ".web" }) {
		r_rules.insert(String("rendering/renderer/rendering_method") + platform, LocalVector<Variant>(in_methods));
	}
}

} // namespace

String EditorBuildProfile::get_build_option_name(BuildOption in_build_option) {
	RETURN_VALUE_IF_BAD_INDEX(in_build_option, BUILD_OPTION_MAX, String());
	return TTR(OPTION_TEXT[in_build_option].name);
}

String EditorBuildProfile::get_build_option_description(BuildOption in_build_option) {
	RETURN_VALUE_IF_BAD_INDEX(in_build_option, BUILD_OPTION_MAX, String());
	return TTR(OPTION_TEXT[in_build_option].description);
}

String EditorBuildProfile::get_build_option_identifier(BuildOption in_build_option) {
	RETURN_VALUE_IF_BAD_INDEX(in_build_option, BUILD_OPTION_MAX, String());
	return OPTION_TEXT[in_build_option].identifier;
}

EditorBuildProfile::BuildOption EditorBuildProfile::_find_build_option(const String &in_identifier) {
	int option = 0;
	while (option < BUILD_OPTION_MAX && in_identifier != OPTION_TEXT[option].identifier) {
		option++;
	}
	return BuildOption(option);
}

// What the build system is told in order to switch the option off.
bool EditorBuildProfile::get_build_option_disable_value(BuildOption in_build_option) {
	RETURN_VALUE_IF_BAD_INDEX(in_build_option, BUILD_OPTION_MAX, false);
	// A "disable_" switch is set to drop a part. Every other switch is cleared.
	return String(OPTION_TEXT[in_build_option].identifier).begins_with("disable_");
}

// Such an option stays unless something in the project asks for it by name.
bool EditorBuildProfile::get_build_option_explicit_use(BuildOption in_build_option) {
	RETURN_VALUE_IF_BAD_INDEX(in_build_option, BUILD_OPTION_MAX, false);
	return in_build_option == BUILD_OPTION_MSDFGEN;
}

EditorBuildProfile::BuildOptionCategory EditorBuildProfile::get_build_option_category(BuildOption in_build_option) {
	RETURN_VALUE_IF_BAD_INDEX(in_build_option, BUILD_OPTION_MAX, BUILD_OPTION_CATEGORY_GENERAL);
	// BuildOption lists one whole category after another.
	if (in_build_option < BUILD_OPTION_RENDERING_DEVICE) {
		return BUILD_OPTION_CATEGORY_GENERAL;
	}
	if (in_build_option < BUILD_OPTION_PHYSICS_PLANAR) {
		return BUILD_OPTION_CATEGORY_GRAPHICS;
	}
	return in_build_option < BUILD_OPTION_TEXT_SYSTEM_FALLBACK ? BUILD_OPTION_CATEGORY_PHYSICS : BUILD_OPTION_CATEGORY_TEXT_SYSTEM;
}

LocalVector<EditorBuildProfile::BuildOption> EditorBuildProfile::get_build_option_dependencies(BuildOption in_build_option) {
	RETURN_VALUE_IF_BAD_INDEX(in_build_option, BUILD_OPTION_MAX, LocalVector<EditorBuildProfile::BuildOption>());
	LocalVector<BuildOption> needed;
	for (const auto &dependency : OPTION_DEPENDENCIES) {
		if (dependency.option == in_build_option) {
			needed.push_back(dependency.needs);
		}
	}
	return needed;
}

LocalVector<String> EditorBuildProfile::get_build_option_classes(BuildOption in_build_option) {
	RETURN_VALUE_IF_BAD_INDEX(in_build_option, BUILD_OPTION_MAX, LocalVector<String>());
	LocalVector<String> classes;
	for (const auto &entry : OPTION_CLASSES) {
		if (entry.option != in_build_option) {
			continue;
		}
		for (const char *const *name = entry.classes; *name; name++) {
			classes.push_back(*name);
		}
	}
	return classes;
}

// The project settings that show a project uses the option. Any listed value counts.
HashMap<String, LocalVector<Variant>> EditorBuildProfile::get_build_option_settings(BuildOption in_build_option) {
	RETURN_VALUE_IF_BAD_INDEX(in_build_option, BUILD_OPTION_MAX, (HashMap<String, LocalVector<Variant>>()));
	SettingRules rules;
	switch (in_build_option) {
		case BUILD_OPTION_OPENXR:
			rules.insert("xr/openxr/enabled", { true });
			break;
		case BUILD_OPTION_WAYLAND:
			rules.insert("display/display_system/driver.linuxbsd", { "default", "wayland" });
			break;
		case BUILD_OPTION_X11:
			rules.insert("display/display_system/driver.linuxbsd", { "default", "x11" });
			break;
		case BUILD_OPTION_RENDERING_DEVICE:
			add_method_rules(rules, { "forward_plus", "mobile" });
			break;
		case BUILD_OPTION_VULKAN:
			add_driver_rules(rules, "vulkan", { "", ".windows", ".linuxbsd", ".android", ".ios", ".macos" });
			rules.insert("rendering/rendering_device/fallback_to_vulkan", { true });
			break;
		case BUILD_OPTION_D3D12:
			add_driver_rules(rules, "d3d12", { "", ".windows", ".linuxbsd", ".android", ".ios", ".macos" });
			rules.insert("rendering/rendering_device/fallback_to_d3d12", { true });
			break;
		case BUILD_OPTION_METAL:
			add_driver_rules(rules, "metal", { "", ".ios", ".macos" });
			break;
		case BUILD_OPTION_OPENGL:
			add_method_rules(rules, { "gl_compatibility" });
			rules.insert("rendering/rendering_device/fallback_to_opengl3", { true });
			break;
		case BUILD_OPTION_PHYSICS_ORBLIT_SPATIAL:
			rules.insert("physics/spatial/physics_engine", { "DEFAULT", PhysicsSystem3DManager::ORBLIT_PHYSICS_3D_NAME });
			break;
		case BUILD_OPTION_MSDFGEN:
			rules.insert("gui/theme/default_font_multichannel_signed_distance_field", { true });
			break;
		default:
			break;
	}
	return rules;
}

String EditorBuildProfile::get_build_option_category_name(BuildOptionCategory in_build_option_category) {
	RETURN_VALUE_IF_BAD_INDEX(in_build_option_category, BUILD_OPTION_CATEGORY_MAX, String());
	const char *names[BUILD_OPTION_CATEGORY_MAX] = {
		TTRC("General Features:"),
		TTRC("Graphics and Rendering:"),
		TTRC("Physics Systems:"),
		TTRC("Text Rendering and Font Options:"),
	};
	return TTR(names[in_build_option_category]);
}
