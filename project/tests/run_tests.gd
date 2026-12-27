# Runs the tests that are built into debug builds. See tests/tests.h
extends SceneTree


func _initialize() -> void:
	# Wait until everything in the tree is ready
	process_frame.connect(_run, CONNECT_ONE_SHOT)


func _run() -> void:
	if not ClassDB.class_exists(&"Cluster3DTestRunner"):
		printerr("This isn't a debug build of Cluster3D, or it couldn't be loaded")
		quit(1)
		return
	var failures: int = ClassDB.class_call_static(&"Cluster3DTestRunner", &"run", root, ",".join(OS.get_cmdline_user_args()))
	quit(1 if failures > 0 else 0)
