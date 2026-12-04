/**************************************************************************/
/*  os_macos_sandbox.h                                                    */

#pragma once

#import <Foundation/Foundation.h>

// A sandboxed app keeps access to the folders the user picked as security-scoped
// bookmarks in the user defaults.
NSArray *macos_stored_bookmarks();

// Replaces the stored bookmarks. Nil removes them.
void macos_store_bookmarks(NSArray *in_bookmarks);

// Returns nil when the bookmark is stale or cannot be resolved.
NSURL *macos_resolve_bookmark(id in_bookmark);
