// Copyright © 2026 Cluster3D contributors

#include <algorithm>
#include <vector>

#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/image_texture.hpp>
#include <godot_cpp/classes/orm_material3d.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/plane_mesh.hpp>
#include <godot_cpp/classes/sphere_mesh.hpp>

#include "cluster_instance_3d.h"
#include "cluster_multimesh_instance_3d.h"
#include "tests.h"

using namespace Cluster3DTests;

// Tests that nodes draw their clusters where they are, and draw their own mesh whenever clusters can't be used

namespace {

RenderingServer *rs() { return RenderingServer::get_singleton(); }

Ref<StandardMaterial3D> make_material(const Color &p_color = Color(.8f, .3f, .1f)) {
	Ref<StandardMaterial3D> material;
	material.instantiate();
	material->set_albedo(p_color);
	return material;
}

Ref<ArrayMesh> make_mesh(const Ref<Material> &p_material = make_material(), const int p_segments = 64) {
	Ref<SphereMesh> sphere;
	sphere.instantiate();
	sphere->set_radial_segments(p_segments);
	sphere->set_rings(p_segments / 2);
	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, sphere->get_mesh_arrays());
	mesh->surface_set_material(0, p_material);
	return mesh;
}

Ref<MultiMesh> make_multimesh(const Ref<Mesh> &p_mesh, const int p_count) {
	Ref<MultiMesh> multimesh;
	multimesh.instantiate();
	multimesh->set_transform_format(MultiMesh::TRANSFORM_3D);
	multimesh->set_use_colors(true);
	multimesh->set_mesh(p_mesh);
	multimesh->set_instance_count(p_count);
	for (int i = 0; i < p_count; i++) {
		multimesh->set_instance_transform(i, Transform3D(Basis(V3_UP, i * .4f).scaled(V3(.5f + .1f * i)), Vector3(i * 1.7f - 4.f, i % 3 - 1.f, -i)));
		multimesh->set_instance_color(i, Color(1.f, i / 8.f, .5f, 1.f));
	}
	return multimesh;
}

struct NodeScene {
	SubViewport *viewport = memnew(SubViewport);
	Camera3D *camera = memnew(Camera3D);
	DirectionalLight3D *light = memnew(DirectionalLight3D);

	NodeScene(Node *p_root) {
		viewport->set_size(Vector2i(320, 200));
		viewport->set_use_own_world_3d(true);
		viewport->set_update_mode(SubViewport::UPDATE_ALWAYS);
		viewport->add_child(camera);
		light->set_shadow(true);
		light->set_rotation(Vector3(-.8f, .5f, 0.f));
		viewport->add_child(light);
		p_root->add_child(viewport);
		camera->set_position(Vector3(0.f, 0.f, 8.f));
		camera->make_current();
	}
	~NodeScene() {
		remove_from_tree(viewport);
		memdelete(viewport);
	}

	template <typename T>
	T *add(const Transform3D &p_transform = Transform3D()) {
		T *node = memnew(T);
		node->set_transform(p_transform);
		viewport->add_child(node);
		return node;
	}
	ClusterInstance3D *add_mesh(const Ref<Mesh> &p_mesh, const Vector3 &p_position = V3_ZERO) {
		ClusterInstance3D *node = add<ClusterInstance3D>(Transform3D(Basis(), p_position));
		node->set_mesh(p_mesh);
		return node;
	}

	void draw(const int p_frames = 1) {
		for (int i = 0; i < p_frames; i++) {
			// Godot only tells the RenderingServer, and nodes, about moved nodes between frames
			const TypedArray<Node> nodes = viewport->find_children("*", "Node3D", true, false);
			for (int n = 0; n < nodes.size(); n++) {
				Object::cast_to<Node3D>(nodes[n])->force_update_transform();
			}
			rs()->force_draw(false);
		}
	}

	Ref<Image> get_image() {
		draw(3);
		return viewport->get_texture()->get_image();
	}

	int count_objects() {
		draw(2);
		rs()->force_sync();
		return viewport->get_render_info(Viewport::RENDER_INFO_TYPE_VISIBLE, Viewport::RENDER_INFO_OBJECTS_IN_FRAME);
	}
};

template <typename T>
bool wait_for_clusters(NodeScene &p_scene, T *p_node) {
	for (int i = 0; i < 500; i++) {
		p_scene.draw();
		if (p_node->is_drawing_clusters()) {
			return true;
		}
		OS::get_singleton()->delay_msec(10);
	}
	fail("Never drew clusters: " + p_node->get_cluster_status(), __FILE__, __LINE__);
	return false;
}

// Average difference from 0 to 255 of all colors
double compare(const Ref<Image> &p_a, const Ref<Image> &p_b) {
	const PackedByteArray a = p_a->get_data(), b = p_b->get_data();
	if (a.size() != b.size() || a.is_empty()) {
		return 255.;
	}
	double sum = 0.;
	for (int64_t i = 0; i < a.size(); i++) {
		sum += std::abs(int(a[i]) - int(b[i]));
	}
	return sum / a.size();
}

// Global transforms of all instances that the GPU has picked clusters for
std::vector<Transform3D> read_transforms(const Ref<ClusterRenderer> &p_renderer) {
	std::vector<Transform3D> transforms;
	if (p_renderer.is_null()) {
		return transforms;
	}
	const PackedByteArray data = p_renderer->read_draws(true); // Shadows, as these aren't culled
	const float *f = reinterpret_cast<const float *>(data.ptr());
	std::vector<int> found;
	for (int i = 0; i < data.size() / ClusterRenderer::DRAW_SIZE; i++, f += ClusterRenderer::DRAW_SIZE / sizeof(float)) {
		const int id = int(f[18]);
		if (std::find(found.begin(), found.end(), id) == found.end()) {
			found.push_back(id);
			transforms.push_back(p_renderer->get_transform() * Transform3D(Basis(f[0], f[1], f[2], f[4], f[5], f[6], f[8], f[9], f[10]), Vector3(f[3], f[7], f[11])));
		}
	}
	return transforms;
}

void check_transforms(const Ref<ClusterRenderer> &p_renderer, const std::vector<Transform3D> &p_expected, const int p_line) {
	const std::vector<Transform3D> actual = read_transforms(p_renderer);
	checks++;
	bool is_same = actual.size() == p_expected.size();
	for (const Transform3D &expected : p_expected) {
		is_same = is_same && std::any_of(actual.begin(), actual.end(), [&](const Transform3D &t) {
			return t.origin.distance_to(expected.origin) < .001f && t.basis.is_equal_approx(expected.basis);
		});
	}
	if (!is_same) {
		fail(String("Wrong instances. Drawn: ") + String::num_int64(actual.size()) + ", expected: " + String::num_int64(p_expected.size()), __FILE__, p_line);
	}
}

template <typename T>
void check_fallback(NodeScene &p_scene, T *p_node, const String &p_status, const int p_line) {
	p_scene.draw();
	checks += 2;
	if (p_node->is_drawing_clusters()) {
		fail("Still draws clusters", __FILE__, p_line);
	}
	if (!p_node->get_cluster_status().contains(p_status)) {
		fail("Status is: " + p_node->get_cluster_status(), __FILE__, p_line);
	}
}

void test_without_gpu(Node *p_root) {
	ClusterInstance3D *node = memnew(ClusterInstance3D);
	EXPECT_TRUE(node->get_use_clusters());
	node->set_cluster_error(NAN);
	EXPECT_EQ(node->get_cluster_error(), real_t(2.f));
	node->set_cluster_error(0.f);
	EXPECT_NEAR(node->get_cluster_error(), .1f, .0001f);
	EXPECT_FALSE(node->get_cluster_status().is_empty());
	node->set_mesh(make_mesh());
	p_root->add_child(node);
	rs()->force_draw(false);
	EXPECT_FALSE(node->is_drawing_clusters());
	EXPECT_FALSE(node->get_cluster_status().is_empty());
	remove_from_tree(node);
	memdelete(node);

	// Saved clusters know which mesh they are from
	const Ref<ArrayMesh> mesh = make_mesh();
	Ref<ClusterMesh> clusters;
	clusters.instantiate();
	EXPECT_FALSE(clusters->matches(mesh));
	clusters->build(mesh);
	EXPECT_TRUE(clusters->matches(mesh));
	EXPECT_FALSE(clusters->matches(make_mesh(make_material(), 48)));
	Ref<ClusterMesh> copy;
	copy.instantiate();
	copy->set_data(clusters->get_data());
	EXPECT_TRUE(copy->matches(mesh));
}

void test_drawing(Node *p_root) {
	NodeScene scene(p_root);
	const Ref<ArrayMesh> mesh = make_mesh();
	ClusterInstance3D *a = scene.add_mesh(mesh, Vector3(-1.5f, 0.f, 0.f));
	a->set_use_clusters(false);
	ClusterInstance3D *b = scene.add_mesh(mesh, Vector3(1.5f, .5f, -1.f));
	b->set_use_clusters(false);
	b->set_scale(Vector3(1.f, 2.f, .7f));
	const Ref<Image> expected = scene.get_image();
	const int objects = scene.count_objects();
	a->set_use_clusters(true);
	b->set_use_clusters(true);
	a->set_cluster_error(.1f);
	b->set_cluster_error(.1f);
	EXPECT_TRUE(wait_for_clusters(scene, a));
	EXPECT_TRUE(b->is_drawing_clusters());
	const double difference = compare(expected, scene.get_image());
	UtilityFunctions::print("Difference to normal meshes: ", difference);
	EXPECT_TRUE(difference < .5);
	EXPECT_TRUE(a->get_cluster_renderer() == b->get_cluster_renderer());
	EXPECT_EQ(objects, 2);
	EXPECT_EQ(scene.count_objects(), 2); // The visible and the late list, and not the nodes
	check_transforms(a->get_cluster_renderer(), { a->get_global_transform(), b->get_global_transform() }, __LINE__);

	// Moving, also far away
	a->set_position(Vector3(0.f, 3.f, 1.f));
	scene.draw();
	check_transforms(a->get_cluster_renderer(), { a->get_global_transform(), b->get_global_transform() }, __LINE__);
	const Vector3 far(50000.f, 10.f, -30000.f);
	scene.camera->set_position(far + Vector3(0.f, 0.f, 8.f));
	a->set_position(far);
	b->set_position(far + Vector3(2.f, 0.f, 0.f));
	scene.draw();
	check_transforms(a->get_cluster_renderer(), { a->get_global_transform(), b->get_global_transform() }, __LINE__);
	EXPECT_TRUE(a->get_cluster_renderer()->get_transform().origin.distance_to(far) < 1024.f);
	scene.camera->set_position(Vector3(0.f, 0.f, 8.f));
	a->set_position(Vector3(-1.5f, 0.f, 0.f));
	b->set_position(Vector3(1.5f, .5f, -1.f));
	EXPECT_TRUE(compare(expected, scene.get_image()) < .5);

	// Leaving and coming back
	b->set_visible(false);
	scene.draw();
	EXPECT_FALSE(b->is_drawing_clusters());
	check_transforms(a->get_cluster_renderer(), { a->get_global_transform() }, __LINE__);
	b->set_visible(true);
	scene.draw();
	check_transforms(a->get_cluster_renderer(), { a->get_global_transform(), b->get_global_transform() }, __LINE__);
	remove_from_tree(b);
	EXPECT_FALSE(b->is_drawing_clusters());
	scene.draw();
	check_transforms(a->get_cluster_renderer(), { a->get_global_transform() }, __LINE__);
	Node3D *parent = scene.add<Node3D>(Transform3D(Basis(), Vector3(0.f, -1.f, 0.f)));
	parent->add_child(b);
	scene.draw();
	check_transforms(a->get_cluster_renderer(), { a->get_global_transform(), b->get_global_transform() }, __LINE__);
	parent->set_position(Vector3(0.f, 1.f, 0.f));
	scene.draw();
	check_transforms(a->get_cluster_renderer(), { a->get_global_transform(), b->get_global_transform() }, __LINE__);
	memdelete(b); // While drawing
	scene.draw();
	check_transforms(a->get_cluster_renderer(), { a->get_global_transform() }, __LINE__);

	// Between worlds
	NodeScene other(p_root);
	remove_from_tree(a);
	other.viewport->add_child(a);
	EXPECT_TRUE(wait_for_clusters(other, a));
	check_transforms(a->get_cluster_renderer(), { a->get_global_transform() }, __LINE__);
}

void test_settings(Node *p_root) {
	NodeScene scene(p_root);
	const Ref<StandardMaterial3D> material = make_material();
	const Ref<ArrayMesh> mesh = make_mesh(material);
	ClusterInstance3D *a = scene.add_mesh(mesh, Vector3(-1.f, 0.f, 0.f));
	ClusterInstance3D *b = scene.add_mesh(mesh, Vector3(1.f, 0.f, 0.f));
	EXPECT_TRUE(wait_for_clusters(scene, a));
	const auto check_works = [&](const int p_line) {
		scene.draw();
		checks++;
		if (!a->is_drawing_clusters()) {
			fail("Doesn't draw clusters: " + a->get_cluster_status(), __FILE__, p_line);
		}
	};

	// Different settings aren't drawn together
	const auto check_split = [&](const bool p_split, const int p_line) {
		check_works(p_line);
		checks++;
		if ((a->get_cluster_renderer() != b->get_cluster_renderer()) != p_split) {
			fail("Wrong batches", __FILE__, p_line);
		}
	};
	check_split(false, __LINE__);
	b->set_material_override(make_material(Color(0.f, 1.f, 0.f)));
	check_split(true, __LINE__);
	b->set_material_override(Ref<Material>());
	check_split(false, __LINE__);
	b->set_surface_override_material(0, make_material());
	check_split(true, __LINE__);
	b->set_surface_override_material(0, material);
	check_split(false, __LINE__);
	b->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	check_split(true, __LINE__);
	b->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_ON);
	b->set_cluster_error(4.f);
	check_split(true, __LINE__);
	b->set_cluster_error(2.f);
	b->set_layer_mask(3); // Which shows the node again, unless noticed
	check_split(true, __LINE__);
	b->set_layer_mask(1);
	b->set_visibility_range_end(5.f);
	check_split(true, __LINE__);
	EXPECT_TRUE(read_transforms(b->get_cluster_renderer()).empty()); // Too far
	b->set_visibility_range_end(50.f);
	scene.draw();
	EXPECT_EQ(int(read_transforms(b->get_cluster_renderer()).size()), 1);
	b->set_visibility_range_end(0.f);
	check_split(false, __LINE__);
	EXPECT_EQ(scene.count_objects(), 2);

	// Settings that clusters don't support, and back
	a->set_transparency(.5f);
	check_fallback(scene, a, "Transparency", __LINE__);
	EXPECT_TRUE(b->is_drawing_clusters());
	EXPECT_EQ(a->_get_configuration_warnings().size(), 1);
	a->set_transparency(0.f);
	check_works(__LINE__);
	EXPECT_EQ(a->_get_configuration_warnings().size(), 0);
	a->set_material_overlay(make_material());
	check_fallback(scene, a, "overlay", __LINE__);
	a->set_material_overlay(Ref<Material>());
	a->set_visibility_range_begin(1.f);
	check_fallback(scene, a, "range begin", __LINE__);
	a->set_visibility_range_begin(0.f);
	a->set_visibility_range_end(90.f);
	a->set_visibility_range_fade_mode(GeometryInstance3D::VISIBILITY_RANGE_FADE_SELF);
	check_fallback(scene, a, "Fading", __LINE__);
	a->set_visibility_range_end(0.f);
	check_works(__LINE__);
	a->set_mesh(Ref<Mesh>());
	check_fallback(scene, a, "no mesh", __LINE__);
	a->set_mesh(mesh);
	check_works(__LINE__);
	material->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA);
	check_fallback(scene, a, "Transparent", __LINE__);
	check_fallback(scene, b, "Transparent", __LINE__);
	material->set_transparency(BaseMaterial3D::TRANSPARENCY_DISABLED);
	check_works(__LINE__);
	mesh->surface_set_material(0, Ref<Material>()); // Has a default look
	EXPECT_TRUE(wait_for_clusters(scene, a));
	mesh->surface_set_material(0, material);
	EXPECT_TRUE(wait_for_clusters(scene, a));

	// Other cameras
	SubViewport *second = memnew(SubViewport);
	second->set_world_3d(scene.viewport->find_world_3d());
	second->set_update_mode(SubViewport::UPDATE_ALWAYS);
	Camera3D *camera = memnew(Camera3D);
	second->add_child(camera);
	p_root->add_child(second);
	camera->make_current();
	check_fallback(scene, a, "More than one camera", __LINE__);
	EXPECT_EQ(a->_get_configuration_warnings().size(), 0);
	camera->set_cull_mask(2);
	check_works(__LINE__);
	memdelete(second);
	ReflectionProbe *probe = scene.add<ReflectionProbe>();
	check_fallback(scene, a, "reflection probe", __LINE__);
	probe->set_cull_mask(2);
	check_works(__LINE__);

	// The mesh itself changes
	mesh->clear_surfaces();
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, make_mesh(material, 40)->surface_get_arrays(0));
	mesh->surface_set_material(0, material);
	check_fallback(scene, a, "Building", __LINE__);
	EXPECT_TRUE(wait_for_clusters(scene, a));
	EXPECT_TRUE(a->get_cluster_renderer()->get_cluster_mesh()->matches(mesh));
}

// Holes from the alpha of the texture, vertex colors and material, also in shadows
void test_cutout(Node *p_root) {
	const Ref<Image> image = Image::create_empty(64, 64, false, Image::FORMAT_RGBA8);
	for (int y = 0; y < 64; y++) {
		for (int x = 0; x < 64; x++) {
			image->set_pixel(x, y, Color(x / 64.f, .8f, y / 64.f, (x / 8 + y / 8) % 2 ? .9f : .1f));
		}
	}
	const Ref<ImageTexture> texture = ImageTexture::create_from_image(image);
	for (const bool orm : { false, true }) {
		// Godot only updates the shader of a material between frames, so each look needs its own
		const auto make = [&](const float p_threshold) {
			Ref<BaseMaterial3D> material = orm ? Ref<BaseMaterial3D>(memnew(ORMMaterial3D)) : Ref<BaseMaterial3D>(make_material(Color(1.f, 1.f, 1.f)));
			material->set_texture(BaseMaterial3D::TEXTURE_ALBEDO, texture);
			material->set_texture_filter(BaseMaterial3D::TEXTURE_FILTER_NEAREST);
			material->set_cull_mode(orm ? BaseMaterial3D::CULL_BACK : BaseMaterial3D::CULL_DISABLED);
			if (p_threshold > 0.f) {
				material->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA_SCISSOR);
				material->set_alpha_scissor_threshold(p_threshold);
			}
			return material;
		};
		NodeScene scene(p_root);
		MeshInstance3D *floor = scene.add<MeshInstance3D>(Transform3D(Basis(Vector3(1.f, 0.f, 0.f), .5f), Vector3(0.f, -2.f, -1.f)));
		Ref<PlaneMesh> plane;
		plane.instantiate();
		plane->set_size(Vector2(20.f, 20.f));
		floor->set_mesh(plane);
		ClusterInstance3D *node = scene.add_mesh(make_mesh(make(0.f)));
		node->set_scale(V3(4.f));
		node->set_cluster_error(.1f);
		node->set_use_clusters(false);
		const Ref<Image> solid = scene.get_image();
		node->set_mesh(make_mesh(make(.95f)));
		const Ref<Image> nothing = scene.get_image();
		const Ref<BaseMaterial3D> material = make(.5f);
		node->set_mesh(make_mesh(material));
		const Ref<Image> expected = scene.get_image();
		EXPECT_TRUE(compare(solid, expected) > 2.);

		node->set_use_clusters(true);
		EXPECT_TRUE(wait_for_clusters(scene, node));
		double difference = compare(expected, scene.get_image());
		UtilityFunctions::print("Difference to cutouts: ", difference);
		EXPECT_TRUE(difference < .5);

		// Clusters that just came into view are drawn by another shader
		MeshInstance3D *wall = scene.add<MeshInstance3D>(Transform3D(Basis(Vector3(1.f, 0.f, 0.f), Math::PI * .5f), Vector3(0.f, 0.f, 5.f)));
		wall->set_mesh(plane);
		wall->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
		scene.draw(4);
		wall->set_visible(false);
		scene.draw();
		const Ref<Image> late = scene.viewport->get_texture()->get_image();
		EXPECT_TRUE(node->get_cluster_renderer()->read_late_count() > 0);
		difference = compare(expected, late);
		UtilityFunctions::print("Difference to late cutouts: ", difference);
		EXPECT_TRUE(difference < 1.);

		// Changes are noticed
		material->set_alpha_scissor_threshold(.95f);
		EXPECT_TRUE(compare(nothing, scene.get_image()) < .1);
		material->set_transparency(BaseMaterial3D::TRANSPARENCY_DISABLED);
		EXPECT_TRUE(compare(solid, scene.get_image()) < .5);
		material->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA_SCISSOR);
		material->set_alpha_antialiasing(BaseMaterial3D::ALPHA_ANTIALIASING_ALPHA_TO_COVERAGE);
		check_fallback(scene, node, "Alpha antialiasing", __LINE__);
	}
}

// Large meshes need wider textures, and too large ones are drawn by Godot
void test_sizes(Node *p_root) {
	NodeScene scene(p_root);
	const Ref<ArrayMesh> mesh = make_mesh(make_material(), 128);
	ClusterInstance3D *node = scene.add_mesh(mesh);
	node->set_cluster_error(.1f);
	node->set_use_clusters(false);
	const Ref<Image> expected = scene.get_image();
	ClusterRenderer::set_max_texture_height(8);
	node->set_use_clusters(true);
	EXPECT_TRUE(wait_for_clusters(scene, node));
	EXPECT_TRUE(compare(expected, scene.get_image()) < .5);
	memdelete(node);
	scene.draw(2);
	ClusterRenderer::set_max_texture_height(1);
	node = scene.add_mesh(mesh);
	for (int i = 0; i < 500 && !node->get_cluster_status().contains("too many"); i++) {
		scene.draw();
		OS::get_singleton()->delay_msec(10);
	}
	check_fallback(scene, node, "too many triangles", __LINE__);
	EXPECT_TRUE(compare(expected, scene.get_image()) < .1);
	ClusterRenderer::set_max_texture_height(0);
}

void test_saved(Node *p_root) {
	NodeScene scene(p_root);
	const Ref<ArrayMesh> mesh = make_mesh();
	Ref<ClusterMesh> clusters;
	clusters.instantiate();
	clusters->build(mesh);
	ClusterInstance3D *node = scene.add_mesh(mesh);
	node->set_cluster_mesh(clusters);
	scene.draw();
	EXPECT_TRUE(node->is_drawing_clusters()); // At once
	EXPECT_TRUE(node->get_cluster_renderer().is_valid() && node->get_cluster_renderer()->get_cluster_mesh() == clusters);
	// Not for this mesh anymore, so these are built instead
	const Ref<ArrayMesh> other = make_mesh(make_material(), 40);
	node->set_mesh(other);
	EXPECT_TRUE(wait_for_clusters(scene, node));
	EXPECT_TRUE(node->get_cluster_renderer()->get_cluster_mesh() != clusters);
	EXPECT_EQ(node->_get_configuration_warnings().size(), 1);
	node->set_cluster_mesh(Ref<ClusterMesh>());
	scene.draw();
	EXPECT_TRUE(node->is_drawing_clusters());
	EXPECT_EQ(node->_get_configuration_warnings().size(), 0);
}

void test_multimesh(Node *p_root) {
	NodeScene scene(p_root);
	const Ref<StandardMaterial3D> material = make_material(Color(1.f, 1.f, 1.f));
	material->set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
	const Ref<ArrayMesh> mesh = make_mesh(material);
	const Ref<MultiMesh> multimesh = make_multimesh(mesh, 6);
	ClusterMultiMeshInstance3D *node = scene.add<ClusterMultiMeshInstance3D>(Transform3D(Basis(V3_UP, .2f), Vector3(0.f, .3f, -1.f)));
	node->set_multimesh(multimesh);
	node->set_use_clusters(false);
	const Ref<Image> expected = scene.get_image();
	node->set_use_clusters(true);
	node->set_cluster_error(.1f);
	EXPECT_TRUE(wait_for_clusters(scene, node));
	const double difference = compare(expected, scene.get_image());
	UtilityFunctions::print("Difference to a normal MultiMesh: ", difference);
	EXPECT_TRUE(difference < .5);
	const auto check_all = [&](const int p_line) {
		std::vector<Transform3D> transforms;
		const int count = multimesh->get_visible_instance_count() < 0 ? multimesh->get_instance_count() : multimesh->get_visible_instance_count();
		for (int i = 0; i < count; i++) {
			transforms.push_back(node->get_global_transform() * multimesh->get_instance_transform(i));
		}
		check_transforms(node->get_cluster_renderer(), transforms, p_line);
	};
	check_all(__LINE__);
	node->set_position(Vector3(1.f, 0.f, 0.f));
	scene.draw();
	check_all(__LINE__);
	multimesh->set_visible_instance_count(4);
	scene.draw();
	check_all(__LINE__);
	multimesh->set_visible_instance_count(-1);
	multimesh->set_instance_transform(2, Transform3D(Basis(), Vector3(0.f, 2.f, 0.f)));
	node->refresh();
	scene.draw();
	check_all(__LINE__);
	node->set_multimesh(make_multimesh(mesh, 3));
	scene.draw();
	EXPECT_EQ(int(read_transforms(node->get_cluster_renderer()).size()), 3);

	// Drawn together with a single node that looks the same
	ClusterInstance3D *single = scene.add_mesh(mesh, Vector3(0.f, -2.f, 0.f));
	single->set_cluster_error(.1f);
	scene.draw();
	EXPECT_TRUE(single->get_cluster_renderer() == node->get_cluster_renderer());
	EXPECT_EQ(int(read_transforms(node->get_cluster_renderer()).size()), 4);
	node->set_multimesh(Ref<MultiMesh>());
	check_fallback(scene, node, "no mesh", __LINE__);
	EXPECT_TRUE(single->is_drawing_clusters());
	const Ref<MultiMesh> empty = make_multimesh(mesh, 0);
	node->set_multimesh(empty);
	scene.draw(2);
	EXPECT_EQ(int(read_transforms(single->get_cluster_renderer()).size()), 1);
}

// Many nodes that come and go, and are freed while their clusters are still built
void test_many(Node *p_root) {
	const auto run = [&]() {
		NodeScene scene(p_root);
		const Ref<ArrayMesh> mesh = make_mesh();
		std::vector<ClusterInstance3D *> nodes;
		for (int i = 0; i < 300; i++) {
			nodes.push_back(scene.add_mesh(mesh, Vector3(i % 20 - 10.f, i / 20 - 7.f, -5.f)));
		}
		wait_for_clusters(scene, nodes[0]);
		EXPECT_EQ(int(read_transforms(nodes[0]->get_cluster_renderer()).size()), 300);
		std::vector<Transform3D> transforms;
		for (int i = 0; i < 300; i++) {
			if (i % 2) {
				memdelete(nodes[i]);
			} else {
				nodes[i]->translate(Vector3(0.f, 0.f, i * .01f));
				transforms.push_back(nodes[i]->get_global_transform());
			}
		}
		scene.draw();
		check_transforms(nodes[0]->get_cluster_renderer(), transforms, __LINE__);
		// A property that takes a few frames to notice with this many nodes
		for (int i = 0; i < 300; i += 2) {
			nodes[i]->set_transparency(.5f);
		}
		scene.draw(5);
		int left = 0;
		for (int i = 0; i < 300; i += 2) {
			left += nodes[i]->is_drawing_clusters();
		}
		EXPECT_EQ(left, 0);
		scene.add_mesh(make_mesh(make_material(), 200));
		scene.draw();
	};
	run();
	rs()->force_sync();
	const uint64_t before = rs()->get_rendering_info(RenderingServer::RENDERING_INFO_BUFFER_MEM_USED);
	for (int i = 0; i < 4; i++) {
		run();
	}
	for (int i = 0; i < 5; i++) {
		rs()->force_draw(false);
	}
	rs()->force_sync();
	const uint64_t after = rs()->get_rendering_info(RenderingServer::RENDERING_INFO_BUFFER_MEM_USED);
	UtilityFunctions::print("Buffer memory: ", before, " before, ", after, " after");
	EXPECT_TRUE(after < before + (1 << 20));
}

} // namespace

void test_cluster_nodes(Node *p_root) {
	test_without_gpu(p_root);
	if (!ClusterRenderer::is_supported() || rs()->get_current_rendering_method() != "forward_plus") {
		UtilityFunctions::print("The rest is skipped, as it needs the Forward+ renderer. Don't use --headless to run it");
		return;
	}
	test_drawing(p_root);
	test_settings(p_root);
	test_cutout(p_root);
	test_sizes(p_root);
	test_saved(p_root);
	test_multimesh(p_root);
	test_many(p_root);
}
