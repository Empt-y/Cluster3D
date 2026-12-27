@tool
# Adds a button that saves the clusters of a node to a file, so they aren't built whenever the scene is loaded
extends EditorInspectorPlugin

var undo_redo: EditorUndoRedoManager


func _can_handle(object: Object) -> bool:
	return object is ClusterInstance3D or object is ClusterMultiMeshInstance3D


func _parse_property(object: Object, _type: Variant.Type, name: String, _hint: PropertyHint, _hint_string: String, _usage: int, _wide: bool) -> bool:
	if name == "cluster_error": # The button goes above it, right below cluster_mesh
		var button := Button.new()
		button.text = "Save Clusters..."
		button.tooltip_text = "Builds the clusters of this mesh and saves them to a file, so they don't need to be built whenever it is loaded."
		button.disabled = get_mesh(object) == null
		button.pressed.connect(_on_save_pressed.bind(object))
		add_custom_control(button)
	return false


static func get_mesh(node: Object) -> Mesh:
	if node is MultiMeshInstance3D:
		return node.multimesh.mesh if node.multimesh else null
	return node.mesh


# Beside the mesh, or the scene if the mesh isn't in a file
static func get_default_path(node: Node3D) -> String:
	var mesh := get_mesh(node)
	var path := mesh.resource_path.get_slice("::", 0)
	if path.is_empty() and node.owner:
		path = node.owner.scene_file_path
	var file := mesh.resource_name if mesh.resource_name else str(node.name)
	return (path.get_base_dir() if path else "res://").path_join(file.validate_filename().to_snake_case() + "_clusters.res")


func _on_save_pressed(node: Node3D) -> void:
	var dialog := EditorFileDialog.new()
	dialog.file_mode = EditorFileDialog.FILE_MODE_SAVE_FILE
	dialog.add_filter("*.res", "Clusters")
	dialog.current_path = node.cluster_mesh.resource_path if node.cluster_mesh and node.cluster_mesh.resource_path.ends_with(".res") else get_default_path(node)
	dialog.file_selected.connect(func(path: String) -> void:
		if is_instance_valid(node):
			save_clusters(node, path))
	dialog.visibility_changed.connect(func() -> void:
		if not dialog.visible:
			dialog.queue_free())
	EditorInterface.popup_dialog_centered_ratio(dialog, 0.5)


func save_clusters(node: Node3D, path: String) -> Error:
	var clusters := ClusterMesh.new()
	var error := clusters.build(get_mesh(node))
	if error == OK:
		clusters.take_over_path(path)
		error = ResourceSaver.save(clusters, path, ResourceSaver.FLAG_COMPRESS)
	if error != OK:
		EditorInterface.get_editor_toaster().push_toast("Couldn't save clusters: " + error_string(error), EditorToaster.SEVERITY_ERROR)
		return error
	EditorInterface.get_resource_filesystem().update_file(path)
	undo_redo.create_action("Save Clusters")
	undo_redo.add_do_property(node, &"cluster_mesh", clusters)
	undo_redo.add_undo_property(node, &"cluster_mesh", node.cluster_mesh)
	undo_redo.commit_action()
	return OK
