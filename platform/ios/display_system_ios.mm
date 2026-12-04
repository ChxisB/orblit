/**************************************************************************/
/*  display_system_ios.mm                                                 */

#import "display_system_ios.h"

#import "device_metrics.h"

#import "backends/apple_embedded/app_delegate_service_apple_embedded.h"
#import "backends/apple_embedded/view_apple_embedded.h"
#import "backends/apple_embedded/view_controller.h"

#import <UIKit/UIKit.h>
#import <sys/utsname.h>

DisplaySystemIOS *DisplaySystemIOS::get_singleton() {
	return (DisplaySystemIOS *)DisplaySystemAppleEmbedded::get_singleton();
}

DisplaySystemIOS::DisplaySystemIOS(const String &in_rendering_driver, DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Vector2i *in_position, const Vector2i &in_resolution, int in_screen, DisplaySystemEnums::Context in_context_arg, int64_t in_parent_window, Error &out_error_arg) :
		DisplaySystemAppleEmbedded(in_rendering_driver, in_mode, in_vsync_mode, in_flags_arg, in_position, in_resolution, in_screen, in_context_arg, in_parent_window, out_error_arg) {
}

DisplaySystemIOS::~DisplaySystemIOS() {
}

DisplaySystem *DisplaySystemIOS::create_func(const String &in_rendering_driver, DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Vector2i *in_position, const Vector2i &in_resolution, int in_screen, DisplaySystemEnums::Context in_context_arg, int64_t in_parent_window, Error &out_error_arg) {
	return heap_new(DisplaySystemIOS(in_rendering_driver, in_mode, in_vsync_mode, in_flags_arg, in_position, in_resolution, in_screen, in_context_arg, in_parent_window, out_error_arg));
}

void DisplaySystemIOS::register_ios_driver() {
	register_create_function("iOS", create_func, get_rendering_drivers_func);
}

String DisplaySystemIOS::get_name() const {
	return "iOS";
}

int DisplaySystemIOS::screen_get_dpi(int in_screen) const {
	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, 72);

	struct utsname systemInfo;
	uname(&systemInfo);

	NSString *string = [NSString stringWithCString:systemInfo.machine encoding:NSUTF8StringEncoding];
	print_line(String::utf8([string UTF8String]));
#if __IPHONE_OS_VERSION_MAX_ALLOWED >= 270100
	if (@available(iOS 27.1, *)) {
		if (!GDTAppDelegateService.viewController.orblitView.hingeClosed) {
			NSDictionary *iOSModelToDPI = [GDTDeviceMetrics dpiListInternal];
			for (NSArray *keyArray in iOSModelToDPI) {
				if ([keyArray containsObject:string]) {
					NSNumber *value = iOSModelToDPI[keyArray];
					return [value intValue];
				}
			}
		}
	}
#endif
	{
		NSDictionary *iOSModelToDPI = [GDTDeviceMetrics dpiList];
		for (NSArray *keyArray in iOSModelToDPI) {
			if ([keyArray containsObject:string]) {
				NSNumber *value = iOSModelToDPI[keyArray];
				return [value intValue];
			}
		}
	}

	// If device wasn't found in dictionary
	// make a best guess from device metrics.
	CGFloat scale = [UIScreen mainScreen].scale;

	UIUserInterfaceIdiom idiom = [UIDevice currentDevice].userInterfaceIdiom;

	switch (idiom) {
		case UIUserInterfaceIdiomPad:
			return scale == 2 ? 264 : 132;
		case UIUserInterfaceIdiomPhone: {
			if (scale == 3) {
				CGFloat nativeScale = [UIScreen mainScreen].nativeScale;
				return nativeScale == 3 ? 458 : 401;
			}

			return 326;
		}
		default:
			return 72;
	}
}

float DisplaySystemIOS::screen_get_refresh_rate(int in_screen) const {
	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, SCREEN_REFRESH_RATE_FALLBACK);

	float fps = [UIScreen mainScreen].maximumFramesPerSecond;
	if ([NSProcessInfo processInfo].lowPowerModeEnabled) {
		fps = 60;
	}
	return fps;
}

float DisplaySystemIOS::screen_get_scale(int in_screen) const {
	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, 1.0f);

	return [UIScreen mainScreen].scale;
}

bool DisplaySystemIOS::_screen_hdr_is_supported() const {
	if (@available(iOS 16.0, *)) {
		return [UIScreen mainScreen].potentialEDRHeadroom > 1.0;
	}
	return false;
}

float DisplaySystemIOS::_screen_potential_edr_headroom() const {
	if (@available(iOS 16.0, *)) {
		return [UIScreen mainScreen].potentialEDRHeadroom;
	}
	return 1.0f;
}

float DisplaySystemIOS::_screen_current_edr_headroom() const {
	if (@available(iOS 16.0, *)) {
		return [UIScreen mainScreen].currentEDRHeadroom;
	}
	return 1.0f;
}
