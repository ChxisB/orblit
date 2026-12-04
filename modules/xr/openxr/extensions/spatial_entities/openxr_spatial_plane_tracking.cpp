/**************************************************************************/
/*  openxr_spatial_plane_tracking.cpp                                     */

#include "openxr_spatial_plane_tracking.h"

#include "../../openxr_api.h"
#include "openxr_spatial_entity_extension.h"

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "systems/xr/xr_system.h"

#ifndef PHYSICS_SPATIAL_DISABLED
#include "scene/resources/spatial/box_shape_spatial.h"
#include "scene/resources/spatial/concave_polygon_shape_spatial.h"
#endif

////////////////////////////////////////////////////////////////////////////
// OpenXRSpatialCapabilityConfigurationPlaneTracking

void OpenXRSpatialCapabilityConfigurationPlaneTracking::register_members() {
	ClassRegistry::bind_method(D_METHOD("supports_mesh_2d"), &OpenXRSpatialCapabilityConfigurationPlaneTracking::get_supports_mesh_2d);
	ClassRegistry::bind_method(D_METHOD("supports_polygons"), &OpenXRSpatialCapabilityConfigurationPlaneTracking::get_supports_polygons);
	ClassRegistry::bind_method(D_METHOD("supports_labels"), &OpenXRSpatialCapabilityConfigurationPlaneTracking::get_supports_labels);

	ClassRegistry::bind_method(D_METHOD("get_enabled_components"), &OpenXRSpatialCapabilityConfigurationPlaneTracking::_get_enabled_components);
}

bool OpenXRSpatialCapabilityConfigurationPlaneTracking::has_valid_configuration() const {
	OpenXRSpatialPlaneTrackingCapability *capability = OpenXRSpatialPlaneTrackingCapability::get_singleton();
	RETURN_VALUE_IF_NULL(capability, false);

	return capability->is_supported();
}

XrSpatialCapabilityConfigurationBaseHeaderEXT *OpenXRSpatialCapabilityConfigurationPlaneTracking::get_configuration() {
	OpenXRSpatialPlaneTrackingCapability *capability = OpenXRSpatialPlaneTrackingCapability::get_singleton();
	RETURN_VALUE_IF_NULL(capability, nullptr);

	if (capability->is_supported()) {
		OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
		RETURN_VALUE_IF_NULL(se_extension, nullptr);

		plane_enabled_components.clear();

		// Guaranteed components:
		plane_enabled_components.push_back(XR_SPATIAL_COMPONENT_TYPE_BOUNDED_2D_EXT);
		plane_enabled_components.push_back(XR_SPATIAL_COMPONENT_TYPE_PLANE_ALIGNMENT_EXT);

		// Optional components:
		if (get_supports_mesh_2d()) {
			plane_enabled_components.push_back(XR_SPATIAL_COMPONENT_TYPE_MESH_2D_EXT);
		} else if (get_supports_polygons()) {
			plane_enabled_components.push_back(XR_SPATIAL_COMPONENT_TYPE_POLYGON_2D_EXT);
		}
		if (get_supports_labels()) {
			plane_enabled_components.push_back(XR_SPATIAL_COMPONENT_TYPE_PLANE_SEMANTIC_LABEL_EXT);
		}

		// Set up our enabled components.
		plane_config.enabledComponentCount = plane_enabled_components.size();
		plane_config.enabledComponents = plane_enabled_components.ptr();

		// and return this.
		return (XrSpatialCapabilityConfigurationBaseHeaderEXT *)&plane_config;
	}

	return nullptr;
}

bool OpenXRSpatialCapabilityConfigurationPlaneTracking::get_supports_mesh_2d() {
	if (supports_mesh_2d == -1) {
		OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
		RETURN_VALUE_IF_NULL(se_extension, false);

		supports_mesh_2d = se_extension->supports_component_type(XR_SPATIAL_CAPABILITY_PLANE_TRACKING_EXT, XR_SPATIAL_COMPONENT_TYPE_MESH_2D_EXT) ? 1 : 0;
	}

	return supports_mesh_2d == 1;
}

bool OpenXRSpatialCapabilityConfigurationPlaneTracking::get_supports_polygons() {
	if (supports_polygons == -1) {
		OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
		RETURN_VALUE_IF_NULL(se_extension, false);

		supports_polygons = se_extension->supports_component_type(XR_SPATIAL_CAPABILITY_PLANE_TRACKING_EXT, XR_SPATIAL_COMPONENT_TYPE_POLYGON_2D_EXT) ? 1 : 0;
	}

	return supports_polygons == 1;
}

bool OpenXRSpatialCapabilityConfigurationPlaneTracking::get_supports_labels() {
	if (supports_labels == -1) {
		OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
		RETURN_VALUE_IF_NULL(se_extension, false);

		supports_labels = se_extension->supports_component_type(XR_SPATIAL_CAPABILITY_PLANE_TRACKING_EXT, XR_SPATIAL_COMPONENT_TYPE_PLANE_SEMANTIC_LABEL_EXT) ? 1 : 0;
	}

	return supports_labels == 1;
}

PackedInt64Array OpenXRSpatialCapabilityConfigurationPlaneTracking::_get_enabled_components() const {
	PackedInt64Array components;

	for (const XrSpatialComponentTypeEXT &component_type : plane_enabled_components) {
		components.push_back((int64_t)component_type);
	}

	return components;
}

////////////////////////////////////////////////////////////////////////////
// OpenXRSpatialComponentPlaneAlignmentList

void OpenXRSpatialComponentPlaneAlignmentList::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_plane_alignment", "index"), &OpenXRSpatialComponentPlaneAlignmentList::_get_plane_alignment);

	BIND_ENUM_VALUE(PLANE_ALIGNMENT_HORIZONTAL_UPWARD);
	BIND_ENUM_VALUE(PLANE_ALIGNMENT_HORIZONTAL_DOWNWARD);
	BIND_ENUM_VALUE(PLANE_ALIGNMENT_VERTICAL);
	BIND_ENUM_VALUE(PLANE_ALIGNMENT_ARBITRARY);
}

void OpenXRSpatialComponentPlaneAlignmentList::set_capacity(uint32_t in_capacity) {
	plane_alignment_data.resize(in_capacity);

	plane_alignment_list.planeAlignmentCount = uint32_t(plane_alignment_data.size());
	plane_alignment_list.planeAlignments = plane_alignment_data.ptrw();
}

XrSpatialComponentTypeEXT OpenXRSpatialComponentPlaneAlignmentList::get_component_type() const {
	return XR_SPATIAL_COMPONENT_TYPE_PLANE_ALIGNMENT_EXT;
}

void *OpenXRSpatialComponentPlaneAlignmentList::get_structure_data(void *in_next) {
	plane_alignment_list.next = in_next;
	return &plane_alignment_list;
}

XrSpatialPlaneAlignmentEXT OpenXRSpatialComponentPlaneAlignmentList::get_plane_alignment(int64_t in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, plane_alignment_data.size(), XR_SPATIAL_PLANE_ALIGNMENT_MAX_ENUM_EXT);

	return plane_alignment_data[in_index];
}

OpenXRSpatialComponentPlaneAlignmentList::PlaneAlignment OpenXRSpatialComponentPlaneAlignmentList::_get_plane_alignment(int64_t in_index) const {
	return (PlaneAlignment)get_plane_alignment(in_index);
}

////////////////////////////////////////////////////////////////////////////
// Spatial component polygon2d list

void OpenXRSpatialComponentPolygon2DList::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_transform", "index"), &OpenXRSpatialComponentPolygon2DList::get_transform);
	ClassRegistry::bind_method(D_METHOD("get_vertices", "snapshot", "index"), &OpenXRSpatialComponentPolygon2DList::get_vertices);
}

void OpenXRSpatialComponentPolygon2DList::set_capacity(uint32_t in_capacity) {
	polygon2d_data.resize(in_capacity);

	polygon2d_list.polygonCount = uint32_t(polygon2d_data.size());
	polygon2d_list.polygons = polygon2d_data.ptrw();
}

XrSpatialComponentTypeEXT OpenXRSpatialComponentPolygon2DList::get_component_type() const {
	return XR_SPATIAL_COMPONENT_TYPE_POLYGON_2D_EXT;
}

void *OpenXRSpatialComponentPolygon2DList::get_structure_data(void *in_next) {
	polygon2d_list.next = in_next;
	return &polygon2d_list;
}

Transform3D OpenXRSpatialComponentPolygon2DList::get_transform(int64_t in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, polygon2d_data.size(), Transform3D());

	OpenXRAPI *openxr_api = OpenXRAPI::get_singleton();
	RETURN_VALUE_IF_NULL(openxr_api, Transform3D());

	return openxr_api->transform_from_pose(polygon2d_data[in_index].origin);
}

XrSpatialBufferIdEXT OpenXRSpatialComponentPolygon2DList::get_vertex_buffer_id(int64_t in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, polygon2d_data.size(), XR_NULL_SPATIAL_BUFFER_ID_EXT);

	return polygon2d_data[in_index].vertexBuffer.bufferId;
}

PackedVector2Array OpenXRSpatialComponentPolygon2DList::get_vertices(RID in_snapshot, int64_t in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, polygon2d_data.size(), PackedVector2Array());

	const XrSpatialBufferEXT &buffer = polygon2d_data[in_index].vertexBuffer;
	if (buffer.bufferId == XR_NULL_SPATIAL_BUFFER_ID_EXT) {
		// We don't have data (yet).
		return PackedVector2Array();
	}

	RETURN_VALUE_IF(buffer.bufferType != XR_SPATIAL_BUFFER_TYPE_VECTOR2F_EXT, PackedVector2Array());

	OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
	RETURN_VALUE_IF_NULL(se_extension, PackedVector2Array());

	return se_extension->get_vector2_buffer(in_snapshot, buffer.bufferId);
}

////////////////////////////////////////////////////////////////////////////
// OpenXRSpatialComponentPlaneSemanticLabelList

void OpenXRSpatialComponentPlaneSemanticLabelList::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_plane_semantic_label", "index"), &OpenXRSpatialComponentPlaneSemanticLabelList::_get_plane_semantic_label);

	BIND_ENUM_VALUE(PLANE_SEMANTIC_LABEL_UNCATEGORIZED);
	BIND_ENUM_VALUE(PLANE_SEMANTIC_LABEL_FLOOR);
	BIND_ENUM_VALUE(PLANE_SEMANTIC_LABEL_WALL);
	BIND_ENUM_VALUE(PLANE_SEMANTIC_LABEL_CEILING);
	BIND_ENUM_VALUE(PLANE_SEMANTIC_LABEL_TABLE);
}

void OpenXRSpatialComponentPlaneSemanticLabelList::set_capacity(uint32_t in_capacity) {
	plane_semantic_label_data.resize(in_capacity);

	plane_semantic_label_list.semanticLabelCount = uint32_t(plane_semantic_label_data.size());
	plane_semantic_label_list.semanticLabels = plane_semantic_label_data.ptrw();
}

XrSpatialComponentTypeEXT OpenXRSpatialComponentPlaneSemanticLabelList::get_component_type() const {
	return XR_SPATIAL_COMPONENT_TYPE_PLANE_SEMANTIC_LABEL_EXT;
}

void *OpenXRSpatialComponentPlaneSemanticLabelList::get_structure_data(void *in_next) {
	plane_semantic_label_list.next = in_next;
	return &plane_semantic_label_list;
}

XrSpatialPlaneSemanticLabelEXT OpenXRSpatialComponentPlaneSemanticLabelList::get_plane_semantic_label(int64_t in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, plane_semantic_label_data.size(), XR_SPATIAL_PLANE_SEMANTIC_LABEL_MAX_ENUM_EXT);

	return plane_semantic_label_data[in_index];
}

OpenXRSpatialComponentPlaneSemanticLabelList::PlaneSemanticLabel OpenXRSpatialComponentPlaneSemanticLabelList::_get_plane_semantic_label(int64_t in_index) const {
	return (PlaneSemanticLabel)get_plane_semantic_label(in_index);
}

////////////////////////////////////////////////////////////////////////////
// OpenXRPlaneTracker

void OpenXRPlaneTracker::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_bounds_size", "bounds_size"), &OpenXRPlaneTracker::set_bounds_size);
	ClassRegistry::bind_method(D_METHOD("get_bounds_size"), &OpenXRPlaneTracker::get_bounds_size);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "bounds_size"), "set_bounds_size", "get_bounds_size");

	ClassRegistry::bind_method(D_METHOD("set_plane_alignment", "plane_alignment"), &OpenXRPlaneTracker::set_plane_alignment);
	ClassRegistry::bind_method(D_METHOD("get_plane_alignment"), &OpenXRPlaneTracker::get_plane_alignment);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "plane_alignment"), "set_plane_alignment", "get_plane_alignment");

	ClassRegistry::bind_method(D_METHOD("set_plane_label", "plane_label"), &OpenXRPlaneTracker::set_plane_label);
	ClassRegistry::bind_method(D_METHOD("get_plane_label"), &OpenXRPlaneTracker::get_plane_label);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "plane_label"), "set_plane_label", "get_plane_label");

	ClassRegistry::bind_method(D_METHOD("set_mesh_data", "origin", "vertices", "indices"), &OpenXRPlaneTracker::set_mesh_data, DEFVAL(PackedInt32Array()));
	ClassRegistry::bind_method(D_METHOD("clear_mesh_data"), &OpenXRPlaneTracker::clear_mesh_data);

	ClassRegistry::bind_method(D_METHOD("get_mesh_offset"), &OpenXRPlaneTracker::get_mesh_offset);
	ClassRegistry::bind_method(D_METHOD("get_vertices"), &OpenXRPlaneTracker::get_vertices);
	ClassRegistry::bind_method(D_METHOD("get_indices"), &OpenXRPlaneTracker::get_indices);
	ClassRegistry::bind_method(D_METHOD("get_mesh"), &OpenXRPlaneTracker::get_mesh);
#ifndef PHYSICS_SPATIAL_DISABLED
	ClassRegistry::bind_method(D_METHOD("get_shape", "thickness"), &OpenXRPlaneTracker::get_shape, DEFVAL(0.01));
#endif

	ADD_SIGNAL(MethodInfo("mesh_changed"));
}

void OpenXRPlaneTracker::set_bounds_size(const Vector2 &in_bounds_size) {
	if (Math::abs(bounds_size.x - in_bounds_size.x) > 0.001 || Math::abs(bounds_size.y - in_bounds_size.y) > 0.001) {
		bounds_size = in_bounds_size;

		if (!mesh.has_mesh_data) {
			// Bounds changing only effects mesh data if we don't have polygon data.
			clear_mesh_data();
			emit_signal(CACHED_NAME("mesh_changed"));
		}
	}
}

Vector2 OpenXRPlaneTracker::get_bounds_size() const {
	return bounds_size;
}

void OpenXRPlaneTracker::set_plane_alignment(OpenXRSpatialComponentPlaneAlignmentList::PlaneAlignment in_plane_alignment) {
	if (plane_alignment != in_plane_alignment) {
		plane_alignment = in_plane_alignment;
	}
}

OpenXRSpatialComponentPlaneAlignmentList::PlaneAlignment OpenXRPlaneTracker::get_plane_alignment() const {
	return plane_alignment;
}

void OpenXRPlaneTracker::set_plane_label(const String &in_plane_label) {
	if (plane_label != in_plane_label) {
		plane_label = in_plane_label;

		// Also copy to description, should do something nicer here.
		set_tracker_desc(plane_label);
	}
}

String OpenXRPlaneTracker::get_plane_label() const {
	return plane_label;
}

void OpenXRPlaneTracker::set_mesh_data(const Transform3D &in_origin, const PackedVector2Array &in_vertices, const PackedInt32Array &in_indices_arg) {
	set_mesh_data_with_buffer_ids(in_origin, in_vertices, in_indices_arg, XR_NULL_SPATIAL_BUFFER_ID_EXT, XR_NULL_SPATIAL_BUFFER_ID_EXT);
}

void OpenXRPlaneTracker::set_mesh_data_with_buffer_ids(const Transform3D &in_origin, const PackedVector2Array &in_vertices, const PackedInt32Array &in_indices_arg, XrSpatialBufferIdEXT in_vertex_buffer_id, XrSpatialBufferIdEXT in_index_buffer_id) {
	if (in_vertices.size() < 3) {
		if (mesh.has_mesh_data) {
			clear_mesh_data();
			emit_signal(CACHED_NAME("mesh_changed"));
		}
	} else {
		bool has_changed = !mesh.has_mesh_data;

		mesh.has_mesh_data = true;
		mesh.origin = in_origin;

		if (mesh.vertices.size() != in_vertices.size()) {
			has_changed = true;
		} else if (in_vertex_buffer_id != XR_NULL_SPATIAL_BUFFER_ID_EXT) {
			has_changed = true;
		} else {
			// Compare the vertices with a bit of margin, we ignore small jittering on vertices.
			for (uint32_t i = 0; i < in_vertices.size() && !has_changed; i++) {
				const Vector2 &a = in_vertices[i];
				const Vector2 &b = mesh.vertices[i];
				has_changed = !a.is_equal_approx(b);
			}
		}
		if (has_changed) {
			vertex_buffer_id = in_vertex_buffer_id;
			mesh.vertices = in_vertices;
		}

		// Q: Should we keep our indices list empty if we get polygon data
		// and create different meshes/collision shapes as a result?
		if (in_indices_arg.is_empty()) {
			// Assume polygon, turn into triangle strip...
			int count = (in_vertices.size() - 2) * 3;

			// If our vertices haven't changed and our indices are already the correct size,
			// assume we don't need to rerun this.
			if (has_changed || mesh.indices.size() != count) {
				has_changed = true;
				index_buffer_id = XR_NULL_SPATIAL_BUFFER_ID_EXT;

				int offset = 1;
				mesh.indices.resize(count);
				int32_t *idx = mesh.indices.ptrw();
				for (int i = 0; i < count; i += 3) {
					idx[i + 0] = 0;
					idx[i + 2] = offset++;
					idx[i + 1] = offset;
				}
			}
		} else {
			if (mesh.indices.size() != in_indices_arg.size()) {
				has_changed = true;
			} else if (in_index_buffer_id != XR_NULL_SPATIAL_BUFFER_ID_EXT) {
				has_changed = true;
			} else {
				for (uint32_t i = 0; i < in_indices_arg.size() && !has_changed; i++) {
					has_changed = mesh.indices[i] != in_indices_arg[i];
				}
			}
			if (has_changed) {
				index_buffer_id = in_index_buffer_id;
				mesh.indices = in_indices_arg;
			}
		}

		if (has_changed) {
			mesh.mesh.unref();
#ifndef PHYSICS_SPATIAL_DISABLED
			mesh.shape3d.unref();
#endif

			emit_signal(CACHED_NAME("mesh_changed"));
		}
	}
}

void OpenXRPlaneTracker::clear_mesh_data() {
	mesh.mesh.unref();
#ifndef PHYSICS_SPATIAL_DISABLED
	mesh.shape3d.unref();
#endif

	vertex_buffer_id = XR_NULL_SPATIAL_BUFFER_ID_EXT;
	index_buffer_id = XR_NULL_SPATIAL_BUFFER_ID_EXT;

	if (mesh.has_mesh_data) {
		mesh.has_mesh_data = false;
		mesh.origin = Transform3D();
		mesh.vertices.clear();
		mesh.indices.clear();

		emit_signal(CACHED_NAME("mesh_changed"));
	}
}

Transform3D OpenXRPlaneTracker::get_mesh_offset() const {
	Transform3D offset;

	if (mesh.has_mesh_data) {
		offset = mesh.origin;

		Ref<XRPose> pose = get_pose(CACHED_NAME("default"));
		if (pose.is_valid()) {
			// Q is this offset * transform.inverse?
			offset = pose->get_transform().inverse() * offset;
		}

		// Reference frame will already be applied to pose used on our XREntity3D but we do need to apply our scale
		XRSystem *xr_system = XRSystem::get_singleton();
		if (xr_system) {
			offset.origin *= xr_system->get_world_scale();
		}
	}

	return offset;
}

Ref<Mesh> OpenXRPlaneTracker::get_mesh() {
	// We've already created this? Just return it!
	if (mesh.mesh.is_valid()) {
		return mesh.mesh;
	}

	if (mesh.has_mesh_data) {
		Ref<ArrayMesh> array_mesh;
		Array arr;

		// We need our vertices as Vector3
		PackedVector3Array vertices;
		vertices.resize(mesh.vertices.size());
		const Vector2 *read = mesh.vertices.ptr();
		Vector3 *write = vertices.ptrw();
		for (int v = 0; v < mesh.vertices.size(); v++) {
			write[v] = Vector3(read[v].x, read[v].y, 0.0);
		}

		// Build our array with data.
		arr.resize(RenderingSystemEnums::ARRAY_MAX);
		arr[RenderingSystemEnums::ARRAY_VERTEX] = vertices;
		arr[RenderingSystemEnums::ARRAY_INDEX] = mesh.indices;

		// Create our array mesh.
		array_mesh.instantiate();
		array_mesh->add_surface_from_arrays(Mesh::PrimitiveType::PRIMITIVE_TRIANGLES, arr);

		// Cache this.
		mesh.mesh = array_mesh;
	} else if (bounds_size.x > 0.0 && bounds_size.y > 0.0) {
		// We can use a plane mesh here.
		Ref<PlaneMesh> plane_mesh;

		plane_mesh.instantiate();
		plane_mesh->set_orientation(PlaneMesh::Orientation::FACE_Z);
		plane_mesh->set_size(bounds_size);

		// Cache this.
		mesh.mesh = plane_mesh;
	} else {
		print_verbose("OpenXR: Can't create mesh for plane, no data.");
	}
	return mesh.mesh;
}

#ifndef PHYSICS_SPATIAL_DISABLED
Ref<Shape3D> OpenXRPlaneTracker::get_shape(real_t in_thickness) {
	// We've already created this? Just return it!
	if (mesh.shape3d.is_valid()) {
		return mesh.shape3d;
	}

	if (mesh.has_mesh_data) {
		Ref<ConcavePolygonShape3D> shape;
		Vector<Vector3> faces;

		// Get some direct access to our data.
		int isize = mesh.indices.size();
		const Vector2 *vr = mesh.vertices.ptr();
		const int32_t *ir = mesh.indices.ptr();

		// Find our edges.
		HashMap<Edge, int, Edge> edge_counts;
		for (int i = 0; i < isize; i += 3) {
			for (int j = 0; j < 3; j++) {
				Edge e(ir[i + j], ir[i + ((j + 1) % 3)]);
				edge_counts[e]++;
			}
		}

		// Find our outer edges.
		thread_local LocalVector<Edge> outer_edges;
		outer_edges.clear();
		for (const KeyValue<Edge, int> &e : edge_counts) {
			if (e.value > 1) {
				outer_edges.push_back(e.key);
			}
		}

		// Make space for these.
		faces.resize(2 * isize + 6 * outer_edges.size());
		Vector3 *write = faces.ptrw();

		// Add top and bottom.
		for (int i = 0; i < isize; i += 3) {
			Vector3 a = Vector3(vr[ir[i]].x, vr[ir[i]].y, 0.0);
			Vector3 b = Vector3(vr[ir[i + 1]].x, vr[ir[i + 1]].y, 0.0);
			Vector3 c = Vector3(vr[ir[i + 2]].x, vr[ir[i + 2]].y, 0.0);

			*write++ = a;
			*write++ = b;
			*write++ = c;

			a.z = -in_thickness;
			b.z = -in_thickness;
			c.z = -in_thickness;

			*write++ = a;
			*write++ = c;
			*write++ = b;
		}

		// Add outer edges.
		for (const Edge &edge : outer_edges) {
			Vector3 a = Vector3(vr[edge.a].x, vr[edge.a].y, 0.0);
			Vector3 b = Vector3(vr[edge.b].x, vr[edge.b].y, 0.0);
			Vector3 c = b + Vector3(0.0, 0.0, -in_thickness);
			Vector3 d = a + Vector3(0.0, 0.0, -in_thickness);

			*write++ = a;
			*write++ = b;
			*write++ = c;

			*write++ = a;
			*write++ = c;
			*write++ = d;
		}

		// Create our shape.
		shape.instantiate();
		shape->set_faces(faces);

		mesh.shape3d = shape;
	} else if (bounds_size.x > 0.0 && bounds_size.y > 0.0) {
		// We can use a box shape here
		Ref<BoxShape3D> box_shape;
		box_shape.instantiate();
		box_shape->set_size(Vector3(bounds_size.x, bounds_size.y, in_thickness));

		mesh.shape3d = box_shape;
	}

	return mesh.shape3d;
}
#endif // PHYSICS_SPATIAL_DISABLED

////////////////////////////////////////////////////////////////////////////
// OpenXRSpatialPlaneTrackingCapability

OpenXRSpatialPlaneTrackingCapability *OpenXRSpatialPlaneTrackingCapability::singleton = nullptr;

OpenXRSpatialPlaneTrackingCapability *OpenXRSpatialPlaneTrackingCapability::get_singleton() {
	return singleton;
}

OpenXRSpatialPlaneTrackingCapability::OpenXRSpatialPlaneTrackingCapability() {
	singleton = this;
}

OpenXRSpatialPlaneTrackingCapability::~OpenXRSpatialPlaneTrackingCapability() {
	singleton = nullptr;
}

void OpenXRSpatialPlaneTrackingCapability::register_members() {
	ClassRegistry::bind_method(D_METHOD("is_supported"), &OpenXRSpatialPlaneTrackingCapability::is_supported);
	ClassRegistry::bind_method(D_METHOD("start_entity_discovery", "spatial_context", "component_data", "next_snapshot_create", "next_snapshot_query", "user_callback"), &OpenXRSpatialPlaneTrackingCapability::start_entity_discovery, DEFVAL(Variant()), DEFVAL(Variant()), DEFVAL(Callable()));

	ClassRegistry::bind_method(D_METHOD("get_built_in_tracking_state"), &OpenXRSpatialPlaneTrackingCapability::get_built_in_tracking_state);
	ClassRegistry::bind_method(D_METHOD("start_built_in_tracking"), &OpenXRSpatialPlaneTrackingCapability::start_built_in_tracking);
	ClassRegistry::bind_method(D_METHOD("stop_built_in_tracking", "clear_trackers"), &OpenXRSpatialPlaneTrackingCapability::stop_built_in_tracking, DEFVAL(true));
}

HashMap<String, bool *> OpenXRSpatialPlaneTrackingCapability::get_requested_extensions(XrVersion in_version_arg) {
	HashMap<String, bool *> request_extensions;

	if (GET_PROJECT_SETTING_CACHED(bool, "xr/openxr/extensions/spatial_entity/enabled") && GET_PROJECT_SETTING_CACHED(bool, "xr/openxr/extensions/spatial_entity/enable_plane_tracking")) {
		request_extensions[XR_EXT_SPATIAL_PLANE_TRACKING_EXTENSION_NAME] = &spatial_plane_tracking_ext;
	}

	return request_extensions;
}

void OpenXRSpatialPlaneTrackingCapability::on_session_created(const XrSession in_session_arg) {
	OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
	RETURN_IF_NULL(se_extension);

	if (!spatial_plane_tracking_ext) {
		return;
	}

	spatial_plane_tracking_supported = se_extension->supports_capability(XR_SPATIAL_CAPABILITY_PLANE_TRACKING_EXT);
	if (!spatial_plane_tracking_supported) {
		// Supported by XR runtime but not by device? We're done.
		return;
	}

	se_extension->connect(CACHED_NAME("spatial_discovery_recommended"), member_callable(this, &OpenXRSpatialPlaneTrackingCapability::_on_spatial_discovery_recommended));

	if (GET_PROJECT_SETTING_CACHED(bool, "xr/openxr/extensions/spatial_entity/enable_builtin_plane_detection")) {
		// Start our built in tracking.
		start_built_in_tracking();
	}
}

void OpenXRSpatialPlaneTrackingCapability::on_session_destroyed() {
	if (!spatial_plane_tracking_supported) {
		return;
	}
	spatial_plane_tracking_supported = false;

	OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
	RETURN_IF_NULL(se_extension);

	// Stop our built in tracking (if applicable), this will also clean up any planes previously detected.
	stop_built_in_tracking();

	se_extension->disconnect(CACHED_NAME("spatial_discovery_recommended"), member_callable(this, &OpenXRSpatialPlaneTrackingCapability::_on_spatial_discovery_recommended));
}

void OpenXRSpatialPlaneTrackingCapability::on_process() {
	if (!spatial_context.is_valid()) {
		return;
	}

	// Protection against plane discovery happening too often.
	if (discovery_cooldown > 0) {
		discovery_cooldown--;
	}

	// Check if we need to start our discovery.
	if (need_discovery && discovery_cooldown == 0 && !discovery_query_result.is_valid()) {
		need_discovery = false;
		discovery_cooldown = 60; // Set our cooldown to 60 frames, it doesn't need to be an exact science.

		if (plane_component_data.is_empty()) {
			if (plane_configuration.is_null()) {
				plane_configuration.instantiate();
			}

			// We always need a query result data object, and it must be first
			Ref<OpenXRSpatialQueryResultData> query_result_data;
			query_result_data.instantiate();
			plane_component_data.push_back(query_result_data);

			// Base our plane_component_data on the component types used in plane_configuration
			XrSpatialCapabilityConfigurationBaseHeaderEXT *config = plane_configuration->get_configuration();
			for (uint32_t i = 0; i < config->enabledComponentCount; ++i) {
				switch (config->enabledComponents[i]) {
					case XR_SPATIAL_COMPONENT_TYPE_BOUNDED_2D_EXT: {
						Ref<OpenXRSpatialComponentBounded2DList> bounded2d_list;
						bounded2d_list.instantiate();
						plane_component_data.push_back(bounded2d_list);
						break;
					}
					case XR_SPATIAL_COMPONENT_TYPE_PLANE_ALIGNMENT_EXT: {
						Ref<OpenXRSpatialComponentPlaneAlignmentList> alignment_list;
						alignment_list.instantiate();
						plane_component_data.push_back(alignment_list);
						break;
					}
					case XR_SPATIAL_COMPONENT_TYPE_MESH_2D_EXT: {
						Ref<OpenXRSpatialComponentMesh2DList> mesh2d_list;
						mesh2d_list.instantiate();
						plane_component_data.push_back(mesh2d_list);
						break;
					}
					case XR_SPATIAL_COMPONENT_TYPE_POLYGON_2D_EXT: {
						Ref<OpenXRSpatialComponentPolygon2DList> poly2d_list;
						poly2d_list.instantiate();
						plane_component_data.push_back(poly2d_list);
						break;
					}
					case XR_SPATIAL_COMPONENT_TYPE_PLANE_SEMANTIC_LABEL_EXT: {
						Ref<OpenXRSpatialComponentPlaneSemanticLabelList> label_list;
						label_list.instantiate();
						plane_component_data.push_back(label_list);
						break;
					}
					default:
						PRINT_WARNING("Unexpected plane component; ignoring");
						break;
				}
			}
		}

		discovery_query_result = start_entity_discovery(spatial_context, plane_component_data);
	}
}

Ref<OpenXRFutureResult> OpenXRSpatialPlaneTrackingCapability::start_entity_discovery(RID in_spatial_context, TypedArray<OpenXRSpatialComponentData> in_component_data, Ref<OpenXRStructureBase> in_next_snapshot_create, Ref<OpenXRStructureBase> in_next_snapshot_query, const Callable &in_user_callback) {
	OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
	RETURN_VALUE_IF_NULL(se_extension, nullptr);
	return se_extension->discover_spatial_entities_with_component_data(in_spatial_context, in_component_data, in_next_snapshot_create, member_callable(this, &OpenXRSpatialPlaneTrackingCapability::_process_snapshot).bind(in_spatial_context, in_component_data, in_next_snapshot_query, in_user_callback));
}

bool OpenXRSpatialPlaneTrackingCapability::is_supported() {
	return spatial_plane_tracking_supported;
}

bool OpenXRSpatialPlaneTrackingCapability::start_built_in_tracking() {
	RETURN_VALUE_IF(builtin_tracking_state > 0, false);

	builtin_tracking_state = OpenXRSpatialEntityExtension::TrackingState::TRACKING_SETTING_UP;

	// Start by creating our spatial context
	built_in_future = _create_spatial_context();
	if (built_in_future.is_null()) {
		builtin_tracking_state = OpenXRSpatialEntityExtension::TrackingState::TRACKING_SETUP_FAILED;
		return false;
	}

	return true;
}

void OpenXRSpatialPlaneTrackingCapability::stop_built_in_tracking(bool in_clear_trackers) {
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

	// Free our spatial context
	if (spatial_context.is_valid()) {
		OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
		RETURN_IF_NULL(se_extension);

		if (in_clear_trackers && plane_trackers.has(spatial_context)) {
			XRSystem *xr_system = XRSystem::get_singleton();
			RETURN_IF_NULL(xr_system);

			// Free and unregister our anchors
			HashMap<XrSpatialEntityIdEXT, Ref<OpenXRPlaneTracker>> &planes = plane_trackers[spatial_context];
			for (const KeyValue<XrSpatialEntityIdEXT, Ref<OpenXRPlaneTracker>> &plane_tracker : planes) {
				xr_system->remove_tracker(plane_tracker.value);
			}
			plane_trackers.erase(spatial_context);
		}

		se_extension->free_spatial_context(spatial_context);
		spatial_context = RID();
	}
}

////////////////////////////////////////////////////////////////////////////
// Discovery logic
Ref<OpenXRFutureResult> OpenXRSpatialPlaneTrackingCapability::_create_spatial_context() {
	OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
	RETURN_VALUE_IF_NULL(se_extension, nullptr);

	TypedArray<OpenXRSpatialCapabilityConfigurationBaseHeader> capability_configurations;

	// Create our configuration objects.
	plane_configuration.instantiate();
	capability_configurations.push_back(plane_configuration);

	return se_extension->create_spatial_context(capability_configurations, nullptr, member_callable(this, &OpenXRSpatialPlaneTrackingCapability::_on_spatial_context_created), member_callable(this, &OpenXRSpatialPlaneTrackingCapability::_on_spatial_context_creation_failed));
}

void OpenXRSpatialPlaneTrackingCapability::_on_spatial_context_created(RID in_spatial_context) {
	builtin_tracking_state = OpenXRSpatialEntityExtension::TrackingState::TRACKING_ENABLED;
	spatial_context = in_spatial_context;
	need_discovery = true;

	// We don't need our future anymore.
	built_in_future.unref();
}

void OpenXRSpatialPlaneTrackingCapability::_on_spatial_context_creation_failed(int in_xr_result, bool in_is_completion_failure) {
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

void OpenXRSpatialPlaneTrackingCapability::_on_spatial_discovery_recommended(RID in_spatial_context) {
	if (in_spatial_context == spatial_context) {
		// Trigger new discovery.
		need_discovery = true;
	}
}

void OpenXRSpatialPlaneTrackingCapability::_process_snapshot(RID in_snapshot, RID in_spatial_context, TypedArray<OpenXRSpatialComponentData> in_component_data, Ref<OpenXRStructureBase> in_next_snapshot_query, const Callable &in_user_callback) {
	if (in_user_callback.is_valid()) {
		in_user_callback.call(in_snapshot, false);
	}

	OpenXRSpatialEntityExtension *se_extension = OpenXRSpatialEntityExtension::get_singleton();
	RETURN_IF_NULL(se_extension);
	XRSystem *xr_system = XRSystem::get_singleton();
	RETURN_IF_NULL(xr_system);
	OpenXRAPI *openxr_api = OpenXRAPI::get_singleton();
	RETURN_IF_NULL(openxr_api);

	// Make a copy of the planes we have right now, so we know which ones to clean up.
	LocalVector<XrSpatialEntityIdEXT> current_planes;
	HashMap<XrSpatialEntityIdEXT, Ref<OpenXRPlaneTracker>> &planes = plane_trackers[in_spatial_context];
	current_planes.resize(planes.size());
	int p = 0;
	for (const KeyValue<XrSpatialEntityIdEXT, Ref<OpenXRPlaneTracker>> &plane : planes) {
		current_planes[p++] = plane.key;
	}

	// The first must be OpenXRSpatialQueryResultData
	Ref<OpenXRSpatialQueryResultData> query_result_data = in_component_data.is_empty() ? Variant() : in_component_data[0];
	RETURN_IF(query_result_data.is_null());

	Ref<OpenXRSpatialComponentBounded2DList> bounded2d_list;
	Ref<OpenXRSpatialComponentPlaneAlignmentList> alignment_list;
	Ref<OpenXRSpatialComponentMesh2DList> mesh2d_list;
	Ref<OpenXRSpatialComponentPolygon2DList> poly2d_list;
	Ref<OpenXRSpatialComponentPlaneSemanticLabelList> label_list;
	for (Ref<OpenXRSpatialComponentData> data : in_component_data) {
		switch (data->get_component_type()) {
			case XR_SPATIAL_COMPONENT_TYPE_BOUNDED_2D_EXT:
				bounded2d_list = data;
				break;
			case XR_SPATIAL_COMPONENT_TYPE_PLANE_ALIGNMENT_EXT:
				alignment_list = data;
				break;
			case XR_SPATIAL_COMPONENT_TYPE_MESH_2D_EXT:
				mesh2d_list = data;
				break;
			case XR_SPATIAL_COMPONENT_TYPE_POLYGON_2D_EXT:
				poly2d_list = data;
				break;
			case XR_SPATIAL_COMPONENT_TYPE_PLANE_SEMANTIC_LABEL_EXT:
				label_list = data;
				break;
			default:
				// Okay, maybe other data types are being queried that we don't know about
				break;
		}
	}

	if (se_extension->query_snapshot(in_snapshot, in_component_data, in_next_snapshot_query)) {
		// Now loop through our data and update our planes.
		// Q we're assuming entity ID, size and state size are equal, is there ever a situation where they would not be?
		int64_t size = query_result_data->get_capacity();
		for (int64_t i = 0; i < size; i++) {
			XrSpatialEntityIdEXT entity_id = query_result_data->get_entity_id(i);
			XrSpatialEntityTrackingStateEXT entity_state = query_result_data->get_entity_state(i);

			// Erase it from our current planes (if we have it, else this is ignored).
			current_planes.erase(entity_id);

			if (entity_state == XR_SPATIAL_ENTITY_TRACKING_STATE_STOPPED_EXT) {
				// We should only get this status on updates as a prelude to needing to remove this marker.
				// So we just update the status.
				if (planes.has(entity_id)) {
					Ref<OpenXRPlaneTracker> plane_tracker = planes[entity_id];
					plane_tracker->invalidate_pose(CACHED_NAME("default"));
					plane_tracker->set_spatial_tracking_state(XR_SPATIAL_ENTITY_TRACKING_STATE_STOPPED_EXT);
				}
			} else {
				// Process our entity
				bool add_to_xr_system = false;
				Ref<OpenXRPlaneTracker> plane_tracker;

				if (planes.has(entity_id)) {
					// We know about this one already
					plane_tracker = planes[entity_id];
				} else {
					// Create a new anchor
					plane_tracker.instantiate();
					plane_tracker->set_spatial_context(in_spatial_context);
					plane_tracker->set_entity(se_extension->make_spatial_entity(se_extension->get_spatial_snapshot_context(in_snapshot), entity_id));
					planes[entity_id] = plane_tracker;

					add_to_xr_system = true;
				}

				// Handle component data
				if (entity_state == XR_SPATIAL_ENTITY_TRACKING_STATE_PAUSED_EXT) {
					plane_tracker->invalidate_pose(CACHED_NAME("default"));
					plane_tracker->set_spatial_tracking_state(XR_SPATIAL_ENTITY_TRACKING_STATE_PAUSED_EXT);

					// No further component data will be valid in this state, we need to ignore it!
				} else if (entity_state == XR_SPATIAL_ENTITY_TRACKING_STATE_TRACKING_EXT) {
					if (bounded2d_list.is_valid()) {
						Transform3D transform = bounded2d_list->get_center_pose(i);
						plane_tracker->set_pose(CACHED_NAME("default"), transform, Vector3(), Vector3());
						plane_tracker->set_spatial_tracking_state(XR_SPATIAL_ENTITY_TRACKING_STATE_TRACKING_EXT);
					}

					if (alignment_list.is_valid()) {
						// Process our component data.
						plane_tracker->set_bounds_size(bounded2d_list->get_size(i));
						plane_tracker->set_plane_alignment((OpenXRSpatialComponentPlaneAlignmentList::PlaneAlignment)alignment_list->get_plane_alignment(i));
					}

					if (mesh2d_list.is_valid()) {
						XrSpatialBufferIdEXT vertex_buffer_id = mesh2d_list->get_vertex_buffer_id(i);
						XrSpatialBufferIdEXT index_buffer_id = mesh2d_list->get_index_buffer_id(i);
						if (plane_tracker->get_vertex_buffer_id() != vertex_buffer_id || plane_tracker->get_index_buffer_id() != index_buffer_id) {
							plane_tracker->set_mesh_data_with_buffer_ids(mesh2d_list->get_transform(i), mesh2d_list->get_vertices(in_snapshot, i), mesh2d_list->get_indices(in_snapshot, i), vertex_buffer_id, index_buffer_id);
						}
					} else if (poly2d_list.is_valid()) {
						XrSpatialBufferIdEXT vertex_buffer_id = poly2d_list->get_vertex_buffer_id(i);
						if (plane_tracker->get_vertex_buffer_id() != vertex_buffer_id || plane_tracker->get_index_buffer_id() != XR_NULL_SPATIAL_BUFFER_ID_EXT) {
							plane_tracker->set_mesh_data_with_buffer_ids(poly2d_list->get_transform(i), poly2d_list->get_vertices(in_snapshot, i), PackedInt32Array(), vertex_buffer_id, XR_NULL_SPATIAL_BUFFER_ID_EXT);
						}
					} else {
						// Just in case we set this before.
						plane_tracker->clear_mesh_data();
					}

					if (label_list.is_valid()) {
						switch (label_list->get_plane_semantic_label(i)) {
							case XR_SPATIAL_PLANE_SEMANTIC_LABEL_UNCATEGORIZED_EXT: {
								plane_tracker->set_plane_label("Uncategorized plane");
							} break;
							case XR_SPATIAL_PLANE_SEMANTIC_LABEL_FLOOR_EXT: {
								plane_tracker->set_plane_label("Floor plane");
							} break;
							case XR_SPATIAL_PLANE_SEMANTIC_LABEL_WALL_EXT: {
								plane_tracker->set_plane_label("Wall plane");
							} break;
							case XR_SPATIAL_PLANE_SEMANTIC_LABEL_CEILING_EXT: {
								plane_tracker->set_plane_label("Ceiling plane");
							} break;
							case XR_SPATIAL_PLANE_SEMANTIC_LABEL_TABLE_EXT: {
								plane_tracker->set_plane_label("Table plane");
							} break;
							default: {
								plane_tracker->set_plane_label("Unknown plane");
							} break;
						}
					}
				}

				if (add_to_xr_system) {
					// Register with XR server
					xr_system->add_tracker(plane_tracker);
				}
			}
		}

		// Remove any planes that are no longer there...
		for (const XrSpatialEntityIdEXT &entity_id : current_planes) {
			if (planes.has(entity_id)) {
				Ref<OpenXRPlaneTracker> plane_tracker = planes[entity_id];

				// Just in case there are still references out there to this marker,
				// reset some stuff.
				plane_tracker->invalidate_pose(CACHED_NAME("default"));
				plane_tracker->set_spatial_tracking_state(XR_SPATIAL_ENTITY_TRACKING_STATE_STOPPED_EXT);

				// Remove it from our XRSystem
				xr_system->remove_tracker(plane_tracker);

				// Remove it from our trackers
				planes.erase(entity_id);
			}
		}
	}

	if (in_user_callback.is_valid()) {
		in_user_callback.call(in_snapshot, true);
	}

	// Now that we're done, clean up our snapshot!
	se_extension->free_spatial_snapshot(in_snapshot);

	// And if this was our discovery snapshot, lets reset it
	if (discovery_query_result.is_valid() && discovery_query_result->get_result_value() == in_snapshot) {
		discovery_query_result.unref();
	}
}
