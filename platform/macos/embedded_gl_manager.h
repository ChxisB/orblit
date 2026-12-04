/**************************************************************************/
/*  embedded_gl_manager.h                                                 */

#pragma once

#if defined(MACOS_ENABLED) && defined(GLES3_ENABLED)

#include "core/containers/rb_map.h"
#include "core/error/error_list.h"
#include "core/math/vector2i.h"
#include "systems/display/display_system_enums.h"

#import <AppKit/AppKit.h>
#import <ApplicationServices/ApplicationServices.h>
#import <CoreVideo/CoreVideo.h>

ORBLIT_CLANG_WARNING_PUSH_AND_IGNORE("-Wdeprecated-declarations") // OpenGL is deprecated in macOS 10.14.

typedef CGLContextObj (*CGLGetCurrentContextPtr)();
typedef CGLError (*CGLTexImageIOSurface2DPtr)(CGLContextObj ctx, GLenum target, GLenum internal_format,
		GLsizei width, GLsizei height, GLenum format, GLenum type, IOSurfaceRef ioSurface, GLuint plane);
typedef const char *(*CGLErrorStringPtr)(CGLError);

class GLManagerEmbedded {
	/// @brief The number of framebuffers to create for each window.
	///
	/// Triple-buffering is used to avoid stuttering.
	static constexpr uint32_t BUFFER_COUNT = 3;

	// The display ID for which vsync is used. If this value is -1, vsync is disabled.
	constexpr static uint32_t INVALID_DISPLAY_ID = static_cast<uint32_t>(-1);

	struct FrameBuffer {
		IOSurfaceRef surface = nullptr;
		unsigned int tex = 0;
		unsigned int fbo = 0;
	};

	struct GLWindow {
		uint32_t width = 0;
		uint32_t height = 0;
		CALayer *layer = nullptr;
		NSOpenGLContext *context = nullptr;
		FrameBuffer framebuffers[BUFFER_COUNT];
		uint32_t current_fb = 0;
		bool is_valid = false;

		void destroy_framebuffers();

		~GLWindow() { destroy_framebuffers(); }
	};

	RBMap<DisplaySystemEnums::WindowID, GLWindow> windows;
	typedef RBMap<DisplaySystemEnums::WindowID, GLWindow>::Element GLWindowElement;

	NSOpenGLContext *shared_context = nullptr;
	DisplaySystemEnums::WindowID current_window = DisplaySystemEnums::INVALID_WINDOW_ID;

	Error create_context(GLWindow &in_win);

	bool framework_loaded = false;
	CGLGetCurrentContextPtr CGLGetCurrentContext = nullptr;
	CGLTexImageIOSurface2DPtr CGLTexImageIOSurface2D = nullptr;
	CGLErrorStringPtr CGLErrorString = nullptr;

	uint32_t display_id = INVALID_DISPLAY_ID;
	CVDisplayLinkRef display_link = nullptr;
	bool vsync_enabled = false;
	bool display_link_running = false;
	dispatch_semaphore_t display_semaphore = nullptr;

	void create_display_link();
	void release_display_link();

public:
	Error window_create(DisplaySystemEnums::WindowID in_window_id, CALayer *in_layer, int in_width_arg, int in_height_arg);
	void window_destroy(DisplaySystemEnums::WindowID in_window_id);
	void window_resize(DisplaySystemEnums::WindowID in_window_id, int in_width_arg, int in_height_arg);
	Size2i window_get_size(DisplaySystemEnums::WindowID in_window_id) const;

	void set_display_id(uint32_t in_display_id);
	void set_vsync_enabled(bool in_enabled);
	bool is_vsync_enabled() const { return vsync_enabled; }

	void release_current();
	void swap_buffers();

	void window_make_current(DisplaySystemEnums::WindowID in_window_id);

	Error initialize();

	GLManagerEmbedded();
	~GLManagerEmbedded();
};

ORBLIT_CLANG_WARNING_PUSH

#endif // MACOS_ENABLED && GLES3_ENABLED
