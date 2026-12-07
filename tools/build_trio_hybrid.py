"""build_trio_hybrid.py
====================
Shared Forma (Rust/WASM B-rep CAD) -> Blender 5.2 (Cycles 2K PBR Bake & Showcase) pipeline
for the Astro-Voyager 3-asset hybrid suite:
  1. relic_probe  - New alien quantum monolith probe (SpaceEventType::RelicProbe)
  2. colony_pad   - AAA remaster of planetary/orbital colony landing pad (Z >= 0.0)
  3. sail         - AAA remaster of Breakthrough Starshot hexagonal photon sail

Run all 3 via Blender 5.2+:
  blender -b -P tools/build_trio_hybrid.py
Optional filter:
  blender -b -P tools/build_trio_hybrid.py -- --only sail
"""

import math
import os
import shutil
import struct
import subprocess
import sys
import tempfile

import bmesh
import bpy
import numpy as np
from mathutils import Vector

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MODELS_DIR = os.path.join(ROOT, "res", "models")
SCREENS_DIR = os.path.join(ROOT, "docs", "screens")
FORMA_DIR = os.path.join(ROOT, "tools", "forma")
os.makedirs(MODELS_DIR, exist_ok=True)
os.makedirs(SCREENS_DIR, exist_ok=True)


ASSETS = {
    "relic_probe": {
        "forma": "relic_probe.forma",
        "obj_name": "RelicProbe",
        "pivot": "center",
        "forward_axis": "NEGATIVE_Z",
        "up_axis": "Y",
        "samples": 48,
        "cam": (4.75, -5.15, 1.55),
        "target": (0.0, 0.0, 0.0),
        "key_color": (1.0, 0.96, 0.92),
        "rim_color": (0.06, 0.92, 0.88),
        "fill_color": (0.58, 0.22, 1.0),
        "bg": (0.004, 0.006, 0.014, 1.0),
    },
    "colony_pad": {
        "forma": "colony_pad.forma",
        "obj_name": "ColonyPad",
        "pivot": "ground_z0",
        "forward_axis": "Y",
        "up_axis": "Z",
        "samples": 48,
        "cam": (2.95, -3.10, 2.05),
        "target": (0.0, 0.0, 0.34),
        "key_color": (1.0, 0.94, 0.86),
        "rim_color": (0.12, 0.84, 1.0),
        "fill_color": (1.0, 0.54, 0.14),
        "bg": (0.006, 0.009, 0.018, 1.0),
    },
    "sail": {
        "forma": "sail.forma",
        "obj_name": "StarshotSail",
        "pivot": "preserve_xy_center",
        "forward_axis": "Y",
        "up_axis": "Z",
        "samples": 48,
        "cam": (2.65, -3.10, -0.78),
        "target": (0.0, 0.0, -0.14),
        "key_color": (1.0, 0.95, 0.85),
        "rim_color": (1.0, 0.72, 0.22),
        "fill_color": (0.14, 0.86, 1.0),
        "bg": (0.004, 0.007, 0.016, 1.0),
    },
}


def write_bmp24(filepath, width, height, rgb_buffer):
    row_bytes = width * 3
    padding = (4 - row_bytes % 4) % 4
    stride = row_bytes + padding
    header = bytearray(54)
    header[0:2] = b"BM"
    struct.pack_into("<I", header, 2, 54 + stride * height)
    struct.pack_into("<I", header, 10, 54)
    struct.pack_into("<I", header, 14, 40)
    struct.pack_into("<i", header, 18, width)
    struct.pack_into("<i", header, 22, height)
    struct.pack_into("<H", header, 26, 1)
    struct.pack_into("<H", header, 28, 24)
    struct.pack_into("<I", header, 34, stride * height)
    struct.pack_into("<i", header, 38, 2835)
    struct.pack_into("<i", header, 42, 2835)
    with open(filepath, "wb") as handle:
        handle.write(header)
        for y in range(height):
            src_row = y * width * 3
            row = rgb_buffer[src_row:src_row + row_bytes]
            bgr = np.frombuffer(row, dtype=np.uint8).reshape(width, 3)[:, ::-1]
            handle.write(bgr.tobytes())
            if padding:
                handle.write(b"\0" * padding)
    print(f"[BMP] {os.path.basename(filepath)} {width}x{height}")


def save_bake_image(image, filepath):
    width, height = image.size
    pixels = np.asarray(image.pixels[:], dtype=np.float32).reshape(height, width, 4)
    rgb = np.flipud(pixels[:, :, :3])
    rgb = (np.clip(rgb, 0.0, 1.0) * 255.0 + 0.5).astype(np.uint8)
    write_bmp24(filepath, width, height, rgb.tobytes())


def run_forma_stage(forma_path, glb_out, cad_png_out):
    npx_cmd = shutil.which("npx.cmd") or shutil.which("npx")
    if not npx_cmd:
        raise RuntimeError("npx CLI not found on PATH; cannot run forma-3d stage")
    with open(forma_path, "r", encoding="utf-8") as fh:
        script_src = fh.read()
    cmd = [
        npx_cmd, "-y", "forma-3d", "eval",
        "--strict", "--critique", "--scene",
        "--out", glb_out,
        "--render", cad_png_out,
        "--size", "1024",
    ]
    print(f"[FORMA] Running CAD kernel on {os.path.basename(forma_path)}...")
    res = subprocess.run(cmd, input=script_src, text=True, capture_output=True, check=False)
    print(res.stdout.strip())
    if res.returncode != 0:
        raise RuntimeError(f"forma-3d failed ({res.returncode}): {res.stderr}")


def enhance_imported_materials(obj):
    """Enrich Forma's scalar glTF materials with Cycles multi-scale grain, panel seams & roughness."""
    for mat in obj.data.materials:
        if not mat or not mat.use_nodes:
            continue
        nodes = mat.node_tree.nodes
        links = mat.node_tree.links
        bsdf = next((n for n in nodes if n.type == "BSDF_PRINCIPLED"), None)
        if bsdf is None:
            continue

        base_col = tuple(bsdf.inputs["Base Color"].default_value[:3])
        base_rough = float(bsdf.inputs["Roughness"].default_value)
        emis_col = tuple(bsdf.inputs["Emission Color"].default_value[:3])
        is_emissive = (
            bsdf.inputs["Emission Strength"].default_value > 0.05
            and max(emis_col) > 0.05
        )
        if is_emissive:
            bsdf.inputs["Emission Strength"].default_value = 1.85
            continue

        # Explicitly clear glTF default white Emission Color on non-emissive surfaces
        bsdf.inputs["Emission Strength"].default_value = 0.0
        bsdf.inputs["Emission Color"].default_value = (0.0, 0.0, 0.0, 1.0)

        texcoord = nodes.new("ShaderNodeTexCoord")

        # Material-class procedural detail: hexagonal Voronoi on foil/obsidian,
        # square solar cell grid on solar panels, brushed grain on machined alloys
        is_solar = ("Solar" in mat.name)
        use_cells = ("Kapton" in mat.name) or ("Obsidian" in mat.name) or is_solar

        noise = nodes.new("ShaderNodeTexNoise")
        noise.inputs["Scale"].default_value = 68.0 if not use_cells else 38.0
        noise.inputs["Detail"].default_value = 4.0
        noise.inputs["Roughness"].default_value = 0.58
        links.new(texcoord.outputs["Object"], noise.inputs["Vector"])

        factor_socket = noise.outputs["Fac"]
        if use_cells:
            vor = nodes.new("ShaderNodeTexVoronoi")
            vor.feature = "DISTANCE_TO_EDGE"
            if is_solar:
                vor.inputs["Scale"].default_value = 6.5
                vor.inputs["Randomness"].default_value = 0.0
            elif "Kapton" in mat.name:
                vor.inputs["Scale"].default_value = 18.0
                vor.inputs["Randomness"].default_value = 0.08
            else:
                vor.inputs["Scale"].default_value = 12.0
                vor.inputs["Randomness"].default_value = 0.35
            links.new(texcoord.outputs["Object"], vor.inputs["Vector"])

            seam_ramp = nodes.new("ShaderNodeValToRGB")
            seam_ramp.color_ramp.elements[0].position = 0.0
            seam_ramp.color_ramp.elements[0].color = (0.0, 0.0, 0.0, 1.0)
            seam_ramp.color_ramp.elements[1].position = 0.04
            seam_ramp.color_ramp.elements[1].color = (1.0, 1.0, 1.0, 1.0)
            links.new(vor.outputs["Distance"], seam_ramp.inputs["Fac"])

            mix_fac = nodes.new("ShaderNodeMix")
            mix_fac.data_type = "FLOAT"
            mix_fac.inputs["Factor"].default_value = 0.35
            links.new(noise.outputs["Fac"], mix_fac.inputs["A"])
            links.new(seam_ramp.outputs["Color"], mix_fac.inputs["B"])
            factor_socket = mix_fac.outputs["Result"]

        albedo_ramp = nodes.new("ShaderNodeValToRGB")
        base_max = max(base_col)
        lo_mult = 0.76 if use_cells else 0.86
        albedo_ramp.color_ramp.elements[0].position = 0.16
        albedo_ramp.color_ramp.elements[0].color = (*(c * lo_mult for c in base_col), 1.0)
        albedo_ramp.color_ramp.elements[1].position = 0.84
        albedo_ramp.color_ramp.elements[1].color = (*(min(1.0, c * 1.12 + base_max * 0.02) for c in base_col), 1.0)
        links.new(factor_socket, albedo_ramp.inputs["Fac"])
        links.new(albedo_ramp.outputs["Color"], bsdf.inputs["Base Color"])

        # Roughness variation from surface grain & wear
        rough_map = nodes.new("ShaderNodeMapRange")
        rough_map.inputs["From Min"].default_value = 0.25
        rough_map.inputs["From Max"].default_value = 0.78
        rough_map.inputs["To Min"].default_value = max(0.06, base_rough - 0.05)
        rough_map.inputs["To Max"].default_value = min(0.94, base_rough + 0.07)
        links.new(noise.outputs["Fac"], rough_map.inputs["Value"])
        links.new(rough_map.outputs["Result"], bsdf.inputs["Roughness"])

        # Crisp micro-normal Bump (subtler on machined alloys, sharper on Kapton/Obsidian)
        bump = nodes.new("ShaderNodeBump")
        bump.inputs["Strength"].default_value = 0.14 if use_cells else 0.075
        bump.inputs["Distance"].default_value = 0.006
        links.new(factor_socket, bump.inputs["Height"])
        links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])


def set_bake_pass(mat, mode, bake_image):
    nodes = mat.node_tree.nodes
    links = mat.node_tree.links
    output = next(n for n in nodes if n.type == "OUTPUT_MATERIAL")
    bsdf = next(n for n in nodes if n.type == "BSDF_PRINCIPLED")
    emit = next((n for n in nodes if n.type == "EMISSION"), None)
    if emit is None:
        emit = nodes.new("ShaderNodeEmission")
    target = next((n for n in nodes if n.type == "TEX_IMAGE"), None)
    if target is None:
        target = nodes.new("ShaderNodeTexImage")
    target.image = bake_image
    nodes.active = target
    if mode == "PBR":
        links.new(bsdf.outputs["BSDF"], output.inputs["Surface"])
        return
    for link in list(links):
        if link.to_node == emit and link.to_socket == emit.inputs["Color"]:
            links.remove(link)
    emit.inputs["Strength"].default_value = 1.0
    if mode == "ALBEDO":
        sock = bsdf.inputs["Base Color"]
        if sock.is_linked:
            links.new(sock.links[0].from_socket, emit.inputs["Color"])
        else:
            emit.inputs["Color"].default_value = sock.default_value
    elif mode == "ROUGHNESS":
        sock = bsdf.inputs["Roughness"]
        if sock.is_linked:
            links.new(sock.links[0].from_socket, emit.inputs["Color"])
        else:
            v = sock.default_value
            emit.inputs["Color"].default_value = (v, v, v, 1.0)
    elif mode == "METALLIC":
        sock = bsdf.inputs["Metallic"]
        if sock.is_linked:
            links.new(sock.links[0].from_socket, emit.inputs["Color"])
        else:
            v = sock.default_value
            emit.inputs["Color"].default_value = (v, v, v, 1.0)
    elif mode == "EMISSIVE":
        col = bsdf.inputs["Emission Color"].default_value
        strength = bsdf.inputs["Emission Strength"].default_value
        emit.inputs["Color"].default_value = (
            *(1.0 - math.exp(-col[i] * strength) for i in range(3)), 1.0)
    links.new(emit.outputs["Emission"], output.inputs["Surface"])


def bake_pbr(obj, base_path, size=2048):
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 4
    scene.render.bake.margin = 10
    image = bpy.data.images.new(f"{obj.name}_BakeTarget", size, size, alpha=True)
    bpy.ops.object.select_all(action="DESELECT")
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    materials = [mat for mat in obj.data.materials if mat and mat.use_nodes]
    passes = (
        ("ALBEDO", "EMIT", "_albedo.bmp"),
        ("NORMAL", "NORMAL", "_normal.bmp"),
        ("ROUGHNESS", "EMIT", "_rough.bmp"),
        ("METALLIC", "EMIT", "_metal.bmp"),
        ("EMISSIVE", "EMIT", "_emissive.bmp"),
    )
    for mode, bake_type, suffix in passes:
        print(f"[BAKE] {obj.name} -> {mode}")
        image.colorspace_settings.name = "sRGB" if mode in ("ALBEDO", "EMISSIVE") else "Non-Color"
        for mat in materials:
            set_bake_pass(mat, mode, image)
        if bake_type == "NORMAL":
            scene.cycles.bake_type = "NORMAL"
            scene.render.bake.normal_space = "TANGENT"
            scene.render.bake.normal_r = "POS_X"
            scene.render.bake.normal_g = "POS_Y"
            scene.render.bake.normal_b = "POS_Z"
            bpy.ops.object.bake(type="NORMAL")
        else:
            scene.cycles.bake_type = "EMIT"
            bpy.ops.object.bake(type="EMIT")
        save_bake_image(image, base_path + suffix)
    for mat in materials:
        set_bake_pass(mat, "PBR", image)
    bpy.data.images.remove(image)


def apply_pivot(obj, pivot_mode):
    verts = obj.data.vertices
    xs = [v.co.x for v in verts]
    ys = [v.co.y for v in verts]
    zs = [v.co.z for v in verts]
    cx = 0.5 * (min(xs) + max(xs))
    cy = 0.5 * (min(ys) + max(ys))
    cz = 0.5 * (min(zs) + max(zs))
    if pivot_mode == "center":
        shift = (-cx, -cy, -cz)
    elif pivot_mode == "ground_z0":
        shift = (-cx, -cy, -min(zs))
    elif pivot_mode == "preserve_xy_center":
        shift = (-cx, -cy, 0.0)
    else:
        raise ValueError(f"Unknown pivot mode: {pivot_mode}")
    obj.location = shift
    bpy.ops.object.transform_apply(location=True, rotation=False, scale=False)


def build_asset(key, cfg):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    forma_path = os.path.join(FORMA_DIR, cfg["forma"])
    cad_png = os.path.join(SCREENS_DIR, f"{key}_forma_cad.png")
    scratch_glb = os.path.join(tempfile.gettempdir(), f"{key}_forma.glb")
    run_forma_stage(forma_path, scratch_glb, cad_png)

    bpy.ops.import_scene.gltf(filepath=scratch_glb)
    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    if not meshes:
        raise RuntimeError(f"No meshes imported from {scratch_glb}")

    bpy.ops.object.select_all(action="DESELECT")
    for o in meshes:
        o.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    bpy.ops.object.parent_clear(type="CLEAR_KEEP_TRANSFORM")
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
    bpy.ops.object.join()

    obj = bpy.context.view_layer.objects.active
    obj.name = cfg["obj_name"]
    apply_pivot(obj, cfg["pivot"])

    enhance_imported_materials(obj)

    # Clean beveled detail pass + WeightedNormal + BEAUTY Triangulate
    bev = obj.modifiers.new("MicroBevel", "BEVEL")
    bev.width = 0.0025
    bev.segments = 1
    bev.limit_method = "ANGLE"
    bev.angle_limit = math.radians(34.0)
    bev.use_clamp_overlap = True

    wn = obj.modifiers.new("WeightedNormal", "WEIGHTED_NORMAL")
    wn.keep_sharp = True
    wn.weight = 80

    tri = obj.modifiers.new("Triangulate", "TRIANGULATE")
    tri.quad_method = "BEAUTY"
    tri.ngon_method = "BEAUTY"
    for mod_name in ("MicroBevel", "WeightedNormal", "Triangulate"):
        bpy.ops.object.modifier_apply(modifier=mod_name)

    bpy.ops.object.mode_set(mode="EDIT")
    bm = bmesh.from_edit_mesh(obj.data)
    bmesh.ops.dissolve_degenerate(bm, dist=1e-5)
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3],
                          quad_method="BEAUTY", ngon_method="BEAUTY")
    tiny = [f for f in bm.faces if f.calc_area() < 1e-8]
    if tiny:
        bmesh.ops.delete(bm, geom=tiny, context="FACES")
    bmesh.update_edit_mesh(obj.data)
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=58.0, island_margin=0.006)
    bpy.ops.mesh.normals_make_consistent(inside=False)
    bpy.ops.object.mode_set(mode="OBJECT")
    bpy.ops.object.shade_smooth_by_angle(angle=math.radians(35.0), keep_sharp_edges=True)

    verts = obj.data.vertices
    print(
        f"[MESH] {key}: {len(verts)} verts, {len(obj.data.polygons)} tris | "
        f"X=[{min(v.co.x for v in verts):.3f},{max(v.co.x for v in verts):.3f}] "
        f"Y=[{min(v.co.y for v in verts):.3f},{max(v.co.y for v in verts):.3f}] "
        f"Z=[{min(v.co.z for v in verts):.3f},{max(v.co.z for v in verts):.3f}]"
    )

    base_path = os.path.join(MODELS_DIR, key)
    bake_pbr(obj, base_path, size=2048)

    out_obj = base_path + ".obj"
    bpy.ops.wm.obj_export(
        filepath=out_obj,
        export_selected_objects=True,
        export_normals=True,
        export_uv=True,
        export_materials=False,
        export_triangulated_mesh=True,
        forward_axis=cfg["forward_axis"],
        up_axis=cfg["up_axis"],
    )
    print(f"[EXPORT] {out_obj}")
    return obj


def render_showcase(key, cfg):
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = cfg["samples"]
    scene.cycles.use_denoising = True
    scene.render.resolution_x = 1600
    scene.render.resolution_y = 1000
    scene.render.image_settings.file_format = "PNG"

    scene.world = bpy.data.worlds.new(f"{key}_Void")
    bg = scene.world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = cfg["bg"]
        bg.inputs["Strength"].default_value = 0.55

    for name, pos, energy, color, sz in (
        ("Key", (3.2, -3.8, 3.2), 680, cfg["key_color"], 3.0),
        ("Rim", (-3.5, 2.8, 1.9), 560, cfg["rim_color"], 4.0),
        ("Fill", (0.6, -2.2, -2.6), 280, cfg["fill_color"], 3.5),
    ):
        ldata = bpy.data.lights.new(name, "AREA")
        ldata.energy = energy
        ldata.color = color
        ldata.size = sz
        lobj = bpy.data.objects.new(name, ldata)
        lobj.location = pos
        lobj.rotation_euler = (-Vector(pos)).to_track_quat("-Z", "Y").to_euler()
        scene.collection.objects.link(lobj)

    cam_d = bpy.data.cameras.new(f"{key}_Cam")
    cam_d.lens = 40.0
    cam = bpy.data.objects.new(f"{key}_Cam", cam_d)
    cam.location = cfg["cam"]
    cam.rotation_euler = (Vector(cfg["target"]) - Vector(cam.location)).to_track_quat("-Z", "Y").to_euler()
    scene.collection.objects.link(cam)
    scene.camera = cam

    out_png = os.path.join(SCREENS_DIR, f"{key}_showcase.png")
    scene.render.filepath = out_png
    bpy.ops.render.render(write_still=True)
    print(f"[RENDER] {out_png}")


def main():
    only = None
    if "--only" in sys.argv:
        idx = sys.argv.index("--only")
        if idx + 1 < len(sys.argv):
            only = sys.argv[idx + 1]
    skip_renders = "--skip-renders" in sys.argv

    for key, cfg in ASSETS.items():
        if only and key != only:
            continue
        build_asset(key, cfg)
        if not skip_renders:
            render_showcase(key, cfg)
    print("=== HYBRID TRIO PIPELINE COMPLETE ===")


if __name__ == "__main__":
    main()
