// Copyright © 2026 Cluster3D contributors

#include <map>
#include <vector>

#include "cluster_build.h"
#include "cluster_world.h"
#include "logger.h"

namespace {

std::map<uint64_t, ClusterBuild *> builds; // From the instance id of the mesh
std::vector<int64_t> old_tasks; // Of meshes that aren't used anymore

} // namespace

void ClusterBuild::_build(const Ref<ClusterMesh> &p_mesh, const TypedArray<Array> &p_arrays, const PackedByteArray &p_source_info) {
	if (p_mesh->build_from_arrays(p_arrays) == OK) {
		p_mesh->set_source_info(p_source_info);
	}
	callable_mp_static(&ClusterWorld::request_redraw).call_deferred();
}

void ClusterBuild::_abandon() {
	if (_task >= 0) {
		old_tasks.push_back(_task);
		_task = -1;
	}
	_mesh.unref();
}

void ClusterBuild::_start() {
	_abandon();
	LOG(INFO, "Building clusters of ", _source);
	const TypedArray<Array> arrays = ClusterMesh::read_arrays(_source);
	_is_outdated = false; // Reading a PrimitiveMesh can update it first
	_mesh.instantiate();
	_task = WorkerThreadPool::get_singleton()->add_task(callable_mp_static(&ClusterBuild::_build).bind(_mesh, arrays, ClusterMesh::get_source_info(_source)), false, "Cluster3D build");
}

ClusterBuild::~ClusterBuild() {
	_abandon();
	if (_source.is_valid()) {
		_source->disconnect("changed", callable_mp(this, &ClusterBuild::_on_source_changed));
		builds.erase(_source->get_instance_id());
	}
}

Ref<ClusterBuild> ClusterBuild::acquire(const Ref<Mesh> &p_mesh) {
	if (p_mesh.is_null()) {
		return Ref<ClusterBuild>();
	}
	const auto found = builds.find(p_mesh->get_instance_id());
	if (found != builds.end()) {
		return Ref<ClusterBuild>(found->second);
	}
	Ref<ClusterBuild> build;
	build.instantiate();
	build->_source = p_mesh;
	p_mesh->connect("changed", callable_mp(build.ptr(), &ClusterBuild::_on_source_changed));
	builds[p_mesh->get_instance_id()] = build.ptr();
	return build;
}

void ClusterBuild::finish_old_tasks(const bool p_wait) {
	WorkerThreadPool *pool = WorkerThreadPool::get_singleton();
	for (size_t i = old_tasks.size(); i-- > 0;) {
		if (p_wait || pool->is_task_completed(old_tasks[i])) {
			pool->wait_for_task_completion(old_tasks[i]);
			old_tasks.erase(old_tasks.begin() + i);
		}
	}
}

Ref<ClusterMesh> ClusterBuild::request() {
	if (_is_outdated) {
		_start();
	}
	if (_task >= 0) {
		if (!WorkerThreadPool::get_singleton()->is_task_completed(_task)) {
			return Ref<ClusterMesh>();
		}
		WorkerThreadPool::get_singleton()->wait_for_task_completion(_task);
		_task = -1;
	}
	return _mesh;
}
