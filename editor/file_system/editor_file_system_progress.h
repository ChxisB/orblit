/**************************************************************************/
/*  editor_file_system_progress.h                                         */

#pragma once

#include "core/object/message_queue.h"
#include "editor/editor_node.h"

// A progress dialog for a list of steps. Short lists get none, because the dialog would only flash.
class EditorFileSystemListProgress {
public:
	struct Spec {
		String task;
		String label;
		int minimum_total = 2;
		// While the message queue flushes, a modal dialog would block it, so the bar goes to the background.
		bool background_when_flushing = false;
	};

	EditorFileSystemListProgress(const Spec &spec, int total) {
		if (total < spec.minimum_total) {
			return;
		}
		const bool background = spec.background_when_flushing && MessageQueue::get_singleton()->is_flushing();
		progress = heap_new(EditorProgress(spec.task, spec.label, total, false, background));
	}

	EditorFileSystemListProgress(const EditorFileSystemListProgress &) = delete;
	EditorFileSystemListProgress &operator=(const EditorFileSystemListProgress &) = delete;

	~EditorFileSystemListProgress() {
		finish();
	}

	// Closes the dialog before the end of the scope.
	void finish() {
		heap_delete(progress);
		progress = nullptr;
	}

	void step(const String &text, int index) {
		if (progress) {
			progress->step(text, index, false);
		}
	}

private:
	EditorProgress *progress = nullptr;
};
