// Copyright © 2026 Cluster3D contributors

#ifndef CLUSTER_INSTANCE_3D_H
#define CLUSTER_INSTANCE_3D_H

#include "cluster_source.h"
#include "constants.h"

// A MeshInstance3D that draws its mesh with clusters. See ClusterSource
class ClusterInstance3D : public MeshInstance3D {
	GDCLASS(ClusterInstance3D, MeshInstance3D);

	class Source : public ClusterSource {
		MeshInstance3D *_instance;

		Ref<Mesh> _get_mesh() const override;
		Ref<Material> _get_material(const int p_surface) const override;
		const char *_get_node_problem() const override;
		int _get_instance_count() const override;
		void _get_instances(std::vector<Transform3D> &r_transforms, std::vector<Color> &r_colors) const override;

	public:
		Source(MeshInstance3D *p_node) :
				ClusterSource(p_node), _instance(p_node) {}
	};
	Source _source{ this };

public:
	CLUSTER_SOURCE_METHODS()

protected:
	void _notification(const int p_what) { _source.notification(p_what); }
	static void _bind_methods() { BIND_CLUSTER_SOURCE(ClusterInstance3D) }
};

#endif // CLUSTER_INSTANCE_3D_H
