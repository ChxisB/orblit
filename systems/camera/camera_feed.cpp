/**************************************************************************/
/*  camera_feed.cpp                                                       */

#include "camera_feed.h"

#include "core/object/class_registry.h"
#include "systems/rendering/rendering_system.h"

void CameraFeed::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_id"), &CameraFeed::get_id);

	ClassRegistry::bind_method(D_METHOD("is_active"), &CameraFeed::is_active);
	ClassRegistry::bind_method(D_METHOD("set_active", "active"), &CameraFeed::set_active);

	ClassRegistry::bind_method(D_METHOD("get_name"), &CameraFeed::get_name);
	ClassRegistry::bind_method(D_METHOD("set_name", "name"), &CameraFeed::set_name);

	ClassRegistry::bind_method(D_METHOD("get_position"), &CameraFeed::get_position);
	ClassRegistry::bind_method(D_METHOD("set_position", "position"), &CameraFeed::set_position);

	// Note, for transform some feeds may override what the user sets (such as ARKit)
	ClassRegistry::bind_method(D_METHOD("get_transform"), &CameraFeed::get_transform);
	ClassRegistry::bind_method(D_METHOD("set_transform", "transform"), &CameraFeed::set_transform);

	ClassRegistry::bind_method(D_METHOD("set_rgb_image", "rgb_image"), &CameraFeed::set_rgb_image);
	ClassRegistry::bind_method(D_METHOD("set_ycbcr_image", "ycbcr_image"), &CameraFeed::set_ycbcr_image);
	ClassRegistry::bind_method(D_METHOD("set_ycbcr_images", "y_image", "cbcr_image"), &CameraFeed::set_ycbcr_images);
	ClassRegistry::bind_method(D_METHOD("set_external", "width", "height"), &CameraFeed::set_external);
	ClassRegistry::bind_method(D_METHOD("get_texture_tex_id", "feed_image_type"), &CameraFeed::get_texture_tex_id);

	ClassRegistry::bind_method(D_METHOD("get_datatype"), &CameraFeed::get_datatype);

	ClassRegistry::bind_method(D_METHOD("get_formats"), &CameraFeed::get_formats);
	ClassRegistry::bind_method(D_METHOD("set_format", "index", "parameters"), &CameraFeed::set_format);

	ORBLIT_VIRTUAL_BIND(_activate_feed);
	ORBLIT_VIRTUAL_BIND(_deactivate_feed);
	ORBLIT_VIRTUAL_BIND(_set_format, "index", "parameters");
	ORBLIT_VIRTUAL_BIND(_get_formats);

	ADD_SIGNAL(MethodInfo("frame_changed"));
	ADD_SIGNAL(MethodInfo("format_changed"));

	ADD_GROUP("Feed", "feed_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "feed_is_active"), "set_active", "is_active");
	ADD_PROPERTY(PropertyInfo(Variant::TRANSFORM2D, "feed_transform"), "set_transform", "get_transform");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "formats"), "", "get_formats");

	BIND_ENUM_VALUE(FEED_NOIMAGE);
	BIND_ENUM_VALUE(FEED_RGB);
	BIND_ENUM_VALUE(FEED_YCBCR);
	BIND_ENUM_VALUE(FEED_YCBCR_SEP);
	BIND_ENUM_VALUE(FEED_EXTERNAL);

	BIND_ENUM_VALUE(FEED_UNSPECIFIED);
	BIND_ENUM_VALUE(FEED_FRONT);
	BIND_ENUM_VALUE(FEED_BACK);
}

int CameraFeed::get_id() const {
	return id;
}

bool CameraFeed::is_active() const {
	return active;
}

void CameraFeed::set_active(bool in_is_active) {
	if (in_is_active == active) {
		// all good
	} else if (in_is_active) {
		// attempt to activate this feed
		if (activate_feed()) {
			active = true;
		}
	} else {
		// just deactivate it
		deactivate_feed();
		active = false;
	}
}

String CameraFeed::get_name() const {
	return name;
}

void CameraFeed::set_name(String in_name_arg) {
	name = in_name_arg;
}

int CameraFeed::get_base_width() const {
	return base_width;
}

int CameraFeed::get_base_height() const {
	return base_height;
}

CameraFeed::FeedDataType CameraFeed::get_datatype() const {
	return datatype;
}

CameraFeed::FeedPosition CameraFeed::get_position() const {
	return position;
}

void CameraFeed::set_position(CameraFeed::FeedPosition in_position) {
	position = in_position;
}

Transform2D CameraFeed::get_transform() const {
	return transform;
}

void CameraFeed::set_transform(const Transform2D &in_transform) {
	transform = in_transform;
}

RID CameraFeed::get_texture(CameraSystem::FeedImage in_which) {
	return texture[in_which];
}

uint64_t CameraFeed::get_texture_tex_id(CameraSystem::FeedImage in_which) {
	return RenderingSystem::get_singleton()->texture_get_native_handle(texture[in_which]);
}

CameraFeed::CameraFeed() {
	// initialize our feed
	id = CameraSystem::get_singleton()->get_free_id();
	base_width = 0;
	base_height = 0;
	name = "???";
	active = false;
	datatype = CameraFeed::FEED_RGB;
	position = CameraFeed::FEED_UNSPECIFIED;
	transform = Transform2D(1.0, 0.0, 0.0, -1.0, 0.0, 1.0);
	texture[CameraSystem::FEED_Y_IMAGE] = RenderingSystem::get_singleton()->texture_2d_placeholder_create();
	texture[CameraSystem::FEED_CBCR_IMAGE] = RenderingSystem::get_singleton()->texture_2d_placeholder_create();
}

CameraFeed::CameraFeed(String in_name_arg, FeedPosition in_position) {
	// initialize our feed
	id = CameraSystem::get_singleton()->get_free_id();
	base_width = 0;
	base_height = 0;
	name = in_name_arg;
	active = false;
	datatype = CameraFeed::FEED_NOIMAGE;
	position = in_position;
	transform = Transform2D(1.0, 0.0, 0.0, -1.0, 0.0, 1.0);
	texture[CameraSystem::FEED_Y_IMAGE] = RenderingSystem::get_singleton()->texture_2d_placeholder_create();
	texture[CameraSystem::FEED_CBCR_IMAGE] = RenderingSystem::get_singleton()->texture_2d_placeholder_create();
}

CameraFeed::~CameraFeed() {
	// Free our textures
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	RenderingSystem::get_singleton()->free_rid(texture[CameraSystem::FEED_Y_IMAGE]);
	RenderingSystem::get_singleton()->free_rid(texture[CameraSystem::FEED_CBCR_IMAGE]);
}

void CameraFeed::set_rgb_image(const Ref<Image> &in_rgb_img) {
	RETURN_IF(in_rgb_img.is_null());
	if (active) {
		int new_width = in_rgb_img->get_width();
		int new_height = in_rgb_img->get_height();

		if (datatype != CameraFeed::FEED_RGB || (base_width != new_width) || (base_height != new_height)) {
			base_width = new_width;
			base_height = new_height;

			RID new_texture = RenderingSystem::get_singleton()->texture_2d_create(in_rgb_img);
			RenderingSystem::get_singleton()->texture_replace(texture[CameraSystem::FEED_RGBA_IMAGE], new_texture);

			// `format_changed` signal is deferred to ensure:
			// - They are emitted on Orblit's main thread.
			// - Both datatype and frame size are updated before the emission.
			call_deferred("emit_signal", format_changed_signal_name);
		} else {
			RenderingSystem::get_singleton()->texture_2d_update(texture[CameraSystem::FEED_RGBA_IMAGE], in_rgb_img);
		}

		datatype = CameraFeed::FEED_RGB;
		// Most of the time the pixel data of camera devices comes from threads outside Orblit.
		// Defer `frame_changed` signals to ensure they are emitted on Orblit's main thread.
		call_deferred("emit_signal", frame_changed_signal_name);
	}
}

void CameraFeed::set_ycbcr_image(const Ref<Image> &in_ycbcr_img) {
	RETURN_IF(in_ycbcr_img.is_null());
	if (active) {
		int new_width = in_ycbcr_img->get_width();
		int new_height = in_ycbcr_img->get_height();

		if (datatype != CameraFeed::FEED_YCBCR || (base_width != new_width) || (base_height != new_height)) {
			base_width = new_width;
			base_height = new_height;

			RID new_texture = RenderingSystem::get_singleton()->texture_2d_create(in_ycbcr_img);
			RenderingSystem::get_singleton()->texture_replace(texture[CameraSystem::FEED_YCBCR_IMAGE], new_texture);

			// `format_changed` signal is deferred to ensure:
			// - They are emitted on Orblit's main thread.
			// - Both datatype and frame size are updated before the emission.
			call_deferred("emit_signal", format_changed_signal_name);
		} else {
			RenderingSystem::get_singleton()->texture_2d_update(texture[CameraSystem::FEED_YCBCR_IMAGE], in_ycbcr_img);
		}

		datatype = CameraFeed::FEED_YCBCR;
		// Most of the time the pixel data of camera devices comes from threads outside Orblit.
		// Defer `frame_changed` signals to ensure they are emitted on Orblit's main thread.
		call_deferred("emit_signal", frame_changed_signal_name);
	}
}

void CameraFeed::set_ycbcr_images(const Ref<Image> &in_y_img, const Ref<Image> &in_cbcr_img) {
	RETURN_IF(in_y_img.is_null());
	RETURN_IF(in_cbcr_img.is_null());
	if (active) {
		///@TODO investigate whether we can use plugins/misc/yuv2rgb.h here to convert our YUV data to RGB, our shader approach is potentially faster though..
		// Wondering about including that into multiple projects, may cause issues.
		// That said, if we convert to RGB, we could enable using texture resources again...

		int new_y_width = in_y_img->get_width();
		int new_y_height = in_y_img->get_height();

		if (datatype != CameraFeed::FEED_YCBCR_SEP || (base_width != new_y_width) || (base_height != new_y_height)) {
			base_width = new_y_width;
			base_height = new_y_height;
			{
				RID new_texture = RenderingSystem::get_singleton()->texture_2d_create(in_y_img);
				RenderingSystem::get_singleton()->texture_replace(texture[CameraSystem::FEED_Y_IMAGE], new_texture);
			}
			{
				RID new_texture = RenderingSystem::get_singleton()->texture_2d_create(in_cbcr_img);
				RenderingSystem::get_singleton()->texture_replace(texture[CameraSystem::FEED_CBCR_IMAGE], new_texture);
			}

			// `format_changed` signal is deferred to ensure:
			// - They are emitted on Orblit's main thread.
			// - Both datatype and frame size are updated before the emission.
			call_deferred("emit_signal", format_changed_signal_name);
		} else {
			RenderingSystem::get_singleton()->texture_2d_update(texture[CameraSystem::FEED_Y_IMAGE], in_y_img);
			RenderingSystem::get_singleton()->texture_2d_update(texture[CameraSystem::FEED_CBCR_IMAGE], in_cbcr_img);
		}

		datatype = CameraFeed::FEED_YCBCR_SEP;
		// Most of the time the pixel data of camera devices comes from threads outside Orblit.
		// Defer `frame_changed` signals to ensure they are emitted on Orblit's main thread.
		call_deferred("emit_signal", frame_changed_signal_name);
	}
}

void CameraFeed::set_external(int in_width_arg, int in_height_arg) {
	if (datatype != CameraFeed::FEED_EXTERNAL || (base_width != in_width_arg) || (base_height != in_height_arg)) {
		base_width = in_width_arg;
		base_height = in_height_arg;

		RID new_texture = RenderingSystem::get_singleton()->texture_external_create(in_width_arg, in_height_arg, 0);
		RenderingSystem::get_singleton()->texture_replace(texture[CameraSystem::FEED_YCBCR_IMAGE], new_texture);

		// `format_changed` signal is deferred to ensure:
		// - They are emitted on Orblit's main thread.
		// - Both datatype and frame size are updated before the emission.
		call_deferred("emit_signal", format_changed_signal_name);
	}

	datatype = CameraFeed::FEED_EXTERNAL;
	// Most of the time the pixel data of camera devices comes from threads outside Orblit.
	// Defer `frame_changed` signals to ensure they are emitted on Orblit's main thread.
	call_deferred("emit_signal", frame_changed_signal_name);
}

bool CameraFeed::activate_feed() {
	bool ret = true;
	ORBLIT_VIRTUAL_CALL(_activate_feed, ret);
	return ret;
}

void CameraFeed::deactivate_feed() {
	ORBLIT_VIRTUAL_CALL(_deactivate_feed);
}

bool CameraFeed::set_format(int in_index, const Dictionary &in_parameters) {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_set_format, in_index, in_parameters, ret);
	return ret;
}

Array CameraFeed::get_formats() const {
	Array ret;
	ORBLIT_VIRTUAL_CALL(_get_formats, ret);
	return ret;
}

CameraFeed::FeedFormat CameraFeed::get_format() const {
	FeedFormat feed_format = {};
	return feed_format;
}
