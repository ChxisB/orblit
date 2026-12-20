/**************************************************************************/
/*  template_parts.h                                                      */

#pragma once

#include "core/config/project_settings.h"
#include "core/input/input_enums.h"
#include "core/math/color.h"
#include "core/math/vector2.h"
#include "core/math/vector3.h"
#include "core/os/keyboard.h"
#include "core/string/ustring.h"
#include "scene/resources/material.h"

class CanvasLayer;
class CharacterBody3D;
class Entity;
class Entity3D;
class Label;
class StaticBody3D;

// The pieces more than one project template builds its scene from.
namespace TemplateParts {

// A module's node, made by name so a build without that module still saves a scene.
Entity *make_from_module(const char *in_class, const String &in_name_arg);
Ref<StandardMaterial3D> matte(const Color &in_albedo);
// A box that blocks the body: a static body with a mesh and a matching shape.
StaticBody3D *add_block(Entity3D *in_root, const String &in_name_arg, const Vector3 &in_size_arg, const Vector3 &in_position);
void add_daylight(Entity3D *in_root);
CharacterBody3D *add_player(Entity3D *in_root);
// The sampler reads the keys and the mouse and hands them to the controller.
// It takes the pointer, so the mouse turns the view.
Entity *add_controller(CharacterBody3D *in_player, const char *in_class);
// The layer the template's text sits on, and a line of text on it.
CanvasLayer *add_screen(Entity3D *in_root);
Label *add_label(CanvasLayer *in_screen, const String &in_name_arg, const String &in_text, const Point2 &in_at);

// A second key may be Key::NONE.
void add_key_action(ProjectSettings::CustomMap &out_settings, const String &in_name_arg, Key in_key, Key in_alternate = Key::NONE);
void add_mouse_action(ProjectSettings::CustomMap &out_settings, const String &in_name_arg, MouseButton in_button);
// Walking, jumping, sprinting and crouching, as the controllers read them.
void add_movement_actions(ProjectSettings::CustomMap &out_settings);

} // namespace TemplateParts
