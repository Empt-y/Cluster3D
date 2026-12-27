// Copyright © 2023-2026 Cory Petkovsek, Roope Palmroos, and Contributors.

#ifndef CONSTANTS_H
#define CONSTANTS_H

#include "godot_compat.h"

#define RS RenderingServer::get_singleton()

// For consistency between compilers
#ifndef FLT_MAX
#define FLT_MAX __FLT_MAX__
#endif

#define V2I(x) Vector2i(x, x)
#define V3(x) Vector3(x, x, x)
static const Color COLOR_WHITE{ 1.f, 1.f, 1.f, 1.f };
static const Vector3 V3_ZERO{ 0.f, 0.f, 0.f };
static const Vector3 V3_MAX{ FLT_MAX, FLT_MAX, FLT_MAX };
static const Vector3 V3_NAN{ NAN, NAN, NAN };
static const Vector3 V3_UP{ 0.f, 1.f, 0.f };

// Names the class in LOG()
#define CLASS_NAME() const String __class__ = String(get_class_static()) + \
		String("#") + String::num_uint64(get_instance_id()).right(4);

// Sets a member, or returns if it already has this value
#define SET_IF_DIFF(a, b) \
	if (a == b) { \
		return; \
	} \
	a = b;

#endif // CONSTANTS_H
