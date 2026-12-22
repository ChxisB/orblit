/**************************************************************************/
/*  stage_dock_clipboard_rules.h                                          */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/list.h"
#include "core/io/resource.h"
#include "scene/stage/entity.h"

// Rules about what a pasted or replacing entity takes over from its source.
namespace StageClipboardRules {

using ResourceRemap = HashMap<Ref<Resource>, Ref<Resource>>;

// Adds a copy of every built-in resource that the entity or its children changed from the default.
// Resources that still hold their default value stay shared.
void remap_changed_resources(Entity *in_entity, ResourceRemap &io_remap);

// Adds a copy of the resource and of every built-in resource it holds.
void remap_resource_graph(const Ref<Resource> &in_resource, ResourceRemap &io_remap);

// True when pasting would put a scene inside itself.
bool would_nest_scene(const Entity *in_scene_root, const List<Entity *> &in_clipboard);

// Gives the replacement the position, rotation and scale of the entity it replaces.
// Only entities of the same family (2D or 3D) carry a transform over.
void carry_transform(const Entity *in_from, Entity *in_to);

// Gives the new entity the position, rotation and scale of the old one, when both are 2D or both are 3D.
// Unlike `carry_transform`, a skew in the old entity is not passed on.
void carry_placement(const Entity *in_from, Entity *in_to);

} //namespace StageClipboardRules
