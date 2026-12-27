// Copyright © 2026 Cluster3D contributors

#include "cluster_source.h"
#include "cluster_world.h"

///////////////////////////
// Private Functions
///////////////////////////

void ClusterSource::_set_hidden(const bool p_hidden) {
	if (_is_hidden != p_hidden) {
		_is_hidden = p_hidden;
		RS->instance_set_layer_mask(_node->get_instance(), p_hidden ? 0 : _node->get_layer_mask());
	}
}

// Returns why the settings of this node don't allow clusters, or an empty string
String ClusterSource::_get_problem() const {
	if (_get_mesh().is_null()) {
		return "There is no mesh";
	}
	if (const char *problem = _get_node_problem()) {
		return problem;
	}
	if (_node->get_material_overlay().is_valid()) {
		return "Material overlay is not supported";
	}
	if (_node->get_transparency() > 0.f) {
		return "Transparency is not supported";
	}
	if (_node->get_visibility_range_begin() > 0.f) {
		return "Visibility range begin is not supported";
	}
	if (_node->get_visibility_range_end() > 0.f && _node->get_visibility_range_fade_mode() != GeometryInstance3D::VISIBILITY_RANGE_FADE_DISABLED) {
		return "Fading by visibility range is not supported";
	}
	if (!_node->get_visibility_parent().is_empty()) {
		return "Visibility parents are not supported";
	}
	return String();
}

void ClusterSource::_update_warning() {
	String warning;
	if (_use_clusters && !_problem.is_empty() && _get_mesh().is_valid()) {
		warning = "Clusters aren't used: " + _problem + ".";
	} else if (_batch && !_batch->problem.is_empty()) {
		warning = "Clusters aren't used: " + _batch->problem + ".";
	} else if (_batch && _batch->is_saved_outdated) {
		warning = "The saved clusters don't match this mesh, so new ones are built whenever it is loaded. Save them again.";
	}
	if (_warning != warning) {
		_warning = warning;
		_node->update_configuration_warnings();
	}
}

void ClusterSource::_request_redraw() const {
	if (_world.is_valid()) {
		RS->instance_set_visible(_node->get_instance(), _node->is_visible_in_tree()); // Changes nothing
	}
}

///////////////////////////
// Public Functions
///////////////////////////

ClusterSource::~ClusterSource() {
	if (_world.is_valid()) {
		_world->remove(this);
	}
}

void ClusterSource::notification(const int p_what) {
	switch (p_what) {
		case Node3D::NOTIFICATION_ENTER_WORLD:
			_world = ClusterWorld::acquire(_node->get_world_3d(), _node->get_tree());
			_world->add(this);
			break;
		case Node3D::NOTIFICATION_EXIT_WORLD:
			if (_world.is_valid()) {
				_world->remove(this);
				_set_hidden(false);
				_world.unref();
			}
			break;
		case Node3D::NOTIFICATION_VISIBILITY_CHANGED:
			_needs_poll = true;
			break;
		case Node3D::NOTIFICATION_TRANSFORM_CHANGED:
			_is_moved = true;
			break;
	}
}

void ClusterSource::set_use_clusters(const bool p_enabled) {
	_use_clusters = p_enabled;
	_needs_poll = true;
	_request_redraw();
}

void ClusterSource::set_cluster_mesh(const Ref<ClusterMesh> &p_mesh) {
	_cluster_mesh = p_mesh;
	_needs_poll = true;
	_request_redraw();
}

void ClusterSource::set_cluster_error(const real_t p_pixels) {
	_cluster_error = Math::is_finite(p_pixels) ? CLAMP(p_pixels, 0.1f, 100.f) : 2.f;
	_needs_poll = true;
	_request_redraw();
}

void ClusterSource::refresh() {
	_needs_poll = true;
	_is_moved = true;
	_has_new_instances = true;
	_request_redraw();
}

String ClusterSource::get_status() const {
	if (!_use_clusters) {
		return "Clusters are turned off";
	}
	if (_world.is_null()) {
		return "The node isn't in the scene tree";
	}
	if (!_problem.is_empty()) {
		return _problem;
	}
	return _batch ? _batch->status : String("The node is hidden");
}

Ref<ClusterRenderer> ClusterSource::get_renderer() const {
	return _batch ? _batch->renderer : Ref<ClusterRenderer>();
}

PackedStringArray ClusterSource::get_warnings() const {
	PackedStringArray warnings;
	if (!_warning.is_empty()) {
		warnings.push_back(_warning);
	}
	return warnings;
}
