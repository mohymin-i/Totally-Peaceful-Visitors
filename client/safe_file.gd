class_name SafeFile
## Writes files that players would miss.


## Replaces the file in one step, so that a crash cannot leave half of one. Returns whether it worked.
static func write(path: String, text: String) -> bool:
	DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path(path.get_base_dir()))
	var file := FileAccess.open(path + ".new", FileAccess.WRITE)
	var stored := file != null and file.store_string(text)
	if file != null:
		file.close()
	return stored and DirAccess.rename_absolute(ProjectSettings.globalize_path(path + ".new"),
			ProjectSettings.globalize_path(path)) == OK


static func remove(path: String) -> void:
	DirAccess.remove_absolute(ProjectSettings.globalize_path(path))
