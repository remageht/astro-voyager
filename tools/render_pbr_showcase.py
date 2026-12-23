"""Render a game-ready OBJ with its baked PBR PNG set as a unified showcase.

One rig for every asset: dark slate backdrop, warm key sun, cool cyan rim,
soft camera-side fill, auto-framed 3/4 hero pose. Showcases rendered with this
script show exactly the textures the engine loads (albedo/normal/rough/metal/
emissive PNGs), so the showcase and the shipped asset cannot drift apart.

Usage (Blender 5.2, headless):
  blender -b -P tools/render_pbr_showcase.py -- --obj res/models/dart.obj \
      --tex res/models/dart --out docs/screens/dart_showcase.png
  ... [--quick] [--samples 64] [--res 1280x720] [--yaw 24] [--pitch 12]
      [--roll 10] [--zoom 1.4] [--flip-v auto|1|0] [--no-orient]

Notes:
  * The engine's baked PNG atlases are stored top-down (same rows as the old
    BMP), so Blender needs V flipped; --flip-v auto flips unless the OBJ is
    the Tripo warp_ship export (whose maps were already authored for Blender
    UV orientation - pass --flip-v 0 to override).
  * Model orientation is auto-detected from the bounding box: longest extent
    becomes the hull length (X), smallest extent becomes up (Z), and the
    narrower end of the length axis is placed at -X (the nose faces the
    camera side of the hero pose).
"""
import math
import os
import sys

import bpy
from mathutils import Matrix, Vector


def arg_value(name, default=None):
    if name in sys.argv:
        i = sys.argv.index(name)
        if i + 1 < len(sys.argv):
            return sys.argv[i + 1]
    return default


def arg_flag(name):
    return name in sys.argv


def load_image(path, non_color):
    img = bpy.data.images.load(path, check_existing=True)
    if non_color:
        img.colorspace_settings.name = "Non-Color"
    return img


def build_material(tex_base):
    mat = bpy.data.materials.new("UnifiedPBR")
    mat.use_nodes = True
    nt = mat.node_tree
    nodes, links = nt.nodes, nt.links
    bsdf = next(n for n in nodes if n.type == "BSDF_PRINCIPLED")

    def tex(suffix, non_color=False, color_space=None):
        path = f"{tex_base}_{suffix}.png"
        if not os.path.isfile(path):
            return None
        node = nodes.new("ShaderNodeTexImage")
        node.image = load_image(path, non_color)
        if color_space and node.image.colorspace_settings.name != color_space:
            node.image.colorspace_settings.name = color_space
        return node

    t_alb = tex("albedo")
    if t_alb:
        links.new(t_alb.outputs["Color"], bsdf.inputs["Base Color"])
    t_rough = tex("rough", True)
    if t_rough:
        links.new(t_rough.outputs["Color"], bsdf.inputs["Roughness"])
    t_metal = tex("metal", True)
    if t_metal:
        links.new(t_metal.outputs["Color"], bsdf.inputs["Metallic"])
    t_nrm = tex("normal", True)
    if t_nrm:
        nmap = nodes.new("ShaderNodeNormalMap")
        links.new(t_nrm.outputs["Color"], nmap.inputs["Color"])
        links.new(nmap.outputs["Normal"], bsdf.inputs["Normal"])
    t_emi = tex("emissive", False, "sRGB")
    if t_emi:
        if "Emission Color" in bsdf.inputs:
            links.new(t_emi.outputs["Color"], bsdf.inputs["Emission Color"])
        else:
            links.new(t_emi.outputs["Color"], bsdf.inputs["Emission"])
        bsdf.inputs["Emission Strength"].default_value = 6.0
    return mat


def world_bbox(obj):
    pts = [obj.matrix_world @ Vector(c) for c in obj.bound_box]
    mn = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
    mx = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
    return mn, mx


def world_corners(obj):
    return [obj.matrix_world @ Vector(c) for c in obj.bound_box]


def narrow_end_sign(obj, axis=0):
    """Return -1 if the +axis end is the narrow end, +1 if the -axis end is.

    Compares the cross-section spread of vertices in the first/last 12% of the
    hull length. A ship nose is pointier than its engine block, so the narrow
    end becomes the -X end of the canonical frame.
    """
    mw = obj.matrix_world
    pts = [mw @ v.co for v in obj.data.vertices]
    if not pts:
        return 1.0
    lo = min(p[axis] for p in pts)
    hi = max(p[axis] for p in pts)
    span = max(1e-6, hi - lo)
    def spread(sel):
        if not sel:
            return 0.0
        other = [a for a in (0, 1, 2) if a != axis]
        c = Vector((0.0, 0.0, 0.0))
        for p in sel:
            c[other[0]] += p[other[0]]
            c[other[1]] += p[other[1]]
        c[other[0]] /= len(sel)
        c[other[1]] /= len(sel)
        return sum(math.hypot(p[other[0]] - c[other[0]], p[other[1]] - c[other[1]]) for p in sel) / len(sel)
    first = [p for p in pts if p[axis] <= lo + span * 0.12]
    last = [p for p in pts if p[axis] >= hi - span * 0.12]
    # If the +end is narrower (last spread < first spread), flip so narrow -> -X.
    return -1.0 if spread(last) < spread(first) else 1.0


def main():
    obj_path = arg_value("--obj")
    tex_base = arg_value("--tex")
    out_png = arg_value("--out")
    if not obj_path or not tex_base or not out_png:
        raise SystemExit("usage: --obj <obj> --tex <base> --out <png>")
    obj_path = os.path.abspath(obj_path)
    tex_base = os.path.abspath(tex_base)
    out_png = os.path.abspath(out_png)
    quick = arg_flag("--quick")
    samples = int(arg_value("--samples", "12" if quick else "64"))
    res = arg_value("--res", "640x360" if quick else "1280x720")
    rx, ry = [int(v) for v in res.lower().split("x")]
    yaw = math.radians(float(arg_value("--yaw", "22")))
    pitch = math.radians(float(arg_value("--pitch", "10")))
    roll = math.radians(float(arg_value("--roll", "12")))
    flip_v_arg = arg_value("--flip-v", "auto")
    do_orient = not arg_flag("--no-orient")
    # >1 приближает камеру (крупный план с обрезкой краёв), <1 отдаляет.
    zoom = max(0.05, float(arg_value("--zoom", "1.0")))

    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    bpy.ops.wm.obj_import(filepath=obj_path, forward_axis="Y", up_axis="Z")
    meshes = [o for o in bpy.context.selected_objects if o.type == "MESH"]
    if not meshes:
        raise SystemExit("no mesh in " + obj_path)
    # Join multi-part OBJs (e.g. telescope_body/mirror) into one render object.
    if len(meshes) > 1:
        bpy.context.view_layer.objects.active = meshes[0]
        for o in meshes:
            o.select_set(True)
        bpy.ops.object.join()
        meshes = [bpy.context.view_layer.objects.active]
    obj = meshes[0]
    obj.name = os.path.splitext(os.path.basename(obj_path))[0]
    bpy.context.view_layer.update()

    if do_orient:
        # Canonical orientation: length -> X, width -> Y, height (smallest) -> Z.
        mn, mx = world_bbox(obj)
        ext = mx - mn
        order = sorted(range(3), key=lambda a: ext[a], reverse=True)  # length, width, height
        len_ax, wid_ax, up_ax = order
        # Row-convention rotation: new axis `new_ax` reads old axis `old_ax`.
        m = Matrix.Identity(3)
        for old_ax, new_ax in ((len_ax, 0), (wid_ax, 1), (up_ax, 2)):
            for r in range(3):
                m[new_ax][r] = 1.0 if r == old_ax else 0.0
        rot = m.to_4x4()
        obj.matrix_world = rot @ obj.matrix_world
        bpy.context.view_layer.update()
        # Put the narrow (nose) end on -X.
        if narrow_end_sign(obj, 0) < 0:
            flip = Matrix.Rotation(math.pi, 4, "Z")
            obj.matrix_world = flip @ obj.matrix_world
            bpy.context.view_layer.update()

    # Center at origin.
    mn, mx = world_bbox(obj)
    center = (mn + mx) * 0.5
    obj.matrix_world = Matrix.Translation(-center) @ obj.matrix_world
    bpy.context.view_layer.update()

    # UV flip for top-down baked atlases.
    do_flip = flip_v_arg == "1" or (flip_v_arg == "auto" and "warp_ship" not in obj_path)
    if do_flip:
        for layer in obj.data.uv_layers:
            for loop_uv in layer.data:
                loop_uv.uv.y = 1.0 - loop_uv.uv.y

    obj.data.materials.clear()
    obj.data.materials.append(build_material(tex_base))
    for poly in obj.data.polygons:
        poly.material_index = 0
        poly.use_smooth = True

    # Hero pose: yaw around up (nose toward camera-left), pitch (nose up), bank.
    pose = (
        Matrix.Rotation(yaw, 4, "Z")
        @ Matrix.Rotation(roll, 4, "X")
        @ Matrix.Rotation(pitch, 4, "Y")
    )
    obj.matrix_world = pose @ obj.matrix_world
    bpy.context.view_layer.update()

    # Camera: 3/4 front-top-left, tightly framed around the posed bbox.
    cam_data = bpy.data.cameras.new("ShowcaseCam")
    cam_data.lens = 52
    cam_data.sensor_width = 36
    cam = bpy.data.objects.new("ShowcaseCam", cam_data)
    scene.collection.objects.link(cam)
    scene.camera = cam
    cam_dir = Vector((-0.58, -0.78, 0.40)).normalized()
    forward = -cam_dir
    world_up = Vector((0.0, 0.0, 1.0))
    right = forward.cross(world_up).normalized()
    up = right.cross(forward).normalized()
    corners = world_corners(obj)
    tan_h = (cam_data.sensor_width * 0.5) / cam_data.lens
    tan_v = tan_h * (ry / rx)
    margin = 1.06
    # Fit to actual vertices (bbox corners overestimate thin hulls badly).
    mw = obj.matrix_world
    verts = obj.data.vertices
    step = max(1, len(verts) // 20000)
    dist = 0.0
    for i in range(0, len(verts), step):
        p = mw @ verts[i].co
        x = p.dot(right)
        y = p.dot(up)
        z = p.dot(cam_dir)  # positive toward the camera
        dist = max(dist, z + abs(x) / tan_h, z + abs(y) / tan_v)
    dist *= margin / zoom
    target = Vector((0.0, 0.0, 0.0))
    cam.location = cam_dir * dist
    cam.rotation_euler = (target - cam.location).to_track_quat("-Z", "Y").to_euler()
    posed_r = max(p.length for p in corners)

    # Unified lighting rig: warm key, cool cyan rim, soft camera-side fill.
    def sun(name, energy, color, direction):
        data = bpy.data.lights.new(name, "SUN")
        data.energy = energy
        data.color = color
        o = bpy.data.objects.new(name, data)
        o.rotation_euler = Vector(direction).normalized().to_track_quat("-Z", "Y").to_euler()
        scene.collection.objects.link(o)
        return o
    # Key comes from camera-left-above so the lit side faces the viewer.
    sun("KeySun", 4.6, (1.0, 0.96, 0.90), (0.35, 0.75, -0.62))
    sun("RimCyan", 3.8, (0.30, 0.66, 1.0), (-0.75, -0.45, -0.50))
    sun("FillCool", 1.2, (0.62, 0.72, 0.95), (-0.25, 0.85, -0.35))
    area = bpy.data.lights.new("SoftFill", "AREA")
    area.energy = 60.0 * posed_r * posed_r
    area.shape = "DISK"
    area.size = posed_r * 2.6
    area.color = (0.80, 0.88, 1.0)
    af = bpy.data.objects.new("SoftFill", area)
    af.location = cam_dir * dist * 0.9 + right * posed_r * 0.6 + up * posed_r * 0.5
    af.rotation_euler = (target - af.location).to_track_quat("-Z", "Y").to_euler()
    scene.collection.objects.link(af)

    world = bpy.data.worlds.new("SlateWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.014, 0.017, 0.022, 1.0)
        bg.inputs["Strength"].default_value = 0.55

    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = samples
    scene.cycles.use_denoising = True
    scene.render.resolution_x = rx
    scene.render.resolution_y = ry
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGB"
    scene.view_settings.exposure = 0.35
    os.makedirs(os.path.dirname(os.path.abspath(out_png)), exist_ok=True)
    scene.render.filepath = os.path.abspath(out_png)
    bpy.ops.render.render(write_still=True)
    print("RENDERED:", out_png)


if __name__ == "__main__":
    main()
