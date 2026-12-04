/**************************************************************************/
/*  openxr_spatial_marker_tracking.cpp                                    */

#include "openxr_spatial_marker_tracking.h"

#include "../../openxr_api.h"
#include "openxr_spatial_entity_extension.h"

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "systems/xr/xr_system.h"

////////////////////////////////////////////////////////////////////////////
// OpenXRSpatialCapabilityConfigurationQrCode

void OpenXRSpatialCapabilityConfigurationQrCode::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_enabled_components"), &OpenXRSpatialCapabilityConfigurationQrCode::_get_enabled_components);
}

bool OpenXRSpatialCapabilityConfigurationQrCode::has_valid_configuration() const {
	OpenXRSpatialMarkerTrackingCapability *capability = OpenXRSpatialMarkerTrackingCapability::get_singleton();
	RETURN_VALUE_IF_NULL(capability, false);

	return capability->is_qrcode_supported();
}

XrSpatialCapabilityConfigurationBaseHeaderEXT *OpenXRSpatialCapabilityConfigurationQrCode::get_configuration() {
	OpenXRSpatialMarkerTrackingCapability *capability = OpenXRSpatialMarkerTrackingCapability::get_singleton();
	RETURN_VALUE_IF_NULL(capability, nullptr);

	if (capability->is_qrcode_supported()) {
		OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
		RETURN_VALUE_IF_NULL(se_extension, nullptr);

		// Guaranteed components:
		enabled_components.push_back(XR_SPATIAL_COMPONENT_TYPE_MARKER_EXT);
		enabled_components.push_back(XR_SPATIAL_COMPONENT_TYPE_BOUNDED_2D_EXT);

		// Set up our enabled components.
		marker_config.enabledComponentCount = enabled_components.size();
		marker_config.enabledComponents = enabled_components.ptr();

		// and return this.
		return (XrSpatialCapabilityConfigurationBaseHeaderEXT *)&marker_config;
	}

	return nullptr;
}

PackedInt64Array OpenXRSpatialCapabilityConfigurationQrCode::_get_enabled_components() const {
	PackedInt64Array components;

	for (const XrSpatialComponentTypeEXT &component_type : enabled_components) {
		components.push_back((int64_t)component_type);
	}

	return components;
}

////////////////////////////////////////////////////////////////////////////
// OpenXRSpatialCapabilityConfigurationMicroQrCode

void OpenXRSpatialCapabilityConfigurationMicroQrCode::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_enabled_components"), &OpenXRSpatialCapabilityConfigurationMicroQrCode::_get_enabled_components);
}

bool OpenXRSpatialCapabilityConfigurationMicroQrCode::has_valid_configuration() const {
	OpenXRSpatialMarkerTrackingCapability *capability = OpenXRSpatialMarkerTrackingCapability::get_singleton();
	RETURN_VALUE_IF_NULL(capability, false);

	return capability->is_micro_qrcode_supported();
}

XrSpatialCapabilityConfigurationBaseHeaderEXT *OpenXRSpatialCapabilityConfigurationMicroQrCode::get_configuration() {
	OpenXRSpatialMarkerTrackingCapability *capability = OpenXRSpatialMarkerTrackingCapability::get_singleton();
	RETURN_VALUE_IF_NULL(capability, nullptr);

	if (capability->is_micro_qrcode_supported()) {
		OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
		RETURN_VALUE_IF_NULL(se_extension, nullptr);

		// Guaranteed components:
		enabled_components.push_back(XR_SPATIAL_COMPONENT_TYPE_MARKER_EXT);
		enabled_components.push_back(XR_SPATIAL_COMPONENT_TYPE_BOUNDED_2D_EXT);

		// Set up our enabled components.
		marker_config.enabledComponentCount = enabled_components.size();
		marker_config.enabledComponents = enabled_components.ptr();

		// and return this.
		return (XrSpatialCapabilityConfigurationBaseHeaderEXT *)&marker_config;
	}

	return nullptr;
}

PackedInt64Array OpenXRSpatialCapabilityConfigurationMicroQrCode::_get_enabled_components() const {
	PackedInt64Array components;

	for (const XrSpatialComponentTypeEXT &component_type : enabled_components) {
		components.push_back((int64_t)component_type);
	}

	return components;
}

////////////////////////////////////////////////////////////////////////////
// OpenXRSpatialCapabilityConfigurationAruco

OpenXRSpatialCapabilityConfigurationAruco::OpenXRSpatialCapabilityConfigurationAruco() {
	int aruco_dict = GET_PROJECT_SETTING_CACHED(int, "xr/openxr/extensions/spatial_entity/marker_tracking/aruco_dict");
	set_aruco_dict((XrSpatialMarkerArucoDictEXT)(XR_SPATIAL_MARKER_ARUCO_DICT_4X4_50_EXT + aruco_dict));
}

OpenXRSpatialCapabilityConfigurationAruco::~OpenXRSpatialCapabilityConfigurationAruco() {
}

void OpenXRSpatialCapabilityConfigurationAruco::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_enabled_components"), &OpenXRSpatialCapabilityConfigurationAruco::_get_enabled_components);

	ClassRegistry::bind_method(D_METHOD("set_aruco_dict", "aruco_dict"), &OpenXRSpatialCapabilityConfigurationAruco::_set_aruco_dict);
	ClassRegistry::bind_method(D_METHOD("get_aruco_dict"), &OpenXRSpatialCapabilityConfigurationAruco::_get_aruco_dict);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "aruco_dict"), "set_aruco_dict", "get_aruco_dict");

	BIND_ENUM_VALUE(ARUCO_DICT_4X4_50);
	BIND_ENUM_VALUE(ARUCO_DICT_4X4_100);
	BIND_ENUM_VALUE(ARUCO_DICT_4X4_250);
	BIND_ENUM_VALUE(ARUCO_DICT_4X4_1000);
	BIND_ENUM_VALUE(ARUCO_DICT_5X5_50);
	BIND_ENUM_VALUE(ARUCO_DICT_5X5_100);
	BIND_ENUM_VALUE(ARUCO_DICT_5X5_250);
	BIND_ENUM_VALUE(ARUCO_DICT_5X5_1000);
	BIND_ENUM_VALUE(ARUCO_DICT_6X6_50);
	BIND_ENUM_VALUE(ARUCO_DICT_6X6_100);
	BIND_ENUM_VALUE(ARUCO_DICT_6X6_250);
	BIND_ENUM_VALUE(ARUCO_DICT_6X6_1000);
	BIND_ENUM_VALUE(ARUCO_DICT_7X7_50);
	BIND_ENUM_VALUE(ARUCO_DICT_7X7_100);
	BIND_ENUM_VALUE(ARUCO_DICT_7X7_250);
	BIND_ENUM_VALUE(ARUCO_DICT_7X7_1000);
}

bool OpenXRSpatialCapabilityConfigurationAruco::has_valid_configuration() const {
	OpenXRSpatialMarkerTrackingCapability *capability = OpenXRSpatialMarkerTrackingCapability::get_singleton();
	RETURN_VALUE_IF_NULL(capability, false);

	return capability->is_aruco_supported();
}

XrSpatialCapabilityConfigurationBaseHeaderEXT *OpenXRSpatialCapabilityConfigurationAruco::get_configuration() {
	OpenXRSpatialMarkerTrackingCapability *capability = OpenXRSpatialMarkerTrackingCapability::get_singleton();
	RETURN_VALUE_IF_NULL(capability, nullptr);

	if (capability->is_aruco_supported()) {
		OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
		RETURN_VALUE_IF_NULL(se_extension, nullptr);

		// Guaranteed components:
		enabled_components.push_back(XR_SPATIAL_COMPONENT_TYPE_MARKER_EXT);
		enabled_components.push_back(XR_SPATIAL_COMPONENT_TYPE_BOUNDED_2D_EXT);

		// Set up our enabled components.
		marker_config.enabledComponentCount = enabled_components.size();
		marker_config.enabledComponents = enabled_components.ptr();

		// and return this.
		return (XrSpatialCapabilityConfigurationBaseHeaderEXT *)&marker_config;
	}

	return nullptr;
}

void OpenXRSpatialCapabilityConfigurationAruco::set_aruco_dict(XrSpatialMarkerArucoDictEXT in_dict_arg) {
	marker_config.arUcoDict = in_dict_arg;
}

void OpenXRSpatialCapabilityConfigurationAruco::_set_aruco_dict(ArucoDict in_dict_arg) {
	set_aruco_dict((XrSpatialMarkerArucoDictEXT)in_dict_arg);
}

XrSpatialMarkerArucoDictEXT OpenXRSpatialCapabilityConfigurationAruco::get_aruco_dict() const {
	return marker_config.arUcoDict;
}

OpenXRSpatialCapabilityConfigurationAruco::ArucoDict OpenXRSpatialCapabilityConfigurationAruco::_get_aruco_dict() const {
	return (ArucoDict)get_aruco_dict();
}

PackedInt64Array OpenXRSpatialCapabilityConfigurationAruco::_get_enabled_components() const {
	PackedInt64Array components;

	for (const XrSpatialComponentTypeEXT &component_type : enabled_components) {
		components.push_back((int64_t)component_type);
	}

	return components;
}

////////////////////////////////////////////////////////////////////////////
// OpenXRSpatialCapabilityConfigurationAprilTag

OpenXRSpatialCapabilityConfigurationAprilTag::OpenXRSpatialCapabilityConfigurationAprilTag() {
	int april_tag_dict = GET_PROJECT_SETTING_CACHED(int, "xr/openxr/extensions/spatial_entity/marker_tracking/april_tag_dict");
	set_april_dict((XrSpatialMarkerAprilTagDictEXT)(XR_SPATIAL_MARKER_APRIL_TAG_DICT_16H5_EXT + april_tag_dict));
}

OpenXRSpatialCapabilityConfigurationAprilTag::~OpenXRSpatialCapabilityConfigurationAprilTag() {
}

void OpenXRSpatialCapabilityConfigurationAprilTag::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_enabled_components"), &OpenXRSpatialCapabilityConfigurationAprilTag::_get_enabled_components);

	ClassRegistry::bind_method(D_METHOD("set_april_dict", "april_dict"), &OpenXRSpatialCapabilityConfigurationAprilTag::_set_april_dict);
	ClassRegistry::bind_method(D_METHOD("get_april_dict"), &OpenXRSpatialCapabilityConfigurationAprilTag::_get_april_dict);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "april_dict"), "set_april_dict", "get_april_dict");

	BIND_ENUM_VALUE(APRIL_TAG_DICT_16H5);
	BIND_ENUM_VALUE(APRIL_TAG_DICT_25H9);
	BIND_ENUM_VALUE(APRIL_TAG_DICT_36H10);
	BIND_ENUM_VALUE(APRIL_TAG_DICT_36H11);
}

bool OpenXRSpatialCapabilityConfigurationAprilTag::has_valid_configuration() const {
	OpenXRSpatialMarkerTrackingCapability *capability = OpenXRSpatialMarkerTrackingCapability::get_singleton();
	RETURN_VALUE_IF_NULL(capability, false);

	return capability->is_april_tag_supported();
}

XrSpatialCapabilityConfigurationBaseHeaderEXT *OpenXRSpatialCapabilityConfigurationAprilTag::get_configuration() {
	OpenXRSpatialMarkerTrackingCapability *capability = OpenXRSpatialMarkerTrackingCapability::get_singleton();
	RETURN_VALUE_IF_NULL(capability, nullptr);

	if (capability->is_april_tag_supported()) {
		OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
		RETURN_VALUE_IF_NULL(se_extension, nullptr);

		// Guaranteed components:
		enabled_components.push_back(XR_SPATIAL_COMPONENT_TYPE_MARKER_EXT);
		enabled_components.push_back(XR_SPATIAL_COMPONENT_TYPE_BOUNDED_2D_EXT);

		// Set up our enabled components.
		marker_config.enabledComponentCount = enabled_components.size();
		marker_config.enabledComponents = enabled_components.ptr();

		// and return this.
		return (XrSpatialCapabilityConfigurationBaseHeaderEXT *)&marker_config;
	}

	return nullptr;
}

void OpenXRSpatialCapabilityConfigurationAprilTag::set_april_dict(XrSpatialMarkerAprilTagDictEXT in_dict_arg) {
	marker_config.aprilDict = in_dict_arg;
}

void OpenXRSpatialCapabilityConfigurationAprilTag::_set_april_dict(AprilTagDict in_dict_arg) {
	set_april_dict((XrSpatialMarkerAprilTagDictEXT)in_dict_arg);
}

XrSpatialMarkerAprilTagDictEXT OpenXRSpatialCapabilityConfigurationAprilTag::get_april_dict() const {
	return marker_config.aprilDict;
}

OpenXRSpatialCapabilityConfigurationAprilTag::AprilTagDict OpenXRSpatialCapabilityConfigurationAprilTag::_get_april_dict() const {
	return (AprilTagDict)get_april_dict();
}

PackedInt64Array OpenXRSpatialCapabilityConfigurationAprilTag::_get_enabled_components() const {
	PackedInt64Array components;

	for (const XrSpatialComponentTypeEXT &component_type : enabled_components) {
		components.push_back((int64_t)component_type);
	}

	return components;
}

////////////////////////////////////////////////////////////////////////////
// OpenXRSpatialComponentMarkerList

void OpenXRSpatialComponentMarkerList::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_marker_type", "index"), &OpenXRSpatialComponentMarkerList::get_marker_type);
	ClassRegistry::bind_method(D_METHOD("get_marker_id", "index"), &OpenXRSpatialComponentMarkerList::get_marker_id);
	ClassRegistry::bind_method(D_METHOD("get_marker_data", "snapshot", "index"), &OpenXRSpatialComponentMarkerList::get_marker_data);

	BIND_ENUM_VALUE(MARKER_TYPE_UNKNOWN);
	BIND_ENUM_VALUE(MARKER_TYPE_QRCODE);
	BIND_ENUM_VALUE(MARKER_TYPE_MICRO_QRCODE);
	BIND_ENUM_VALUE(MARKER_TYPE_ARUCO);
	BIND_ENUM_VALUE(MARKER_TYPE_APRIL_TAG);
	BIND_ENUM_VALUE(MARKER_TYPE_MAX);
}

void OpenXRSpatialComponentMarkerList::set_capacity(uint32_t in_capacity) {
	marker_data.resize(in_capacity);

	marker_list.markerCount = uint32_t(marker_data.size());
	marker_list.markers = marker_data.ptrw();
}

XrSpatialComponentTypeEXT OpenXRSpatialComponentMarkerList::get_component_type() const {
	return XR_SPATIAL_COMPONENT_TYPE_MARKER_EXT;
}

void *OpenXRSpatialComponentMarkerList::get_structure_data(void *in_next) {
	marker_list.next = in_next;
	return &marker_list;
}

OpenXRSpatialComponentMarkerList::MarkerType OpenXRSpatialComponentMarkerList::get_marker_type(int64_t in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, marker_data.size(), MARKER_TYPE_UNKNOWN);

	// We can't simply cast these.
	// This may give us problems in the future if we get new types through vendor extensions.
	switch (marker_data[in_index].capability) {
		case XR_SPATIAL_CAPABILITY_MARKER_TRACKING_QR_CODE_EXT: {
			return MARKER_TYPE_QRCODE;
		} break;
		case XR_SPATIAL_CAPABILITY_MARKER_TRACKING_MICRO_QR_CODE_EXT: {
			return MARKER_TYPE_MICRO_QRCODE;
		} break;
		case XR_SPATIAL_CAPABILITY_MARKER_TRACKING_ARUCO_MARKER_EXT: {
			return MARKER_TYPE_ARUCO;
		} break;
		case XR_SPATIAL_CAPABILITY_MARKER_TRACKING_APRIL_TAG_EXT: {
			return MARKER_TYPE_APRIL_TAG;
		} break;
		default: {
			return MARKER_TYPE_UNKNOWN;
		} break;
	}
}

uint32_t OpenXRSpatialComponentMarkerList::get_marker_id(int64_t in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, marker_data.size(), 0);

	return marker_data[in_index].markerId;
}

XrSpatialBufferIdEXT OpenXRSpatialComponentMarkerList::get_marker_buffer_id(int64_t in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, marker_data.size(), XR_NULL_SPATIAL_BUFFER_ID_EXT);

	return marker_data[in_index].data.bufferId;
}

Variant OpenXRSpatialComponentMarkerList::get_marker_data(RID in_snapshot, int64_t in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, marker_data.size(), Variant());

	OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
	RETURN_VALUE_IF_NULL(se_extension, Variant());

	const XrSpatialBufferEXT &data = marker_data[in_index].data;
	switch (data.bufferType) {
		case XR_SPATIAL_BUFFER_TYPE_STRING_EXT: {
			return se_extension->get_string(in_snapshot, data.bufferId);
		} break;
		case XR_SPATIAL_BUFFER_TYPE_UINT8_EXT: {
			return se_extension->get_uint8_buffer(in_snapshot, data.bufferId);
		} break;
		default: {
			return Variant();
		} break;
	}
}

////////////////////////////////////////////////////////////////////////////
// OpenXRMarkerTracker

void OpenXRMarkerTracker::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_bounds_size", "bounds_size"), &OpenXRMarkerTracker::set_bounds_size);
	ClassRegistry::bind_method(D_METHOD("get_bounds_size"), &OpenXRMarkerTracker::get_bounds_size);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "bounds_size"), "set_bounds_size", "get_bounds_size");

	ClassRegistry::bind_method(D_METHOD("set_marker_type", "marker_type"), &OpenXRMarkerTracker::set_marker_type);
	ClassRegistry::bind_method(D_METHOD("get_marker_type"), &OpenXRMarkerTracker::get_marker_type);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "marker_type"), "set_marker_type", "get_marker_type");

	ClassRegistry::bind_method(D_METHOD("set_marker_id", "marker_id"), &OpenXRMarkerTracker::set_marker_id);
	ClassRegistry::bind_method(D_METHOD("get_marker_id"), &OpenXRMarkerTracker::get_marker_id);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "marker_id"), "set_marker_id", "get_marker_id");

	// As the type of marker data can vary, we can't make this a property.
	ClassRegistry::bind_method(D_METHOD("set_marker_data", "marker_data"), &OpenXRMarkerTracker::set_marker_data);
	ClassRegistry::bind_method(D_METHOD("get_marker_data"), &OpenXRMarkerTracker::get_marker_data);
}

void OpenXRMarkerTracker::set_bounds_size(const Vector2 &in_bounds_size) {
	bounds_size = in_bounds_size;
}

Vector2 OpenXRMarkerTracker::get_bounds_size() const {
	return bounds_size;
}

void OpenXRMarkerTracker::set_marker_type(OpenXRSpatialComponentMarkerList::MarkerType in_marker_type) {
	marker_type = in_marker_type;
}

OpenXRSpatialComponentMarkerList::MarkerType OpenXRMarkerTracker::get_marker_type() const {
	return marker_type;
}

void OpenXRMarkerTracker::set_marker_id(uint32_t in_id_arg) {
	marker_id = in_id_arg;
}

uint32_t OpenXRMarkerTracker::get_marker_id() const {
	return marker_id;
}

void OpenXRMarkerTracker::set_marker_data_with_buffer_id(const Variant &in_data_arg, XrSpatialBufferIdEXT in_buffer_id) {
	marker_data = in_data_arg;
	marker_buffer_id = in_buffer_id;
}

void OpenXRMarkerTracker::set_marker_data(const Variant &in_data_arg) {
	marker_data = in_data_arg;
	marker_buffer_id = XR_NULL_SPATIAL_BUFFER_ID_EXT;
}

Variant OpenXRMarkerTracker::get_marker_data() const {
	return marker_data;
}

////////////////////////////////////////////////////////////////////////////
// OpenXRSpatialMarkerTrackingCapability

OpenXRSpatialMarkerTrackingCapability *OpenXRSpatialMarkerTrackingCapability::singleton = nullptr;

OpenXRSpatialMarkerTrackingCapability *OpenXRSpatialMarkerTrackingCapability::get_singleton() {
	return singleton;
}

OpenXRSpatialMarkerTrackingCapability::OpenXRSpatialMarkerTrackingCapability() {
	singleton = this;
}

OpenXRSpatialMarkerTrackingCapability::~OpenXRSpatialMarkerTrackingCapability() {
	singleton = nullptr;
}

void OpenXRSpatialMarkerTrackingCapability::register_members() {
	ClassRegistry::bind_method(D_METHOD("is_qrcode_supported"), &OpenXRSpatialMarkerTrackingCapability::is_qrcode_supported);
	ClassRegistry::bind_method(D_METHOD("is_micro_qrcode_supported"), &OpenXRSpatialMarkerTrackingCapability::is_micro_qrcode_supported);
	ClassRegistry::bind_method(D_METHOD("is_aruco_supported"), &OpenXRSpatialMarkerTrackingCapability::is_aruco_supported);
	ClassRegistry::bind_method(D_METHOD("is_april_tag_supported"), &OpenXRSpatialMarkerTrackingCapability::is_april_tag_supported);

	ClassRegistry::bind_method(D_METHOD("start_entity_discovery", "spatial_context", "component_data", "next_snapshot_create", "next_snapshot_query", "user_callback"), &OpenXRSpatialMarkerTrackingCapability::start_entity_discovery, DEFVAL(Variant()), DEFVAL(Variant()), DEFVAL(Callable()));
	ClassRegistry::bind_method(D_METHOD("do_entity_update", "spatial_context", "component_data", "next_snapshot_create", "next_snapshot_query"), &OpenXRSpatialMarkerTrackingCapability::do_entity_update, DEFVAL(Variant()), DEFVAL(Variant()));

	ClassRegistry::bind_method(D_METHOD("get_built_in_tracking_state"), &OpenXRSpatialMarkerTrackingCapability::get_built_in_tracking_state);
	ClassRegistry::bind_method(D_METHOD("start_built_in_tracking", "marker_types"), &OpenXRSpatialMarkerTrackingCapability::start_built_in_tracking);
	ClassRegistry::bind_method(D_METHOD("stop_built_in_tracking", "clear_trackers"), &OpenXRSpatialMarkerTrackingCapability::stop_built_in_tracking, DEFVAL(true));

	BIND_FLAG_VALUE(MARKER_QR_CODE);
	BIND_FLAG_VALUE(MARKER_MICRO_QR_CODE);
	BIND_FLAG_VALUE(MARKER_ARUCO);
	BIND_FLAG_VALUE(MARKER_APRIL_TAG);
}

HashMap<String, bool *> OpenXRSpatialMarkerTrackingCapability::get_requested_extensions(XrVersion in_version_arg) {
	HashMap<String, bool *> request_extensions;

	if (GET_PROJECT_SETTING_CACHED(bool, "xr/openxr/extensions/spatial_entity/enabled") && GET_PROJECT_SETTING_CACHED(bool, "xr/openxr/extensions/spatial_entity/marker_tracking/enable")) {
		request_extensions[XR_EXT_SPATIAL_MARKER_TRACKING_EXTENSION_NAME] = &spatial_marker_tracking_ext;
	}

	return request_extensions;
}

void OpenXRSpatialMarkerTrackingCapability::on_session_created(const XrSession in_session_arg) {
	OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
	RETURN_IF_NULL(se_extension);

	if (!spatial_marker_tracking_ext) {
		return;
	}

	se_extension->connect(CACHED_NAME("spatial_discovery_recommended"), member_callable(this, &OpenXRSpatialMarkerTrackingCapability::_on_spatial_discovery_recommended));

	int marker_types = GET_PROJECT_SETTING_CACHED(int, "xr/openxr/extensions/spatial_entity/marker_tracking/enable_builtin_for_types");
	if (marker_types != 0) {
		// Start our builtin tracking system.
		start_built_in_tracking(marker_types);
	}
}

void OpenXRSpatialMarkerTrackingCapability::on_session_destroyed() {
	// Stop our built in tracking (if applicable), this will also clean up any markers previously detected.
	stop_built_in_tracking();

	// Free and unregister all our markers
	XRSystem *xr_system = XRSystem::get_singleton();
	RETURN_IF_NULL(xr_system);
	for (const KeyValue<RID, HashMap<XrSpatialEntityIdEXT, Ref<OpenXRMarkerTracker>>> &markers : marker_trackers) {
		for (const KeyValue<XrSpatialEntityIdEXT, Ref<OpenXRMarkerTracker>> &marker_tracker : markers.value) {
			xr_system->remove_tracker(marker_tracker.value);
		}
	}
	marker_trackers.clear();

	// Disconnect our discovery
	OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
	RETURN_IF_NULL(se_extension);

	if (se_extension->is_connected(CACHED_NAME("spatial_discovery_recommended"), member_callable(this, &OpenXRSpatialMarkerTrackingCapability::_on_spatial_discovery_recommended))) {
		se_extension->disconnect(CACHED_NAME("spatial_discovery_recommended"), member_callable(this, &OpenXRSpatialMarkerTrackingCapability::_on_spatial_discovery_recommended));
	}
}

void OpenXRSpatialMarkerTrackingCapability::on_process() {
	if (!spatial_context.is_valid()) {
		return;
	}

	// Protection against marker discovery happening too often.
	if (discovery_cooldown > 0) {
		discovery_cooldown--;
	}

	// Check if we need to start our discovery.
	if (need_discovery && discovery_cooldown == 0 && !discovery_query_result.is_valid()) {
		need_discovery = false;
		discovery_cooldown = 60; // Set our cooldown to 60 frames, it doesn't need to be an exact science.

		if (marker_discovery_component_data.is_empty()) {
			// We always need a query result data object, and it must be first
			Ref<OpenXRSpatialQueryResultData> query_result_data;
			query_result_data.instantiate();
			marker_discovery_component_data.push_back(query_result_data);

			// Add bounded2D.
			Ref<OpenXRSpatialComponentBounded2DList> bounded2d_list;
			bounded2d_list.instantiate();
			marker_discovery_component_data.push_back(bounded2d_list);

			// Marker data list.
			Ref<OpenXRSpatialComponentMarkerList> marker_list;
			marker_list.instantiate();
			marker_discovery_component_data.push_back(marker_list);
		}

		discovery_query_result = start_entity_discovery(spatial_context, marker_discovery_component_data);
	}

	if (marker_update_component_data.is_empty()) {
		// We always need a query result data object, and it must be first
		Ref<OpenXRSpatialQueryResultData> query_result_data;
		query_result_data.instantiate();
		marker_update_component_data.push_back(query_result_data);

		// Add bounded2D.
		Ref<OpenXRSpatialComponentBounded2DList> bounded2d_list;
		bounded2d_list.instantiate();
		marker_update_component_data.push_back(bounded2d_list);
	}

	do_entity_update(spatial_context, marker_update_component_data);
}

Ref<OpenXRFutureResult> OpenXRSpatialMarkerTrackingCapability::start_entity_discovery(RID in_spatial_context, TypedArray<OpenXRSpatialComponentData> in_component_data, Ref<OpenXRStructureBase> in_next_snapshot_create, Ref<OpenXRStructureBase> in_next_snapshot_query, const Callable &in_user_callback) {
	OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
	RETURN_VALUE_IF_NULL(se_extension, nullptr);
	return se_extension->discover_spatial_entities_with_component_data(in_spatial_context, in_component_data, in_next_snapshot_create, member_callable(this, &OpenXRSpatialMarkerTrackingCapability::_process_snapshot).bind(in_spatial_context, true, in_component_data, in_next_snapshot_query, in_user_callback));
}

void OpenXRSpatialMarkerTrackingCapability::do_entity_update(RID in_spatial_context, TypedArray<OpenXRSpatialComponentData> in_component_data, Ref<OpenXRStructureBase> in_next_snapshot_create, Ref<OpenXRStructureBase> in_next_snapshot_query) {
	if (marker_trackers.is_empty() || marker_trackers[in_spatial_context].is_empty()) {
		return;
	}

	// We have markers, do an update query to check for changed positions.

	OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
	RETURN_IF_NULL(se_extension);

	// The first should be OpenXRSpatialQueryResultData
	Ref<OpenXRSpatialQueryResultData> query_result_data = in_component_data[0];
	RETURN_IF_MSG(query_result_data.is_null(), "OpenXR: The first component must be of type OpenXRSpatialQueryResultData");

	// Skip OpenXRSpatialQueryResultData and copy the other component types
	LocalVector<XrSpatialComponentTypeEXT> component_types;
	component_types.resize(in_component_data.size() - 1);
	XrSpatialComponentTypeEXT *dst = component_types.ptr();
	for (unsigned int i = 0; i < component_types.size(); ++i) {
		Ref<OpenXRSpatialComponentData> ele = in_component_data[i + 1];
		dst[i] = ele->get_component_type();
	}

	// We want updates for all anchors
	thread_local LocalVector<RID> entities;
	HashMap<XrSpatialEntityIdEXT, Ref<OpenXRMarkerTracker>> &markers = marker_trackers[in_spatial_context];
	entities.resize(markers.size());
	RID *entity = entities.ptr();
	for (const KeyValue<XrSpatialEntityIdEXT, Ref<OpenXRMarkerTracker>> &e : markers) {
		*entity = e.value->get_entity();
		entity++;
	}

	// And we get our update snapshot, this is NOT async!
	RID snapshot = se_extension->update_spatial_entities(in_spatial_context, entities, component_types, in_next_snapshot_create);
	if (snapshot.is_valid()) {
		_process_snapshot(snapshot, in_spatial_context, false, in_component_data, in_next_snapshot_query);
	}
}

bool OpenXRSpatialMarkerTrackingCapability::is_qrcode_supported() {
	if (!spatial_marker_tracking_ext) {
		return false;
	}

	OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
	RETURN_VALUE_IF_NULL(se_extension, false);

	return se_extension->supports_capability(XR_SPATIAL_CAPABILITY_MARKER_TRACKING_QR_CODE_EXT);
}

bool OpenXRSpatialMarkerTrackingCapability::is_micro_qrcode_supported() {
	OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
	RETURN_VALUE_IF_NULL(se_extension, false);

	return se_extension->supports_capability(XR_SPATIAL_CAPABILITY_MARKER_TRACKING_MICRO_QR_CODE_EXT);
}

bool OpenXRSpatialMarkerTrackingCapability::is_aruco_supported() {
	OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
	RETURN_VALUE_IF_NULL(se_extension, false);

	return se_extension->supports_capability(XR_SPATIAL_CAPABILITY_MARKER_TRACKING_ARUCO_MARKER_EXT);
}

bool OpenXRSpatialMarkerTrackingCapability::is_april_tag_supported() {
	OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
	RETURN_VALUE_IF_NULL(se_extension, false);

	return se_extension->supports_capability(XR_SPATIAL_CAPABILITY_MARKER_TRACKING_APRIL_TAG_EXT);
}

bool OpenXRSpatialMarkerTrackingCapability::start_built_in_tracking(BitField<MarkerTypeFlags> in_marker_types) {
	RETURN_VALUE_IF(builtin_tracking_state > 0, false);

	builtin_tracking_state = OpenXRSpatialEntityExtension::TrackingState::TRACKING_SETTING_UP;

	// Start by creating our spatial context
	built_in_future = _create_spatial_context(in_marker_types);
	if (built_in_future.is_null()) {
		builtin_tracking_state = OpenXRSpatialEntityExtension::TrackingState::TRACKING_SETUP_FAILED;
		return false;
	}

	return true;
}

void OpenXRSpatialMarkerTrackingCapability::stop_built_in_tracking(bool in_clear_trackers) {
	// Reset our tracking state
	builtin_tracking_state = OpenXRSpatialEntityExtension::TrackingState::TRACKING_NOT_ACTIVE;

	// Cancel any discovery query
	if (discovery_query_result.is_valid()) {
		if (discovery_query_result->get_status() == OpenXRFutureResult::RESULT_RUNNING) {
			discovery_query_result->cancel_future();
		}

		discovery_query_result.unref();
	}

	// If we have our future object, clean it up.
	if (built_in_future.is_valid()) {
		if (built_in_future->get_status() == OpenXRFutureResult::RESULT_RUNNING) {
			built_in_future->cancel_future();
		}

		built_in_future.unref();
	}

	// If we have a spatial context, clean it up.
	if (spatial_context.is_valid()) {
		OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
		RETURN_IF_NULL(se_extension);

		if (in_clear_trackers && marker_trackers.has(spatial_context)) {
			XRSystem *xr_system = XRSystem::get_singleton();
			RETURN_IF_NULL(xr_system);

			// Free and unregister our markers
			HashMap<XrSpatialEntityIdEXT, Ref<OpenXRMarkerTracker>> &markers = marker_trackers[spatial_context];
			for (const KeyValue<XrSpatialEntityIdEXT, Ref<OpenXRMarkerTracker>> &marker : markers) {
				xr_system->remove_tracker(marker.value);
			}
			marker_trackers.erase(spatial_context);
		}

		se_extension->free_spatial_context(spatial_context);
		spatial_context = RID();
	}
}

////////////////////////////////////////////////////////////////////////////
// Discovery logic

Ref<OpenXRFutureResult> OpenXRSpatialMarkerTrackingCapability::_create_spatial_context(BitField<MarkerTypeFlags> in_marker_types) {
	OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
	RETURN_VALUE_IF_NULL(se_extension, nullptr);

	TypedArray<OpenXRSpatialCapabilityConfigurationBaseHeader> capability_configurations;

	// Create our configuration objects.
	if (is_qrcode_supported() && in_marker_types.has_flag(MARKER_QR_CODE)) {
		qrcode_configuration.instantiate();
		capability_configurations.push_back(qrcode_configuration);
	}

	if (is_micro_qrcode_supported() && in_marker_types.has_flag(MARKER_MICRO_QR_CODE)) {
		micro_qrcode_configuration.instantiate();
		capability_configurations.push_back(micro_qrcode_configuration);
	}

	if (is_aruco_supported() && in_marker_types.has_flag(MARKER_ARUCO)) {
		aruco_configuration.instantiate();
		capability_configurations.push_back(aruco_configuration);
	}

	if (is_april_tag_supported() && in_marker_types.has_flag(MARKER_APRIL_TAG)) {
		april_tag_configuration.instantiate();
		capability_configurations.push_back(april_tag_configuration);
	}

	if (capability_configurations.is_empty()) {
		print_verbose("OpenXR: There are no supported marker types. Marker tracking is not enabled.");
		return nullptr;
	}

	return se_extension->create_spatial_context(capability_configurations, nullptr, member_callable(this, &OpenXRSpatialMarkerTrackingCapability::_on_spatial_context_created), member_callable(this, &OpenXRSpatialMarkerTrackingCapability::_on_spatial_context_creation_failed));
}

void OpenXRSpatialMarkerTrackingCapability::_on_spatial_context_created(RID in_spatial_context) {
	builtin_tracking_state = OpenXRSpatialEntityExtension::TrackingState::TRACKING_ENABLED;
	spatial_context = in_spatial_context;
	need_discovery = true;

	// We don't need our future anymore.
	built_in_future.unref();
}

void OpenXRSpatialMarkerTrackingCapability::_on_spatial_context_creation_failed(int in_xr_result, bool in_is_completion_failure) {
	XrResult result = XrResult(in_xr_result);

	switch (result) {
		case XR_ERROR_PERMISSION_INSUFFICIENT:
			builtin_tracking_state = OpenXRSpatialEntityExtension::TrackingState::TRACKING_NO_PERMISSION;
			break;
		case XR_ERROR_SPATIAL_CAPABILITY_UNSUPPORTED_EXT:
			builtin_tracking_state = OpenXRSpatialEntityExtension::TrackingState::TRACKING_UNSUPPORTED_CAPABILITY;
			break;
		// We may wish to support additional error codes that are likely here.
		default:
			builtin_tracking_state = OpenXRSpatialEntityExtension::TrackingState::TRACKING_SETUP_FAILED;
			break;
	}

	// We don't need our future anymore.
	built_in_future.unref();
}

void OpenXRSpatialMarkerTrackingCapability::_on_spatial_discovery_recommended(RID in_spatial_context) {
	if (in_spatial_context == spatial_context) {
		// Trigger new discovery.
		need_discovery = true;
	}
}

void OpenXRSpatialMarkerTrackingCapability::_process_snapshot(RID in_snapshot, RID in_spatial_context, bool in_is_discovery, TypedArray<OpenXRSpatialComponentData> in_component_data, Ref<OpenXRStructureBase> in_next_snapshot_query, const Callable &in_user_callback) {
	if (in_user_callback.is_valid()) {
		in_user_callback.call(in_snapshot, false);
	}

	OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
	RETURN_IF_NULL(se_extension);
	XRSystem *xr_system = XRSystem::get_singleton();
	RETURN_IF_NULL(xr_system);
	OpenXRAPI *openxr_api = OpenXRAPI::get_singleton();
	RETURN_IF_NULL(openxr_api);

	// Make a copy of the markers we have right now, so we know which ones to clean up.
	HashMap<XrSpatialEntityIdEXT, Ref<OpenXRMarkerTracker>> &markers = marker_trackers[in_spatial_context];
	LocalVector<XrSpatialEntityIdEXT> current_markers;
	if (in_is_discovery) {
		current_markers.resize(markers.size());
		int m = 0;
		for (const KeyValue<XrSpatialEntityIdEXT, Ref<OpenXRMarkerTracker>> &marker : markers) {
			current_markers[m++] = marker.key;
		}
	}

	// The first must be OpenXRSpatialQueryResultData
	Ref<OpenXRSpatialQueryResultData> query_result_data = in_component_data.is_empty() ? Variant() : in_component_data[0];
	RETURN_IF(query_result_data.is_null());

	Ref<OpenXRSpatialComponentBounded2DList> bounded2d_list;
	Ref<OpenXRSpatialComponentMarkerList> marker_list;
	for (Ref<OpenXRSpatialComponentData> data : in_component_data) {
		switch (data->get_component_type()) {
			case XR_SPATIAL_COMPONENT_TYPE_BOUNDED_2D_EXT:
				bounded2d_list = data;
				break;
			case XR_SPATIAL_COMPONENT_TYPE_MARKER_EXT:
				marker_list = data;
				break;
			default:
				// Okay, maybe other data types are being queried that we don't know about
				break;
		}
	}

	// If discovering, we must be at least discovering markers, otherwise why are we here?
	RETURN_IF(in_is_discovery && marker_list.is_null());

	if (se_extension->query_snapshot(in_snapshot, in_component_data, in_next_snapshot_query)) {
		// Now loop through our data and update our markers.
		int64_t size = query_result_data->get_capacity();

		for (int64_t i = 0; i < size; i++) {
			XrSpatialEntityIdEXT entity_id = query_result_data->get_entity_id(i);
			XrSpatialEntityTrackingStateEXT entity_state = query_result_data->get_entity_state(i);

			// Erase it from our current markers (if we have it, else this is ignored).
			current_markers.erase(entity_id);

			if (entity_state == XR_SPATIAL_ENTITY_TRACKING_STATE_STOPPED_EXT) {
				// We should only get this status on update queries.
				// We'll remove the marker.
				if (markers.has(entity_id)) {
					Ref<OpenXRMarkerTracker> marker_tracker = markers[entity_id];

					marker_tracker->invalidate_pose(CACHED_NAME("default"));
					marker_tracker->set_spatial_tracking_state(XR_SPATIAL_ENTITY_TRACKING_STATE_STOPPED_EXT);

					// Remove it from our XRSystem.
					xr_system->remove_tracker(marker_tracker);

					// Remove it from our trackers.
					markers.erase(entity_id);
				}
			} else {
				// Process our entity.
				bool add_to_xr_system = false;
				Ref<OpenXRMarkerTracker> marker_tracker;

				if (markers.has(entity_id)) {
					// We know about this one already.
					marker_tracker = markers[entity_id];
				} else {
					// Create a new anchor.
					marker_tracker.instantiate();
					marker_tracker->set_spatial_context(in_spatial_context);
					marker_tracker->set_entity(se_extension->make_spatial_entity(se_extension->get_spatial_snapshot_context(in_snapshot), entity_id));
					markers[entity_id] = marker_tracker;

					add_to_xr_system = true;
				}

				// Handle component data.
				if (entity_state == XR_SPATIAL_ENTITY_TRACKING_STATE_PAUSED_EXT) {
					marker_tracker->invalidate_pose(CACHED_NAME("default"));
					marker_tracker->set_spatial_tracking_state(XR_SPATIAL_ENTITY_TRACKING_STATE_PAUSED_EXT);

					// No further component data will be valid in this state, we need to ignore it!
				} else if (entity_state == XR_SPATIAL_ENTITY_TRACKING_STATE_TRACKING_EXT) {
					marker_tracker->set_spatial_tracking_state(XR_SPATIAL_ENTITY_TRACKING_STATE_TRACKING_EXT);

					if (bounded2d_list.is_valid()) {
						Transform3D transform = bounded2d_list->get_center_pose(i);
						marker_tracker->set_pose(CACHED_NAME("default"), transform, Vector3(), Vector3());

						// Set bounds size.
						marker_tracker->set_bounds_size(bounded2d_list->get_size(i));
					}

					// Set marker data.
					if (marker_list.is_valid()) {
						marker_tracker->set_marker_type(marker_list->get_marker_type(i));
						marker_tracker->set_marker_id(marker_list->get_marker_id(i));

						// If the buffer id is the same, there is no new marker data.
						XrSpatialBufferIdEXT buffer_id = marker_list->get_marker_buffer_id(i);
						if (marker_tracker->get_marker_buffer_id() != buffer_id) {
							marker_tracker->set_marker_data_with_buffer_id(marker_list->get_marker_data(in_snapshot, i), buffer_id);
						}
					}
				}

				if (add_to_xr_system) {
					// Register with XR server.
					xr_system->add_tracker(marker_tracker);
				}
			}
		}

		if (in_is_discovery) {
			// Remove any markers that are no longer there...
			for (const XrSpatialEntityIdEXT &entity_id : current_markers) {
				if (markers.has(entity_id)) {
					Ref<OpenXRMarkerTracker> marker_tracker = markers[entity_id];

					// Just in case there are still references out there to this marker,
					// reset some stuff.
					marker_tracker->invalidate_pose(CACHED_NAME("default"));
					marker_tracker->set_spatial_tracking_state(XR_SPATIAL_ENTITY_TRACKING_STATE_STOPPED_EXT);

					// Remove it from our XRSystem.
					xr_system->remove_tracker(marker_tracker);

					// Remove it from our trackers.
					markers.erase(entity_id);
				}
			}
		}
	}

	if (in_user_callback.is_valid()) {
		in_user_callback.call(in_snapshot, true);
	}

	// Now that we're done, clean up our snapshot!
	se_extension->free_spatial_snapshot(in_snapshot);

	// And if this was our discovery snapshot, let's reset it.
	if (in_is_discovery && discovery_query_result.is_valid() && discovery_query_result->get_result_value() == in_snapshot) {
		discovery_query_result.unref();
	}
}
