/**************************************************************************/
/*  open_save_delegate.h                                                  */

#pragma once

#include "core/containers/hash_map.h"
#include "core/variant/typed_array.h"
#include "core/variant/variant.h"

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

@interface OrblitOpenSaveDelegate : NSObject <NSOpenSavePanelDelegate> {
	NSSavePanel *dialog;
	NSMutableArray *allowed_types;
	Vector<Vector<String>> preferred_types;

	HashMap<int, String> ctr_ids;
	Dictionary options;
	int cur_index;
	int ctr_id;

	String root;
}

- (void)makeAccessoryView:(NSSavePanel *)in_panel filters:(const Vector<String> &)in_filters options:(const TypedArray<Dictionary> &)in_options;
- (void)setFileTypes:(NSMutableArray *)in_allowed_types pref:(const Vector<Vector<String>> &)in_preftypes;
- (void)popupOptionAction:(id)in_sender;
- (void)popupCheckAction:(id)in_sender;
- (void)popupFileAction:(id)in_sender;
- (int)getIndex;
- (Dictionary)getSelection;
- (int)setDefaultInt:(const String &)in_name_arg value:(int)in_value;
- (int)setDefaultBool:(const String &)in_name_arg value:(bool)in_value;
- (void)setRootPath:(const String &)in_root_path;
- (String)validateFilename:(const String &)in_path;

@end
