/**************************************************************************/
/*  openxr_spatial_entities.cpp                                           */

#include "openxr_spatial_entities.h"

#include "../../openxr_api.h"
#include "../../openxr_util.h"
#include "openxr_spatial_entity_extension.h"

#include "core/object/class_registry.h"

#include <openxr/openxr.h>

////////////////////////////////////////////////////////////////////////////
// OpenXRSpatialCapabilityConfigurationBaseHeader

void OpenXRSpatialCapabilityConfigurationBaseHeader::register_members() {
	ClassRegistry::bind_method(D_METHOD("has_valid_configuration"), &OpenXRSpatialCapabilityConfigurationBaseHeader::has_valid_configuration);
	ClassRegistry::bind_method(D_METHOD("get_configuration"), &OpenXRSpatialCapabilityConfigurationBaseHeader::_get_configurationgd);

	ORBLIT_VIRTUAL_BIND(_has_valid_configuration);
	ORBLIT_VIRTUAL_BIND(_get_configuration);
}

bool OpenXRSpatialCapabilityConfigurationBaseHeader::has_valid_configuration() const {
	bool is_valid = false;

	if (ORBLIT_VIRTUAL_CALL(_has_valid_configuration, is_valid)) {
		return is_valid;
	}

	return false;
}

// For exposing this to NativeExtension
uint64_t OpenXRSpatialCapabilityConfigurationBaseHeader::_get_configurationgd() {
	return (uint64_t)get_configuration();
}

XrSpatialCapabilityConfigurationBaseHeaderEXT *OpenXRSpatialCapabilityConfigurationBaseHeader::get_configuration() {
	uint64_t pointer = 0;

	if (ORBLIT_VIRTUAL_CALL(_get_configuration, pointer)) {
		return reinterpret_cast<XrSpatialCapabilityConfigurationBaseHeaderEXT *>(pointer);
	}

	return nullptr;
}

////////////////////////////////////////////////////////////////////////////
// OpenXRSpatialEntityTracker

void OpenXRSpatialEntityTracker::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_spatial_context", "spatial_context"), &OpenXRSpatialEntityTracker::set_spatial_context);
	ClassRegistry::bind_method(D_METHOD("get_spatial_context"), &OpenXRSpatialEntityTracker::get_spatial_context);

	ClassRegistry::bind_method(D_METHOD("set_entity", "entity"), &OpenXRSpatialEntityTracker::set_entity);
	ClassRegistry::bind_method(D_METHOD("get_entity"), &OpenXRSpatialEntityTracker::get_entity);

	ADD_PROPERTY(PropertyInfo(Variant::RID, "entity"), "set_entity", "get_entity");

	ClassRegistry::bind_method(D_METHOD("set_spatial_tracking_state", "spatial_tracking_state"), &OpenXRSpatialEntityTracker::_set_spatial_tracking_state);
	ClassRegistry::bind_method(D_METHOD("get_spatial_tracking_state"), &OpenXRSpatialEntityTracker::_get_spatial_tracking_state);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "spatial_tracking_state"), "set_spatial_tracking_state", "get_spatial_tracking_state");

	ClassRegistry::bind_method(D_METHOD("get_next"), &OpenXRSpatialEntityTracker::get_next);
	ClassRegistry::bind_method(D_METHOD("add_next", "next"), &OpenXRSpatialEntityTracker::add_next);
	ClassRegistry::bind_method(D_METHOD("remove_next", "next"), &OpenXRSpatialEntityTracker::remove_next);
	ADD_SIGNAL(MethodInfo("next_changed"));

	ADD_SIGNAL(MethodInfo("spatial_tracking_state_changed", PropertyInfo(Variant::INT, "spatial_tracking_state")));

	BIND_ENUM_VALUE(ENTITY_TRACKING_STATE_STOPPED);
	BIND_ENUM_VALUE(ENTITY_TRACKING_STATE_PAUSED);
	BIND_ENUM_VALUE(ENTITY_TRACKING_STATE_TRACKING);
}

OpenXRSpatialEntityTracker::OpenXRSpatialEntityTracker() {
	set_tracker_type(XRSystem::TrackerType::TRACKER_ANCHOR);
}

OpenXRSpatialEntityTracker::~OpenXRSpatialEntityTracker() {
	if (spatial_entity.is_valid()) {
		OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
		if (se_extension) {
			se_extension->free_spatial_entity(spatial_entity);
			spatial_entity = RID();
		}
	}
}

void OpenXRSpatialEntityTracker::set_spatial_context(const RID &in_spatial_context) {
	// Trackers shouldn't be switching spatial contexts; always create a new tracker for new contexts
	RETURN_IF(spatial_context.is_valid() && spatial_context != in_spatial_context);
	spatial_context = in_spatial_context;
}

RID OpenXRSpatialEntityTracker::get_spatial_context() const {
	return spatial_context;
}

void OpenXRSpatialEntityTracker::set_entity(const RID &in_entity) {
	if (spatial_entity.is_valid()) {
		if (spatial_entity == in_entity) {
			return;
		}

		OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
		if (se_extension) {
			se_extension->free_spatial_entity(spatial_entity);
			spatial_entity = RID();
		}
	}

	spatial_entity = in_entity;

	if (in_entity.is_valid()) {
		OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
		RETURN_IF_NULL(se_extension);

		XrSpatialEntityIdEXT entity_id = se_extension->get_spatial_entity_id(in_entity);

		String tracker_name = String("openxr/spatial_entity/") + String::num_uint64(entity_id);
		set_tracker_name(tracker_name);
	} else {
		set_tracker_name("openxr/spatial_entity/null");
	}
}

RID OpenXRSpatialEntityTracker::get_entity() const {
	return spatial_entity;
}

void OpenXRSpatialEntityTracker::set_spatial_tracking_state(const XrSpatialEntityTrackingStateEXT in_state_arg) {
	if (spatial_tracking_state != in_state_arg) {
		spatial_tracking_state = in_state_arg;

		emit_signal(CACHED_NAME("spatial_tracking_state_changed"), spatial_tracking_state);
	}
}

void OpenXRSpatialEntityTracker::_set_spatial_tracking_state(const EntityTrackingState in_state_arg) {
	set_spatial_tracking_state((XrSpatialEntityTrackingStateEXT)in_state_arg);
}

XrSpatialEntityTrackingStateEXT OpenXRSpatialEntityTracker::get_spatial_tracking_state() const {
	return spatial_tracking_state;
}

OpenXRSpatialEntityTracker::EntityTrackingState OpenXRSpatialEntityTracker::_get_spatial_tracking_state() const {
	return (EntityTrackingState)get_spatial_tracking_state();
}

void OpenXRSpatialEntityTracker::add_next(Ref<OpenXRStructureBase> in_next) {
	// Prepend in_next to next
	if (in_next.is_valid()) {
		if (next.is_valid()) {
			in_next->set_next(next);
		}

		next = in_next;
		emit_signal(CACHED_NAME("next_changed"));
	}
}

void OpenXRSpatialEntityTracker::remove_next(Ref<OpenXRStructureBase> in_next) {
	if (in_next.is_null()) {
		return;
	}

	Ref<OpenXRStructureBase> prev;
	for (Ref<OpenXRStructureBase> n = next; n.is_valid(); n = n->get_next()) {
		if (n == in_next) {
			if (prev.is_null()) {
				next = in_next->get_next();
			} else {
				prev->set_next(in_next->get_next());
			}

			in_next->set_next(nullptr);
			emit_signal(CACHED_NAME("next_changed"));
			break;
		}

		prev = n;
	}
}

Ref<OpenXRStructureBase> OpenXRSpatialEntityTracker::get_next() const {
	return next;
}

////////////////////////////////////////////////////////////////////////////
// OpenXRSpatialComponentData

void OpenXRSpatialComponentData::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_capacity", "capacity"), &OpenXRSpatialComponentData::set_capacity);
	ClassRegistry::bind_method(D_METHOD("get_component_type"), &OpenXRSpatialComponentData::_get_component_typegd);

	ORBLIT_VIRTUAL_BIND(_set_capacity, "capacity");
	ORBLIT_VIRTUAL_BIND(_get_component_type);
	ORBLIT_VIRTUAL_BIND(_get_structure_data, "next");
}

void OpenXRSpatialComponentData::set_capacity(uint32_t in_capacity) {
	ORBLIT_VIRTUAL_CALL(_set_capacity, in_capacity);
}

// For exposing this to NativeExtension
int64_t OpenXRSpatialComponentData::_get_component_typegd() const {
	return (int64_t)get_component_type();
}

XrSpatialComponentTypeEXT OpenXRSpatialComponentData::get_component_type() const {
	uint64_t component_type = XR_SPATIAL_COMPONENT_TYPE_MAX_ENUM_EXT;

	if (ORBLIT_VIRTUAL_CALL(_get_component_type, component_type)) {
		return (XrSpatialComponentTypeEXT)component_type;
	}

	return XR_SPATIAL_COMPONENT_TYPE_MAX_ENUM_EXT;
}

void *OpenXRSpatialComponentData::get_structure_data(void *in_next) {
	uint64_t pointer = 0;

	if (ORBLIT_VIRTUAL_CALL(_get_structure_data, (uint64_t)in_next, pointer)) {
		return reinterpret_cast<void *>(pointer);
	}

	return in_next;
}

////////////////////////////////////////////////////////////////////////////
// Spatial component bounded2d list

void OpenXRSpatialComponentBounded2DList::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_center_pose", "index"), &OpenXRSpatialComponentBounded2DList::get_center_pose);
	ClassRegistry::bind_method(D_METHOD("get_size", "index"), &OpenXRSpatialComponentBounded2DList::get_size);
}

void OpenXRSpatialComponentBounded2DList::set_capacity(uint32_t in_capacity) {
	bounded2d_data.resize(in_capacity);

	bounded2d_list.boundCount = uint32_t(bounded2d_data.size());
	bounded2d_list.bounds = bounded2d_data.ptrw();
}

XrSpatialComponentTypeEXT OpenXRSpatialComponentBounded2DList::get_component_type() const {
	return XR_SPATIAL_COMPONENT_TYPE_BOUNDED_2D_EXT;
}

void *OpenXRSpatialComponentBounded2DList::get_structure_data(void *in_next) {
	bounded2d_list.next = in_next;
	return &bounded2d_list;
}

Transform3D OpenXRSpatialComponentBounded2DList::get_center_pose(int64_t in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, bounded2d_data.size(), Transform3D());

	OpenXRAPI *openxr_api = OpenXRAPI::get_singleton();
	RETURN_VALUE_IF_NULL(openxr_api, Transform3D());

	return openxr_api->transform_from_pose(bounded2d_data[in_index].center);
}

Vector2 OpenXRSpatialComponentBounded2DList::get_size(int64_t in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, bounded2d_data.size(), Vector2());

	OpenXRAPI *openxr_api = OpenXRAPI::get_singleton();
	RETURN_VALUE_IF_NULL(openxr_api, Vector2());

	const XrExtent2Df &extents = bounded2d_data[in_index].extents;
	return Vector2(extents.width, extents.height);
}

////////////////////////////////////////////////////////////////////////////
// Spatial component bounded3d list

void OpenXRSpatialComponentBounded3DList::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_center_pose", "index"), &OpenXRSpatialComponentBounded3DList::get_center_pose);
	ClassRegistry::bind_method(D_METHOD("get_size", "index"), &OpenXRSpatialComponentBounded3DList::get_size);
}

void OpenXRSpatialComponentBounded3DList::set_capacity(uint32_t in_capacity) {
	bounded3d_data.resize(in_capacity);

	bounded3d_list.boundCount = uint32_t(bounded3d_data.size());
	bounded3d_list.bounds = bounded3d_data.ptrw();
}

XrSpatialComponentTypeEXT OpenXRSpatialComponentBounded3DList::get_component_type() const {
	return XR_SPATIAL_COMPONENT_TYPE_BOUNDED_3D_EXT;
}

void *OpenXRSpatialComponentBounded3DList::get_structure_data(void *in_next) {
	bounded3d_list.next = in_next;
	return &bounded3d_list;
}

Transform3D OpenXRSpatialComponentBounded3DList::get_center_pose(int64_t in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, bounded3d_data.size(), Transform3D());

	OpenXRAPI *openxr_api = OpenXRAPI::get_singleton();
	RETURN_VALUE_IF_NULL(openxr_api, Transform3D());

	return openxr_api->transform_from_pose(bounded3d_data[in_index].center);
}

Vector3 OpenXRSpatialComponentBounded3DList::get_size(int64_t in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, bounded3d_data.size(), Vector3());

	OpenXRAPI *openxr_api = OpenXRAPI::get_singleton();
	RETURN_VALUE_IF_NULL(openxr_api, Vector3());

	const XrExtent3Df &extents = bounded3d_data[in_index].extents;
	return Vector3(extents.width, extents.height, extents.depth);
}

////////////////////////////////////////////////////////////////////////////
// Spatial component parent list

void OpenXRSpatialComponentParentList::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_parent", "index"), &OpenXRSpatialComponentParentList::get_parent);
}

void OpenXRSpatialComponentParentList::set_capacity(uint32_t in_capacity) {
	parent_data.resize(in_capacity);

	parent_list.parentCount = uint32_t(parent_data.size());
	parent_list.parents = parent_data.ptrw();
}

XrSpatialComponentTypeEXT OpenXRSpatialComponentParentList::get_component_type() const {
	return XR_SPATIAL_COMPONENT_TYPE_PARENT_EXT;
}

void *OpenXRSpatialComponentParentList::get_structure_data(void *in_next) {
	parent_list.next = in_next;
	return &parent_list;
}

RID OpenXRSpatialComponentParentList::get_parent(int64_t in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, parent_data.size(), RID());

	OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
	RETURN_VALUE_IF_NULL(se_extension, RID());

	return se_extension->find_spatial_entity(parent_data[in_index]);
}

////////////////////////////////////////////////////////////////////////////
// Spatial component mesh2d list

void OpenXRSpatialComponentMesh2DList::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_transform", "index"), &OpenXRSpatialComponentMesh2DList::get_transform);
	ClassRegistry::bind_method(D_METHOD("get_vertices", "snapshot", "index"), &OpenXRSpatialComponentMesh2DList::get_vertices);
	ClassRegistry::bind_method(D_METHOD("get_indices", "snapshot", "index"), &OpenXRSpatialComponentMesh2DList::get_indices);
}

void OpenXRSpatialComponentMesh2DList::set_capacity(uint32_t in_capacity) {
	mesh2d_data.resize(in_capacity);

	mesh2d_list.meshCount = uint32_t(mesh2d_data.size());
	mesh2d_list.meshes = mesh2d_data.ptrw();
}

XrSpatialComponentTypeEXT OpenXRSpatialComponentMesh2DList::get_component_type() const {
	return XR_SPATIAL_COMPONENT_TYPE_MESH_2D_EXT;
}

void *OpenXRSpatialComponentMesh2DList::get_structure_data(void *in_next) {
	mesh2d_list.next = in_next;
	return &mesh2d_list;
}

Transform3D OpenXRSpatialComponentMesh2DList::get_transform(int64_t in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, mesh2d_data.size(), Transform3D());

	OpenXRAPI *openxr_api = OpenXRAPI::get_singleton();
	RETURN_VALUE_IF_NULL(openxr_api, Transform3D());

	return openxr_api->transform_from_pose(mesh2d_data[in_index].origin);
}

XrSpatialBufferIdEXT OpenXRSpatialComponentMesh2DList::get_vertex_buffer_id(int64_t in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, mesh2d_data.size(), XR_NULL_SPATIAL_BUFFER_ID_EXT);

	return mesh2d_data[in_index].vertexBuffer.bufferId;
}

PackedVector2Array OpenXRSpatialComponentMesh2DList::get_vertices(RID in_snapshot, int64_t in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, mesh2d_data.size(), PackedVector2Array());

	const XrSpatialBufferEXT &buffer = mesh2d_data[in_index].vertexBuffer;
	if (buffer.bufferId == XR_NULL_SPATIAL_BUFFER_ID_EXT) {
		// We don't have data (yet).
		return PackedVector2Array();
	}

	RETURN_VALUE_IF(buffer.bufferType != XR_SPATIAL_BUFFER_TYPE_VECTOR2F_EXT, PackedVector2Array());

	OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
	RETURN_VALUE_IF_NULL(se_extension, PackedVector2Array());

	return se_extension->get_vector2_buffer(in_snapshot, buffer.bufferId);
}

XrSpatialBufferIdEXT OpenXRSpatialComponentMesh2DList::get_index_buffer_id(int64_t in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, mesh2d_data.size(), XR_NULL_SPATIAL_BUFFER_ID_EXT);

	return mesh2d_data[in_index].indexBuffer.bufferId;
}

PackedInt32Array OpenXRSpatialComponentMesh2DList::get_indices(RID in_snapshot, int64_t in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, mesh2d_data.size(), PackedInt32Array());

	const XrSpatialBufferEXT &buffer = mesh2d_data[in_index].indexBuffer;
	if (buffer.bufferId == XR_NULL_SPATIAL_BUFFER_ID_EXT) {
		// We don't have data (yet).
		return PackedInt32Array();
	}

	OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
	RETURN_VALUE_IF_NULL(se_extension, PackedInt32Array());

	PackedInt32Array ret;

	switch (buffer.bufferType) {
		case XR_SPATIAL_BUFFER_TYPE_UINT8_EXT: {
			PackedByteArray data = se_extension->get_uint8_buffer(in_snapshot, buffer.bufferId);

			ret.resize(data.size());
			int count = ret.size();
			int32_t *ptr = ret.ptrw();
			for (int i = 0; i < count; i++) {
				ptr[i] = data[i];
			}
		} break;
		case XR_SPATIAL_BUFFER_TYPE_UINT16_EXT: {
			Vector<uint16_t> data = se_extension->get_uint16_buffer(in_snapshot, buffer.bufferId);

			ret.resize(data.size());
			int count = ret.size();
			int32_t *ptr = ret.ptrw();
			for (int i = 0; i < count; i++) {
				ptr[i] = data[i];
			}
		} break;
		case XR_SPATIAL_BUFFER_TYPE_UINT32_EXT: {
			Vector<uint32_t> data = se_extension->get_uint32_buffer(in_snapshot, buffer.bufferId);

			ret.resize(data.size());
			int count = ret.size();
			int32_t *ptr = ret.ptrw();
			for (int i = 0; i < count; i++) {
				ptr[i] = data[i];
			}
		} break;
		default: {
			RETURN_VALUE_AFTER_ERROR_MSG(PackedInt32Array(), "OpenXR: Unsupported buffer type for indices.");
		} break;
	}

	return ret;
}

////////////////////////////////////////////////////////////////////////////
// Spatial component mesh3d list

void OpenXRSpatialComponentMesh3DList::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_transform", "index"), &OpenXRSpatialComponentMesh3DList::get_transform);
	ClassRegistry::bind_method(D_METHOD("get_mesh", "index"), &OpenXRSpatialComponentMesh3DList::get_mesh);
}

void OpenXRSpatialComponentMesh3DList::set_capacity(uint32_t in_capacity) {
	mesh3d_data.resize(in_capacity);

	mesh3d_list.meshCount = uint32_t(mesh3d_data.size());
	mesh3d_list.meshes = mesh3d_data.ptrw();
}

XrSpatialComponentTypeEXT OpenXRSpatialComponentMesh3DList::get_component_type() const {
	return XR_SPATIAL_COMPONENT_TYPE_MESH_3D_EXT;
}

void *OpenXRSpatialComponentMesh3DList::get_structure_data(void *in_next) {
	mesh3d_list.next = in_next;
	return &mesh3d_list;
}

Transform3D OpenXRSpatialComponentMesh3DList::get_transform(int64_t in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, mesh3d_data.size(), Transform3D());

	OpenXRAPI *openxr_api = OpenXRAPI::get_singleton();
	RETURN_VALUE_IF_NULL(openxr_api, Transform3D());

	return openxr_api->transform_from_pose(mesh3d_data[in_index].origin);
}

Ref<Mesh> OpenXRSpatialComponentMesh3DList::get_mesh(int64_t in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, mesh3d_data.size(), nullptr);

	// TODO implement, need to convert mesh data to Orblit mesh resource

	return nullptr;
}

////////////////////////////////////////////////////////////////////////////
// OpenXRSpatialQueryResultData

void OpenXRSpatialQueryResultData::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_capacity"), &OpenXRSpatialQueryResultData::get_capacity);
	ClassRegistry::bind_method(D_METHOD("get_entity_id", "index"), &OpenXRSpatialQueryResultData::_get_entity_id);
	ClassRegistry::bind_method(D_METHOD("get_entity_state", "index"), &OpenXRSpatialQueryResultData::_get_entity_state);
}

void OpenXRSpatialQueryResultData::set_capacity(uint32_t in_capacity) {
	entity_ids.resize(in_capacity);
	entity_states.resize(in_capacity);

	query_result.entityIdCapacityInput = entity_ids.size();
	query_result.entityIds = entity_ids.ptrw();
	query_result.entityStateCapacityInput = entity_states.size();
	query_result.entityStates = entity_states.ptrw();
}

XrSpatialComponentTypeEXT OpenXRSpatialQueryResultData::get_component_type() const {
	// This component is always included and has no type.
	return XR_SPATIAL_COMPONENT_TYPE_MAX_ENUM_EXT;
}

void *OpenXRSpatialQueryResultData::get_structure_data(void *in_next) {
	query_result.next = in_next;
	query_result.entityIdCountOutput = 0;
	query_result.entityStateCountOutput = 0;
	return &query_result;
}

XrSpatialEntityIdEXT OpenXRSpatialQueryResultData::get_entity_id(int64_t in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, entity_ids.size(), XR_NULL_SPATIAL_ENTITY_ID_EXT);

	return entity_ids[in_index];
}

uint64_t OpenXRSpatialQueryResultData::_get_entity_id(int64_t in_index) const {
	return (uint64_t)get_entity_id(in_index);
}

XrSpatialEntityTrackingStateEXT OpenXRSpatialQueryResultData::get_entity_state(int64_t in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, entity_states.size(), XR_SPATIAL_ENTITY_TRACKING_STATE_MAX_ENUM_EXT);

	return entity_states[in_index];
}

OpenXRSpatialEntityTracker::EntityTrackingState OpenXRSpatialQueryResultData::_get_entity_state(int64_t in_index) const {
	return (OpenXRSpatialEntityTracker::EntityTrackingState)get_entity_state(in_index);
}

String OpenXRSpatialQueryResultData::get_entity_tracking_state_name(XrSpatialEntityTrackingStateEXT in_tracking_state) {
	XR_ENUM_SWITCH(XrSpatialEntityTrackingStateEXT, in_tracking_state)
}
