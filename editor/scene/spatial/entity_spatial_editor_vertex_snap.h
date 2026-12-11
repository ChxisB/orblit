/**************************************************************************/
/*  entity_spatial_editor_vertex_snap.h                                   */

#pragma once

class Entity;

// Vertex snapping takes its vertices from the meshes of geometry, or from the collision shapes
// when the snap uses collision.
namespace EntityVertexSnap {

bool is_snap_source(Entity *in_node, bool in_use_collision);

// Whether the node or one of its descendants is a snap source.
bool has_snap_target(Entity *in_node, bool in_use_collision);

} //namespace EntityVertexSnap
