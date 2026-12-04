/**************************************************************************/
/*  android_launcher_icons.cpp                                            */

#include "android_launcher_icons.h"

namespace {

struct Density {
	const char *folder;
	// Size relative to the 48 dp base, in quarters. The largest density is 16 quarters, or 4x.
	int quarters;
};

const Density DENSITIES[] = {
	{ "xxxhdpi-v4", 16 },
	{ "xxhdpi-v4", 12 },
	{ "xhdpi-v4", 8 },
	{ "hdpi-v4", 6 },
	{ "mdpi-v4", 4 },
};

// Adaptive layers are drawn on a 108 dp canvas and plain icons on 48 dp.
int base_dp(AndroidIconKind in_kind) {
	return in_kind == AndroidIconKind::MAIN ? 48 : 108;
}

const char *file_stem(AndroidIconKind in_kind) {
	switch (in_kind) {
		case AndroidIconKind::FOREGROUND:
			return "icon_foreground";
		case AndroidIconKind::BACKGROUND:
			return "icon_background";
		case AndroidIconKind::MONOCHROME:
			return "icon_monochrome";
		default:
			return "icon";
	}
}

} // namespace

Vector<AndroidIconSlot> android_icon_slots(AndroidIconKind in_kind) {
	const String file = String(file_stem(in_kind)) + ".webp";
	Vector<AndroidIconSlot> slots;
	for (const Density &density : DENSITIES) {
		slots.push_back({ String("res/mipmap-") + density.folder + "/" + file, base_dp(in_kind) * density.quarters / 4 });
	}
	slots.push_back({ "res/mipmap/" + file, base_dp(in_kind) * DENSITIES[0].quarters / 4 });
	return slots;
}

Vector<uint8_t> android_render_icon(const Ref<Image> &in_source, int in_dimension) {
	if (in_source->get_width() == in_dimension && in_source->get_height() == in_dimension) {
		return in_source->save_webp_to_buffer();
	}
	Ref<Image> scaled = in_source->duplicate();
	scaled->resize(in_dimension, in_dimension, Image::INTERPOLATE_LANCZOS);
	return scaled->save_webp_to_buffer();
}

// Keep this in step with res/mipmap-anydpi-v26/icon.xml of the Java library.
String android_icon_xml(bool in_with_monochrome) {
	String xml = "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n";
	xml += "<adaptive-icon xmlns:android=\"http://schemas.android.com/apk/res/android\">\n";
	xml += "    <background android:drawable=\"@mipmap/icon_background\"/>\n";
	xml += "    <foreground android:drawable=\"@mipmap/icon_foreground\"/>\n";
	if (in_with_monochrome) {
		xml += "    <monochrome android:drawable=\"@mipmap/icon_monochrome\"/>\n";
	}
	return xml + "</adaptive-icon>";
}
