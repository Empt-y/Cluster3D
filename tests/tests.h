// Copyright © 2023-2026 Cory Petkovsek, Roope Palmroos, and Contributors.

#ifndef CLUSTER3D_TESTS_H
#define CLUSTER3D_TESTS_H

#include <type_traits>

#include "godot_compat.h"

// Cluster3D test suite
//
// Built into debug builds only, where SConstruct defines CLUSTER3D_TESTS. Results are printed, then Godot
// quits with exit code 0 on success, or 1 on failure. Run it with:
//   godot --path project --script res://tests/run_tests.gd
// Run only some suites with a comma separated list:
//   godot --path project --script res://tests/run_tests.gd -- cluster_mesh,cluster_nodes
//
// Tests that draw are skipped with --headless.
//
// Writing tests:
// - Test behavior that would hurt users if it broke. Skip trivial getters and setters.
// - Prefer checking results against an independent calculation over hard coding many values.
// - Add a suite by writing a function in a test_*.cpp file, declaring it below, and listing it in tests.cpp

namespace Cluster3DTests {
inline int checks = 0;
inline int failures = 0;

inline void fail(const String &p_message, const char *p_file, const int p_line) {
	failures++;
	UtilityFunctions::print("FAILED: ", p_message, " (", p_file, ":", p_line, ")");
}

// Converts values for printing, including types Variant can't hold directly. Which integers it can
// hold depends on the platform, eg. size_t is ambiguous on macOS
template <typename T>
Variant to_variant(const T &p_value) {
	if constexpr (std::is_integral_v<T> && !std::is_same_v<T, bool>) {
		return Variant(int64_t(p_value));
	} else {
		return Variant(p_value);
	}
}
inline Variant to_variant(const char *p_value) { return Variant(String(p_value)); }

// Silences Godot errors while it exists, for tests that check bad input is rejected. Create it in a
// scope around only the calls expected to print errors, so unexpected errors still show.
struct ExpectErrors {
	const bool was_printing;
	ExpectErrors() :
			was_printing(Engine::get_singleton()->is_printing_error_messages()) {
		Engine::get_singleton()->set_print_error_messages(false);
	}
	~ExpectErrors() { Engine::get_singleton()->set_print_error_messages(was_printing); }
};

inline void remove_from_tree(Node *p_node) {
	if (p_node && p_node->get_parent()) {
		p_node->get_parent()->remove_child(p_node);
	}
}

} //namespace Cluster3DTests

#define EXPECT_TRUE(cond) \
	do { \
		Cluster3DTests::checks++; \
		if (!(cond)) { \
			Cluster3DTests::fail(#cond, __FILE__, __LINE__); \
		} \
	} while (0)

#define EXPECT_FALSE(cond) EXPECT_TRUE(!(cond))

// Prints both values on failure
#define EXPECT_EQ(actual, expected) \
	do { \
		Cluster3DTests::checks++; \
		const auto _actual = (actual); \
		const auto _expected = (expected); \
		if (!(_actual == _expected)) { \
			Cluster3DTests::fail(String(#actual) + " == " + #expected + ", got " + \
							Cluster3DTests::to_variant(_actual).stringify() + ", expected " + \
							Cluster3DTests::to_variant(_expected).stringify(), \
					__FILE__, __LINE__); \
		} \
	} while (0)

#define EXPECT_NEAR(actual, expected, tolerance) \
	do { \
		Cluster3DTests::checks++; \
		const double _actual = double(actual); \
		const double _expected = double(expected); \
		if (!(std::abs(_actual - _expected) <= double(tolerance))) { \
			Cluster3DTests::fail(String(#actual) + " ~= " + #expected + ", got " + String::num(_actual) + \
							", expected " + String::num(_expected), \
					__FILE__, __LINE__); \
		} \
	} while (0)

// Lets a script run the tests
class Cluster3DTestRunner : public RefCounted {
	GDCLASS(Cluster3DTestRunner, RefCounted);

public:
	static int run(Node *p_root, const String &p_filter);

protected:
	static void _bind_methods();
};

// Test suites. p_root is the root of the scene tree
void test_cluster_mesh(Node *p_root);
void test_cluster_renderer(Node *p_root);
void test_cluster_culling(Node *p_root);
void test_cluster_nodes(Node *p_root);

#endif // CLUSTER3D_TESTS_H
