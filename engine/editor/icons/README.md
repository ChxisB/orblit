# Editor icons

This folder contains all the icons used by Orblit editor (except for platform
icons which are located in their respective platform folder).

Most icons are Lucide files in `lucide/`. `lucide_map.txt` gives each editor
icon name, the Lucide file that draws it and the color that replaces
`currentColor`. The theme maps that colour for light and dark editors, so keep
the colors of the old art. `lucide_avalonia_only.txt` names the icons only the
Avalonia editor draws.

The drawn `*.svg` files here have no Lucide equal. They are the logo, the
control parts, the animation key frames and the gizmo handles.

To add an icon, copy its file from a Lucide release into `lucide/`, run the
svgo hook on it, add a line to the map and run `generate_avalonia_icons.py`.
Lucide's license text is in `lucide/LICENSE` and ships beside the editor.
