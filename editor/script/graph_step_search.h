/**************************************************************************/
/*  graph_step_search.h                                                   */

#pragma once

#include "core/containers/hash_set.h"
#include "core/containers/vector.h"
#include "core/string/ustring.h"
#include "core/variant/array.h"
#include "core/variant/dictionary.h"

// Finds the steps of a function by the words they show, and walks a list of step ids in reading order.
// A step is its entry in the script document.
namespace GraphStepSearch {

// The heading a step shows, which is its kind in words.
String get_title(const Dictionary &in_step_arg);

// The ids of the steps that show the text in a title, a kind, a pin name or a parameter value, or whose
// number is the text, in reading order. Case is ignored. Empty text finds nothing.
Vector<int> find(const Array &in_steps, const String &in_text);

// The ids of the steps in the set that the function has, in reading order.
Vector<int> find_marked(const Array &in_steps, const HashSet<int> &in_marked);

// The id after the current one, or before it going back. It is the first or last id when no step is current
// or the current one is not in the list, and -1 for an empty list.
int get_next(const Vector<int> &in_ids, int in_current, bool in_forward);

} // namespace GraphStepSearch
