/**************************************************************************/
/*  os_macos_fonts.mm                                                     */

#import "os_macos.h"
#import "os_macos_cf.h"
#import "os_macos_font_traits.h"

#include "core/io/file_access.h"

#import <CoreText/CoreText.h>

namespace {

struct FontRequest {
	String family;
	int weight;
	int stretch;
	bool bold;
	bool italic;
};

// Some legacy fonts keep their data only in the resource fork.
String font_file_path(CFURLRef in_url) {
	const String path = String::utf8([[(__bridge NSURL *)in_url path] UTF8String]);
	const String fork = path + "/..namedfork/rsrc";
	if (FileAccess::get_size(path) == 0 && FileAccess::get_size(fork) > 0) {
		return fork;
	}
	return path;
}

CTFontSymbolicTraits symbolic_traits(const FontRequest &in_request) {
	CTFontSymbolicTraits traits = 0;
	if (in_request.bold) {
		traits |= kCTFontBoldTrait;
	}
	if (in_request.italic) {
		traits |= kCTFontItalicTrait;
	}
	if (in_request.stretch < 100) {
		traits |= kCTFontCondensedTrait;
	} else if (in_request.stretch > 100) {
		traits |= kCTFontExpandedTrait;
	}
	return traits;
}

CFOwned<CTFontDescriptorRef> create_descriptor(const FontRequest &in_request) {
	const CFOwned<CFStringRef> family(CFStringCreateWithCString(kCFAllocatorDefault, in_request.family.utf8().get_data(), kCFStringEncodingUTF8));

	CTFontSymbolicTraits traits = symbolic_traits(in_request);
	const CFOwned<CFNumberRef> traits_number(CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &traits));
	CGFloat weight = macos_font_weight_trait(in_request.weight);
	const CFOwned<CFNumberRef> weight_number(CFNumberCreate(kCFAllocatorDefault, kCFNumberCGFloatType, &weight));
	CGFloat width = macos_font_stretch_trait(in_request.stretch);
	const CFOwned<CFNumberRef> width_number(CFNumberCreate(kCFAllocatorDefault, kCFNumberCGFloatType, &width));

	// The descriptor keeps a reference to the attribute dictionary, so the dictionaries retain their values.
	const CFOwned<CFMutableDictionaryRef> traits_dictionary(CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks));
	CFDictionaryAddValue(traits_dictionary.get(), kCTFontSymbolicTrait, traits_number.get());
	CFDictionaryAddValue(traits_dictionary.get(), kCTFontWeightTrait, weight_number.get());
	CFDictionaryAddValue(traits_dictionary.get(), kCTFontWidthTrait, width_number.get());

	const CFOwned<CFMutableDictionaryRef> attributes(CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks));
	CFDictionaryAddValue(attributes.get(), kCTFontFamilyNameAttribute, family.get());
	CFDictionaryAddValue(attributes.get(), kCTFontTraitsAttribute, traits_dictionary.get());
	return CFOwned<CTFontDescriptorRef>(CTFontDescriptorCreateWithAttributes(attributes.get()));
}

String descriptor_file_path(CTFontDescriptorRef in_descriptor) {
	const CFOwned<CFURLRef> url(static_cast<CFURLRef>(CTFontDescriptorCopyAttribute(in_descriptor, kCTFontURLAttribute)));
	return url ? font_file_path(url.get()) : String();
}

// Families that stay out of the list: the last-resort glyph set and hidden system fonts.
bool is_listed_family(CFStringRef in_name) {
	return in_name && CFStringGetLength(in_name) > 0 && CFStringCompare(in_name, CFSTR("LastResort"), kCFCompareCaseInsensitive) != kCFCompareEqualTo && CFStringGetCharacterAtIndex(in_name, 0) != '.';
}

} // namespace

Vector<String> OS_MacOS::get_system_fonts() const {
	const CFOwned<CFArrayRef> families(CTFontManagerCopyAvailableFontFamilyNames());
	if (!families) {
		return Vector<String>();
	}

	HashSet<String> names;
	for (CFIndex i = 0; i < CFArrayGetCount(families.get()); i++) {
		CFStringRef name = static_cast<CFStringRef>(CFArrayGetValueAtIndex(families.get(), i));
		if (is_listed_family(name)) {
			names.insert(String::utf8([(__bridge NSString *)name UTF8String]));
		}
	}

	Vector<String> fonts;
	for (const String &name : names) {
		fonts.push_back(name);
	}
	return fonts;
}

String OS_MacOS::get_system_font_path(const String &in_font_name, int in_weight, int in_stretch, bool in_italic) const {
	const FontRequest request = { macos_generic_font_family(in_font_name), in_weight, in_stretch, in_weight > 700, in_italic };
	const CFOwned<CTFontDescriptorRef> descriptor = create_descriptor(request);
	return descriptor ? descriptor_file_path(descriptor.get()) : String();
}

Vector<String> OS_MacOS::get_system_font_path_for_text(const String &in_font_name, const String &in_text, const String &in_locale, const String &in_script, int in_weight, int in_stretch, bool in_italic) const {
	Vector<String> paths;
	const FontRequest request = { macos_generic_font_family(in_font_name), in_weight, in_stretch, in_weight >= 700, in_italic };
	const CFOwned<CTFontDescriptorRef> descriptor = create_descriptor(request);
	if (!descriptor) {
		return paths;
	}
	const CFOwned<CTFontRef> font(CTFontCreateWithFontDescriptor(descriptor.get(), 0, nullptr));
	if (!font) {
		return paths;
	}

	// Core Text picks the font that can show the text when the requested one cannot.
	const CFOwned<CFStringRef> text(CFStringCreateWithCString(kCFAllocatorDefault, in_text.utf8().get_data(), kCFStringEncodingUTF8));
	const CFOwned<CTFontRef> fallback(CTFontCreateForString(font.get(), text.get(), CFRangeMake(0, CFStringGetLength(text.get()))));
	if (!fallback) {
		return paths;
	}
	const CFOwned<CTFontDescriptorRef> fallback_descriptor(CTFontCopyFontDescriptor(fallback.get()));
	if (fallback_descriptor) {
		const CFOwned<CFURLRef> url(static_cast<CFURLRef>(CTFontDescriptorCopyAttribute(fallback_descriptor.get(), kCTFontURLAttribute)));
		if (url) {
			paths.push_back(font_file_path(url.get()));
		}
	}
	return paths;
}
