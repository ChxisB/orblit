/**************************************************************************/
/*  openxr_spatial_entity_extension.h                                     */

#pragma once

#include "../../openxr_structure.h"
#include "../openxr_extension_wrapper.h"
#include "../openxr_future_extension.h"
#include "openxr_spatial_entities.h"

#include "core/containers/rid_owner.h"
#include "core/variant/typed_array.h"

// Spatial entity extension
class OpenXRSpatialEntityExtension : public OpenXRExtensionWrapper {
	ORBLIT_CLASS(OpenXRSpatialEntityExtension, OpenXRExtensionWrapper);

public:
	enum Capability {
		CAPABILITY_PLANE_TRACKING = XR_SPATIAL_CAPABILITY_PLANE_TRACKING_EXT,
		CAPABILITY_MARKER_TRACKING_QR_CODE = XR_SPATIAL_CAPABILITY_MARKER_TRACKING_QR_CODE_EXT,
		CAPABILITY_MARKER_TRACKING_MICRO_QR_CODE = XR_SPATIAL_CAPABILITY_MARKER_TRACKING_MICRO_QR_CODE_EXT,
		CAPABILITY_MARKER_TRACKING_ARUCO_MARKER = XR_SPATIAL_CAPABILITY_MARKER_TRACKING_ARUCO_MARKER_EXT,
		CAPABILITY_MARKER_TRACKING_APRIL_TAG = XR_SPATIAL_CAPABILITY_MARKER_TRACKING_APRIL_TAG_EXT,
		CAPABILITY_ANCHOR = XR_SPATIAL_CAPABILITY_ANCHOR_EXT,
	};

	enum ComponentType {
		COMPONENT_TYPE_BOUNDED_2D = XR_SPATIAL_COMPONENT_TYPE_BOUNDED_2D_EXT,
		COMPONENT_TYPE_BOUNDED_3D = XR_SPATIAL_COMPONENT_TYPE_BOUNDED_3D_EXT,
		COMPONENT_TYPE_PARENT = XR_SPATIAL_COMPONENT_TYPE_PARENT_EXT,
		COMPONENT_TYPE_MESH_3D = XR_SPATIAL_COMPONENT_TYPE_MESH_3D_EXT,
		COMPONENT_TYPE_PLANE_ALIGNMENT = XR_SPATIAL_COMPONENT_TYPE_PLANE_ALIGNMENT_EXT,
		COMPONENT_TYPE_MESH_2D = XR_SPATIAL_COMPONENT_TYPE_MESH_2D_EXT,
		COMPONENT_TYPE_POLYGON_2D = XR_SPATIAL_COMPONENT_TYPE_POLYGON_2D_EXT,
		COMPONENT_TYPE_PLANE_SEMANTIC_LABEL = XR_SPATIAL_COMPONENT_TYPE_PLANE_SEMANTIC_LABEL_EXT,
		COMPONENT_TYPE_MARKER = XR_SPATIAL_COMPONENT_TYPE_MARKER_EXT,
		COMPONENT_TYPE_ANCHOR = XR_SPATIAL_COMPONENT_TYPE_ANCHOR_EXT,
		COMPONENT_TYPE_PERSISTENCE = XR_SPATIAL_COMPONENT_TYPE_PERSISTENCE_EXT,
	};

	enum TrackingState {
		TRACKING_UNSUPPORTED_CAPABILITY = -3,
		TRACKING_NO_PERMISSION = -2,
		TRACKING_SETUP_FAILED = -1,
		TRACKING_NOT_ACTIVE = 0,
		TRACKING_SETTING_UP = 1,
		TRACKING_ENABLED = 2,
	};

	static OpenXRSpatialEntityExtension *get_singleton();

	OpenXRSpatialEntityExtension();
	virtual ~OpenXRSpatialEntityExtension() override;

	virtual HashMap<String, bool *> get_requested_extensions(XrVersion in_version_arg) override;

	virtual void on_instance_created(const XrInstance in_instance) override;
	virtual void on_instance_destroyed() override;
	virtual void on_session_destroyed() override;

	virtual bool on_event_polled(const XrEventDataBuffer &event) override;

	bool get_active() const;
	bool supports_capability(XrSpatialCapabilityEXT in_capability);
	bool supports_component_type(XrSpatialCapabilityEXT in_capability, XrSpatialComponentTypeEXT in_component_type);

	// Spatial contexts
	Ref<OpenXRFutureResult> create_spatial_context(const TypedArray<OpenXRSpatialCapabilityConfigurationBaseHeader> &in_capability_configurations, Ref<OpenXRStructureBase> in_next, const Callable &in_user_callback = Callable(), const Callable &in_failure_callback = Callable());
	bool get_spatial_context_ready(RID in_spatial_context) const;
	void free_spatial_context(RID in_spatial_context);
	XrSpatialContextEXT get_spatial_context_handle(RID in_spatial_context) const;

	// Discovery query
	Ref<OpenXRFutureResult> discover_spatial_entities_with_component_data(RID in_spatial_context, const TypedArray<OpenXRSpatialComponentData> &in_component_data, Ref<OpenXRStructureBase> in_next, const Callable &in_user_callback);
	Ref<OpenXRFutureResult> discover_spatial_entities(RID in_spatial_context, const Vector<XrSpatialComponentTypeEXT> &in_component_types, Ref<OpenXRStructureBase> in_next, const Callable &in_user_callback);

	// Update query
	RID update_spatial_entities(RID in_spatial_context, const LocalVector<RID> &in_entities, const LocalVector<XrSpatialComponentTypeEXT> &in_component_types, Ref<OpenXRStructureBase> in_next);

	// Snapshot data
	void free_spatial_snapshot(RID in_spatial_snapshot);
	XrSpatialSnapshotEXT get_spatial_snapshot_handle(RID in_spatial_snapshot) const;
	RID get_spatial_snapshot_context(RID in_spatial_snapshot) const;

	bool query_snapshot(RID in_spatial_snapshot, const TypedArray<OpenXRSpatialComponentData> &in_component_data, Ref<OpenXRStructureBase> in_next);

	// Buffers from snapshot
	String get_string(RID in_spatial_snapshot, XrSpatialBufferIdEXT in_buffer_id) const;
	PackedByteArray get_uint8_buffer(RID in_spatial_snapshot, XrSpatialBufferIdEXT in_buffer_id) const;
	Vector<uint16_t> get_uint16_buffer(RID in_spatial_snapshot, XrSpatialBufferIdEXT in_buffer_id) const;
	Vector<uint32_t> get_uint32_buffer(RID in_spatial_snapshot, XrSpatialBufferIdEXT in_buffer_id) const;
	PackedFloat32Array get_float_buffer(RID in_spatial_snapshot, XrSpatialBufferIdEXT in_buffer_id) const;
	PackedVector2Array get_vector2_buffer(RID in_spatial_snapshot, XrSpatialBufferIdEXT in_buffer_id) const;
	PackedVector3Array get_vector3_buffer(RID in_spatial_snapshot, XrSpatialBufferIdEXT in_buffer_id) const;

	// Entities
	RID find_spatial_entity(XrSpatialEntityIdEXT in_entity_id) const;
	RID add_spatial_entity(RID in_spatial_context, XrSpatialEntityIdEXT in_entity_id, XrSpatialEntityEXT in_entity);
	RID make_spatial_entity(RID in_spatial_context, XrSpatialEntityIdEXT in_entity_id);
	XrSpatialEntityIdEXT get_spatial_entity_id(RID in_entity) const;
	RID get_spatial_entity_context(RID in_entity) const;
	void free_spatial_entity(RID in_entity);

	static String get_spatial_capability_name(XrSpatialCapabilityEXT in_capability);
	static String get_spatial_component_type_name(XrSpatialComponentTypeEXT in_component_type);
	static String get_spatial_feature_name(XrSpatialCapabilityFeatureEXT in_feature);

protected:
	static void register_members();

private:
	static OpenXRSpatialEntityExtension *singleton;

	bool spatial_entity_ext = false;

	// Capabilities
	struct SpatialEntityCapabality {
		Vector<XrSpatialComponentTypeEXT> component_types;
		Vector<XrSpatialCapabilityFeatureEXT> features;
	};
	HashMap<XrSpatialCapabilityEXT, SpatialEntityCapabality> supported_capabilities;
	int capabilities_load_state = 0; // 0 = no, 1 = yes, 2 = failed
	bool _load_capabilities();

	bool _supports_capability(Capability in_capability);
	bool _supports_component_type(Capability in_capability, ComponentType in_component_type);

	// Spatial context
	struct SpatialContextData {
		XrSpatialContextEXT spatial_context = XR_NULL_HANDLE;
	};
	mutable RID_Owner<SpatialContextData> spatial_context_owner;

	void _on_context_creation_ready(Ref<OpenXRFutureResult> in_future_result, const Callable &in_user_callback, const Callable &in_failure_callback);
	uint64_t _get_spatial_context_handle(RID in_spatial_context) const;

	// Spatial query
	Ref<OpenXRFutureResult> _discover_spatial_entities(RID in_spatial_context, const PackedInt64Array &in_component_types, Ref<OpenXRStructureBase> in_next, const Callable &in_callback);
	void _on_discovered_spatial_entities(Ref<OpenXRFutureResult> in_future_result, RID in_discovery_spatial_context, const Callable &in_user_callback);

	// Update query
	RID _update_spatial_entities(RID in_spatial_context, const TypedArray<RID> &in_entities, const PackedInt64Array &in_component_types, Ref<OpenXRStructureBase> in_next);

	// Snapshot data
	struct SpatialSnapshotData {
		RID spatial_context;
		XrSpatialSnapshotEXT spatial_snapshot = XR_NULL_HANDLE;
	};
	mutable RID_Owner<SpatialSnapshotData> spatial_snapshot_owner;

	uint64_t _get_spatial_snapshot_handle(RID in_spatial_snapshot) const;

	// Buffers from snapshot
	String _get_string(RID in_spatial_snapshot, uint64_t in_buffer_id) const;
	PackedByteArray _get_uint8_buffer(RID in_spatial_snapshot, uint64_t in_buffer_id) const;
	PackedInt32Array _get_uint16_buffer(RID in_spatial_snapshot, uint64_t in_buffer_id) const;
	PackedInt32Array _get_uint32_buffer(RID in_spatial_snapshot, uint64_t in_buffer_id) const;
	PackedFloat32Array _get_float_buffer(RID in_spatial_snapshot, uint64_t in_buffer_id) const;
	PackedVector2Array _get_vector2_buffer(RID in_spatial_snapshot, uint64_t in_buffer_id) const;
	PackedVector3Array _get_vector3_buffer(RID in_spatial_snapshot, uint64_t in_buffer_id) const;

	// Entities
	struct SpatialEntityData {
		RID spatial_context;
		XrSpatialEntityIdEXT entity_id = XR_NULL_SPATIAL_ENTITY_ID_EXT;
		XrSpatialEntityEXT entity = XR_NULL_HANDLE;
	};
	mutable RID_Owner<SpatialEntityData> spatial_entity_owner;

	RID _find_entity(uint64_t in_entity_id);
	RID _add_entity(RID in_spatial_context, uint64_t in_entity_id, uint64_t in_entity);
	RID _make_entity(RID in_spatial_context, uint64_t in_entity_id);
	uint64_t _get_entity_id(RID in_entity) const;

	// OpenXR API call wrappers

	// Spatial entities
	EXT_PROTO_XRRESULT_FUNC5(xrEnumerateSpatialCapabilitiesEXT, (XrInstance), instance, (XrSystemId), system_id, (uint32_t), capability_capacity_input, (uint32_t *), capability_count_output, (XrSpatialCapabilityEXT *), capabilities);
	EXT_PROTO_XRRESULT_FUNC4(xrEnumerateSpatialCapabilityComponentTypesEXT, (XrInstance), instance, (XrSystemId), systemId, (XrSpatialCapabilityEXT), capability, (XrSpatialCapabilityComponentTypesEXT *), capability_components);
	EXT_PROTO_XRRESULT_FUNC6(xrEnumerateSpatialCapabilityFeaturesEXT, (XrInstance), instance, (XrSystemId), systemId, (XrSpatialCapabilityEXT), capability, (uint32_t), capability_feature_capacity_input, (uint32_t *), capability_feature_count_output, (XrSpatialCapabilityFeatureEXT *), capability_features);
	EXT_PROTO_XRRESULT_FUNC3(xrCreateSpatialContextAsyncEXT, (XrSession), session, (const XrSpatialContextCreateInfoEXT *), create_info, (XrFutureEXT *), future);
	EXT_PROTO_XRRESULT_FUNC3(xrCreateSpatialContextCompleteEXT, (XrSession), session, (XrFutureEXT), future, (XrCreateSpatialContextCompletionEXT *), completion);
	EXT_PROTO_XRRESULT_FUNC1(xrDestroySpatialContextEXT, (XrSpatialContextEXT), spatial_context);
	EXT_PROTO_XRRESULT_FUNC3(xrCreateSpatialDiscoverySnapshotAsyncEXT, (XrSpatialContextEXT), spatial_context, (const XrSpatialDiscoverySnapshotCreateInfoEXT *), create_info, (XrFutureEXT *), future);
	EXT_PROTO_XRRESULT_FUNC3(xrCreateSpatialDiscoverySnapshotCompleteEXT, (XrSpatialContextEXT), spatial_context, (const XrCreateSpatialDiscoverySnapshotCompletionInfoEXT *), create_snapshot_completion_info, (XrCreateSpatialDiscoverySnapshotCompletionEXT *), completion);
	EXT_PROTO_XRRESULT_FUNC3(xrQuerySpatialComponentDataEXT, (XrSpatialSnapshotEXT), snapshot, (const XrSpatialComponentDataQueryConditionEXT *), query_condition, (XrSpatialComponentDataQueryResultEXT *), query_result);
	EXT_PROTO_XRRESULT_FUNC1(xrDestroySpatialSnapshotEXT, (XrSpatialSnapshotEXT), snapshot);
	EXT_PROTO_XRRESULT_FUNC3(xrCreateSpatialEntityFromIdEXT, (XrSpatialContextEXT), spatial_context, (const XrSpatialEntityFromIdCreateInfoEXT *), create_info, (XrSpatialEntityEXT *), spatial_entity);
	EXT_PROTO_XRRESULT_FUNC1(xrDestroySpatialEntityEXT, (XrSpatialEntityEXT), spatial_entity);
	EXT_PROTO_XRRESULT_FUNC3(xrCreateSpatialUpdateSnapshotEXT, (XrSpatialContextEXT), spatial_context, (const XrSpatialUpdateSnapshotCreateInfoEXT *), createInfo, (XrSpatialSnapshotEXT *), snapshot);
	EXT_PROTO_XRRESULT_FUNC5(xrGetSpatialBufferStringEXT, (XrSpatialSnapshotEXT), snapshot, (const XrSpatialBufferGetInfoEXT *), info, (uint32_t), buffer_capacity_input, (uint32_t *), buffer_count_output, (char *), buffer);
	EXT_PROTO_XRRESULT_FUNC5(xrGetSpatialBufferUint8EXT, (XrSpatialSnapshotEXT), snapshot, (const XrSpatialBufferGetInfoEXT *), info, (uint32_t), buffer_capacity_input, (uint32_t *), buffer_count_output, (uint8_t *), buffer);
	EXT_PROTO_XRRESULT_FUNC5(xrGetSpatialBufferUint16EXT, (XrSpatialSnapshotEXT), snapshot, (const XrSpatialBufferGetInfoEXT *), info, (uint32_t), buffer_capacity_input, (uint32_t *), buffer_count_output, (uint16_t *), buffer);
	EXT_PROTO_XRRESULT_FUNC5(xrGetSpatialBufferUint32EXT, (XrSpatialSnapshotEXT), snapshot, (const XrSpatialBufferGetInfoEXT *), info, (uint32_t), buffer_capacity_input, (uint32_t *), buffer_count_output, (uint32_t *), buffer);
	EXT_PROTO_XRRESULT_FUNC5(xrGetSpatialBufferFloatEXT, (XrSpatialSnapshotEXT), snapshot, (const XrSpatialBufferGetInfoEXT *), info, (uint32_t), buffer_capacity_input, (uint32_t *), buffer_count_output, (float *), buffer);
	EXT_PROTO_XRRESULT_FUNC5(xrGetSpatialBufferVector2fEXT, (XrSpatialSnapshotEXT), snapshot, (const XrSpatialBufferGetInfoEXT *), info, (uint32_t), buffer_capacity_input, (uint32_t *), buffer_count_output, (XrVector2f *), buffer);
	EXT_PROTO_XRRESULT_FUNC5(xrGetSpatialBufferVector3fEXT, (XrSpatialSnapshotEXT), snapshot, (const XrSpatialBufferGetInfoEXT *), info, (uint32_t), buffer_capacity_input, (uint32_t *), buffer_count_output, (XrVector3f *), buffer);
};

DECLARE_VARIANT_ENUM(OpenXRSpatialEntityExtension::Capability);
DECLARE_VARIANT_ENUM(OpenXRSpatialEntityExtension::ComponentType);
DECLARE_VARIANT_ENUM(OpenXRSpatialEntityExtension::TrackingState);
