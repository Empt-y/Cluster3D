// Copyright © 2026 Cluster3D contributors

#ifndef CLUSTER_SOURCE_H
#define CLUSTER_SOURCE_H

#include <vector>

#include "cluster_mesh.h"
#include "cluster_renderer.h"
#include "constants.h"

class ClusterWorld;
struct ClusterBatch;

/* What ClusterInstance3D and ClusterMultiMeshInstance3D have in common.
 *
 * Both inherit an ordinary node of Godot, which draws the mesh when clusters can't. While ClusterWorld draws the clusters
 * instead, the node is hidden by setting its layers to 0 on the RenderingServer. So it still works for everything else,
 * such as clicking on it in the editor, and none of its properties change.
 */
class ClusterSource {
	friend class ClusterWorld;

	bool _use_clusters = true;
	Ref<ClusterMesh> _cluster_mesh; // Set by the user
	real_t _cluster_error = 2.f;

	Ref<ClusterWorld> _world; // While in the tree
	ClusterBatch *_batch = nullptr; // While its clusters are drawn, or could be. Owned by _world
	String _problem; // With this node
	std::vector<Transform3D> _transforms; // Of the instances, relative to the node
	std::vector<Color> _colors;
	AABB _local_aabb; // Of all instances
	uint64_t _instances_id = 0; // Last seen
	int _instance_count = 0; // Last seen
	size_t _first_instance = 0; // In the batch
	AABB _aabb; // Of all instances, relative to the anchor of the batch
	uint32_t _layers = 0; // Last seen
	bool _is_hidden = false;
	bool _needs_poll = true; // Check all properties in the next frame
	bool _is_moved = true;
	bool _has_new_instances = true;
	String _warning;

	void _set_hidden(const bool p_hidden);
	String _get_problem() const;
	void _update_warning();
	void _request_redraw() const; // The editor only draws after changes that Godot knows of

protected:
	GeometryInstance3D *_node;

	virtual Ref<Mesh> _get_mesh() const = 0;
	virtual Ref<Material> _get_material(const int p_surface) const = 0;
	virtual const char *_get_node_problem() const = 0; // Or nullptr
	virtual uint64_t _get_instances_id() const { return 0; } // Changes with the resource the instances are from
	virtual int _get_instance_count() const = 0;
	// Relative to the node
	virtual void _get_instances(std::vector<Transform3D> &r_transforms, std::vector<Color> &r_colors) const = 0;

public:
	ClusterSource(GeometryInstance3D *p_node) :
			_node(p_node) {}
	virtual ~ClusterSource();

	void notification(const int p_what);
	void set_use_clusters(const bool p_enabled);
	bool get_use_clusters() const { return _use_clusters; }
	void set_cluster_mesh(const Ref<ClusterMesh> &p_mesh);
	Ref<ClusterMesh> get_cluster_mesh() const { return _cluster_mesh; }
	void set_cluster_error(const real_t p_pixels);
	real_t get_cluster_error() const { return _cluster_error; }

	void refresh(); // Applies all changes in the next frame
	bool is_drawing_clusters() const { return _is_hidden; }
	String get_status() const;
	Ref<ClusterRenderer> get_renderer() const;
	PackedStringArray get_warnings() const;
};

// Gives a node the methods and properties of its _source

#define CLUSTER_SOURCE_METHODS() \
	void set_use_clusters(const bool p_enabled) { _source.set_use_clusters(p_enabled); } \
	bool get_use_clusters() const { return _source.get_use_clusters(); } \
	void set_cluster_mesh(const Ref<ClusterMesh> &p_mesh) { _source.set_cluster_mesh(p_mesh); } \
	Ref<ClusterMesh> get_cluster_mesh() const { return _source.get_cluster_mesh(); } \
	void set_cluster_error(const real_t p_pixels) { _source.set_cluster_error(p_pixels); } \
	real_t get_cluster_error() const { return _source.get_cluster_error(); } \
	void refresh() { _source.refresh(); } \
	bool is_drawing_clusters() const { return _source.is_drawing_clusters(); } \
	String get_cluster_status() const { return _source.get_status(); } \
	Ref<ClusterRenderer> get_cluster_renderer() const { return _source.get_renderer(); } \
	PackedStringArray _get_configuration_warnings() const override { return _source.get_warnings(); }

#define BIND_CLUSTER_SOURCE(m_class) \
	ClassDB::bind_method(D_METHOD("set_use_clusters", "enabled"), &m_class::set_use_clusters); \
	ClassDB::bind_method(D_METHOD("get_use_clusters"), &m_class::get_use_clusters); \
	ClassDB::bind_method(D_METHOD("set_cluster_mesh", "mesh"), &m_class::set_cluster_mesh); \
	ClassDB::bind_method(D_METHOD("get_cluster_mesh"), &m_class::get_cluster_mesh); \
	ClassDB::bind_method(D_METHOD("set_cluster_error", "pixels"), &m_class::set_cluster_error); \
	ClassDB::bind_method(D_METHOD("get_cluster_error"), &m_class::get_cluster_error); \
	ClassDB::bind_method(D_METHOD("refresh"), &m_class::refresh); \
	ClassDB::bind_method(D_METHOD("is_drawing_clusters"), &m_class::is_drawing_clusters); \
	ClassDB::bind_method(D_METHOD("get_cluster_status"), &m_class::get_cluster_status); \
	ClassDB::bind_method(D_METHOD("get_cluster_renderer"), &m_class::get_cluster_renderer); \
	ADD_GROUP("Clusters", ""); \
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_clusters"), "set_use_clusters", "get_use_clusters"); \
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "cluster_mesh", PROPERTY_HINT_RESOURCE_TYPE, "ClusterMesh"), "set_cluster_mesh", "get_cluster_mesh"); \
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cluster_error", PROPERTY_HINT_RANGE, "0.25,16.0,0.05,or_greater,suffix:px"), "set_cluster_error", "get_cluster_error");

#endif // CLUSTER_SOURCE_H
