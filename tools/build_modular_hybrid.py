"""build_modular_hybrid.py
=======================
Shared Forma (Rust/WASM B-rep CAD) -> Blender 5.2 (Joint Multi-Module 2K UV Atlas Bake & Export)
pipeline for Astro-Voyager modular space assemblies:
  1. telescope       -> telescope_body.obj, telescope_mirror.obj, telescope.obj + telescope_*.bmp
  2. station_aurora  -> station_aurora_core.obj, _ring.obj, _panels.obj, station_aurora.obj + station_aurora_*.bmp

Reuses core Forma/Cycles bake helpers from `build_trio_hybrid.py` without code duplication.

Run via Blender 5.2+:
  blender -b --python-exit-code 1 -P tools/build_modular_hybrid.py
Optional filter:
  blender -b --python-exit-code 1 -P tools/build_modular_hybrid.py -- --only telescope
"""

import math
import os
import sys
import tempfile

import bmesh
import bpy

TOOLS_DIR = os.path.dirname(os.path.abspath(__file__))
if TOOLS_DIR not in sys.path:
    sys.path.insert(0, TOOLS_DIR)

from build_trio_hybrid import (  # noqa: E402
    FORMA_DIR,
    MODELS_DIR,
    SCREENS_DIR,
    bake_pbr,
    enhance_imported_materials,
    render_showcase,
    run_forma_stage,
)


MODULAR_SUITES = {
    "telescope": {
        "forma": "telescope.forma",
        "modules": ("body", "mirror"),
        "bevel_width": 0.0022,
        "forward_axis": "Y",
        "up_axis": "Z",
        "samples": 48,
        "cam": (2.35, -2.55, 1.05),
        "target": (0.05, 0.0, 0.14),
        "key_color": (1.0, 0.96, 0.90),
        "rim_color": (1.0, 0.78, 0.30),
        "fill_color": (0.14, 0.78, 1.0),
        "bg": (0.004, 0.006, 0.014, 1.0),
    },
    "station_aurora": {
        "forma": "station_aurora.forma",
        "modules": ("core", "ring", "panels"),
        "bevel_width": 0.0045,
        "forward_axis": "Y",
        "up_axis": "Z",
        "samples": 48,
        "cam": (14.2, -16.5, 8.2),
        "target": (0.0, 0.0, -0.35),
        "key_color": (1.0, 0.96, 0.92),
        "rim_color": (0.12, 0.84, 1.0),
        "fill_color": (1.0, 0.62, 0.22),
        "bg": (0.004, 0.006, 0.015, 1.0),
    },
}


def prepare_module_mesh(meshes, obj_name, bevel_width):
    """Apply transforms, join meshes for a single module, bevel & BEAUTY triangulate."""
    bpy.ops.object.select_all(action="DESELECT")
    for o in meshes:
        o.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    bpy.ops.object.parent_clear(type="CLEAR_KEEP_TRANSFORM")
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    if len(meshes) > 1:
        bpy.ops.object.join()

    mod_obj = bpy.context.view_layer.objects.active
    mod_obj.name = obj_name
    enhance_imported_materials(mod_obj)

    bev = mod_obj.modifiers.new("MicroBevel", "BEVEL")
    bev.width = bevel_width
    bev.segments = 2
    bev.limit_method = "ANGLE"
    bev.angle_limit = math.radians(34.0)
    bev.use_clamp_overlap = True

    wn = mod_obj.modifiers.new("WeightedNormal", "WEIGHTED_NORMAL")
    wn.keep_sharp = True
    wn.weight = 80

    tri = mod_obj.modifiers.new("Triangulate", "TRIANGULATE")
    tri.quad_method = "BEAUTY"
    tri.ngon_method = "BEAUTY"
    for mod_name in ("MicroBevel", "WeightedNormal", "Triangulate"):
        bpy.ops.object.modifier_apply(modifier=mod_name)

    bpy.ops.object.mode_set(mode="EDIT")
    bm = bmesh.from_edit_mesh(mod_obj.data)
    bmesh.ops.dissolve_degenerate(bm, dist=1e-5)
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3],
                          quad_method="BEAUTY", ngon_method="BEAUTY")
    tiny = [f for f in bm.faces if f.calc_area() < 1e-8]
    if tiny:
        bmesh.ops.delete(bm, geom=tiny, context="FACES")
    bmesh.update_edit_mesh(mod_obj.data)
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.normals_make_consistent(inside=False)
    bpy.ops.object.mode_set(mode="OBJECT")
    bpy.ops.object.shade_smooth_by_angle(angle=math.radians(35.0), keep_sharp_edges=True)
    return mod_obj


def export_single_obj(obj, filepath, cfg):
    bpy.ops.object.select_all(action="DESELECT")
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.wm.obj_export(
        filepath=filepath,
        export_selected_objects=True,
        export_normals=True,
        export_uv=True,
        export_materials=False,
        export_triangulated_mesh=True,
        forward_axis=cfg["forward_axis"],
        up_axis=cfg["up_axis"],
    )
    verts = obj.data.vertices
    print(
        f"[EXPORT] {os.path.basename(filepath)}: {len(verts)} verts, {len(obj.data.polygons)} tris | "
        f"X=[{min(v.co.x for v in verts):.3f},{max(v.co.x for v in verts):.3f}] "
        f"Y=[{min(v.co.y for v in verts):.3f},{max(v.co.y for v in verts):.3f}] "
        f"Z=[{min(v.co.z for v in verts):.3f},{max(v.co.z for v in verts):.3f}]"
    )


def build_modular_suite(suite_key, cfg):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    forma_path = os.path.join(FORMA_DIR, cfg["forma"])
    cad_png = os.path.join(SCREENS_DIR, f"{suite_key}_forma_cad.png")
    scratch_glb = os.path.join(tempfile.gettempdir(), f"{suite_key}_forma.glb")
    run_forma_stage(forma_path, scratch_glb, cad_png)

    bpy.ops.import_scene.gltf(filepath=scratch_glb)
    all_meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    if not all_meshes:
        raise RuntimeError(f"No meshes imported from {scratch_glb}")

    # Collect per-module object lists BEFORE join() invalidates merged StructRNA references
    buckets = {mod_name: [] for mod_name in cfg["modules"]}
    for o in all_meshes:
        lname = o.name.lower()
        for mod_name in cfg["modules"]:
            if lname.startswith(f"{mod_name}_"):
                buckets[mod_name].append(o)
                break

    module_objs = {}
    for mod_name in cfg["modules"]:
        matched = buckets[mod_name]
        if not matched:
            raise RuntimeError(f"Module '{mod_name}' has no Forma parts starting with '{mod_name}_' in {suite_key}")
        module_objs[mod_name] = prepare_module_mesh(matched, f"{suite_key}_{mod_name}", cfg["bevel_width"])

    # Joint non-overlapping UV pack across ALL modules of this suite in multi-object Edit Mode
    mod_list = list(module_objs.values())
    bpy.ops.object.select_all(action="DESELECT")
    for o in mod_list:
        o.select_set(True)
    bpy.context.view_layer.objects.active = mod_list[0]
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=58.0, island_margin=0.006)
    bpy.ops.object.mode_set(mode="OBJECT")

    # Export each split module (exact pivot preserved around (0,0,0))
    for mod_name, mod_obj in module_objs.items():
        mod_path = os.path.join(MODELS_DIR, f"{suite_key}_{mod_name}.obj")
        export_single_obj(mod_obj, mod_path, cfg)

    # Join all modules cleanly into merged suite mesh with identical UVs for shared 2K bake & showcase
    bpy.ops.object.select_all(action="DESELECT")
    for o in mod_list:
        o.select_set(True)
    bpy.context.view_layer.objects.active = mod_list[0]
    bpy.ops.object.join()
    combined = bpy.context.view_layer.objects.active
    combined.name = suite_key

    base_path = os.path.join(MODELS_DIR, suite_key)
    bake_pbr(combined, base_path, size=2048)
    export_single_obj(combined, base_path + ".obj", cfg)
    return combined


def main():
    only = None
    if "--only" in sys.argv:
        idx = sys.argv.index("--only")
        if idx + 1 < len(sys.argv):
            only = sys.argv[idx + 1]
    skip_renders = "--skip-renders" in sys.argv

    for key, cfg in MODULAR_SUITES.items():
        if only and key != only:
            continue
        build_modular_suite(key, cfg)
        if not skip_renders:
            render_showcase(key, cfg)
    print("=== HYBRID MODULAR PIPELINE COMPLETE ===")


if __name__ == "__main__":
    main()
