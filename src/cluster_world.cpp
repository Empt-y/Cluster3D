// Copyright © 2023-2026 Cory Petkovsek, Roope Palmroos, and Contributors.

#include <algorithm>
#include <cstring>

#include "cluster_material.h"
#include "cluster_world.h"
#include "logger.h"

ClusterRenderer::Culling ClusterWorld::_max_culling = ClusterRenderer::CULLING_OCCLUSION;

namespace {

std::map<uint64_t, ClusterWorld *> worlds; // From the instance id of the World3D

} // namespace

///////////////////////////
// Private Functions
///////////////////////////

SceneTree *ClusterWorld::_get_tree() const {
	return cast_to<SceneTree>(ObjectDB::get_instance(_tree_id));
}

void ClusterWorld::_on_node_added(Node *p_node) {
	if (cast_to<ReflectionProbe>(p_node)) {
		_probes.insert(p_node->get_instance_id());
	} else if (cast_to<GPUParticlesCollisionHeightField3D>(p_node)) {
		_height_fields.insert(p_node->get_instance_id());
	} else if (cast_to<Light3D>(p_node)) {
		_lights.insert(p_node->get_instance_id());
	}
}

void ClusterWorld::_on_node_removed(Node *p_node) {
	const uint64_t id = p_node->get_instance_id();
	_probes.erase(id);
	_height_fields.erase(id);
	_lights.erase(id);
}

void ClusterWorld::_leave_batch(ClusterSource *p_source) {
	if (ClusterBatch *batch = p_source->_batch) {
		batch->sources.erase(std::find(batch->sources.begin(), batch->sources.end(), p_source));
		batch->needs_all = true;
		p_source->_batch = nullptr;
	}
}

// Checks all properties of a node, and moves it to another batch if needed
void ClusterWorld::_poll(ClusterSource *p_source) {
	GeometryInstance3D *node = p_source->_node;
	p_source->_needs_poll = false;
	const uint32_t layers = node->get_layer_mask();
	if (p_source->_is_hidden && (p_source->_layers != layers || !Engine::get_singleton()->is_editor_hint())) {
		// Setting the layers shows the node again. In the editor, only do this if needed, or it would always redraw
		RS->instance_set_layer_mask(node->get_instance(), 0);
	}
	p_source->_layers = layers;

	const bool is_used = p_source->_use_clusters && node->is_visible_in_tree();
	p_source->_problem = p_source->_use_clusters ? p_source->_get_problem() : String();
	if (!is_used || !p_source->_problem.is_empty()) {
		_leave_batch(p_source);
		return;
	}
	const Ref<Mesh> mesh = p_source->_get_mesh();
	ClusterBatch::Key key;
	TypedArray<Material> materials;
	for (int i = 0; i < mesh->get_surface_count(); i++) {
		Ref<Material> material = p_source->_get_material(i);
		if (material.is_null()) {
			material = _default_material;
		}
		materials.push_back(material);
		key.materials.push_back(material->get_instance_id());
	}
	key.mesh = mesh->get_instance_id();
	key.cluster_mesh = p_source->_cluster_mesh.is_valid() ? p_source->_cluster_mesh->get_instance_id() : 0;
	key.cast_shadows = int(node->get_cast_shadows_setting());
	key.layers = layers;
	key.range_end = node->get_visibility_range_end();
	key.error = p_source->_cluster_error;

	const uint64_t instances_id = p_source->_get_instances_id();
	const int instance_count = p_source->_get_instance_count();
	if (p_source->_instances_id != instances_id || p_source->_instance_count != instance_count) {
		p_source->_instances_id = instances_id;
		p_source->_instance_count = instance_count;
		p_source->_has_new_instances = true;
	}
	if (p_source->_batch && p_source->_batch->key == key) {
		return;
	}
	_leave_batch(p_source);
	std::unique_ptr<ClusterBatch> &batch = _batches[key];
	if (!batch) {
		batch = std::make_unique<ClusterBatch>();
		batch->key = key;
		batch->mesh = mesh;
		batch->saved = p_source->_cluster_mesh;
		batch->materials = materials;
	}
	batch->sources.push_back(p_source);
	batch->needs_all = true;
	p_source->_batch = batch.get();
	p_source->_has_new_instances = true; // The mesh may have another size
}

// Returns why the mesh or materials don't allow clusters, or nullptr
const char *ClusterWorld::_get_mesh_problem(const ClusterBatch &p_batch) const {
	if (!p_batch.clusters->is_built()) {
		return "The mesh can't be split into clusters";
	}
	if (ClusterRenderer::is_too_large(p_batch.clusters)) {
		return "The mesh has too many triangles";
	}
	const PackedInt32Array &offsets = p_batch.clusters->get_surface_offsets();
	if (offsets.size() != p_batch.materials.size() + 1) {
		return "The surfaces of the mesh have changed";
	}
	const ArrayMesh *array_mesh = cast_to<ArrayMesh>(p_batch.mesh.ptr());
	for (int i = 0; i < p_batch.materials.size(); i++) {
		if (offsets[i] == offsets[i + 1]) {
			return "A surface has no triangles";
		}
		if (array_mesh && !(int64_t(array_mesh->surface_get_format(i)) & int64_t(Mesh::ARRAY_FORMAT_NORMAL))) {
			return "A surface has no normals";
		}
		if (const char *problem = ClusterMaterial::get_problem(p_batch.materials[i])) {
			return problem;
		}
	}
	return nullptr;
}

// Decides if clusters can be drawn. If so, status and problem are empty, and clusters is set
void ClusterWorld::_update_batch_status(ClusterBatch &p_batch, const std::vector<Viewer> &p_viewers) const {
	p_batch.status = String();
	p_batch.problem = String();
	if (!ClusterRenderer::is_supported() || RS->get_current_rendering_method() != "forward_plus") {
		p_batch.status = p_batch.problem = "Clusters need the Forward+ renderer";
		return;
	}
	int viewer_count = 0;
	for (const Viewer &viewer : p_viewers) {
		if (viewer.layers & p_batch.key.layers) {
			viewer_count += viewer.is_xr ? 2 : 1;
		}
	}
	if (viewer_count > 1) {
		p_batch.status = "More than one camera sees the mesh";
		return;
	}
	if (viewer_count == 0 && p_batch.renderer.is_null()) {
		p_batch.status = "No camera sees the mesh";
		return;
	}
	for (const uint64_t &id : _probes) {
		const ReflectionProbe *probe = cast_to<ReflectionProbe>(ObjectDB::get_instance(id));
		if (probe && probe->is_visible_in_tree() && (probe->get_cull_mask() & p_batch.key.layers) && probe->get_world_3d() == _world) {
			p_batch.status = p_batch.problem = "A reflection probe sees the mesh";
			return;
		}
	}
	p_batch.is_saved_outdated = p_batch.saved.is_valid() && !p_batch.saved->matches(p_batch.mesh);
	Ref<ClusterMesh> clusters;
	if (p_batch.saved.is_valid() && !p_batch.is_saved_outdated) {
		clusters = p_batch.saved;
		p_batch.build.unref();
	} else {
		if (p_batch.build.is_null()) {
			p_batch.build = ClusterBuild::acquire(p_batch.mesh);
		}
		clusters = p_batch.build->request();
		if (clusters.is_null()) {
			p_batch.status = "Building clusters";
			return;
		}
	}
	p_batch.clusters = clusters;
	if (const char *problem = _get_mesh_problem(p_batch)) {
		p_batch.status = p_batch.problem = problem;
	}
}

void ClusterWorld::_read_instances(const ClusterBatch &p_batch, ClusterSource *p_source) const {
	p_source->_transforms.clear();
	p_source->_colors.clear();
	p_source->_get_instances(p_source->_transforms, p_source->_colors);
	const AABB mesh_aabb = p_batch.mesh->get_aabb();
	p_source->_local_aabb = AABB();
	for (size_t i = 0; i < p_source->_transforms.size(); i++) {
		const AABB aabb = p_source->_transforms[i].xform(mesh_aabb);
		p_source->_local_aabb = i == 0 ? aabb : p_source->_local_aabb.merge(aabb);
	}
	p_source->_has_new_instances = false;
}

void ClusterWorld::_write_instances(ClusterBatch &p_batch, ClusterSource *p_source) const {
	GeometryInstance3D *node = p_source->_node;
	const Transform3D current = node->get_global_transform();
	Transform3D transform = current;
	if (node->is_physics_interpolated_and_enabled()) {
		transform = node->get_global_transform_interpolated();
	}
	p_source->_is_moved = transform != current; // Until interpolation arrives
	transform.origin -= p_batch.anchor;
	p_source->_aabb = transform.xform(p_source->_local_aabb);
	// Godot measures visibility ranges to the center of everything a node draws
	const Vector3 center = p_source->_aabb.get_center();
	for (size_t i = 0; i < p_source->_transforms.size(); i++) {
		p_batch.instances[p_source->_first_instance + i] = ClusterRenderer::make_instance(transform * p_source->_transforms[i], p_source->_colors[i], center);
	}
}

// Sends instances to the renderer if any have changed
void ClusterWorld::_update_instances(ClusterBatch &p_batch, const Viewer *p_viewer) {
	bool is_reanchored = false;
	if (p_viewer) {
		const Vector3 camera_position = p_viewer->camera->get_camera_transform().origin;
		if (camera_position.is_finite() && (camera_position - p_batch.anchor).length() > ANCHOR_DISTANCE) {
			p_batch.anchor = camera_position.snapped(V3(ANCHOR_DISTANCE / 4.f));
			is_reanchored = true;
		}
	}
	bool needs_layout = p_batch.needs_all;
	for (const ClusterSource *source : p_batch.sources) {
		needs_layout = needs_layout || source->_has_new_instances;
	}
	bool is_changed = needs_layout || is_reanchored;
	if (needs_layout) {
		size_t count = 0;
		for (ClusterSource *source : p_batch.sources) {
			if (source->_has_new_instances) {
				_read_instances(p_batch, source);
			}
			source->_first_instance = count;
			count += source->_transforms.size();
		}
		p_batch.instances.resize(count);
	}
	const bool is_all = is_changed;
	for (ClusterSource *source : p_batch.sources) {
		if (is_all || source->_is_moved) {
			_write_instances(p_batch, source);
			is_changed = true;
		}
	}
	p_batch.needs_all = false;
	if (!is_changed) {
		return;
	}
	AABB aabb;
	bool is_first = true;
	for (const ClusterSource *source : p_batch.sources) {
		if (!source->_transforms.empty()) {
			aabb = is_first ? source->_aabb : aabb.merge(source->_aabb);
			is_first = false;
		}
	}
	PackedByteArray data;
	data.resize(p_batch.instances.size() * sizeof(ClusterRenderer::GpuInstance));
	if (!p_batch.instances.empty()) {
		memcpy(data.ptrw(), p_batch.instances.data(), data.size());
	}
	p_batch.renderer->set_transform(Transform3D(Basis(), p_batch.anchor));
	p_batch.renderer->set_instance_data(data, aabb);
	if (is_reanchored) {
		p_batch.renderer->teleport(); // Nothing has moved
	}
}

// Finds all cameras that see this world
std::vector<ClusterWorld::Viewer> ClusterWorld::_get_viewers() const {
	std::vector<Viewer> viewers;
	const TypedArray<Node> nodes = _get_tree()->get_nodes_in_group("_viewports"); // All of them, added by Godot
	for (int i = 0; i < nodes.size(); i++) {
		Viewport *viewport = cast_to<Viewport>(nodes[i]);
		if (!viewport || viewport->is_3d_disabled()) {
			continue;
		}
		if (const SubViewport *sub_viewport = cast_to<SubViewport>(viewport)) {
			const SubViewportContainer *container = cast_to<SubViewportContainer>(sub_viewport->get_parent());
			if (sub_viewport->get_update_mode() == SubViewport::UPDATE_DISABLED || (container && !container->is_visible_in_tree() && sub_viewport->get_update_mode() != SubViewport::UPDATE_ALWAYS)) {
				continue;
			}
		}
		const Window *window = cast_to<Window>(viewport);
		if (window && !window->is_visible()) {
			continue;
		}
		Viewer viewer;
		viewer.camera = viewport->get_camera_3d();
		if (!viewer.camera || viewport->find_world_3d() != _world) {
			continue;
		}
		viewer.layers = viewer.camera->get_cull_mask();
		const Ref<ViewportTexture> texture = viewport->get_texture();
		viewer.height = MAX((texture.is_valid() ? real_t(texture->get_height()) : 1.f) * viewport->get_scaling_3d_scale(), 1.f);
		viewer.width = MAX((texture.is_valid() ? real_t(texture->get_width()) : 1.f) * viewport->get_scaling_3d_scale(), 1.f);
		viewer.is_xr = viewport->is_using_xr();
		viewers.push_back(viewer);
	}
	return viewers;
}

const ClusterWorld::Viewer *ClusterWorld::_get_viewer(const ClusterBatch &p_batch, const std::vector<Viewer> &p_viewers) const {
	for (const Viewer &viewer : p_viewers) {
		if (viewer.layers & p_batch.key.layers) {
			return &viewer;
		}
	}
	return nullptr;
}

// Others than the camera may see the same clusters as the camera. Those that can't be drawn separately need all of them
ClusterRenderer::Culling ClusterWorld::_get_culling(const Viewer &p_viewer) const {
	Ref<Environment> environment = p_viewer.camera->get_environment();
	if (environment.is_null()) {
		environment = _world->get_environment();
	}
	if (environment.is_null()) {
		environment = _world->get_fallback_environment();
	}
	if (p_viewer.is_xr || (environment.is_valid() && environment->is_sdfgi_enabled())) {
		return ClusterRenderer::CULLING_NONE;
	}
	for (const uint64_t &id : _height_fields) {
		const GPUParticlesCollisionHeightField3D *collider = cast_to<GPUParticlesCollisionHeightField3D>(ObjectDB::get_instance(id));
		if (collider && collider->is_visible_in_tree() && collider->get_world_3d() == _world) {
			return ClusterRenderer::CULLING_NONE;
		}
	}
	return _max_culling;
}

// Returns the area that each lamp with shadows reaches. It can be very close, so its shadows need all detail
std::vector<AABB> ClusterWorld::_get_near_lights() const {
	std::vector<AABB> boxes;
	for (const uint64_t &id : _lights) {
		const Light3D *light = cast_to<Light3D>(ObjectDB::get_instance(id));
		if (light && !cast_to<DirectionalLight3D>(light) && light->has_shadow() && light->is_visible_in_tree() && light->get_world_3d() == _world) {
			boxes.push_back(light->get_global_transform().xform(light->get_aabb()));
		}
	}
	return boxes;
}

// Returns the size of the smallest pixel in the shadow maps of directional lights, or 0 if there are none. Shadows can't
// show smaller details, which the near clusters otherwise have many of
real_t ClusterWorld::_get_shadow_texel(const Viewer &p_viewer) const {
	const Projection projection = p_viewer.camera->get_camera_projection();
	const bool is_orthogonal = p_viewer.camera->get_projection() == Camera3D::PROJECTION_ORTHOGONAL;
	const real_t near = p_viewer.camera->get_near();
	const real_t far = p_viewer.camera->get_far();
	const int atlas_size = ProjectSettings::get_singleton()->get_setting_with_override("rendering/lights_and_shadows/directional_shadow/size");
	real_t texel = 0.f;
	for (const uint64_t &id : _lights) {
		const DirectionalLight3D *light = cast_to<DirectionalLight3D>(ObjectDB::get_instance(id));
		if (!light || !light->has_shadow() || !light->is_visible_in_tree() || light->get_world_3d() != _world || light->get_sky_mode() == DirectionalLight3D::SKY_MODE_SKY_ONLY) {
			continue;
		}
		// The same as Godot does. A split of the shadow map covers a sphere around the part of the view it is for
		const DirectionalLight3D::ShadowMode mode = light->get_shadow_mode();
		const real_t shadow_max = light->get_param(Light3D::PARAM_SHADOW_MAX_DISTANCE);
		real_t end = shadow_max > 0.f && !is_orthogonal ? CLAMP(shadow_max, near, far) : far;
		if (mode != DirectionalLight3D::SHADOW_ORTHOGONAL) {
			end = near + (end - near) * light->get_param(Light3D::PARAM_SHADOW_SPLIT_1_OFFSET);
		}
		const Vector2 slope(1.f / projection.columns[0][0], 1.f / projection.columns[1][1]);
		const real_t side = slope.length() * (is_orthogonal ? 1.f : end);
		const real_t radius = Vector2(side, (end - near) * 0.5f).length();
		const real_t size = 2.f * radius / real_t(MAX(mode == DirectionalLight3D::SHADOW_PARALLEL_4_SPLITS ? atlas_size / 2 : atlas_size, 1));
		texel = texel > 0.f ? MIN(texel, size) : size;
	}
	return texel;
}

void ClusterWorld::_update_culler(const std::vector<Viewer> &p_viewers) {
	std::vector<Camera3D *> cameras;
	for (const auto &batch : _batches) {
		const Viewer *viewer = batch.second->renderer.is_valid() ? _get_viewer(*batch.second, p_viewers) : nullptr;
		if (viewer && _get_culling(*viewer) != ClusterRenderer::CULLING_NONE && std::find(cameras.begin(), cameras.end(), viewer->camera) == cameras.end()) {
			cameras.push_back(viewer->camera);
		}
	}
	if (cameras.empty()) {
		if (_culler.is_valid()) {
			ClusterCuller::release(_culler);
			_culler.unref();
		}
		return;
	}
	if (_culler.is_null()) {
		_culler = ClusterCuller::acquire(_world);
	}
	_culler->prepare(get_instance_id(), cameras);
}

void ClusterWorld::_draw_batch(ClusterBatch &p_batch, const Viewer *p_viewer, const std::vector<AABB> &p_near_lights) {
	const Ref<ClusterRenderer> &renderer = p_batch.renderer;
	// These do nothing if nothing changed
	renderer->set_cast_shadows(RenderingServer::ShadowCastingSetting(p_batch.key.cast_shadows));
	renderer->set_layers(p_batch.key.layers);
	renderer->set_materials(p_batch.materials);
	renderer->set_visibility_range(p_batch.key.range_end, 0.f, p_batch.key.range_end);
	_update_instances(p_batch, p_viewer);
	const int wanted = renderer->get_wanted_cluster_count();
	if (wanted > renderer->get_max_clusters() && renderer->get_max_clusters() < MAX_DRAWS) {
		// Until this frame, there was less detail
		renderer->set_max_clusters(MIN(MAX(renderer->get_max_clusters() * 2, wanted + wanted / 4), MAX_DRAWS));
	}
	if (!p_viewer) {
		return;
	}
	Camera3D *camera = p_viewer->camera;
	const Projection projection = camera->get_camera_projection();
	// TAA moves the camera by less than a pixel, which must stay inside
	const real_t border = 0.01f + 4.f / MIN(p_viewer->width, p_viewer->height);
	renderer->set_view(_culler, _get_culling(*p_viewer), camera->get_camera_transform(), projection, camera->get_far() * 1.01f, border);
	// The size of a pixel at a distance of 1, or at any distance if orthographic
	const real_t error = p_batch.key.error * 2.f / (projection.columns[1][1] * p_viewer->height);
	const bool is_orthogonal = camera->get_projection() == Camera3D::PROJECTION_ORTHOGONAL;
	renderer->set_shadow_error(SHADOW_TEXELS * _get_shadow_texel(*p_viewer), p_near_lights);
	renderer->update(camera->get_camera_transform().origin, is_orthogonal ? 0.f : error, is_orthogonal ? error : 0.f);
}

// Runs right before each frame is drawn
void ClusterWorld::_update() {
	if (!_get_tree()) {
		return;
	}
	ClusterBuild::finish_old_tasks(false);
	const bool poll_all = Engine::get_singleton()->is_editor_hint();
	for (ClusterSource *source : _sources) {
		if (poll_all || source->_needs_poll) {
			_poll(source);
		}
	}
	if (!poll_all) {
		// Changes to properties of Godot's nodes can't be noticed otherwise, so check a few of them at a time
		const size_t count = MIN(_sources.size(), MAX(POLLS_PER_FRAME, _sources.size() / 8));
		for (size_t i = 0; i < count; i++) {
			_next_poll = _next_poll + 1 < _sources.size() ? _next_poll + 1 : 0;
			_poll(_sources[_next_poll]);
		}
	}

	const std::vector<Viewer> viewers = _get_viewers();
	for (auto it = _batches.begin(); it != _batches.end();) {
		ClusterBatch &batch = *it->second;
		if (batch.sources.empty()) {
			it = _batches.erase(it);
			continue;
		}
		_update_batch_status(batch, viewers);
		const bool is_drawn = batch.status.is_empty();
		if (is_drawn) {
			batch.status = "Drawing clusters";
			if (batch.renderer.is_null() || batch.renderer->get_cluster_mesh() != batch.clusters) {
				batch.renderer.instantiate();
				batch.renderer->set_scenario(_world->get_scenario());
				batch.renderer->set_cluster_mesh(batch.clusters);
				batch.needs_all = true;
				for (ClusterSource *source : batch.sources) {
					source->_has_new_instances = true;
				}
			}
		} else {
			batch.renderer.unref();
		}
		++it;
	}
	for (ClusterSource *source : _sources) {
		source->_set_hidden(source->_batch && source->_batch->renderer.is_valid());
		source->_update_warning();
	}
	_update_culler(viewers);
	const std::vector<AABB> near_lights = _get_near_lights();
	for (const auto &batch : _batches) {
		if (batch.second->renderer.is_valid()) {
			_draw_batch(*batch.second, _get_viewer(*batch.second, viewers), near_lights);
		}
	}
}

///////////////////////////
// Public Functions
///////////////////////////

ClusterWorld::~ClusterWorld() {
	if (_world.is_null()) {
		return;
	}
	worlds.erase(_world->get_instance_id());
	RS->disconnect("frame_pre_draw", callable_mp(this, &ClusterWorld::_update));
	if (SceneTree *tree = _get_tree()) {
		tree->disconnect("node_added", callable_mp(this, &ClusterWorld::_on_node_added));
		tree->disconnect("node_removed", callable_mp(this, &ClusterWorld::_on_node_removed));
	}
	_batches.clear();
	if (_culler.is_valid()) {
		ClusterCuller::release(_culler);
	}
}

Ref<ClusterWorld> ClusterWorld::acquire(const Ref<World3D> &p_world, SceneTree *p_tree) {
	ERR_FAIL_COND_V(p_world.is_null() || !p_tree, Ref<ClusterWorld>());
	const auto found = worlds.find(p_world->get_instance_id());
	if (found != worlds.end()) {
		return Ref<ClusterWorld>(found->second);
	}
	Ref<ClusterWorld> world;
	world.instantiate();
	world->_world = p_world;
	world->_tree_id = p_tree->get_instance_id();
	world->_default_material.instantiate();
	world->_default_material->set_albedo(Color(.6f, .6f, .6f).linear_to_srgb());
	world->_default_material->set_metallic(.2f);
	world->_default_material->set_roughness(.8f);
	worlds[p_world->get_instance_id()] = world.ptr();
	RS->connect("frame_pre_draw", callable_mp(world.ptr(), &ClusterWorld::_update));
	p_tree->connect("node_added", callable_mp(world.ptr(), &ClusterWorld::_on_node_added));
	p_tree->connect("node_removed", callable_mp(world.ptr(), &ClusterWorld::_on_node_removed));
	for (const char *type : { "ReflectionProbe", "GPUParticlesCollisionHeightField3D", "Light3D" }) {
		const TypedArray<Node> nodes = p_tree->get_root()->find_children("*", type, true, false);
		for (int i = 0; i < nodes.size(); i++) {
			world->_on_node_added(cast_to<Node>(nodes[i]));
		}
	}
	return world;
}

void ClusterWorld::request_redraw() {
	for (const auto &world : worlds) {
		if (!world.second->_sources.empty()) {
			world.second->_sources[0]->_request_redraw();
		}
	}
}

void ClusterWorld::set_max_culling(const ClusterRenderer::Culling p_culling) {
	_max_culling = ClusterRenderer::Culling(CLAMP(int(p_culling), 0, int(ClusterRenderer::CULLING_MAX) - 1));
	request_redraw();
}

void ClusterWorld::add(ClusterSource *p_source) {
	p_source->refresh();
	_sources.push_back(p_source);
}

void ClusterWorld::remove(ClusterSource *p_source) {
	_leave_batch(p_source);
	_sources.erase(std::find(_sources.begin(), _sources.end(), p_source));
}
