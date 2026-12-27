// Copyright © 2026 Cluster3D contributors

#include "cluster_instance_3d.h"

Ref<Mesh> ClusterInstance3D::Source::_get_mesh() const {
	return _instance->get_mesh();
}

Ref<Material> ClusterInstance3D::Source::_get_material(const int p_surface) const {
	return _instance->get_active_material(p_surface);
}

const char *ClusterInstance3D::Source::_get_node_problem() const {
	if (_instance->get_skin().is_valid()) {
		return "Skinned meshes are not supported";
	}
	return _instance->get_blend_shape_count() > 0 ? "Blend shapes are not supported" : nullptr;
}

int ClusterInstance3D::Source::_get_instance_count() const {
	return 1;
}

void ClusterInstance3D::Source::_get_instances(std::vector<Transform3D> &r_transforms, std::vector<Color> &r_colors) const {
	r_transforms.push_back(Transform3D());
	r_colors.push_back(COLOR_WHITE);
}
