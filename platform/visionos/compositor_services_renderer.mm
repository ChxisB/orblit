/**************************************************************************/
/*  compositor_services_renderer.mm                                       */

#import "compositor_services_renderer.h"

#import "orblit_swift_module-Swift.gen.h"

#import "backends/apple_embedded/os_apple_embedded.h"
#include "core/containers/vector.h"
#include "core/math/transform_spatial.h"
#include "core/math/vector3.h"

#include "modules/modules_enabled.gen.h"
#if defined(MODULE_VISIONOS_XR_ENABLED)
#include "modules/xr/visionos_xr/visionos_xr_interface.h"
#endif

#import <CompositorServices/CompositorServices.h>

extern void apple_embedded_finish();

#if defined(MODULE_VISIONOS_XR_ENABLED)

namespace {

inline Vector3 convert(simd_double3 in_v_arg) {
	return Vector3(in_v_arg.x, in_v_arg.y, in_v_arg.z);
}

inline Vector3 xyz(simd_double4 in_v_arg) {
	return Vector3(in_v_arg.x, in_v_arg.y, in_v_arg.z);
}

inline Transform3D convert(simd_double4x4 in_v_arg) {
	return Transform3D(xyz(in_v_arg.columns[0]), xyz(in_v_arg.columns[1]), xyz(in_v_arg.columns[2]), xyz(in_v_arg.columns[3]));
}

} // namespace

@implementation GDTCompositorServicesRenderer {
	cp_layer_renderer_t _layer_renderer;
	cp_layer_renderer_capabilities_t _layer_renderer_capabilities;
}

- (instancetype)initWithLayerRenderer:(cp_layer_renderer_t)layer_renderer
						 capabilities:(cp_layer_renderer_capabilities_t)capabilities {
	self = [super init];
	if (self) {
		_layer_renderer = layer_renderer;
		_layer_renderer_capabilities = capabilities;
	}
	return self;
}

// On visionOS Compositor Services mode (used by the visionOS XR module),
// there's no way to easily show the boot logo on a simple quad.
- (void)setUpProjectDataShowingBootLogo:(BOOL)in_show_boot_logo {
	[super setUpProjectDataShowingBootLogo:NO];
}

- (void)updateXRInterface {
	Ref<VisionOSXRInterface> visionos_xr_interface = VisionOSXRInterface::find_interface();
	if (visionos_xr_interface.is_valid()) {
		visionos_xr_interface->update_layer_renderer(_layer_renderer, _layer_renderer_capabilities);
	}
}

- (void)startRenderLoop {
	Ref<VisionOSXRInterface> visionos_xr_interface = VisionOSXRInterface::find_interface();
	cp_layer_renderer_state previous_state = cp_layer_renderer_state_running;
	if (visionos_xr_interface.is_valid()) {
		visionos_xr_interface->emit_signal_enum(VisionOSXRInterface::VISIONOS_XR_SIGNAL_SESSION_STARTED);
	}
	while (true) {
		cp_layer_renderer_state state = cp_layer_renderer_get_state(_layer_renderer);
		if (state == cp_layer_renderer_state_invalidated) {
			if (visionos_xr_interface.is_valid()) {
				visionos_xr_interface->emit_signal_enum(VisionOSXRInterface::VISIONOS_XR_SIGNAL_SESSION_INVALIDATED);
			}
			// Exit render loop and wait for a new layer renderer
			return;
		} else if (state == cp_layer_renderer_state_paused) {
			if (previous_state == cp_layer_renderer_state_running && visionos_xr_interface.is_valid()) {
				visionos_xr_interface->emit_signal_enum(VisionOSXRInterface::VISIONOS_XR_SIGNAL_SESSION_PAUSED);
			}
			previous_state = state;
			cp_layer_renderer_wait_until_running(_layer_renderer);
			continue;
		} else {
			@autoreleasepool {
				if (previous_state == cp_layer_renderer_state_paused && visionos_xr_interface.is_valid()) {
					visionos_xr_interface->emit_signal_enum(VisionOSXRInterface::VISIONOS_XR_SIGNAL_SESSION_RESUMED);
				}
				[self renderFrame];
			}
		}
	}
}

- (void)renderFrame {
	safeDispatchSyncToMain(^{
		if (!OS_AppleEmbedded::get_singleton()) {
			return;
		}
		// Check state again after possible thread hop
		cp_layer_renderer_state state = cp_layer_renderer_get_state(_layer_renderer);
		if (state != cp_layer_renderer_state_running) {
			return;
		}
		OS_AppleEmbedded::get_singleton()->iterate();
	});
}

- (void)worldRecentered {
	Ref<VisionOSXRInterface> visionos_xr_interface = VisionOSXRInterface::find_interface();
	if (visionos_xr_interface.is_valid()) {
		visionos_xr_interface->emit_signal_enum(VisionOSXRInterface::VISIONOS_XR_SIGNAL_POSE_RECENTERED);
	}
}

- (void)onSpatialEvent:(SpatialEventObjC *)in_event {
	Ref<VisionOSXRInterface> visionos_xr_interface = VisionOSXRInterface::find_interface();
	if (visionos_xr_interface.is_valid()) {
		VisionOSSpatialEvent event;

		// Convert from the ObjC/Swift type to the C++ type.
		{
			// Ray
			event.has_ray = in_event.hasRay;
			if (in_event.hasRay) {
				event.ray.set_look_at(convert(in_event.rayOrigin), convert(in_event.rayOrigin + in_event.rayDirection));
			}
			// Hand
			static_assert((int)VisionOSSpatialEvent::Chirality::right == (int)ChiralityRight);
			event.chirality = (VisionOSSpatialEvent::Chirality)in_event.chirality;
			event.hand_pose = convert(in_event.handPose);
			// Phase
			static_assert((int)VisionOSSpatialEvent::Phase::ended == (int)PhaseEnded);
			event.phase = (VisionOSSpatialEvent::Phase)in_event.phase;
		}

		// Send the event to the VisionOSXRInterface.
		visionos_xr_interface->on_spatial_event(event);
	}
}

@end

#else

@implementation GDTCompositorServicesRenderer

- (instancetype)initWithLayerRenderer:(cp_layer_renderer_t)layer_renderer
						 capabilities:(cp_layer_renderer_capabilities_t)capabilities {
	self = [super init];
	return self;
}

- (void)updateXRInterface {
}

- (void)startRenderLoop {
}

- (void)renderFrame {
}

- (void)worldRecentered {
}

@end

#endif
