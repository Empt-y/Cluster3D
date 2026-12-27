// Copyright © 2026 Cluster3D contributors

#include "cluster_multimesh_instance_3d.h"

Ref<Mesh> ClusterMultiMeshInstance3D::Source::_get_mesh() const {
	const Ref<MultiMesh> multimesh = _instance->get_multimesh();
	return multimesh.is_valid() ? multimesh->get_mesh() : Ref<Mesh>();
}

Ref<Material> ClusterMultiMeshInstance3D::Source::_get_material(const int p_surface) const {
	const Ref<Material> material = _instance->get_material_override();
	return material.is_valid() ? material : _get_mesh()->surface_get_material(p_surface);
}

const char *ClusterMultiMeshInstance3D::Source::_get_node_problem() const {
	return _instance->get_multimesh()->get_transform_format() == MultiMesh::TRANSFORM_3D ? nullptr : "2D transforms are not supported";
}

uint64_t ClusterMultiMeshInstance3D::Source::_get_instances_id() const {
	return _instance->get_multimesh()->get_instance_id();
}

int ClusterMultiMeshInstance3D::Source::_get_instance_count() const {
	const Ref<MultiMesh> multimesh = _instance->get_multimesh();
	const int visible = multimesh->get_visible_instance_count();
	return visible < 0 ? multimesh->get_instance_count() : MIN(visible, multimesh->get_instance_count());
}

void ClusterMultiMeshInstance3D::Source::_get_instances(std::vector<Transform3D> &r_transforms, std::vector<Color> &r_colors) const {
	const Ref<MultiMesh> multimesh = _instance->get_multimesh();
	const int count = _get_instance_count();
	const PackedFloat32Array buffer = multimesh->get_buffer();
	const bool has_colors = multimesh->is_using_colors();
	const int stride = 12 + (has_colors ? 4 : 0) + (multimesh->is_using_custom_data() ? 4 : 0);
	if (buffer.size() < int64_t(count) * stride) {
		return;
	}
	r_transforms.reserve(count);
	r_colors.reserve(count);
	for (int i = 0; i < count; i++) {
		const float *f = buffer.ptr() + int64_t(i) * stride;
		r_transforms.push_back(Transform3D(Basis(f[0], f[1], f[2], f[4], f[5], f[6], f[8], f[9], f[10]), Vector3(f[3], f[7], f[11])));
		r_colors.push_back(has_colors ? Color(f[12], f[13], f[14], f[15]) : COLOR_WHITE);
	}
}
