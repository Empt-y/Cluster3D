// Copyright © 2026 Cluster3D contributors

#ifndef CLUSTER_WORLD_H
#define CLUSTER_WORLD_H

#include <map>
#include <memory>
#include <tuple>
#include <vector>

#include "cluster_build.h"
#include "cluster_culler.h"
#include "cluster_renderer.h"
#include "cluster_source.h"
#include "constants.h"

// Nodes with the same mesh and settings, which are drawn together
struct ClusterBatch {
	struct Key {
		uint64_t mesh = 0;
		uint64_t cluster_mesh = 0;
		std::vector<uint64_t> materials;
		int cast_shadows = 0;
		uint32_t layers = 0;
		real_t range_end = 0.f;
		real_t error = 0.f;

		bool operator<(const Key &p_other) const { return tie() < p_other.tie(); }
		bool operator==(const Key &p_other) const { return tie() == p_other.tie(); }

	private:
		std::tuple<const uint64_t &, const uint64_t &, const std::vector<uint64_t> &, const int &, const uint32_t &, const real_t &, const real_t &> tie() const {
			return std::tie(mesh, cluster_mesh, materials, cast_shadows, layers, range_end, error);
		}
	};
	Key key;
	Ref<Mesh> mesh;
	Ref<ClusterMesh> saved; // Set by the user
	TypedArray<Material> materials;
	std::vector<ClusterSource *> sources;

	Ref<ClusterBuild> build;
	Ref<ClusterMesh> clusters;
	Ref<ClusterRenderer> renderer; // Only while clusters are drawn
	std::vector<ClusterRenderer::GpuInstance> instances; // Relative to the anchor
	Vector3 anchor; // Where the renderer is positioned. Keeps the numbers sent to the GPU small
	bool needs_all = true; // Send all instances again
	bool is_saved_outdated = false;
	String status;
	String problem; // Only if someone needs to change something. Empty while building, for example
};

/* Draws the clusters of all nodes in a World3D. Exists while there are any.
 *
 * Before each frame:
 * - Checks the nodes for changes, and sorts them into batches. Each batch has its own ClusterRenderer.
 * - Finds the cameras that see each batch. If its clusters can't be drawn, its nodes draw their own meshes instead.
 * - Picks the clusters for the camera.
 */
class ClusterWorld : public RefCounted {
	GDCLASS(ClusterWorld, RefCounted);
	CLASS_NAME();

	static constexpr real_t ANCHOR_DISTANCE = 1024.f;
	static constexpr int MAX_DRAWS = 1 << 21; // Uses up to 160MB for each list
	static constexpr real_t SHADOW_TEXELS = 1.f; // Error in shadows of directional lights
	static constexpr size_t POLLS_PER_FRAME = 64;

	struct Viewer {
		Camera3D *camera = nullptr;
		uint32_t layers = 0;
		real_t height = 1.f; // In pixels
		real_t width = 1.f;
		bool is_xr = false;
	};

	static ClusterRenderer::Culling _max_culling;

	Ref<World3D> _world;
	uint64_t _tree_id = 0;
	std::vector<ClusterSource *> _sources;
	size_t _next_poll = 0;
	std::map<ClusterBatch::Key, std::unique_ptr<ClusterBatch>> _batches;
	Ref<ClusterCuller> _culler; // While needed
	Ref<StandardMaterial3D> _default_material; // Looks like surfaces without a material

	// Searching for these every frame is too slow
	HashSet<uint64_t> _probes; // They see the clusters from elsewhere
	HashSet<uint64_t> _height_fields; // Also colliders of particles, which need everything to be drawn
	HashSet<uint64_t> _lights; // To know how much detail their shadows can have

	SceneTree *_get_tree() const;
	void _on_node_added(Node *p_node);
	void _on_node_removed(Node *p_node);

	void _poll(ClusterSource *p_source);
	void _leave_batch(ClusterSource *p_source);
	void _update_batch_status(ClusterBatch &p_batch, const std::vector<Viewer> &p_viewers) const;
	const char *_get_mesh_problem(const ClusterBatch &p_batch) const;
	void _read_instances(const ClusterBatch &p_batch, ClusterSource *p_source) const;
	void _write_instances(ClusterBatch &p_batch, ClusterSource *p_source) const;
	void _update_instances(ClusterBatch &p_batch, const Viewer *p_viewer);

	void _draw_batch(ClusterBatch &p_batch, const Viewer *p_viewer, const std::vector<AABB> &p_near_lights);

	std::vector<Viewer> _get_viewers() const;
	const Viewer *_get_viewer(const ClusterBatch &p_batch, const std::vector<Viewer> &p_viewers) const;
	ClusterRenderer::Culling _get_culling(const Viewer &p_viewer) const;
	std::vector<AABB> _get_near_lights() const;
	real_t _get_shadow_texel(const Viewer &p_viewer) const;
	void _update_culler(const std::vector<Viewer> &p_viewers);
	void _update();

public:
	ClusterWorld() {}
	~ClusterWorld();

	static Ref<ClusterWorld> acquire(const Ref<World3D> &p_world, SceneTree *p_tree);
	static void request_redraw(); // Of all worlds
	static void set_max_culling(const ClusterRenderer::Culling p_culling);
	static ClusterRenderer::Culling get_max_culling() { return _max_culling; }

	void add(ClusterSource *p_source);
	void remove(ClusterSource *p_source);

protected:
	static void _bind_methods() {}
};

#endif // CLUSTER_WORLD_H
