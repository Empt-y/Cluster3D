@tool
extends EditorPlugin

const InspectorPlugin := preload("res://addons/cluster_3d/inspector_plugin.gd")

var inspector_plugin: EditorInspectorPlugin


func _enter_tree() -> void:
	inspector_plugin = InspectorPlugin.new()
	inspector_plugin.undo_redo = get_undo_redo()
	add_inspector_plugin(inspector_plugin)


func _exit_tree() -> void:
	remove_inspector_plugin(inspector_plugin)
