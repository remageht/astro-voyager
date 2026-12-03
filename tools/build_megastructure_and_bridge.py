"""build_megastructure_and_bridge.py
==================================
AAA Procedural generation & Cycles 2K PBR bake of:
1. res/models/station_megastructure.obj + 2K PBR BMPs
2. res/models/bridge_interior.obj + 2K PBR BMPs
3. Cycles showcase renders in docs/screens/

Run via Blender 5.2+:
  blender -b -P tools/build_megastructure_and_bridge.py
"""

import math
import os
import struct
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MODELS_DIR = os.path.join(ROOT, "res", "models")
SCREENS_DIR = os.path.join(ROOT, "docs", "screens")
TOOLKIT_DIR = os.environ.get(
    "ASTRO_GENERATORS_DIR",
    os.path.join(os.path.dirname(ROOT), "astro-voyager-generators", "scripts"),
)
for directory in (MODELS_DIR, SCREENS_DIR):
    os.makedirs(directory, exist_ok=True)
if os.path.isdir(TOOLKIT_DIR) and TOOLKIT_DIR not in sys.path:
    sys.path.insert(0, TOOLKIT_DIR)

try:
    import scifi_detailing_toolkit as sdt
    HAS_SDT = True
except ImportError:
    HAS_SDT = False


def active_object():
    return bpy.context.view_layer.objects.active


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


def make_pbr_mat(name, color, metallic, roughness, emission=(0.0, 0.0, 0.0),
                 strength=0.0, noise_scale=38.0, bump_strength=0.14):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nodes = mat.node_tree.nodes
    links = mat.node_tree.links
    nodes.clear()
    output = nodes.new("ShaderNodeOutputMaterial")
    bsdf = nodes.new("ShaderNodeBsdfPrincipled")
    links.new(bsdf.outputs["BSDF"], output.inputs["Surface"])
    bsdf.inputs["Base Color"].default_value = (*color, 1.0)
    bsdf.inputs["Metallic"].default_value = metallic
    bsdf.inputs["Roughness"].default_value = roughness
    bsdf.inputs["Emission Color"].default_value = (*emission, 1.0)
    bsdf.inputs["Emission Strength"].default_value = strength

    texcoord = nodes.new("ShaderNodeTexCoord")
    noise = nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = noise_scale
    noise.inputs["Detail"].default_value = 3.0
    noise.inputs["Roughness"].default_value = 0.62
    links.new(texcoord.outputs["Object"], noise.inputs["Vector"])

    ramp = nodes.new("ShaderNodeValToRGB")
    base = max(color)
    ramp.color_ramp.elements[0].position = 0.22
    ramp.color_ramp.elements[0].color = (*(c * 0.78 for c in color), 1.0)
    ramp.color_ramp.elements[1].position = 0.80
    ramp.color_ramp.elements[1].color = (*(min(1.0, c * 1.10 + base * 0.02) for c in color), 1.0)
    links.new(noise.outputs["Fac"], ramp.inputs["Fac"])
    links.new(ramp.outputs["Color"], bsdf.inputs["Base Color"])

    if bump_strength > 0.0:
        bump = nodes.new("ShaderNodeBump")
        bump.inputs["Strength"].default_value = bump_strength
        bump.inputs["Distance"].default_value = 0.008
        links.new(noise.outputs["Fac"], bump.inputs["Height"])
        links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    return mat


def set_bake_pass(mat, mode, bake_image):
    nodes = mat.node_tree.nodes
    links = mat.node_tree.links
    output = next(node for node in nodes if node.type == "OUTPUT_MATERIAL")
    bsdf = next(node for node in nodes if node.type == "BSDF_PRINCIPLED")
    emit = next((node for node in nodes if node.type == "EMISSION"), None)
    if emit is None:
        emit = nodes.new("ShaderNodeEmission")
    target = next((node for node in nodes if node.type == "TEX_IMAGE"), None)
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
        source = next((node for node in nodes if node.type == "VALTORGB"), None)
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


def finish_part(obj, mats, parts, bevel=0.0):
    if mats:
        for mat in mats:
            obj.data.materials.append(mat)
    if bevel > 0.0:
        mod = obj.modifiers.new("MicroBevel", "BEVEL")
        mod.width = bevel
        mod.segments = 2
        mod.limit_method = "ANGLE"
        mod.angle_limit = math.radians(32.0)
        mod.harden_normals = True
        bpy.context.view_layer.objects.active = obj
        bpy.ops.object.modifier_apply(modifier=mod.name)
    parts.append(obj)
    return obj


def p_box(name, loc, dims, rot=(0.0, 0.0, 0.0), mats=None, parts=None, bevel=0.006):
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=loc, rotation=rot)
    obj = active_object()
    obj.name = name
    obj.scale = dims
    bpy.ops.object.transform_apply(scale=True)
    return finish_part(obj, mats, parts, bevel)


def p_cyl(name, loc, radius, depth, rot=(0.0, 0.0, 0.0), segs=32,
          mats=None, parts=None, bevel=0.0):
    bpy.ops.mesh.primitive_cylinder_add(vertices=segs, radius=radius, depth=depth,
                                        location=loc, rotation=rot)
    obj = active_object()
    obj.name = name
    return finish_part(obj, mats, parts, bevel)


def p_cone(name, loc, r1, r2, depth, rot=(0.0, 0.0, 0.0), segs=32,
           mats=None, parts=None, bevel=0.0):
    bpy.ops.mesh.primitive_cone_add(vertices=segs, radius1=r1, radius2=r2,
                                    depth=depth, location=loc, rotation=rot)
    obj = active_object()
    obj.name = name
    return finish_part(obj, mats, parts, bevel)


def p_torus(name, loc, major, minor, rot=(0.0, 0.0, 0.0), segs=48, sides=12,
            mats=None, parts=None):
    bpy.ops.mesh.primitive_torus_add(major_segments=segs, minor_segments=sides,
                                     major_radius=major, minor_radius=minor,
                                     location=loc, rotation=rot)
    obj = active_object()
    obj.name = name
    return finish_part(obj, mats, parts)


def p_beam(name, start, end, radius, mats, parts, segs=10):
    start_v = Vector(start)
    end_v = Vector(end)
    delta = end_v - start_v
    if delta.length < 1e-5:
        return None
    return p_cyl(name, (start_v + end_v) * 0.5, radius, delta.length,
                 rot=delta.to_track_quat("Z", "Y").to_euler(),
                 segs=segs, mats=mats, parts=parts)


def p_dish(name, loc, radius, depth, rot_euler, mats, parts):
    bm = bmesh.new()
    rings, segs = 12, 48
    front, back = [], []
    for i in range(rings + 1):
        t = i / rings
        r = radius * t if i else 0.0001
        z = depth * t * t
        front.append([bm.verts.new((math.cos(j * math.tau / segs) * r,
                                    math.sin(j * math.tau / segs) * r, z))
                      for j in range(segs)])
        back.append([bm.verts.new((math.cos(j * math.tau / segs) * r,
                                   math.sin(j * math.tau / segs) * r,
                                   z - 0.025 * (1.0 - 0.5 * t)))
                     for j in range(segs)])
    for i in range(rings):
        for j in range(segs):
            k = (j + 1) % segs
            bm.faces.new((front[i][j], front[i + 1][j], front[i + 1][k], front[i][k]))
            bm.faces.new((back[i][k], back[i + 1][k], back[i + 1][j], back[i][j]))
    for j in range(segs):
        k = (j + 1) % segs
        bm.faces.new((front[-1][j], front[-1][k], back[-1][k], back[-1][j]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new(f"{name}_Mesh")
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    obj.location = loc
    obj.rotation_euler = rot_euler
    bpy.context.collection.objects.link(obj)
    finish_part(obj, [mats[0]], parts)

    xform = (Matrix.Translation(Vector(loc))
             @ Matrix.Rotation(rot_euler[2], 4, "Z")
             @ Matrix.Rotation(rot_euler[1], 4, "Y")
             @ Matrix.Rotation(rot_euler[0], 4, "X"))
    feed = xform @ Vector((0.0, 0.0, depth * 1.45))
    p_cyl(f"{name}_Feed", feed, radius * 0.075, depth * 0.65, rot=rot_euler,
          segs=14, mats=[mats[1]], parts=parts)
    for j in range(3):
        ang = j * math.tau / 3.0
        a = xform @ Vector((math.cos(ang) * radius * 0.78, math.sin(ang) * radius * 0.78, depth * 0.61))
        p_beam(f"{name}_Strut_{j}", a, feed, radius * 0.018, [mats[1]], parts, segs=8)


def add_toolkit_part(obj, mats, parts, name):
    obj.name = name
    if mats:
        obj.data.materials.clear()
        for mat in mats:
            obj.data.materials.append(mat)
    for mod in list(obj.modifiers):
        bpy.context.view_layer.objects.active = obj
        bpy.ops.object.modifier_apply(modifier=mod.name)
    parts.append(obj)
    return obj


def finalize_and_unwrap(parts, name, island_margin=0.008, angle_limit=58.0, bevel_w=0.0):
    bpy.ops.object.select_all(action="DESELECT")
    for p in parts:
        p.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    obj = active_object()
    obj.name = name

    if bevel_w > 0.0:
        bev = obj.modifiers.new("FinalBevel", "BEVEL")
        bev.width = bevel_w
        bev.segments = 1
        bev.limit_method = "ANGLE"
        bev.angle_limit = math.radians(35.0)
        bev.use_clamp_overlap = True
        bev.harden_normals = True
        bpy.ops.object.modifier_apply(modifier=bev.name)

    wn = obj.modifiers.new("WeightedNormal", "WEIGHTED_NORMAL")
    wn.keep_sharp = True
    wn.weight = 80

    tri = obj.modifiers.new("Triangulate", "TRIANGULATE")
    tri.quad_method = "BEAUTY"
    tri.ngon_method = "BEAUTY"

    bpy.context.view_layer.objects.active = obj
    for m_name in ("WeightedNormal", "Triangulate"):
        bpy.ops.object.modifier_apply(modifier=m_name)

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
    bpy.ops.uv.smart_project(angle_limit=angle_limit, island_margin=island_margin)
    bpy.ops.mesh.normals_make_consistent(inside=False)
    bpy.ops.object.mode_set(mode="OBJECT")
    bpy.ops.object.shade_smooth_by_angle(angle=math.radians(34.0), keep_sharp_edges=True)

    bpy.ops.object.origin_set(type="ORIGIN_GEOMETRY", center="BOUNDS")
    obj.location = (0.0, 0.0, 0.0)
    return obj


# =========================================================================
# 1. AAA ORBITAL MEGASTRUCTURE (Remastered)
# =========================================================================
def build_megastructure_mesh():
    print("[MESH] Building AAA Remastered Orbital Megastructure...")
    bpy.ops.wm.read_factory_settings(use_empty=True)
    parts = []

    hull = make_pbr_mat("Mega_Hull", (0.52, 0.56, 0.60), 0.72, 0.40)
    pale = make_pbr_mat("Mega_Armor", (0.72, 0.75, 0.78), 0.25, 0.52)
    dark = make_pbr_mat("Mega_Frame", (0.055, 0.068, 0.085), 0.80, 0.38)
    gold = make_pbr_mat("Mega_MLI", (0.62, 0.36, 0.06), 0.90, 0.26)
    copper = make_pbr_mat("Mega_Copper", (0.48, 0.20, 0.08), 0.92, 0.25)
    solar_m = make_pbr_mat("Mega_Solar", (0.03, 0.08, 0.24), 0.65, 0.22)
    win_warm = make_pbr_mat("Mega_WinWarm", (0.95, 0.78, 0.42), 0.15, 0.20,
                            (1.0, 0.74, 0.30), 2.4, bump_strength=0.0)
    win_cyan = make_pbr_mat("Mega_WinCyan", (0.08, 0.68, 0.95), 0.15, 0.18,
                            (0.06, 0.72, 1.0), 2.8, bump_strength=0.0)
    beacon_amb = make_pbr_mat("Mega_Amber", (0.95, 0.45, 0.05), 0.20, 0.25,
                              (1.0, 0.42, 0.02), 3.2, bump_strength=0.0)

    torus_specs = (
        ("Primary", 12.0, 1.15, 0.0, 112, 28, 36, True),
        ("Secondary", 7.2, 0.75, 2.4, 88, 22, 24, False),
    )
    for tag, major_r, minor_r, z_off, m_segs, t_segs, ribs_n, is_main in torus_specs:
        p_torus(f"Mega_{tag}Torus", (0, 0, z_off), major_r, minor_r,
                segs=m_segs, sides=t_segs, mats=[hull], parts=parts)
        for ring_dr, ring_dz, r_min, mat in (
            (minor_r * 0.88, minor_r * 0.42, minor_r * 0.09, win_warm),
            (-minor_r * 0.88, minor_r * 0.42, minor_r * 0.08, win_cyan),
            (0.0, minor_r * 0.98, minor_r * 0.06, win_cyan if is_main else win_warm),
        ):
            p_torus(f"Mega_{tag}_Viewport_{ring_dr:.2f}", (0, 0, z_off + ring_dz),
                    major_r + ring_dr, r_min, segs=m_segs, sides=8, mats=[mat], parts=parts)
        for i in range(ribs_n):
            ang = i * math.tau / ribs_n
            rx = math.cos(ang) * major_r
            ry = math.sin(ang) * major_r
            p_torus(f"Mega_{tag}_Rib_{i}", (rx, ry, z_off), minor_r * 1.045, minor_r * 0.085,
                    rot=(math.pi / 2.0, 0.0, ang), segs=20, sides=8, mats=[dark], parts=parts)
            if i % 3 == 0:
                px = math.cos(ang) * (major_r + minor_r + 0.16)
                py = math.sin(ang) * (major_r + minor_r + 0.16)
                p_box(f"Mega_{tag}_SensorModule_{i}", (px, py, z_off),
                      (0.32, 0.65, 0.45), rot=(0, 0, ang), mats=[pale], parts=parts, bevel=0.015)

    p_cyl("Mega_CoreLower", (0, 0, -2.5), 2.85, 5.2, segs=48, mats=[dark], parts=parts, bevel=0.04)
    p_cyl("Mega_CoreMid", (0, 0, 1.4), 2.55, 4.8, segs=48, mats=[hull], parts=parts, bevel=0.04)
    p_cyl("Mega_CoreBridge", (0, 0, 4.5), 2.10, 2.2, segs=48, mats=[pale], parts=parts, bevel=0.03)
    for bz in (-4.4, -2.4, -0.5, 1.4, 3.2, 5.0):
        rad = 2.95 if bz < 0.0 else (2.66 if bz < 3.5 else 2.22)
        p_torus(f"Mega_ArmorBand_{bz}", (0, 0, bz), rad, 0.14, segs=48, sides=10, mats=[dark], parts=parts)
    for i in range(8):
        ang = i * math.tau / 8.0
        bx = math.cos(ang) * 2.72
        by = math.sin(ang) * 2.72
        p_box(f"Mega_CoreButtress_{i}", (bx, by, 0.6), (0.36, 0.45, 7.6),
              rot=(0, 0, ang), mats=[dark], parts=parts, bevel=0.018)
        if i % 2 == 0:
            p_box(f"Mega_CoreGlowStrip_{i}", (math.cos(ang) * 2.58, math.sin(ang) * 2.58, 1.8),
                  (0.06, 0.22, 3.6), rot=(0, 0, ang), mats=[win_cyan], parts=parts, bevel=0.005)
    p_torus("Mega_CupolaHalo", (0, 0, 4.3), 2.95, 0.30, segs=48, sides=12, mats=[hull], parts=parts)
    p_torus("Mega_CupolaGlass", (0, 0, 4.6), 2.24, 0.09, segs=48, sides=8, mats=[win_cyan], parts=parts)

    p_cone("Mega_Spire", (0, 0, 9.6), 0.92, 0.08, 8.6, segs=32, mats=[hull], parts=parts, bevel=0.02)
    for sz in (6.5, 8.2, 10.2, 12.2):
        r_b = max(0.24, 1.15 - (sz - 5.5) * 0.12)
        p_torus(f"Mega_SpireCollar_{sz}", (0, 0, sz), r_b, 0.075, segs=32, sides=8, mats=[dark], parts=parts)
    p_cyl("Mega_BeaconTip", (0, 0, 14.05), 0.11, 0.35, segs=16, mats=[beacon_amb], parts=parts)

    for a in range(4):
        ang = a * math.pi * 0.5
        px, py = math.cos(ang) * 2.35, math.sin(ang) * 2.35
        p_beam(f"Mega_DishBoom_{a}", (math.cos(ang) * 0.75, math.sin(ang) * 0.75, 7.3),
               (px, py, 8.4), 0.11, [dark], parts, segs=10)
        p_dish(f"Mega_Dish_{a}", (px, py, 8.45), 0.95, 0.26,
               (math.pi / 3.0, 0.0, ang), [pale, dark], parts)

    for i in range(6):
        ang = i * math.tau / 6.0
        ca, sa = math.cos(ang), math.sin(ang)
        p_beam(f"Mega_SpokeMain_{i}", (ca * 2.6, sa * 2.6, 0.0), (ca * 11.2, sa * 11.2, 0.0),
               0.36, [hull], parts, segs=20)
        for off in (-0.36, 0.36):
            p_beam(f"Mega_SpokeTruss_{i}_{off}",
                   (ca * 2.8, sa * 2.8, off), (ca * 11.0, sa * 11.0, off),
                   0.10, [dark], parts, segs=10)
        p_cyl(f"Mega_SpokeInnerCollar_{i}", (ca * 2.95, sa * 2.95, 0.0),
              0.62, 1.05, rot=(math.pi / 2.0, 0, ang + math.pi / 2.0), segs=24, mats=[dark], parts=parts, bevel=0.02)
        p_cyl(f"Mega_SpokeOuterCollar_{i}", (ca * 10.95, sa * 10.95, 0.0),
              0.58, 1.00, rot=(math.pi / 2.0, 0, ang + math.pi / 2.0), segs=24, mats=[dark], parts=parts, bevel=0.02)
        px, py = ca * 5.2, sa * 5.2
        p_box(f"Mega_TransferPod_{i}", (px, py, 0.0), (1.85, 0.92, 0.92),
              rot=(0, 0, ang), mats=[pale], parts=parts, bevel=0.03)
        p_box(f"Mega_TransferWin_{i}", (px, py, 0.47), (1.1, 0.40, 0.06),
              rot=(0, 0, ang), mats=[win_cyan], parts=parts, bevel=0.005)

    for i in range(4):
        ang = i * math.pi * 0.5 + math.pi * 0.25
        ca, sa = math.cos(ang), math.sin(ang)
        p_beam(f"Mega_SecStrut_{i}", (ca * 2.2, sa * 2.2, 0.3), (ca * 6.8, sa * 6.8, 2.2),
               0.24, [dark], parts, segs=14)

    p_cyl("Mega_DockBase", (0, 0, -6.6), 3.35, 3.0, segs=48, mats=[dark], parts=parts, bevel=0.04)
    for d in range(4):
        dang = d * math.pi * 0.5
        ca, sa = math.cos(dang), math.sin(dang)
        p_box(f"Mega_Cradle_{d}", (ca * 5.5, sa * 5.5, -6.6), (3.4, 1.15, 1.75),
              rot=(0, 0, dang), mats=[hull], parts=parts, bevel=0.035)
        p_box(f"Mega_CradleGuide_{d}", (ca * 6.9, sa * 6.9, -5.85), (0.9, 1.25, 0.16),
              rot=(0, 0, dang), mats=[beacon_amb], parts=parts, bevel=0.01)
        if HAS_SDT:
            apas = sdt.create_docking_port_apas(f"Mega_APAS_{d}", radius=0.56)
            apas.location = (ca * 7.25, sa * 7.25, -6.6)
            apas.rotation_euler = (0, math.pi / 2.0, dang)
            add_toolkit_part(apas, [pale, dark, win_cyan], parts, f"Mega_APAS_{d}")

        ma = dang + math.pi * 0.25
        p_cyl(f"Mega_MLITank_{d}", (math.cos(ma) * 2.55, math.sin(ma) * 2.55, -8.5),
              0.72, 1.9, segs=24, mats=[gold], parts=parts, bevel=0.08)

    # 5. Lower Tail Spine & Radiators & Articulated Solar Farms
    p_cyl("Mega_TailSpine", (0, 0, -10.5), 1.65, 5.2, segs=32, mats=[dark], parts=parts, bevel=0.04)
    p_cone("Mega_TailReactorCap", (0, 0, -13.5), 1.55, 0.45, 1.1, segs=32, mats=[hull], parts=parts, bevel=0.02)
    p_torus("Mega_TailClampRing", (0, 0, -10.5), 2.15, 0.14, segs=36, sides=8, mats=[hull], parts=parts)
    for f in range(6):
        fang = f * math.tau / 6.0
        ca, sa = math.cos(fang), math.sin(fang)
        fx, fy = ca * 4.5, sa * 4.5
        if HAS_SDT:
            rad = sdt.create_radiator_panel(f"Mega_Rad_{f}", length=4.4, width=1.55, vanes=20)
            rad.location = (fx, fy, -10.5)
            rad.rotation_euler = (0, 0, fang)
            add_toolkit_part(rad, [pale, dark], parts, f"Mega_Rad_{f}")
        p_beam(f"Mega_RadTopBoom_{f}", (ca * 1.5, sa * 1.5, -9.0), (ca * 3.8, sa * 3.8, -9.0), 0.12, [dark], parts, segs=10)
        p_beam(f"Mega_RadBotBoom_{f}", (ca * 1.5, sa * 1.5, -12.0), (ca * 3.8, sa * 3.8, -12.0), 0.12, [dark], parts, segs=10)
        p_beam(f"Mega_RadPipe_{f}", (ca * 1.6, sa * 1.6, -10.5), (fx * 0.85, fy * 0.85, -10.5), 0.11, [copper], parts, segs=10)

    for s_idx in range(4):
        sang = s_idx * math.pi * 0.5 + math.pi * 0.25
        sx, sy = math.cos(sang) * 3.1, math.sin(sang) * 3.1
        if HAS_SDT:
            solar = sdt.create_solar_array(f"Mega_Solar_{s_idx}", length=7.8, width=2.3, segments=6)
            solar.location = (sx, sy, -2.5)
            solar.rotation_euler = (0, 0, sang)
            add_toolkit_part(solar, [solar_m, dark], parts, f"Mega_Solar_{s_idx}")

    mega = finalize_and_unwrap(parts, "StationMegastructure", island_margin=0.008, angle_limit=58.0)
    print(f"[MESH] Megastructure: {len(mega.data.vertices)} verts, {len(mega.data.polygons)} tris")
    base_path = os.path.join(MODELS_DIR, "station_megastructure")
    bake_pbr(mega, base_path, size=2048)

    out_obj = base_path + ".obj"
    bpy.ops.wm.obj_export(filepath=out_obj, export_selected_objects=True,
                          export_normals=True, export_uv=True, export_materials=False,
                          export_triangulated_mesh=True, forward_axis="Y", up_axis="Z")
    print(f"[EXPORT] {out_obj}")
    return mega


# =========================================================================
# 2. AAA SHIP BRIDGE INTERIOR (Remastered)
# =========================================================================
def build_bridge_interior_mesh():
    print("[MESH] Building AAA Remastered Bridge Interior...")
    bpy.ops.wm.read_factory_settings(use_empty=True)
    parts = []

    deck_m = make_pbr_mat("Br_Deck", (0.09, 0.11, 0.14), 0.65, 0.48)
    grate_m = make_pbr_mat("Br_Grate", (0.04, 0.05, 0.07), 0.82, 0.42)
    armor_m = make_pbr_mat("Br_Armor", (0.22, 0.25, 0.30), 0.55, 0.44)
    trim_m = make_pbr_mat("Br_Titanium", (0.48, 0.52, 0.56), 0.88, 0.24)
    brass_m = make_pbr_mat("Br_Copper", (0.58, 0.32, 0.10), 0.90, 0.26)
    leather_m = make_pbr_mat("Br_Leather", (0.075, 0.085, 0.105), 0.08, 0.68)
    stitch_m = make_pbr_mat("Br_OrangeStitch", (0.78, 0.32, 0.05), 0.10, 0.50)
    bezel_m = make_pbr_mat("Br_Bezel", (0.03, 0.035, 0.045), 0.70, 0.30)
    screen_cyan = make_pbr_mat("Br_MfdCyan", (0.04, 0.42, 0.58), 0.12, 0.14,
                               (0.04, 0.78, 1.0), 2.6, bump_strength=0.0)
    screen_em = make_pbr_mat("Br_MfdEmerald", (0.05, 0.48, 0.30), 0.12, 0.14,
                             (0.06, 0.90, 0.52), 2.2, bump_strength=0.0)
    holo_m = make_pbr_mat("Br_HoloRing", (0.08, 0.72, 0.98), 0.10, 0.12,
                          (0.08, 0.88, 1.0), 3.4, bump_strength=0.0)
    amber_m = make_pbr_mat("Br_AmberLed", (0.85, 0.45, 0.04), 0.15, 0.20,
                           (1.0, 0.52, 0.05), 2.5, bump_strength=0.0)

    p_box("Br_FloorBase", (0.0, 0.0, -0.10), (6.2, 7.5, 0.18), mats=[deck_m], parts=parts, bevel=0.012)
    for side in (-1, 1):
        p_box(f"Br_AisleGrate_{side}", (side * 2.15, 0.2, 0.005), (0.78, 6.2, 0.025),
              mats=[grate_m], parts=parts, bevel=0.004)
        for slat in range(28):
            sy = -2.7 + slat * 0.21
            p_box(f"Br_GrateBar_{side}_{slat}", (side * 2.15, sy, 0.022), (0.70, 0.08, 0.012),
                  mats=[trim_m], parts=parts, bevel=0.002)
        p_box(f"Br_WalkwayGlow_{side}", (side * 1.55, 0.1, 0.006), (0.045, 5.8, 0.014),
              mats=[holo_m], parts=parts, bevel=0.003)
        p_box(f"Br_WalkwayCurb_{side}", (side * 2.82, 0.1, 0.05), (0.34, 6.5, 0.12),
              mats=[armor_m], parts=parts, bevel=0.012)

    p_cyl("Br_DaisStep1", (0.0, 0.90, 0.025), 1.68, 0.07, segs=16, mats=[armor_m], parts=parts, bevel=0.010)
    p_cyl("Br_DaisStep2", (0.0, 0.90, 0.090), 1.38, 0.08, segs=16, mats=[deck_m], parts=parts, bevel=0.010)
    p_torus("Br_DaisBrassTrim", (0.0, 0.90, 0.125), 1.36, 0.018, segs=48, sides=8, mats=[brass_m], parts=parts)

    p_cyl("Cap_GimbalPedestal", (0.0, 0.92, 0.30), 0.34, 0.34, segs=24, mats=[trim_m], parts=parts, bevel=0.012)
    p_torus("Cap_GimbalCollar", (0.0, 0.92, 0.20), 0.38, 0.032, segs=28, sides=8, mats=[brass_m], parts=parts)
    p_box("Cap_SeatBase", (0.0, 0.90, 0.50), (0.86, 0.78, 0.14), mats=[armor_m], parts=parts, bevel=0.025)
    p_box("Cap_Cushion", (0.0, 0.88, 0.60), (0.72, 0.70, 0.12), mats=[leather_m], parts=parts, bevel=0.030)
    for s in (-1, 1):
        p_box(f"Cap_SideBolster_{s}", (s * 0.38, 0.90, 0.64), (0.14, 0.68, 0.18),
              mats=[stitch_m], parts=parts, bevel=0.028)
    p_box("Cap_BackShell", (0.0, 1.24, 1.05), (0.76, 0.14, 0.92), rot=(math.radians(11), 0, 0),
          mats=[armor_m], parts=parts, bevel=0.028)
    for rib_i in range(4):
        rz = 0.78 + rib_i * 0.17
        ry = 1.15 + (rz - 0.78) * 0.19
        p_box(f"Cap_LumbarPad_{rib_i}", (0.0, ry, rz), (0.58, 0.09, 0.13), rot=(math.radians(11), 0, 0),
              mats=[leather_m], parts=parts, bevel=0.022)
    p_box("Cap_Headrest", (0.0, 1.35, 1.56), (0.48, 0.14, 0.24), rot=(math.radians(6), 0, 0),
          mats=[stitch_m], parts=parts, bevel=0.030)
    for s in (-1, 1):
        p_box(f"Cap_ArmStanchion_{s}", (s * 0.45, 0.94, 0.68), (0.08, 0.18, 0.28),
              mats=[trim_m], parts=parts, bevel=0.012)
        p_box(f"Cap_ArmPad_{s}", (s * 0.46, 0.82, 0.83), (0.16, 0.62, 0.08),
              mats=[leather_m], parts=parts, bevel=0.018)
        p_box(f"Cap_ArmConsole_{s}", (s * 0.46, 0.64, 0.875), (0.11, 0.18, 0.025),
              mats=[screen_cyan if s < 0 else amber_m], parts=parts, bevel=0.004)
        p_cyl(f"Cap_Hotas_{s}", (s * 0.46, 0.54, 0.94), 0.026, 0.12,
              rot=(math.radians(-12), 0, 0), segs=12, mats=[bezel_m], parts=parts, bevel=0.005)

    hx, hy = 0.0, -0.65
    p_cyl("Holo_BasePlinth", (hx, hy, 0.06), 1.02, 0.12, segs=16, mats=[armor_m], parts=parts, bevel=0.015)
    p_cyl("Holo_Pedestal", (hx, hy, 0.42), 0.78, 0.62, segs=16, mats=[bezel_m], parts=parts, bevel=0.015)
    for i in range(16):
        ang = i * math.tau / 16.0
        p_box(f"Holo_LouverFin_{i}",
              (hx + math.cos(ang) * 0.82, hy + math.sin(ang) * 0.82, 0.40),
              (0.10, 0.04, 0.50), rot=(0, 0, ang), mats=[trim_m], parts=parts, bevel=0.006)
    p_cyl("Holo_UpperDeck", (hx, hy, 0.78), 0.96, 0.14, segs=32, mats=[armor_m], parts=parts, bevel=0.018)
    p_torus("Holo_BrassRim", (hx, hy, 0.855), 0.92, 0.030, segs=48, sides=10, mats=[brass_m], parts=parts)
    p_cyl("Holo_LensBed", (hx, hy, 0.835), 0.68, 0.03, segs=32, mats=[bezel_m], parts=parts)
    p_torus("Holo_EmitterOuter", (hx, hy, 0.865), 0.66, 0.035, segs=48, sides=12, mats=[holo_m], parts=parts)
    p_torus("Holo_ProjOrbitA", (hx, hy, 0.97), 0.44, 0.012,
            rot=(math.radians(14), math.radians(-10), 0), segs=48, sides=8, mats=[holo_m], parts=parts)
    p_torus("Holo_ProjOrbitB", (hx, hy, 1.02), 0.28, 0.010,
            rot=(math.radians(-18), math.radians(16), 0), segs=40, sides=8, mats=[screen_em], parts=parts)
    p_cyl("Holo_CenterCore", (hx, hy, 0.99), 0.055, 0.08, segs=16, mats=[amber_m], parts=parts, bevel=0.008)
    for k in range(4):
        kang = k * math.pi * 0.5 + math.pi * 0.25
        kx = hx + math.cos(kang) * 0.85
        ky = hy + math.sin(kang) * 0.85
        p_box(f"Holo_Pad_{k}", (kx, ky, 0.865), (0.34, 0.16, 0.035),
              rot=(math.radians(12), 0, kang + math.pi * 0.5),
              mats=[screen_cyan], parts=parts, bevel=0.005)

    for s in (-1, 1):
        cx, cy = s * 1.72, -1.68
        yaw = -s * math.radians(22.0)
        p_box(f"Helm_Desk_{s}", (cx, cy, 0.44), (1.58, 0.78, 0.72), rot=(0, 0, yaw),
              mats=[armor_m], parts=parts, bevel=0.025)
        p_box(f"Helm_Cowl_{s}", (cx, cy - 0.10, 0.86), (1.54, 0.58, 0.16), rot=(math.radians(-14), 0, yaw),
              mats=[bezel_m], parts=parts, bevel=0.018)
        for m_i in (-1, 0, 1):
            mx_loc = m_i * 0.46
            c_y, s_y = math.cos(yaw), math.sin(yaw)
            wx = cx + mx_loc * c_y
            wy = cy - 0.24 + mx_loc * s_y
            p_box(f"Helm_MfdFrame_{s}_{m_i}", (wx, wy, 1.04), (0.40, 0.07, 0.30),
                  rot=(math.radians(-26), 0, yaw), mats=[bezel_m], parts=parts, bevel=0.008)
            p_box(f"Helm_MfdGlass_{s}_{m_i}", (wx, wy + 0.028, 1.045), (0.35, 0.02, 0.25),
                  rot=(math.radians(-26), 0, yaw),
                  mats=[screen_cyan if (m_i + s) % 2 == 0 else screen_em], parts=parts, bevel=0.003)
        p_box(f"Helm_Keypad_{s}", (cx, cy + 0.22, 0.81), (0.92, 0.22, 0.03), rot=(math.radians(-8), 0, yaw),
              mats=[amber_m if s > 0 else screen_cyan], parts=parts, bevel=0.004)
        ox, oy = cx - s * 0.06, cy + 0.92
        p_cyl(f"Helm_ChairBase_{s}", (ox, oy, 0.24), 0.26, 0.36, segs=18, mats=[trim_m], parts=parts, bevel=0.010)
        p_box(f"Helm_ChairSeat_{s}", (ox, oy, 0.48), (0.58, 0.56, 0.12), rot=(0, 0, yaw),
              mats=[leather_m], parts=parts, bevel=0.024)
        p_box(f"Helm_ChairBack_{s}", (ox + math.sin(yaw) * 0.24, oy + math.cos(yaw) * 0.24, 0.90),
              (0.52, 0.11, 0.72), rot=(math.radians(9), 0, yaw), mats=[leather_m], parts=parts, bevel=0.022)
        p_box(f"Helm_ChairHead_{s}", (ox + math.sin(yaw) * 0.28, oy + math.cos(yaw) * 0.28, 1.30),
              (0.32, 0.11, 0.18), rot=(0, 0, yaw), mats=[stitch_m], parts=parts, bevel=0.018)

    for s in (-1, 1):
        p_beam(f"Canopy_OuterPillar_{s}", (s * 2.86, -1.25, 0.05), (s * 2.48, -2.55, 2.28),
               0.14, [armor_m], parts, segs=12)
        p_beam(f"Canopy_InnerRib_{s}", (s * 1.88, -2.28, 0.55), (s * 2.18, -2.50, 2.28),
               0.075, [trim_m], parts, segs=10)
        for ry in (-0.35, 1.35, 2.75):
            p_box(f"Hull_SideRib_{s}_{ry}", (s * 2.92, ry, 1.32), (0.24, 0.24, 2.65),
                  mats=[armor_m], parts=parts, bevel=0.016)
        p_box(f"Zettel_Rack_{s}", (s * 2.78, 0.50, 1.05), (0.34, 1.35, 1.85),
              mats=[bezel_m], parts=parts, bevel=0.018)
        for led_z in (0.45, 0.85, 1.25, 1.65):
            p_box(f"Zettel_Led_{s}_{led_z}", (s * 2.59, 0.50, led_z), (0.03, 1.05, 0.04),
                  mats=[screen_cyan if s < 0 else amber_m], parts=parts, bevel=0.003)

    p_box("Canopy_TopBrow", (0.0, -2.52, 2.34), (5.2, 0.34, 0.24), mats=[armor_m], parts=parts, bevel=0.018)
    p_box("Canopy_BrowStrip", (0.0, -2.35, 2.25), (4.2, 0.05, 0.05), mats=[holo_m], parts=parts, bevel=0.004)
    p_box("Ceiling_SpineMain", (0.0, 0.45, 2.52), (1.35, 5.6, 0.26), mats=[armor_m], parts=parts, bevel=0.018)
    for c_i in (-0.42, 0.0, 0.42):
        p_cyl(f"Ceiling_Pipe_{c_i}", (c_i, 0.45, 2.37), 0.045, 5.3,
              rot=(math.pi * 0.5, 0, 0), segs=12, mats=[brass_m if c_i == 0 else trim_m], parts=parts)
    for l_i in range(4):
        ly = -1.6 + l_i * 1.35
        p_box(f"Ceiling_LightBar_{l_i}", (0.0, ly, 2.38), (0.85, 0.14, 0.03),
              mats=[screen_cyan], parts=parts, bevel=0.004)

    p_box("Aft_Bulkhead", (0.0, 3.45, 1.30), (6.0, 0.34, 2.75), mats=[armor_m], parts=parts, bevel=0.020)
    p_box("Aft_DoorFrame", (0.0, 3.24, 1.05), (1.85, 0.20, 2.15), mats=[trim_m], parts=parts, bevel=0.018)
    p_box("Aft_DoorLeaf", (0.0, 3.20, 1.02), (1.42, 0.12, 1.92), mats=[bezel_m], parts=parts, bevel=0.014)
    p_torus("Aft_LockWheel", (0.0, 3.12, 1.05), 0.24, 0.032,
            rot=(math.pi * 0.5, 0, 0), segs=24, sides=8, mats=[brass_m], parts=parts)
    p_box("Aft_DoorBeacon", (0.0, 3.14, 2.22), (0.65, 0.08, 0.07), mats=[amber_m], parts=parts, bevel=0.006)

    bridge = finalize_and_unwrap(parts, "BridgeInterior", island_margin=0.008, angle_limit=58.0)
    print(f"[MESH] Bridge Interior: {len(bridge.data.vertices)} verts, {len(bridge.data.polygons)} tris")
    base_path = os.path.join(MODELS_DIR, "bridge_interior")
    bake_pbr(bridge, base_path, size=2048)

    out_obj = base_path + ".obj"
    bpy.ops.wm.obj_export(filepath=out_obj, export_selected_objects=True,
                          export_normals=True, export_uv=True, export_materials=False,
                          export_triangulated_mesh=True)
    print(f"[EXPORT] {out_obj}")
    return bridge


# =========================================================================
# 3. CYCLES SHOWCASE RENDERS
# =========================================================================
def render_showcases():
    print("[RENDER] Rendering Cycles showcase frames...")

    mega = build_megastructure_mesh()
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 48
    scene.cycles.use_denoising = True
    scene.render.resolution_x = 1600
    scene.render.resolution_y = 1000
    scene.render.image_settings.file_format = "PNG"

    scene.world = bpy.data.worlds.new("CosmicVoid")
    bg = scene.world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.004, 0.007, 0.014, 1.0)
        bg.inputs["Strength"].default_value = 0.42

    for name, pos, energy, color, sz in (
        ("Key", (22, -26, 16), 14000, (1.0, 0.94, 0.86), 12),
        ("CyanRim", (-24, 20, 12), 11000, (0.14, 0.72, 1.0), 14),
        ("WarmBounce", (4, -14, -18), 5500, (1.0, 0.52, 0.16), 15),
    ):
        ldata = bpy.data.lights.new(name, "AREA")
        ldata.energy = energy
        ldata.color = color
        ldata.size = sz
        lobj = bpy.data.objects.new(name, ldata)
        lobj.location = pos
        lobj.rotation_euler = (-Vector(pos)).to_track_quat("-Z", "Y").to_euler()
        scene.collection.objects.link(lobj)

    cam_d = bpy.data.cameras.new("MegaCam")
    cam_d.lens = 34.0
    cam = bpy.data.objects.new("MegaCam", cam_d)
    cam.location = (24.0, -28.0, 14.0)
    cam.rotation_euler = (Vector((0, 0, -0.5)) - Vector(cam.location)).to_track_quat("-Z", "Y").to_euler()
    scene.collection.objects.link(cam)
    scene.camera = cam
    out_mega = os.path.join(SCREENS_DIR, "megastructure_showcase.png")
    scene.render.filepath = out_mega
    bpy.ops.render.render(write_still=True)

    bridge = build_bridge_interior_mesh()
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 48
    scene.cycles.use_denoising = True
    scene.render.resolution_x = 1600
    scene.render.resolution_y = 1000
    scene.render.image_settings.file_format = "PNG"

    scene.world = bpy.data.worlds.new("BridgeAmbience")
    bg = scene.world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.008, 0.014, 0.026, 1.0)
        bg.inputs["Strength"].default_value = 0.55

    for name, pos, energy, color in (
        ("RoofMain", (0.0, 0.2, 0.8), 320, (0.80, 0.90, 1.0)),
        ("HoloGlow", (0.0, -0.65, -0.1), 160, (0.05, 0.92, 1.0)),
        ("AftFill", (1.4, 2.2, 0.4), 200, (1.0, 0.72, 0.42)),
        ("CanopyKey", (-1.5, -2.5, 0.5), 260, (0.72, 0.88, 1.0)),
    ):
        ldata = bpy.data.lights.new(name, "POINT")
        ldata.energy = energy
        ldata.color = color
        lobj = bpy.data.objects.new(name, ldata)
        lobj.location = pos
        scene.collection.objects.link(lobj)

    bcam_d = bpy.data.cameras.new("BridgeCam")
    bcam_d.lens = 22.0
    bcam = bpy.data.objects.new("BridgeCam", bcam_d)
    bcam.location = (2.15, 2.45, 0.65)
    bcam.rotation_euler = (Vector((-0.25, -1.25, -0.30)) - Vector(bcam.location)).to_track_quat("-Z", "Y").to_euler()
    scene.collection.objects.link(bcam)
    scene.camera = bcam
    out_bridge = os.path.join(SCREENS_DIR, "bridge_interior_showcase.png")
    scene.render.filepath = out_bridge
    bpy.ops.render.render(write_still=True)


def main():
    if "--skip-renders" in sys.argv:
        build_megastructure_mesh()
        build_bridge_interior_mesh()
    else:
        render_showcases()
    print("=== AAA MEGASTRUCTURE & BRIDGE REMASTER COMPLETE ===")


if __name__ == "__main__":
    main()
