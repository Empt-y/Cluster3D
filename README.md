# Cluster3D

A Godot addon that draws detailed meshes as many small clusters of triangles, each with its own level of detail.

The GPU picks how much detail each cluster needs on screen, and skips those that are off screen or hidden behind something. Changes between levels are hard to see, and there are no LOD meshes to make.

**This is experimental.** It has been tested on one Windows PC with an NVIDIA GPU, with Godot 4.6 and 4.8. The Linux and macOS builds pass the tests that don't draw anything, but nobody has tried them with a GPU yet.

## Is It for You?

It's made for solid meshes with a lot of triangles, such as rocks, cliffs, ruins and statues.

It doesn't help with grass, leaves, or simple meshes. It needs:

- The Forward+ renderer
- `StandardMaterial3D` or `ORMMaterial3D` materials that are opaque or use alpha scissor, without custom shaders
- A single camera, and no reflection probes that see the meshes

When something isn't supported, the mesh is drawn by Godot as usual, so nothing disappears.

In the demo, with 2,000 rocks of 176,000 triangles at 1080p on an RTX 3070 Laptop GPU:

| | Frame time | GPU time |
|---|---|---|
| Cluster3D | 7.9 ms | 7.0 ms |
| `MeshInstance3D` nodes, with Godot's automatic LODs | 14.8 ms | 14.3 ms |

## How to Use It

1. Get the addon. Until there is a release, open the newest successful run under [Actions](https://github.com/Empt-y/Cluster3D/actions) and download `cluster_3d` (needs a GitHub account), or [build it](#building). Then copy `addons/cluster_3d` into your project. Enable Cluster3D in `Project Settings > Plugins`, and restart Godot.
2. Right click a `MeshInstance3D`, select `Change Type`, and pick `ClusterInstance3D`. For many copies, use `ClusterMultiMeshInstance3D` in place of a `MultiMeshInstance3D`.
3. Optional: press `Save Clusters...` in the inspector. Otherwise they are built in the background whenever the mesh is loaded.

`cluster_error` sets the detail. It's how far the surface may be off on screen, in pixels. Lower is sharper, and the default is 2.

If nothing seems to change, print `node.get_cluster_status()`, which says why. The editor also shows a warning on nodes with unsupported settings.

After changing transforms in a `MultiMesh`, call `refresh()` on its node. Godot doesn't tell when they change.

Run `demo/demo.tscn` to try it, and `demo/cluster_view.tscn` to see the clusters in colors. [How It Works](docs/how_it_works.md) explains the rest, and all classes are in the editor's help.

## Building

You need Python, [SCons](https://scons.org) and a C++ compiler, as described in [Godot's documentation](https://docs.godotengine.org/en/stable/tutorials/scripting/cpp/build_system/index.html).

```
git submodule update --init
scons target=template_debug
scons target=template_release
```

Run the tests with a debug build. Those that draw are skipped with `--headless`:

```
godot --path project --script res://tests/run_tests.gd
```

## Credits

MIT license. Cluster3D began as an experiment for [Terrain3D](https://github.com/TokisanGames/Terrain3D), and some of its helper code is from there. Clusters are built with [meshoptimizer](https://github.com/zeux/meshoptimizer), also MIT.
