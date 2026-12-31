/**************************************************************************/
/*  destructible.cpp                                                      */

#include "destructible.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"
#include "scene/resources/spatial/convex_polygon_shape_spatial.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/spatial/physics/collision_shape_spatial.h"
#include "scene/spatial/physics/rigid_body_spatial.h"

static void gather_meshes(Entity *in_node, LocalVector<MeshInstance3D *> &out_meshes) {
	MeshInstance3D *mesh = Object::cast_to<MeshInstance3D>(in_node);
	if (mesh && mesh->get_mesh().is_valid()) {
		out_meshes.push_back(mesh);
	}
	for (int i = 0; i < in_node->get_child_count(); i++) {
		gather_meshes(in_node->get_child(i), out_meshes);
	}
}

// The smallest box in global space that holds every mesh.
static AABB bounds_of(const LocalVector<MeshInstance3D *> &in_meshes) {
	AABB bounds = in_meshes[0]->get_global_transform().xform(in_meshes[0]->get_aabb());
	for (MeshInstance3D *mesh : in_meshes) {
		bounds.merge_with(mesh->get_global_transform().xform(mesh->get_aabb()));
	}
	return bounds;
}

// A convex hull is cheap to collide with and close enough for a falling lump.
static void add_hull(RigidBody3D *in_body, const MeshInstance3D *in_mesh) {
	const Ref<ConvexPolygonShape3D> shape = in_mesh->get_mesh()->create_convex_shape();
	if (shape.is_null()) {
		return;
	}
	// The points carry the mesh's scale, because a collision shape cannot be scaled.
	const Transform3D to_body = in_body->get_global_transform().affine_inverse() * in_mesh->get_global_transform();
	Vector<Vector3> points = shape->get_points();
	Vector3 *write = points.ptrw();
	for (int i = 0; i < points.size(); i++) {
		write[i] = to_body.xform(write[i]);
	}
	shape->set_points(points);

	CollisionShape3D *collision = heap_new(CollisionShape3D);
	collision->set_shape(shape);
	in_body->add_child(collision);
}

void Destructible3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			// The editor shows the pieces as they were authored, so a saved scene never holds the bodies.
			if (!Engine::get_singleton()->is_editor_hint()) {
				_build();
			}
		} break;
	}
}

void Destructible3D::_build() {
	LocalVector<Entity3D *> children;
	for (int i = 0; i < get_child_count(); i++) {
		Entity3D *child = Object::cast_to<Entity3D>(get_child(i));
		if (child) {
			children.push_back(child);
		}
	}
	for (Entity3D *child : children) {
		_add_piece(child);
	}
	_link();
}

void Destructible3D::_add_piece(Entity3D *in_child) {
	LocalVector<MeshInstance3D *> meshes;
	gather_meshes(in_child, meshes);
	if (meshes.is_empty()) {
		return;
	}

	Piece piece;
	piece.bounds = bounds_of(meshes);

	RigidBody3D *body = heap_new(RigidBody3D);
	body->set_name(String(in_child->get_name()) + "Body");
	body->set_freeze_enabled(true);
	body->set_collision_layer(collision_layer);
	add_child(body);
	// The body sits in the middle of the piece, so a freed piece tumbles about its own middle.
	body->set_global_transform(Transform3D(Basis(), piece.bounds.get_center()));
	for (MeshInstance3D *mesh : meshes) {
		add_hull(body, mesh);
	}
	in_child->reparent(body);

	piece.body = body->get_instance_id();
	pieces.push_back(piece);
}

void Destructible3D::_link() {
	real_t lowest = INFINITY;
	for (const Piece &piece : pieces) {
		lowest = MIN(lowest, piece.bounds.position.y);
	}
	for (uint32_t i = 0; i < pieces.size(); i++) {
		pieces[i].support = pieces[i].bounds.position.y <= lowest + join_distance;
		const AABB reach = pieces[i].bounds.grow(join_distance);
		for (uint32_t j = i + 1; j < pieces.size(); j++) {
			if (reach.intersects(pieces[j].bounds)) {
				pieces[i].touching.push_back(j);
				pieces[j].touching.push_back(i);
			}
		}
	}
}

void Destructible3D::blast(const Vector3 &in_point, float in_radius, float in_speed) {
	int freed = 0;
	for (Piece &piece : pieces) {
		// Drawn for every piece, so which pieces stand does not change how the next one breaks.
		const float reach = in_radius * (1.0f + ragged_edge * (random.randf() - 0.5f));
		const RigidBody3D *body = ObjectRegistry::get_instance<RigidBody3D>(piece.body);
		if (!piece.standing || !body) {
			continue;
		}
		const Vector3 away = body->get_global_position() - in_point;
		const float distance = away.length();
		if (distance > reach) {
			continue;
		}
		const float speed = in_speed * (1.0f - 0.5f * distance / MAX(reach, (float)CMP_EPSILON));
		_release(piece, away.normalized() * speed);
		freed++;
	}
	if (freed == 0) {
		return;
	}
	if (collapse) {
		freed += _drop_unheld();
	}
	_unwedge();
	emit_signal(CACHED_NAME("broke"), freed);
}

void Destructible3D::_release(Piece &in_piece, const Vector3 &in_velocity) {
	in_piece.standing = false;
	RigidBody3D *body = ObjectRegistry::get_instance<RigidBody3D>(in_piece.body);
	if (!body) {
		return;
	}
	body->set_collision_layer(debris_layer);
	body->set_collision_mask(debris_mask);
	// Debris is thin and fast, so without this it passes through floors.
	body->set_use_continuous_collision_detection(true);
	body->set_freeze_enabled(false);
	body->set_linear_velocity(in_velocity);
	const Vector3 axis(random.randf() - 0.5f, random.randf() - 0.5f, random.randf() - 0.5f);
	body->set_angular_velocity(axis * 2.0f * spin);
}

int Destructible3D::_drop_unheld() {
	LocalVector<bool> held;
	held.resize(pieces.size());
	LocalVector<uint32_t> open;
	for (uint32_t i = 0; i < pieces.size(); i++) {
		held[i] = pieces[i].standing && pieces[i].support;
		if (held[i]) {
			open.push_back(i);
		}
	}
	for (uint32_t next = 0; next < open.size(); next++) {
		for (const uint32_t other : pieces[open[next]].touching) {
			if (pieces[other].standing && !held[other]) {
				held[other] = true;
				open.push_back(other);
			}
		}
	}
	int fallen = 0;
	for (uint32_t i = 0; i < pieces.size(); i++) {
		if (pieces[i].standing && !held[i]) {
			_release(pieces[i], Vector3());
			fallen++;
		}
	}
	return fallen;
}

// A freed piece wedges against the ones it was built against. Passing those beside and above it lets it
// leave cleanly, and it still rests on the ones below.
void Destructible3D::_unwedge() {
	for (const Piece &piece : pieces) {
		RigidBody3D *body = ObjectRegistry::get_instance<RigidBody3D>(piece.body);
		if (piece.standing || !body) {
			continue;
		}
		const real_t height = piece.bounds.get_center().y - 0.01f;
		for (const uint32_t other : piece.touching) {
			const Piece &next = pieces[other];
			RigidBody3D *beside = ObjectRegistry::get_instance<RigidBody3D>(next.body);
			if (next.standing && beside && next.bounds.get_center().y >= height) {
				body->add_collision_exception_with(beside);
			}
		}
	}
}

int Destructible3D::get_standing_count() const {
	int standing = 0;
	for (const Piece &piece : pieces) {
		standing += piece.standing ? 1 : 0;
	}
	return standing;
}

void Destructible3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_collision_layer", "layer"), &Destructible3D::set_collision_layer);
	ClassRegistry::bind_method(D_METHOD("get_collision_layer"), &Destructible3D::get_collision_layer);
	ClassRegistry::bind_method(D_METHOD("set_debris_layer", "layer"), &Destructible3D::set_debris_layer);
	ClassRegistry::bind_method(D_METHOD("get_debris_layer"), &Destructible3D::get_debris_layer);
	ClassRegistry::bind_method(D_METHOD("set_debris_mask", "mask"), &Destructible3D::set_debris_mask);
	ClassRegistry::bind_method(D_METHOD("get_debris_mask"), &Destructible3D::get_debris_mask);
	ClassRegistry::bind_method(D_METHOD("set_spin", "spin"), &Destructible3D::set_spin);
	ClassRegistry::bind_method(D_METHOD("get_spin"), &Destructible3D::get_spin);
	ClassRegistry::bind_method(D_METHOD("set_ragged_edge", "ragged_edge"), &Destructible3D::set_ragged_edge);
	ClassRegistry::bind_method(D_METHOD("get_ragged_edge"), &Destructible3D::get_ragged_edge);
	ClassRegistry::bind_method(D_METHOD("set_join_distance", "distance"), &Destructible3D::set_join_distance);
	ClassRegistry::bind_method(D_METHOD("get_join_distance"), &Destructible3D::get_join_distance);
	ClassRegistry::bind_method(D_METHOD("set_collapse", "collapse"), &Destructible3D::set_collapse);
	ClassRegistry::bind_method(D_METHOD("is_collapse_enabled"), &Destructible3D::is_collapse_enabled);
	ClassRegistry::bind_method(D_METHOD("blast", "point", "radius", "speed"), &Destructible3D::blast);
	ClassRegistry::bind_method(D_METHOD("get_piece_count"), &Destructible3D::get_piece_count);
	ClassRegistry::bind_method(D_METHOD("get_standing_count"), &Destructible3D::get_standing_count);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "collapse"), "set_collapse", "is_collapse_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "join_distance", PROPERTY_HINT_RANGE, "0,2,0.01,or_greater,suffix:m"), "set_join_distance", "get_join_distance");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "ragged_edge", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_ragged_edge", "get_ragged_edge");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "spin", PROPERTY_HINT_RANGE, "0,20,0.1,or_greater,suffix:rad/s"), "set_spin", "get_spin");
	ADD_GROUP("Collision", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "collision_layer", PROPERTY_HINT_LAYERS_3D_PHYSICS), "set_collision_layer", "get_collision_layer");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "debris_layer", PROPERTY_HINT_LAYERS_3D_PHYSICS), "set_debris_layer", "get_debris_layer");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "debris_mask", PROPERTY_HINT_LAYERS_3D_PHYSICS), "set_debris_mask", "get_debris_mask");

	ADD_SIGNAL(MethodInfo("broke", PropertyInfo(Variant::INT, "pieces")));
}
