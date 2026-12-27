// Copyright © 2026 Cluster3D contributors

#ifndef CLUSTER_BUILD_H
#define CLUSTER_BUILD_H

#include "cluster_mesh.h"
#include "constants.h"

// Builds the clusters of a mesh on another thread. Shared by everything that uses the mesh, and freed with the last.
// Only for the main thread
class ClusterBuild : public RefCounted {
	GDCLASS(ClusterBuild, RefCounted);
	CLASS_NAME();

	Ref<Mesh> _source;
	Ref<ClusterMesh> _mesh;
	int64_t _task = -1; // -1 if finished
	bool _is_outdated = true;

	void _start();
	void _abandon();
	void _on_source_changed() { _is_outdated = true; }
	static void _build(const Ref<ClusterMesh> &p_mesh, const TypedArray<Array> &p_arrays, const PackedByteArray &p_source_info);

public:
	ClusterBuild() {}
	~ClusterBuild();

	static Ref<ClusterBuild> acquire(const Ref<Mesh> &p_mesh);
	// Call regularly, or when quitting. The thread pool keeps finished tasks until someone waits for them
	static void finish_old_tasks(const bool p_wait);

	// Starts building if needed. Returns null until finished, and a mesh that isn't built if it isn't possible
	Ref<ClusterMesh> request();

protected:
	static void _bind_methods() {}
};

#endif // CLUSTER_BUILD_H
