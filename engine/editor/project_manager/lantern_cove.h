/**************************************************************************/
/*  lantern_cove.h                                                        */

#pragma once

class Entity;

// A small harbour at dusk, built from the engine's own nodes. The launcher
// renders it as its art, and it is the Lantern Cove template. No picture
// ships with the editor.
class LanternCove {
public:
	// The caller owns the returned tree. Every node is owned by the root, so
	// the tree packs into a scene.
	static Entity *build();
};
