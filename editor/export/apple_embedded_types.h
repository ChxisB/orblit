/**************************************************************************/
/*  apple_embedded_types.h                                                */

#pragma once

#include "core/containers/vector.h"
#include "core/string/ustring.h"

// Plain data passed between the Apple embedded export platform, its subclasses
// and the units that turn a preset into an Xcode project.

// A CPU architecture that export templates are built for.
struct AppleArchitecture {
	const char *name;
	bool enabled_by_default;
};

inline constexpr AppleArchitecture APPLE_EMBEDDED_ARCHITECTURES[] = { { "arm64", true } };

// UIImageView content modes, in the order of the launch screen preset option.
inline constexpr const char *storyboard_image_scale_mode[] = { "center", "scaleAspectFit", "scaleAspectFill", "scaleToFill" };

// What the placeholders in the template files expand to.
struct AppleProjectConfig {
	// Identity of the app.
	String binary_name;
	String pkg_name;

	// Build settings and generated source.
	String architectures;
	String linker_flags;
	String cpp_code;
	String plist_content;
	Vector<String> capabilities;

	// Fragments of project.pbxproj for plugins and Swift packages.
	String modules_buildfile; // Build file objects.
	String modules_fileref; // File reference objects.
	String modules_buildphase; // Ids listed in the link phase.
	String modules_buildgrp; // Ids listed in the file group.
	String spm_packages; // Ids listed on the project.
	String spm_package_refs; // Where each package comes from.
	String spm_package_products; // What is linked from each package.

	// Frameworks that only some templates ship.
	bool has_accesskit = false;
	bool has_moltenvk = false;
};

// How the Xcode project uses an asset.
struct AppleAssetRole {
	bool is_framework = false; // Linked into the binary. Anything else is a resource.
	bool should_embed = false;
};

inline constexpr AppleAssetRole APPLE_LINKED_FRAMEWORK = { true, false };
inline constexpr AppleAssetRole APPLE_EMBEDDED_FRAMEWORK = { true, true };
inline constexpr AppleAssetRole APPLE_RESOURCE = { false, false };

// Something the Xcode project references next to the engine.
struct AppleExportedAsset {
	String exported_path;
	AppleAssetRole role;
};

// One slot of the asset catalog's app icon set.
struct AppleIcon {
	const char *preset_key; // The preset option that picks the image.
	const char *idiom; // The device family in Contents.json.
	const char *export_name; // File name without the look suffix or extension.
	const char *actual_size_side; // Width and height in pixels.
	const char *scale; // Pixels for each point, such as "2x".
	const char *unscaled_size; // Size in points, such as "60x60".
	bool force_opaque; // Apple rejects an alpha channel in this slot.
};

struct AppleIconLook {
	const char *suffix; // Of the preset option and of the file name.
	const char *appearance; // Null for the normal look.
};

inline constexpr AppleIconLook APPLE_ICON_LOOKS[] = { { "", nullptr }, { "_dark", "dark" }, { "_tinted", "tinted" } };

// The image one icon file is made from.
struct AppleIconSource {
	String path;
	bool is_project_icon = false; // Nothing was chosen, so the app's icon stands in.
	bool is_slot_icon = false; // Chosen for this very slot, so faults are worth a warning.
};

// A privacy prompt the app can show, and the preset option holding its text.
struct AppleUsageText {
	String preset_key;
	String plist_key; // The Info.plist entry that shows the text.
	String placeholder; // Gray text in the export dialog while unset.
};
