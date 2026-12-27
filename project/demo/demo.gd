@tool
# A field of detailed rocks. Press C to switch between clusters and Godot's normal levels of detail.
# Hold the right mouse button to look around, and use WASD, Q and E to move.
extends Node3D

const ROCK_SUBDIVISIONS := 120 # Per side of a cube. The rock has 12 * (this + 1)^2 triangles
const COUNT := 2000
const FIELD_SIZE := 160.0

var speed := 8.0
var rocks: ClusterMultiMeshInstance3D
var single: ClusterInstance3D

@onready var camera: Camera3D = $Camera3D
@onready var label: Label = $Label


func _ready() -> void:
	var mesh := _make_rock()
	var multimesh := MultiMesh.new()
	multimesh.transform_format = MultiMesh.TRANSFORM_3D
	multimesh.mesh = mesh
	multimesh.instance_count = COUNT
	var random := RandomNumberGenerator.new()
	random.seed = 1
	for i in COUNT:
		var basis := Basis.from_euler(Vector3(random.randf(), random.randf(), random.randf()) * TAU).scaled(Vector3.ONE * random.randf_range(0.3, 1.4))
		multimesh.set_instance_transform(i, Transform3D(basis, Vector3(random.randf_range(-0.5, 0.5) * FIELD_SIZE, 0.0, random.randf_range(-0.5, 0.5) * FIELD_SIZE)))
	rocks = ClusterMultiMeshInstance3D.new()
	rocks.multimesh = multimesh
	add_child(rocks)
	single = ClusterInstance3D.new()
	single.mesh = mesh
	single.position = Vector3(0.0, 3.0, 0.0)
	add_child(single)


# A cube pushed into the shape of a rock with noise
func _make_rock() -> ArrayMesh:
	var box := BoxMesh.new()
	box.subdivide_width = ROCK_SUBDIVISIONS
	box.subdivide_height = ROCK_SUBDIVISIONS
	box.subdivide_depth = ROCK_SUBDIVISIONS
	var noise := FastNoiseLite.new()
	noise.seed = 7
	noise.frequency = 0.8
	noise.fractal_type = FastNoiseLite.FRACTAL_RIDGED
	noise.fractal_octaves = 6
	var arrays := box.get_mesh_arrays()
	var vertices: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
	for i in vertices.size():
		var direction := vertices[i].normalized()
		vertices[i] = direction * (1.0 + 0.3 * noise.get_noise_3dv(direction)) * Vector3(1.4, 0.9, 1.1)
	arrays[Mesh.ARRAY_VERTEX] = vertices
	# With levels of detail, as an imported mesh has
	var importer := ImporterMesh.new()
	var tool := SurfaceTool.new()
	tool.create_from_arrays(arrays)
	tool.generate_normals()
	var material := StandardMaterial3D.new()
	material.albedo_color = Color(0.45, 0.42, 0.38)
	material.roughness = 0.9
	importer.add_surface(Mesh.PRIMITIVE_TRIANGLES, tool.commit_to_arrays(), [], {}, material)
	importer.generate_lods(60.0, 25.0, [])
	return importer.get_mesh()


func _process(delta: float) -> void:
	if Engine.is_editor_hint():
		return
	var direction := Vector3(
		float(Input.is_physical_key_pressed(KEY_D)) - float(Input.is_physical_key_pressed(KEY_A)),
		float(Input.is_physical_key_pressed(KEY_E)) - float(Input.is_physical_key_pressed(KEY_Q)),
		float(Input.is_physical_key_pressed(KEY_S)) - float(Input.is_physical_key_pressed(KEY_W)))
	camera.translate_object_local(direction.normalized() * speed * delta)
	single.rotate_y(delta * 0.3)
	var renderer := rocks.get_cluster_renderer()
	label.text = "%s\n%d fps\nTriangles: %s\nC: Clusters on or off" % [
		rocks.get_cluster_status(), Engine.get_frames_per_second(),
		"%.2f million" % (renderer.get_drawn_triangle_count() / 1e6) if renderer else "not counted"]


func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventKey and event.pressed and event.physical_keycode == KEY_C:
		rocks.use_clusters = not rocks.use_clusters
		single.use_clusters = rocks.use_clusters
	elif event is InputEventMouseButton and event.button_index == MOUSE_BUTTON_RIGHT:
		Input.mouse_mode = Input.MOUSE_MODE_CAPTURED if event.pressed else Input.MOUSE_MODE_VISIBLE
	elif event is InputEventMouseMotion and Input.mouse_mode == Input.MOUSE_MODE_CAPTURED:
		camera.rotation.y -= event.relative.x * 0.003
		camera.rotation.x = clampf(camera.rotation.x - event.relative.y * 0.003, -1.55, 1.55)
