"""build_new_space_assets.py
===========================
AAA Procedural generation & Cycles 2K PBR bake of new game assets:
1. res/models/recon_drone.obj + 2K PBR BMPs (Autonomous 10km Recon VTOL Drone)
2. res/models/deep_sentinel.obj + 2K PBR BMPs (Deep-Space Astrophysical Sentinel Observatory)
3. Cycles showcase renders in docs/screens/

Run via Blender 5.2+:
  blender -b -P tools/build_new_space_assets.py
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
                 strength=0.0, noise_scale=42.0, bump_strength=0.14):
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
    ramp.color_ramp.elements[0].position = 0.20
    ramp.color_ramp.elements[0].color = (*(c * 0.76 for c in color), 1.0)
    ramp.color_ramp.elements[1].position = 0.80
    ramp.color_ramp.elements[1].color = (*(min(1.0, c * 1.12 + base * 0.02) for c in color), 1.0)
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
                                   z - 0.02 * (1.0 - 0.5 * t)))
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


def finalize_and_unwrap(parts, name, island_margin=0.008, angle_limit=58.0):
    bpy.ops.object.select_all(action="DESELECT")
    for p in parts:
        p.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    obj = active_object()
    obj.name = name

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
# ASSET 1: AUTONOMOUS 10KM PLANETARY RECON DRONE (recon_drone.obj)
# Blender forward = +Y (exported to OBJ -Z forward, +Y up)
# =========================================================================
def build_recon_drone():
    print("[MESH] Building Autonomous Planetary Recon Drone...")
    bpy.ops.wm.read_factory_settings(use_empty=True)
    parts = []

    ceramic = make_pbr_mat("RD_Ceramic", (0.76, 0.78, 0.80), 0.18, 0.44)
    stealth = make_pbr_mat("RD_Stealth", (0.09, 0.11, 0.14), 0.65, 0.36)
    titanium = make_pbr_mat("RD_Titanium", (0.48, 0.52, 0.56), 0.88, 0.24)
    gold = make_pbr_mat("RD_GoldOptic", (0.72, 0.45, 0.08), 0.92, 0.22)
    accent = make_pbr_mat("RD_Orange", (0.85, 0.32, 0.05), 0.25, 0.40)
    cyan_glow = make_pbr_mat("RD_IonCyan", (0.06, 0.72, 0.98), 0.12, 0.16,
                             (0.05, 0.85, 1.0), 3.4, bump_strength=0.0)
    amber_led = make_pbr_mat("RD_Amber", (0.95, 0.52, 0.04), 0.15, 0.20,
                             (1.0, 0.55, 0.05), 2.8, bump_strength=0.0)

    # 1. Faceted Central Lifting Body Fuselage (along Y axis; nose at +Y)
    p_box("RD_CoreHull", (0.0, -0.18, 0.0), (0.62, 1.32, 0.26), mats=[ceramic], parts=parts, bevel=0.035)
    p_cone("RD_NoseCone", (0.0, 0.72, -0.01), 0.33, 0.08, 0.62,
           rot=(-math.pi * 0.5, 0, 0), segs=24, mats=[stealth], parts=parts, bevel=0.015)
    # Side chine strakes for seamless fuselage-to-nose silhouette
    for s in (-1, 1):
        p_box(f"RD_SideChine_{s}", (s * 0.32, -0.05, -0.02), (0.10, 1.18, 0.14),
              mats=[stealth], parts=parts, bevel=0.018)
    # Dorsal SATCOM / Radar Radome Fairing
    p_box("RD_DorsalSpine", (0.0, -0.18, 0.17), (0.38, 1.05, 0.14), mats=[accent], parts=parts, bevel=0.025)
    p_cyl("RD_RadomeDish", (0.0, 0.18, 0.25), 0.20, 0.07, segs=32, mats=[ceramic], parts=parts, bevel=0.012)
    p_torus("RD_RadomeCollar", (0.0, 0.18, 0.23), 0.21, 0.018, segs=32, sides=8, mats=[titanium], parts=parts)
    # Tail twin stabilizer V-fins & aft avionics nozzle
    for s in (-1, 1):
        p_box(f"RD_TailFin_{s}", (s * 0.26, -0.82, 0.20), (0.04, 0.42, 0.34),
              rot=(math.radians(-18), s * math.radians(24), 0), mats=[stealth], parts=parts, bevel=0.008)
        p_box(f"RD_TailStrobe_{s}", (s * 0.32, -0.96, 0.34), (0.04, 0.05, 0.04),
              mats=[amber_led], parts=parts, bevel=0.004)
    p_cone("RD_AftThruster", (0.0, -0.96, 0.0), 0.16, 0.11, 0.26,
           rot=(math.pi * 0.5, 0, 0), segs=24, mats=[titanium], parts=parts, bevel=0.008)
    p_cyl("RD_AftGlow", (0.0, -1.07, 0.0), 0.085, 0.04,
          rot=(math.pi * 0.5, 0, 0), segs=20, mats=[cyan_glow], parts=parts)

    # 2. Quad Shrouded Ducted VTOL EDF Nacelles (2 forward-port/stbd, 2 aft-port/stbd)
    rotor_locs = (
        (-0.88, 0.55, 0.04),
        (0.88, 0.55, 0.04),
        (-0.96, -0.58, 0.06),
        (0.96, -0.58, 0.06),
    )
    for idx, (rx, ry, rz) in enumerate(rotor_locs):
        side = -1 if rx < 0 else 1
        # Swept boom pylon connecting fuselage to duct
        p_beam(f"RD_ArmMain_{idx}", (side * 0.25, ry * 0.72, 0.0), (rx * 0.62, ry, rz),
               0.052, [stealth], parts, segs=12)
        p_beam(f"RD_ArmStrut_{idx}", (side * 0.25, ry * 0.55, -0.06), (rx * 0.64, ry, rz - 0.03),
               0.028, [titanium], parts, segs=10)
        # Shroud barrel wall (hollow ring) + upper/lower lip cowlings + ion glow ring
        bm_d = bmesh.new()
        d_segs = 36
        outer_r, inner_r, d_h = 0.36, 0.30, 0.12
        top_o = [bm_d.verts.new((rx + math.cos(j * math.tau / d_segs) * outer_r,
                                 ry + math.sin(j * math.tau / d_segs) * outer_r, rz + d_h * 0.5)) for j in range(d_segs)]
        bot_o = [bm_d.verts.new((rx + math.cos(j * math.tau / d_segs) * outer_r,
                                 ry + math.sin(j * math.tau / d_segs) * outer_r, rz - d_h * 0.5)) for j in range(d_segs)]
        top_i = [bm_d.verts.new((rx + math.cos(j * math.tau / d_segs) * inner_r,
                                 ry + math.sin(j * math.tau / d_segs) * inner_r, rz + d_h * 0.5)) for j in range(d_segs)]
        bot_i = [bm_d.verts.new((rx + math.cos(j * math.tau / d_segs) * inner_r,
                                 ry + math.sin(j * math.tau / d_segs) * inner_r, rz - d_h * 0.5)) for j in range(d_segs)]
        for j in range(d_segs):
            k = (j + 1) % d_segs
            bm_d.faces.new((top_o[j], bot_o[j], bot_o[k], top_o[k]))
            bm_d.faces.new((top_i[k], bot_i[k], bot_i[j], top_i[j]))
            bm_d.faces.new((top_o[j], top_o[k], top_i[k], top_i[j]))
            bm_d.faces.new((bot_o[k], bot_o[j], bot_i[j], bot_i[k]))
        bmesh.ops.recalc_face_normals(bm_d, faces=bm_d.faces)
        d_mesh = bpy.data.meshes.new(f"RD_DuctWall_{idx}_Mesh")
        bm_d.to_mesh(d_mesh)
        bm_d.free()
        d_obj = bpy.data.objects.new(f"RD_DuctWall_{idx}", d_mesh)
        bpy.context.collection.objects.link(d_obj)
        finish_part(d_obj, [ceramic], parts)

        p_torus(f"RD_DuctUpperLip_{idx}", (rx, ry, rz + 0.065), 0.33, 0.036, segs=40, sides=12,
                mats=[ceramic], parts=parts)
        p_torus(f"RD_DuctLowerLip_{idx}", (rx, ry, rz - 0.065), 0.33, 0.034, segs=40, sides=12,
                mats=[stealth], parts=parts)
        p_torus(f"RD_DuctIonRing_{idx}", (rx, ry, rz), 0.30, 0.018, segs=40, sides=8,
                mats=[cyan_glow], parts=parts)
        # Central rotor hub + 6 pitched turbine blades + 3 stator vanes
        p_cyl(f"RD_Hub_{idx}", (rx, ry, rz), 0.085, 0.14, segs=20, mats=[titanium], parts=parts, bevel=0.012)
        p_cone(f"RD_Spinner_{idx}", (rx, ry, rz + 0.09), 0.075, 0.01, 0.07, segs=20,
               mats=[accent], parts=parts)
        for b_i in range(6):
            bang = b_i * math.tau / 6.0
            bx = rx + math.cos(bang) * 0.18
            by = ry + math.sin(bang) * 0.18
            p_box(f"RD_Blade_{idx}_{b_i}", (bx, by, rz), (0.19, 0.055, 0.012),
                  rot=(math.radians(22), 0, bang), mats=[stealth], parts=parts, bevel=0.002)
        for st_i in range(3):
            sang = st_i * math.tau / 3.0 + math.pi / 6.0
            p_beam(f"RD_Stator_{idx}_{st_i}", (rx, ry, rz - 0.05),
                   (rx + math.cos(sang) * 0.32, ry + math.sin(sang) * 0.32, rz - 0.05),
                   0.016, [titanium], parts, segs=8)

    # 3. Ventral 3-Axis LIDAR / Optical Recon Gimbal + Terrain SAR Array
    p_cyl("RD_TurretBase", (0.0, 0.45, -0.15), 0.18, 0.08, segs=24, mats=[titanium], parts=parts, bevel=0.010)
    p_box("RD_TurretYoke", (0.0, 0.45, -0.25), (0.24, 0.14, 0.14), mats=[stealth], parts=parts, bevel=0.015)
    p_cyl("RD_OpticDrum", (0.0, 0.50, -0.27), 0.11, 0.22,
          rot=(math.pi * 0.5, 0, 0), segs=24, mats=[ceramic], parts=parts, bevel=0.010)
    p_torus("RD_OpticApertureRing", (0.0, 0.61, -0.27), 0.085, 0.015,
            rot=(math.pi * 0.5, 0, 0), segs=24, sides=8, mats=[gold], parts=parts)
    p_cyl("RD_LidarLens", (0.0, 0.60, -0.27), 0.068, 0.025,
          rot=(math.pi * 0.5, 0, 0), segs=24, mats=[cyan_glow], parts=parts)
    # Ventral phased-array terrain SAR plate
    p_box("RD_SarPlate", (0.0, -0.18, -0.15), (0.44, 0.72, 0.04), mats=[gold], parts=parts, bevel=0.006)
    # Compact landing skids tucked under body
    for s in (-1, 1):
        p_beam(f"RD_SkidFront_{s}", (s * 0.22, 0.22, -0.12), (s * 0.30, 0.22, -0.32), 0.016, [titanium], parts, segs=8)
        p_beam(f"RD_SkidAft_{s}", (s * 0.22, -0.45, -0.12), (s * 0.30, -0.45, -0.32), 0.016, [titanium], parts, segs=8)
        p_beam(f"RD_SkidRunner_{s}", (s * 0.30, 0.32, -0.32), (s * 0.30, -0.55, -0.32), 0.018, [stealth], parts, segs=8)

    # Micro sensor boom seated into nose tip
    p_cyl("RD_PitotProbe", (0.0, 1.08, -0.01), 0.014, 0.24,
          rot=(math.pi * 0.5, 0, 0), segs=12, mats=[titanium], parts=parts)

    drone = finalize_and_unwrap(parts, "ReconDrone", island_margin=0.008, angle_limit=58.0)
    print(f"[MESH] Recon Drone: {len(drone.data.vertices)} verts, {len(drone.data.polygons)} tris")
    base_path = os.path.join(MODELS_DIR, "recon_drone")
    bake_pbr(drone, base_path, size=2048)

    out_obj = base_path + ".obj"
    bpy.ops.wm.obj_export(filepath=out_obj, export_selected_objects=True,
                          export_normals=True, export_uv=True, export_materials=False,
                          export_triangulated_mesh=True)
    print(f"[EXPORT] {out_obj}")
    return drone


# =========================================================================
# ASSET 2: DEEP-SPACE ASTROPHYSICAL SENTINEL OBSERVATORY (deep_sentinel.obj)
# =========================================================================
def build_deep_sentinel():
    print("[MESH] Building Deep-Space Astrophysical Sentinel Observatory...")
    bpy.ops.wm.read_factory_settings(use_empty=True)
    parts = []

    hull = make_pbr_mat("DS_Hull", (0.58, 0.62, 0.66), 0.72, 0.36)
    pale = make_pbr_mat("DS_Ceramic", (0.78, 0.80, 0.82), 0.22, 0.48)
    dark = make_pbr_mat("DS_Truss", (0.055, 0.068, 0.085), 0.82, 0.36)
    gold = make_pbr_mat("DS_MLI", (0.68, 0.40, 0.07), 0.90, 0.24)
    solar_m = make_pbr_mat("DS_Solar", (0.03, 0.09, 0.28), 0.65, 0.20)
    cyan = make_pbr_mat("DS_LaserCyan", (0.06, 0.74, 0.98), 0.15, 0.16,
                        (0.06, 0.85, 1.0), 3.6, bump_strength=0.0)
    amber = make_pbr_mat("DS_Amber", (0.94, 0.48, 0.04), 0.20, 0.24,
                         (1.0, 0.50, 0.04), 2.8, bump_strength=0.0)

    # 1. Central Superconducting Cryo-Dewar Bus & Wolter-I X-Ray Optics Barrel (vertical along Z)
    p_cyl("DS_CryoCore", (0, 0, 0.0), 0.82, 2.50, segs=24, mats=[gold], parts=parts, bevel=0.025)
    for bz in (-1.05, -0.45, 0.15, 0.75, 1.25):
        p_torus(f"DS_ArmorRing_{bz}", (0, 0, bz), 0.87, 0.055, segs=32, sides=10, mats=[dark], parts=parts)
    # Nested Wolter-I X-Ray mirror shroud barrel on upper end (+Z) + longitudinal armor ribs
    p_cyl("DS_OpticBarrel", (0, 0, 1.85), 0.74, 1.25, segs=32, mats=[hull], parts=parts, bevel=0.020)
    p_torus("DS_OpticNeckRing", (0, 0, 2.46), 0.77, 0.045, segs=36, sides=10, mats=[dark], parts=parts)
    for r_i in range(8):
        rang = r_i * math.tau / 8.0
        p_box(f"DS_BarrelRib_{r_i}", (math.cos(rang) * 0.75, math.sin(rang) * 0.75, 1.85),
              (0.06, 0.06, 1.15), rot=(0, 0, rang), mats=[dark], parts=parts, bevel=0.008)
        if r_i % 2 == 0:
            p_box(f"DS_CoreVent_{r_i}", (math.cos(rang) * 0.84, math.sin(rang) * 0.84, 0.45),
                  (0.05, 0.14, 0.45), rot=(0, 0, rang), mats=[cyan], parts=parts, bevel=0.005)
    p_cone("DS_SunBaffle", (0, 0, 2.65), 0.74, 0.92, 0.48, segs=32, mats=[dark], parts=parts, bevel=0.015)
    for m_r in (0.62, 0.46, 0.30):
        p_torus(f"DS_WolterShell_{m_r}", (0, 0, 2.38), m_r, 0.032, segs=36, sides=8, mats=[gold], parts=parts)
    p_cyl("DS_ApertureSensor", (0, 0, 2.35), 0.16, 0.08, segs=24, mats=[cyan], parts=parts)

    # 2. Three 120-deg Interferometer Truss Booms with Laser Optics End-Pods
    for i in range(3):
        ang = i * math.tau / 3.0
        ca, sa = math.cos(ang), math.sin(ang)
        r_in, r_out = 0.85, 3.85
        # Triangular spatial truss along boom
        p_beam(f"DS_BoomTop_{i}", (ca * r_in, sa * r_in, 0.22), (ca * r_out, sa * r_out, 0.14),
               0.042, [dark], parts, segs=10)
        p_beam(f"DS_BoomLeft_{i}",
               (ca * r_in - sa * 0.22, sa * r_in + ca * 0.22, -0.14),
               (ca * r_out - sa * 0.12, sa * r_out + ca * 0.12, -0.10),
               0.036, [dark], parts, segs=10)
        p_beam(f"DS_BoomRight_{i}",
               (ca * r_in + sa * 0.22, sa * r_in - ca * 0.22, -0.14),
               (ca * r_out + sa * 0.12, sa * r_out - ca * 0.12, -0.10),
               0.036, [dark], parts, segs=10)
        # Diagonal truss lacing bays
        for b in range(6):
            t0 = r_in + (r_out - r_in) * (b / 6.0)
            t1 = r_in + (r_out - r_in) * ((b + 1) / 6.0)
            p_beam(f"DS_LaceL_{i}_{b}", (ca * t0, sa * t0, 0.18),
                   (ca * t1 - sa * 0.16, sa * t1 + ca * 0.16, -0.12), 0.018, [hull], parts, segs=8)
            p_beam(f"DS_LaceR_{i}_{b}", (ca * t0, sa * t0, 0.18),
                   (ca * t1 + sa * 0.16, sa * t1 - ca * 0.16, -0.12), 0.018, [hull], parts, segs=8)
        # Interferometer Laser End-Pod
        ex, ey = ca * (r_out + 0.18), sa * (r_out + 0.18)
        p_box(f"DS_EndPod_{i}", (ex, ey, 0.0), (0.52, 0.44, 0.46), rot=(0, 0, ang),
              mats=[pale], parts=parts, bevel=0.020)
        p_cyl(f"DS_LaserNode_{i}", (ca * (r_out + 0.42), sa * (r_out + 0.42), 0.0), 0.13, 0.16,
              rot=(0, math.pi * 0.5, ang), segs=20, mats=[cyan], parts=parts)
        p_box(f"DS_PodBeacon_{i}", (ex, ey, 0.26), (0.14, 0.14, 0.06), rot=(0, 0, ang),
              mats=[amber], parts=parts, bevel=0.006)

    # 3. Aft Dish Pedestal + High-Gain Parabolic Dish + APAS Docking Port + Cryo Radiators + Solar Wings
    p_cyl("DS_AftPedestal", (0.0, 0.0, -1.52), 0.48, 0.65, segs=24, mats=[dark], parts=parts, bevel=0.015)
    p_dish("DS_AftDish", (0.0, 0.0, -1.82), 1.05, 0.32, (math.pi, 0.0, 0.0), [pale, dark], parts)

    if HAS_SDT:
        for s_i, ang_deg in enumerate((60.0, 180.0, 300.0)):
            rad_ang = math.radians(ang_deg)
            ca, sa = math.cos(rad_ang), math.sin(rad_ang)
            rad = sdt.create_radiator_panel(f"DS_Rad_{s_i}", length=1.8, width=0.65, vanes=16)
            rad.location = (ca * 1.45, sa * 1.45, -0.65)
            rad.rotation_euler = (0, 0, rad_ang)
            add_toolkit_part(rad, [pale, dark], parts, f"DS_Rad_{s_i}")
            p_beam(f"DS_RadMount_{s_i}", (ca * 0.75, sa * 0.75, -0.65),
                   (ca * 1.45, sa * 1.45, -0.65), 0.055, [dark], parts, segs=10)

        for w_i, side in enumerate((-1, 1)):
            sang = math.radians(30.0 if side > 0 else 210.0)
            ca, sa = math.cos(sang), math.sin(sang)
            solar = sdt.create_solar_array(f"DS_Solar_{w_i}", length=2.8, width=0.85, segments=5)
            solar.location = (ca * 1.15, sa * 1.15, 0.65)
            solar.rotation_euler = (0, 0, sang)
            add_toolkit_part(solar, [solar_m, dark], parts, f"DS_Solar_{w_i}")
            p_beam(f"DS_SolarGimbal_{w_i}", (ca * 0.78, sa * 0.78, 0.65),
                   (ca * 1.15, sa * 1.15, 0.65), 0.065, [dark], parts, segs=12)

        for q_i in range(4):
            qang = q_i * math.pi * 0.5 + math.pi * 0.25
            rcs = sdt.create_rcs_quad(f"DS_RCS_{q_i}", scale=0.14)
            rcs.location = (math.cos(qang) * 0.85, math.sin(qang) * 0.85, 1.35)
            rcs.rotation_euler = (0, 0, qang)
            add_toolkit_part(rcs, [pale, dark, hull], parts, f"DS_RCS_{q_i}")

        apas = sdt.create_docking_port_apas("DS_DockPort", radius=0.44)
        apas.location = (0.0, -0.90, -0.15)
        apas.rotation_euler = (math.pi * 0.5, 0.0, 0.0)
        add_toolkit_part(apas, [pale, dark, cyan], parts, "DS_DockPort")

    sentinel = finalize_and_unwrap(parts, "DeepSentinel", island_margin=0.008, angle_limit=58.0)
    print(f"[MESH] Deep Sentinel: {len(sentinel.data.vertices)} verts, {len(sentinel.data.polygons)} tris")
    base_path = os.path.join(MODELS_DIR, "deep_sentinel")
    bake_pbr(sentinel, base_path, size=2048)

    out_obj = base_path + ".obj"
    bpy.ops.wm.obj_export(filepath=out_obj, export_selected_objects=True,
                          export_normals=True, export_uv=True, export_materials=False,
                          export_triangulated_mesh=True)
    print(f"[EXPORT] {out_obj}")
    return sentinel


def render_showcase_frame(obj, out_path, cam_pos, target, lens=42.0, world_name="DeepVoid"):
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 48
    scene.cycles.use_denoising = True
    scene.render.resolution_x = 1600
    scene.render.resolution_y = 1000
    scene.render.image_settings.file_format = "PNG"

    scene.world = bpy.data.worlds.new(world_name)
    bg = scene.world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.003, 0.006, 0.014, 1.0)
        bg.inputs["Strength"].default_value = 0.40

    for name, pos, energy, color, sz in (
        ("Key", (cam_pos[0] * 1.4, cam_pos[1] * 1.4, cam_pos[2] + 4.0), 1800, (1.0, 0.95, 0.88), 5.0),
        ("CyanRim", (-cam_pos[0] * 1.6, -cam_pos[1] * 1.2, cam_pos[2] + 2.0), 1400, (0.14, 0.74, 1.0), 6.0),
        ("Bounce", (0.0, 0.0, -5.0), 650, (1.0, 0.56, 0.20), 6.0),
    ):
        ldata = bpy.data.lights.new(name, "AREA")
        ldata.energy = energy
        ldata.color = color
        ldata.size = sz
        lobj = bpy.data.objects.new(name, ldata)
        lobj.location = pos
        lobj.rotation_euler = (-Vector(pos)).to_track_quat("-Z", "Y").to_euler()
        scene.collection.objects.link(lobj)

    cam_d = bpy.data.cameras.new(f"{obj.name}_Cam")
    cam_d.lens = lens
    cam = bpy.data.objects.new(f"{obj.name}_Cam", cam_d)
    cam.location = cam_pos
    cam.rotation_euler = (Vector(target) - Vector(cam_pos)).to_track_quat("-Z", "Y").to_euler()
    scene.collection.objects.link(cam)
    scene.camera = cam
    scene.render.filepath = out_path
    bpy.ops.render.render(write_still=True)


def main():
    only_arg = sys.argv[sys.argv.index("--only") + 1] if "--only" in sys.argv and len(sys.argv) > sys.argv.index("--only") + 1 else "all"
    skip_renders = "--skip-renders" in sys.argv
    if only_arg in ("all", "recon_drone"):
        drone = build_recon_drone()
        if not skip_renders:
            render_showcase_frame(drone, os.path.join(SCREENS_DIR, "recon_drone_showcase.png"),
                                  (2.6, 2.5, 1.35), (0.0, 0.0, -0.05), lens=44.0, world_name="DroneSpace")
    if only_arg in ("all", "deep_sentinel"):
        sentinel = build_deep_sentinel()
        if not skip_renders:
            render_showcase_frame(sentinel, os.path.join(SCREENS_DIR, "deep_sentinel_showcase.png"),
                                  (7.8, -8.4, 4.4), (0.0, 0.0, 0.25), lens=35.0, world_name="SentinelSpace")
    print("=== NEW SPACE ASSETS GENERATION COMPLETE ===")


if __name__ == "__main__":
    main()
