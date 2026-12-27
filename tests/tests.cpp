// Copyright © 2023-2026 Cory Petkovsek, Roope Palmroos, and Contributors.

#include "tests.h"

namespace {

struct TestSuite {
	const char *name;
	void (*func)(Node *);
};

const TestSuite SUITES[] = {
	{ "cluster_mesh", test_cluster_mesh },
	{ "cluster_renderer", test_cluster_renderer },
	{ "cluster_culling", test_cluster_culling },
	{ "cluster_nodes", test_cluster_nodes },
};

} // namespace

int Cluster3DTestRunner::run(Node *p_root, const String &p_filter) {
	ERR_FAIL_NULL_V(p_root, 1);
	const PackedStringArray filter = p_filter.split(",", false);
	UtilityFunctions::print("===== Cluster3D tests begin =====");
	Cluster3DTests::checks = 0;
	Cluster3DTests::failures = 0;
	PackedStringArray failed_suites;
	int suites = 0;
	for (const TestSuite &suite : SUITES) {
		if (!filter.is_empty() && !filter.has(suite.name)) {
			continue;
		}
		suites++;
		UtilityFunctions::print("--- ", suite.name);
		const int failures = Cluster3DTests::failures;
		suite.func(p_root);
		if (Cluster3DTests::failures > failures) {
			failed_suites.push_back(suite.name);
		}
	}
	if (suites == 0) {
		Cluster3DTests::fail("No suite is named " + p_filter, __FILE__, __LINE__);
	}
	UtilityFunctions::print("===== Cluster3D tests complete: ", Cluster3DTests::checks, " checks, ",
			Cluster3DTests::failures, " failures", failed_suites.is_empty() ? String() : " in: " + String(", ").join(failed_suites), " =====");
	return Cluster3DTests::failures;
}

void Cluster3DTestRunner::_bind_methods() {
	ClassDB::bind_static_method("Cluster3DTestRunner", D_METHOD("run", "root", "filter"), &Cluster3DTestRunner::run);
}
