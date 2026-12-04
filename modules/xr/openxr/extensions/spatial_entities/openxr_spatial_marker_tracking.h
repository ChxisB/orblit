/**************************************************************************/
/*  openxr_spatial_marker_tracking.h                                      */

#pragma once

#include "../openxr_extension_wrapper.h"
#include "../openxr_future_extension.h"
#include "openxr_spatial_entities.h"
#include "openxr_spatial_entity_extension.h"

// QrCode marker tracking capability configuration
class OpenXRSpatialCapabilityConfigurationQrCode : public OpenXRSpatialCapabilityConfigurationBaseHeader {
	ORBLIT_CLASS(OpenXRSpatialCapabilityConfigurationQrCode, OpenXRSpatialCapabilityConfigurationBaseHeader);

public:
	virtual bool has_valid_configuration() const override;
	virtual XrSpatialCapabilityConfigurationBaseHeaderEXT *get_configuration() override;

	Vector<XrSpatialComponentTypeEXT> get_enabled_components() const { return enabled_components; }

protected:
	static void register_members();

private:
	Vector<XrSpatialComponentTypeEXT> enabled_components;
	XrSpatialCapabilityConfigurationQrCodeEXT marker_config = { XR_TYPE_SPATIAL_CAPABILITY_CONFIGURATION_QR_CODE_EXT, nullptr, XR_SPATIAL_CAPABILITY_MARKER_TRACKING_QR_CODE_EXT, 0, nullptr };

	PackedInt64Array _get_enabled_components() const;
};

// Micro QrCode marker tracking capability configuration
class OpenXRSpatialCapabilityConfigurationMicroQrCode : public OpenXRSpatialCapabilityConfigurationBaseHeader {
	ORBLIT_CLASS(OpenXRSpatialCapabilityConfigurationMicroQrCode, OpenXRSpatialCapabilityConfigurationBaseHeader);

public:
	virtual bool has_valid_configuration() const override;
	virtual XrSpatialCapabilityConfigurationBaseHeaderEXT *get_configuration() override;

	Vector<XrSpatialComponentTypeEXT> get_enabled_components() const { return enabled_components; }

protected:
	static void register_members();

private:
	Vector<XrSpatialComponentTypeEXT> enabled_components;
	XrSpatialCapabilityConfigurationMicroQrCodeEXT marker_config = { XR_TYPE_SPATIAL_CAPABILITY_CONFIGURATION_MICRO_QR_CODE_EXT, nullptr, XR_SPATIAL_CAPABILITY_MARKER_TRACKING_MICRO_QR_CODE_EXT, 0, nullptr };

	PackedInt64Array _get_enabled_components() const;
};

// ArUco marker tracking capability configuration
class OpenXRSpatialCapabilityConfigurationAruco : public OpenXRSpatialCapabilityConfigurationBaseHeader {
	ORBLIT_CLASS(OpenXRSpatialCapabilityConfigurationAruco, OpenXRSpatialCapabilityConfigurationBaseHeader);

public:
	enum ArucoDict {
		ARUCO_DICT_4X4_50 = XR_SPATIAL_MARKER_ARUCO_DICT_4X4_50_EXT,
		ARUCO_DICT_4X4_100 = XR_SPATIAL_MARKER_ARUCO_DICT_4X4_100_EXT,
		ARUCO_DICT_4X4_250 = XR_SPATIAL_MARKER_ARUCO_DICT_4X4_250_EXT,
		ARUCO_DICT_4X4_1000 = XR_SPATIAL_MARKER_ARUCO_DICT_4X4_1000_EXT,
		ARUCO_DICT_5X5_50 = XR_SPATIAL_MARKER_ARUCO_DICT_5X5_50_EXT,
		ARUCO_DICT_5X5_100 = XR_SPATIAL_MARKER_ARUCO_DICT_5X5_100_EXT,
		ARUCO_DICT_5X5_250 = XR_SPATIAL_MARKER_ARUCO_DICT_5X5_250_EXT,
		ARUCO_DICT_5X5_1000 = XR_SPATIAL_MARKER_ARUCO_DICT_5X5_1000_EXT,
		ARUCO_DICT_6X6_50 = XR_SPATIAL_MARKER_ARUCO_DICT_6X6_50_EXT,
		ARUCO_DICT_6X6_100 = XR_SPATIAL_MARKER_ARUCO_DICT_6X6_100_EXT,
		ARUCO_DICT_6X6_250 = XR_SPATIAL_MARKER_ARUCO_DICT_6X6_250_EXT,
		ARUCO_DICT_6X6_1000 = XR_SPATIAL_MARKER_ARUCO_DICT_6X6_1000_EXT,
		ARUCO_DICT_7X7_50 = XR_SPATIAL_MARKER_ARUCO_DICT_7X7_50_EXT,
		ARUCO_DICT_7X7_100 = XR_SPATIAL_MARKER_ARUCO_DICT_7X7_100_EXT,
		ARUCO_DICT_7X7_250 = XR_SPATIAL_MARKER_ARUCO_DICT_7X7_250_EXT,
		ARUCO_DICT_7X7_1000 = XR_SPATIAL_MARKER_ARUCO_DICT_7X7_1000_EXT,
	};

	OpenXRSpatialCapabilityConfigurationAruco();
	virtual ~OpenXRSpatialCapabilityConfigurationAruco() override;

	virtual bool has_valid_configuration() const override;
	virtual XrSpatialCapabilityConfigurationBaseHeaderEXT *get_configuration() override;

	void set_aruco_dict(XrSpatialMarkerArucoDictEXT in_dict_arg);
	XrSpatialMarkerArucoDictEXT get_aruco_dict() const;

	Vector<XrSpatialComponentTypeEXT> get_enabled_components() const { return enabled_components; }

protected:
	static void register_members();

private:
	Vector<XrSpatialComponentTypeEXT> enabled_components;
	XrSpatialCapabilityConfigurationArucoMarkerEXT marker_config = { XR_TYPE_SPATIAL_CAPABILITY_CONFIGURATION_ARUCO_MARKER_EXT, nullptr, XR_SPATIAL_CAPABILITY_MARKER_TRACKING_ARUCO_MARKER_EXT, 0, nullptr, XR_SPATIAL_MARKER_ARUCO_DICT_7X7_1000_EXT };

	PackedInt64Array _get_enabled_components() const;

	void _set_aruco_dict(ArucoDict in_dict_arg);
	ArucoDict _get_aruco_dict() const;
};

DECLARE_VARIANT_ENUM(OpenXRSpatialCapabilityConfigurationAruco::ArucoDict);

// April tag marker tracking capability configuration
class OpenXRSpatialCapabilityConfigurationAprilTag : public OpenXRSpatialCapabilityConfigurationBaseHeader {
	ORBLIT_CLASS(OpenXRSpatialCapabilityConfigurationAprilTag, OpenXRSpatialCapabilityConfigurationBaseHeader);

public:
	enum AprilTagDict {
		APRIL_TAG_DICT_16H5 = XR_SPATIAL_MARKER_APRIL_TAG_DICT_16H5_EXT,
		APRIL_TAG_DICT_25H9 = XR_SPATIAL_MARKER_APRIL_TAG_DICT_25H9_EXT,
		APRIL_TAG_DICT_36H10 = XR_SPATIAL_MARKER_APRIL_TAG_DICT_36H10_EXT,
		APRIL_TAG_DICT_36H11 = XR_SPATIAL_MARKER_APRIL_TAG_DICT_36H11_EXT,
	};

	OpenXRSpatialCapabilityConfigurationAprilTag();
	virtual ~OpenXRSpatialCapabilityConfigurationAprilTag() override;

	virtual bool has_valid_configuration() const override;
	virtual XrSpatialCapabilityConfigurationBaseHeaderEXT *get_configuration() override;

	void set_april_dict(XrSpatialMarkerAprilTagDictEXT in_dict_arg);
	XrSpatialMarkerAprilTagDictEXT get_april_dict() const;

	Vector<XrSpatialComponentTypeEXT> get_enabled_components() const { return enabled_components; }

protected:
	static void register_members();

private:
	Vector<XrSpatialComponentTypeEXT> enabled_components;
	XrSpatialCapabilityConfigurationAprilTagEXT marker_config = { XR_TYPE_SPATIAL_CAPABILITY_CONFIGURATION_APRIL_TAG_EXT, nullptr, XR_SPATIAL_CAPABILITY_MARKER_TRACKING_APRIL_TAG_EXT, 0, nullptr, XR_SPATIAL_MARKER_APRIL_TAG_DICT_36H11_EXT };

	PackedInt64Array _get_enabled_components() const;

	void _set_april_dict(AprilTagDict in_dict_arg);
	AprilTagDict _get_april_dict() const;
};

DECLARE_VARIANT_ENUM(OpenXRSpatialCapabilityConfigurationAprilTag::AprilTagDict);

// Marker component data
class OpenXRSpatialComponentMarkerList : public OpenXRSpatialComponentData {
	ORBLIT_CLASS(OpenXRSpatialComponentMarkerList, OpenXRSpatialComponentData);

public:
	enum MarkerType {
		MARKER_TYPE_UNKNOWN,
		MARKER_TYPE_QRCODE,
		MARKER_TYPE_MICRO_QRCODE,
		MARKER_TYPE_ARUCO,
		MARKER_TYPE_APRIL_TAG,
		MARKER_TYPE_MAX
	};

	virtual void set_capacity(uint32_t in_capacity) override;
	virtual XrSpatialComponentTypeEXT get_component_type() const override;
	virtual void *get_structure_data(void *in_next) override;

	MarkerType get_marker_type(int64_t in_index) const;
	uint32_t get_marker_id(int64_t in_index) const;
	XrSpatialBufferIdEXT get_marker_buffer_id(int64_t in_index) const;
	Variant get_marker_data(RID in_snapshot, int64_t in_index) const;

protected:
	static void register_members();

private:
	Vector<XrSpatialMarkerDataEXT> marker_data;

	XrSpatialComponentMarkerListEXT marker_list = { XR_TYPE_SPATIAL_COMPONENT_MARKER_LIST_EXT, nullptr, 0, nullptr };
};

DECLARE_VARIANT_ENUM(OpenXRSpatialComponentMarkerList::MarkerType);

// Marker tracker
class OpenXRMarkerTracker : public OpenXRSpatialEntityTracker {
	ORBLIT_CLASS(OpenXRMarkerTracker, OpenXRSpatialEntityTracker);

public:
	void set_bounds_size(const Vector2 &in_bounds_size);
	Vector2 get_bounds_size() const;

	void set_marker_type(OpenXRSpatialComponentMarkerList::MarkerType in_marker_type);
	OpenXRSpatialComponentMarkerList::MarkerType get_marker_type() const;

	void set_marker_id(uint32_t in_id_arg);
	uint32_t get_marker_id() const;

	XrSpatialBufferIdEXT get_marker_buffer_id() { return marker_buffer_id; }

	void set_marker_data_with_buffer_id(const Variant &in_data_arg, XrSpatialBufferIdEXT in_buffer_id);
	void set_marker_data(const Variant &in_data_arg);
	Variant get_marker_data() const;

protected:
	static void register_members();

private:
	Vector2 bounds_size;

	OpenXRSpatialComponentMarkerList::MarkerType marker_type = OpenXRSpatialComponentMarkerList::MarkerType::MARKER_TYPE_UNKNOWN;
	uint32_t marker_id = 0;
	XrSpatialBufferIdEXT marker_buffer_id = XR_NULL_SPATIAL_BUFFER_ID_EXT;
	Variant marker_data;
};

// Marker tracking logic
class OpenXRSpatialMarkerTrackingCapability : public OpenXRExtensionWrapper {
	ORBLIT_CLASS(OpenXRSpatialMarkerTrackingCapability, OpenXRExtensionWrapper);

protected:
	static void register_members();

public:
	enum MarkerTypeFlags {
		MARKER_QR_CODE = 1,
		MARKER_MICRO_QR_CODE = 2,
		MARKER_ARUCO = 4,
		MARKER_APRIL_TAG = 8,
	};

	static OpenXRSpatialMarkerTrackingCapability *get_singleton();

	OpenXRSpatialMarkerTrackingCapability();
	virtual ~OpenXRSpatialMarkerTrackingCapability() override;

	virtual HashMap<String, bool *> get_requested_extensions(XrVersion in_version_arg) override;

	virtual void on_session_created(const XrSession in_session_arg) override;
	virtual void on_session_destroyed() override;

	virtual void on_process() override;

	Ref<OpenXRFutureResult> start_entity_discovery(RID in_spatial_context, TypedArray<OpenXRSpatialComponentData> in_component_data, Ref<OpenXRStructureBase> in_next_snapshot_create = nullptr, Ref<OpenXRStructureBase> in_next_snapshot_query = nullptr, const Callable &in_user_callback = Callable());
	void do_entity_update(RID in_spatial_context, TypedArray<OpenXRSpatialComponentData> in_component_data, Ref<OpenXRStructureBase> in_next_snapshot_create = nullptr, Ref<OpenXRStructureBase> in_next_snapshot_query = nullptr);

	bool is_qrcode_supported();
	bool is_micro_qrcode_supported();
	bool is_aruco_supported();
	bool is_april_tag_supported();

	OpenXRSpatialEntityExtension::TrackingState get_built_in_tracking_state() { return builtin_tracking_state; }
	bool start_built_in_tracking(BitField<MarkerTypeFlags> in_marker_types);
	void stop_built_in_tracking(bool in_clear_trackers = true);

private:
	static OpenXRSpatialMarkerTrackingCapability *singleton;
	bool spatial_marker_tracking_ext = false;

	OpenXRSpatialEntityExtension::TrackingState builtin_tracking_state = OpenXRSpatialEntityExtension::TrackingState::TRACKING_NOT_ACTIVE;
	Ref<OpenXRFutureResult> built_in_future;
	RID spatial_context;

	bool need_discovery = false;
	int discovery_cooldown = 0;
	Ref<OpenXRFutureResult> discovery_query_result;
	TypedArray<OpenXRSpatialComponentData> marker_discovery_component_data;
	TypedArray<OpenXRSpatialComponentData> marker_update_component_data;

	Ref<OpenXRSpatialCapabilityConfigurationQrCode> qrcode_configuration;
	Ref<OpenXRSpatialCapabilityConfigurationMicroQrCode> micro_qrcode_configuration;
	Ref<OpenXRSpatialCapabilityConfigurationAruco> aruco_configuration;
	Ref<OpenXRSpatialCapabilityConfigurationAprilTag> april_tag_configuration;

	// Discovery logic
	Ref<OpenXRFutureResult> _create_spatial_context(BitField<MarkerTypeFlags> in_marker_types);
	void _on_spatial_context_created(RID in_spatial_context);
	void _on_spatial_context_creation_failed(int in_xr_result, bool in_is_completion_failure);

	void _on_spatial_discovery_recommended(RID in_spatial_context);

	void _process_snapshot(RID in_snapshot, RID in_spatial_context, bool in_is_discovery, TypedArray<OpenXRSpatialComponentData> in_component_data, Ref<OpenXRStructureBase> in_next_snapshot_query, const Callable &in_user_callback = Callable());

	// Trackers; maps each Spatial Context RID to their marker entities and trackers
	HashMap<RID, HashMap<XrSpatialEntityIdEXT, Ref<OpenXRMarkerTracker>>> marker_trackers;
};

DECLARE_VARIANT_BITFIELD(OpenXRSpatialMarkerTrackingCapability::MarkerTypeFlags);
