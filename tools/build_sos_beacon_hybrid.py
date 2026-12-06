"""build_sos_beacon_hybrid.py
==========================
Hybrid Forma (Rust/WASM B-rep CAD) -> Blender 5.2 (Cycles 2K PBR Bake & Showcase) pipeline.

Workflow:
1. Evaluates `tools/forma/sos_beacon.forma` via `forma-3d` CLI (`npx.cmd -y forma-3d`)
   producing a strict-manifold multi-material glTF 2.0 binary (`.glb`) + 4-view CAD sheet.
2. Imports the `.glb` into Blender 5.2, enriches imported scalar PBR materials with
   procedural surface grain, panel wear & micro-normal bump nodes.
3. Unwraps & packs UVs, applies WeightedNormal + BEAUTY Triangulate, and bakes a complete
   2048x2048 5-map 24-bit BMP PBR suite (`_albedo`, `_normal`, `_rough`, `_metal`, `_emissive`)
   with V-flip safety for the astro-voyager OpenGL engine.
4. Exports `res/models/sos_beacon.obj` and renders `docs/screens/sos_beacon_showcase.png`.

Run via Blender 5.2+:
  blender -b -P tools/build_sos_beacon_hybrid.py
"""

import math
import os
import shutil
import struct
import subprocess
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Vector

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MODELS_DIR = os.path.join(ROOT, "res", "models")
SCREENS_DIR = os.path.join(ROOT, "docs", "screens")
FORMA_SCRIPT = os.path.join(ROOT, "tools", "forma", "sos_beacon.forma")
SCRATCH_GLB = os.path.join(ROOT, "blender", "out", "sos_beacon_forma.glb")
os.makedirs(MODELS_DIR, exist_ok=True)
os.makedirs(SCREENS_DIR, exist_ok=True)
os.makedirs(os.path.dirname(SCRATCH_GLB), exist_ok=True)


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


def run_forma_stage(glb_out, cad_png_out):
    npx_cmd = shutil.which("npx.cmd") or shutil.which("npx")
    if not npx_cmd:
        raise RuntimeError("npx CLI not found on PATH; cannot run forma-3d stage")
    with open(FORMA_SCRIPT, "r", encoding="utf-8") as fh:
        script_src = fh.read()
    cmd = [
        npx_cmd, "-y", "forma-3d", "eval",
        "--strict", "--critique", "--scene",
        "--out", glb_out,
        "--render", cad_png_out,
    ]
    print(f"[FORMA] Running CAD kernel on {os.path.basename(FORMA_SCRIPT)}...")
    res = subprocess.run(cmd, input=script_src, text=True, capture_output=True, check=False)
    print(res.stdout.strip())
    if res.returncode != 0:
        raise RuntimeError(f"forma-3d failed ({res.returncode}): {res.stderr}")


def enhance_imported_materials(obj):
    """Enrich Forma's flat scalar PBR materials with Cycles noise + normal micro-bump."""
    for mat in obj.data.materials:
        if not mat or not mat.use_nodes:
            continue
        nodes = mat.node_tree.nodes
        links = mat.node_tree.links
        bsdf = next((n for n in nodes if n.type == "BSDF_PRINCIPLED"), None)
        if bsdf is None:
            continue

        base_col = tuple(bsdf.inputs["Base Color"].default_value[:3])
        emis_col = tuple(bsdf.inputs["Emission Color"].default_value[:3])
        is_emissive = (
            bsdf.inputs["Emission Strength"].default_value > 0.05
            and max(emis_col) > 0.05
        )
        if is_emissive:
            if bsdf.inputs["Emission Strength"].default_value < 2.5:
                bsdf.inputs["Emission Strength"].default_value = 3.2
        else:
            bsdf.inputs["Emission Strength"].default_value = 0.0
            bsdf.inputs["Emission Color"].default_value = (0.0, 0.0, 0.0, 1.0)

        # Add micro-surface variation to non-emissive hull materials
        if not is_emissive:
            texcoord = nodes.new("ShaderNodeTexCoord")
            noise = nodes.new("ShaderNodeTexNoise")
            noise.inputs["Scale"].default_value = 46.0
            noise.inputs["Detail"].default_value = 3.0
            noise.inputs["Roughness"].default_value = 0.62
            links.new(texcoord.outputs["Object"], noise.inputs["Vector"])

            ramp = nodes.new("ShaderNodeValToRGB")
            base_max = max(base_col)
            ramp.color_ramp.elements[0].position = 0.22
            ramp.color_ramp.elements[0].color = (*(c * 0.78 for c in base_col), 1.0)
            ramp.color_ramp.elements[1].position = 0.80
            ramp.color_ramp.elements[1].color = (*(min(1.0, c * 1.12 + base_max * 0.02) for c in base_col), 1.0)
            links.new(noise.outputs["Fac"], ramp.inputs["Fac"])
            links.new(ramp.outputs["Color"], bsdf.inputs["Base Color"])

            bump = nodes.new("ShaderNodeBump")
            bump.inputs["Strength"].default_value = 0.16
            bump.inputs["Distance"].default_value = 0.008
            links.new(noise.outputs["Fac"], bump.inputs["Height"])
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
        source = next((n for n in nodes if n.type == "VALTORGB"), None)
        emit.inputs["Color"].default_value = bsdf.inputs["Base Color"].default_value
        if source is not None:
            links.new(source.outputs["Color"], emit.inputs["Color"])
    elif mode == "ROUGHNESS":
        val = bsdf.inputs["Roughness"].default_value
        emit.inputs["Color"].default_value = (val, val, val, 1.0)
    elif mode == "METALLIC":
        val = bsdf.inputs["Metallic"].default_value
        emit.inputs["Color"].default_value = (val, val, val, 1.0)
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


def build_sos_beacon():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    cad_png = os.path.join(SCREENS_DIR, "sos_beacon_forma_cad.png")
    run_forma_stage(SCRATCH_GLB, cad_png)

    bpy.ops.import_scene.gltf(filepath=SCRATCH_GLB)
    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    if not meshes:
        raise RuntimeError("No meshes imported from Forma GLB")

    bpy.ops.object.select_all(action="DESELECT")
    for o in meshes:
        o.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    bpy.ops.object.parent_clear(type="CLEAR_KEEP_TRANSFORM")
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
    bpy.ops.object.join()

    beacon = bpy.context.view_layer.objects.active
    beacon.name = "SosBeacon"
    bpy.ops.object.origin_set(type="ORIGIN_GEOMETRY", center="BOUNDS")
    beacon.location = (0.0, 0.0, 0.0)

    enhance_imported_materials(beacon)

    wn = beacon.modifiers.new("WeightedNormal", "WEIGHTED_NORMAL")
    wn.keep_sharp = True
    wn.weight = 80
    tri = beacon.modifiers.new("Triangulate", "TRIANGULATE")
    tri.quad_method = "BEAUTY"
    tri.ngon_method = "BEAUTY"
    for mod_name in ("WeightedNormal", "Triangulate"):
        bpy.ops.object.modifier_apply(modifier=mod_name)

    bpy.ops.object.mode_set(mode="EDIT")
    bm = bmesh.from_edit_mesh(beacon.data)
    bmesh.ops.dissolve_degenerate(bm, dist=1e-5)
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3],
                          quad_method="BEAUTY", ngon_method="BEAUTY")
    tiny = [f for f in bm.faces if f.calc_area() < 1e-8]
    if tiny:
        bmesh.ops.delete(bm, geom=tiny, context="FACES")
    bmesh.update_edit_mesh(beacon.data)
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=58.0, island_margin=0.006)
    bpy.ops.mesh.normals_make_consistent(inside=False)
    bpy.ops.object.mode_set(mode="OBJECT")
    bpy.ops.object.shade_smooth_by_angle(angle=math.radians(35.0), keep_sharp_edges=True)

    print(f"[MESH] SOS Beacon (Forma->Blender): {len(beacon.data.vertices)} verts, {len(beacon.data.polygons)} tris")

    base_path = os.path.join(MODELS_DIR, "sos_beacon")
    bake_pbr(beacon, base_path, size=2048)

    out_obj = base_path + ".obj"
    bpy.ops.wm.obj_export(filepath=out_obj, export_selected_objects=True,
                          export_normals=True, export_uv=True, export_materials=False,
                          export_triangulated_mesh=True)
    print(f"[EXPORT] {out_obj}")
    return beacon


def render_showcase(beacon):
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 48
    scene.cycles.use_denoising = True
    scene.render.resolution_x = 1600
    scene.render.resolution_y = 1000
    scene.render.image_settings.file_format = "PNG"

    scene.world = bpy.data.worlds.new("BeaconVoid")
    bg = scene.world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.004, 0.007, 0.015, 1.0)
        bg.inputs["Strength"].default_value = 0.45

    for name, pos, energy, color, sz in (
        ("Key", (3.2, -3.8, 2.8), 650, (1.0, 0.94, 0.88), 3.0),
        ("CyanRim", (-3.5, 2.8, 1.6), 550, (0.14, 0.76, 1.0), 4.0),
        ("WarmBounce", (0.5, -2.0, -3.2), 260, (1.0, 0.46, 0.14), 3.5),
    ):
        ldata = bpy.data.lights.new(name, "AREA")
        ldata.energy = energy
        ldata.color = color
        ldata.size = sz
        lobj = bpy.data.objects.new(name, ldata)
        lobj.location = pos
        lobj.rotation_euler = (-Vector(pos)).to_track_quat("-Z", "Y").to_euler()
        scene.collection.objects.link(lobj)

    cam_d = bpy.data.cameras.new("BeaconCam")
    cam_d.lens = 40.0
    cam = bpy.data.objects.new("BeaconCam", cam_d)
    cam.location = (3.35, -3.65, 1.65)
    cam.rotation_euler = (Vector((0.0, 0.0, 0.12)) - Vector(cam.location)).to_track_quat("-Z", "Y").to_euler()
    scene.collection.objects.link(cam)
    scene.camera = cam

    out_png = os.path.join(SCREENS_DIR, "sos_beacon_showcase.png")
    scene.render.filepath = out_png
    bpy.ops.render.render(write_still=True)
    print(f"[RENDER] {out_png}")


def main():
    beacon = build_sos_beacon()
    if "--skip-renders" not in sys.argv:
        render_showcase(beacon)
    print("=== HYBRID FORMA -> BLENDER PIPELINE COMPLETE ===")


if __name__ == "__main__":
    main()
