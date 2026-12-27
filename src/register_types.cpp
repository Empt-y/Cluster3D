// Copyright © 2026 Cluster3D contributors

#include <gdextension_interface.h>

#include "cluster_build.h"
#include "cluster_culler.h"
#include "cluster_instance_3d.h"
#include "cluster_mesh.h"
#include "cluster_multimesh_instance_3d.h"
#include "cluster_renderer.h"
#include "cluster_world.h"
#ifdef CLUSTER3D_TESTS
#include "tests.h"
#endif

namespace {

void initialize(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	ClassDB::register_class<ClusterMesh>();
	ClassDB::register_class<ClusterRenderer>();
	ClassDB::register_internal_class<ClusterBuild>();
	ClassDB::register_internal_class<ClusterCuller>();
	ClassDB::register_internal_class<ClusterWorld>();
	ClassDB::register_class<ClusterInstance3D>();
	ClassDB::register_class<ClusterMultiMeshInstance3D>();
#ifdef CLUSTER3D_TESTS
	ClassDB::register_internal_class<Cluster3DTestRunner>();
#endif
}

void uninitialize(ModuleInitializationLevel p_level) {
	if (p_level == MODULE_INITIALIZATION_LEVEL_SCENE) {
		ClusterBuild::finish_old_tasks(true);
	}
}

} // namespace

extern "C" GDExtensionBool GDE_EXPORT cluster_3d_init(GDExtensionInterfaceGetProcAddress p_get_proc_address,
		GDExtensionClassLibraryPtr p_library, GDExtensionInitialization *r_initialization) {
	GDExtensionBinding::InitObject init(p_get_proc_address, p_library, r_initialization);
	init.register_initializer(initialize);
	init.register_terminator(uninitialize);
	init.set_minimum_library_initialization_level(MODULE_INITIALIZATION_LEVEL_SCENE);
	return init.init();
}
