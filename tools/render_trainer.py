"""Renders a trainer's 3D model as an animated sprite sheet for gen_sprite.ps1.

    "C:\\Program Files\\Blender Foundation\\Blender 5.3\\blender.exe" -b --python tools\\render_trainer.py -- <id> [--still]

<id> is a key of CHARACTERS below. The model is read from assets/models/<id>/
(a Let's Go model rip: one .smd and its *_col.png textures; not kept in git)
and the sheet written to assets/portraits_extra/<id>_anim.png: FRAMES frames
of WIDTH x HEIGHT in a COLS-wide grid, transparent background. --still writes
four frames (t = 0, 1/4, 1/2, 3/4) side by side to
assets/portraits_extra/<id>_still.png, to check a pose.

Blender 5 has no Collada or SMD importer, so the SMD (text: bones, bind pose,
skinned triangles) is read here and skinned by hand (linear blend skinning)
for every frame. The models stand in a T pose, Y up, facing +Z; X is the
model's left (the viewer's right). The camera frames the figure over all
frames automatically.

A pose may also turn the hat ("hat": rotations about the head joint): the
vertices of material "obj" bound to the Head bone only (工程師's helmet).

Poses are written for the model's right arm (R*) as rotations about world
axes; side("L", ...) mirrors them. Right arm: Z +72 hangs it down, Z -x
raises it; the forearm turns the same way relative to the upper arm.
"""
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Euler, Matrix

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WIDTH, HEIGHT = 360, 400
COLS = 6


def wave(t, n=1, phase=0.0):
    return math.sin(2 * math.pi * (n * t + phase))


# ------------------------------------------------------------------ poses
# Each returns {bone name: [(axis, degrees), ...]} for t in [0, 1), plus an
# optional "lift" (whole figure up, model units). Rotations are for the R
# side; "L:" names are mirrored.

def arms_down(p, side="both", bend=8):
    for s in (("R", "L") if side == "both" else (side,)):
        p[f"{s}:Arm"] = [("Z", 72)]
        p[f"{s}:ForeArm"] = [("Z", bend)]


def akimbo(p, s):
    p[f"{s}:Arm"] = [("Z", 45), ("Y", -10)]
    p[f"{s}:ForeArm"] = [("Z", 95)]


def fist(p, s):
    """Curls the fingers of side s into a fist (thumb less)."""
    for f in "BCDE":
        for j in "123":
            p[f"{s}:Finger{f}{j}"] = [("Z", 75)]
    for j in "23":
        p[f"{s}:FingerA{j}"] = [("Z", 35)]


def smooth(x):
    x = min(1.0, max(0.0, x))
    return x * x * (3 - 2 * x)


def mix(a, b, k):
    """Pose a blended into pose b by k (same keys and axes in both)."""
    return {key: [(ax, da + (db - da) * k) for (ax, da), (_, db) in zip(a[key], b[key])] for key in a}


def pose_oak(t):
    p = {}
    arms_down(p, "L")
    w = wave(t, 2)
    p["R:Arm"] = [("Z", 30)]
    p["R:ForeArm"] = [("Z", -118 + 22 * w)]
    p["R:Hand"] = [("X", -90), ("Z", 10 * w)]
    p["Head"] = [("Z", 3 * w)]
    return p


def pose_brock(t):
    # 小剛: hands on hips, steady breathing, a slow nod.
    p = {}
    akimbo(p, "R")
    akimbo(p, "L")
    b = wave(t)
    p["Spine2"] = [("X", -2 * b)]
    p["Head"] = [("X", 4 * wave(t, 1, 0.25))]
    p["lift"] = 0.6 * b
    return p


def pose_misty(t):
    # 小霞: left hand on hip, right fist raised and pumping, lively bounce.
    p = {}
    akimbo(p, "L")
    w = wave(t, 2)
    p["R:Arm"] = [("Z", -25 + 8 * w)]
    p["R:ForeArm"] = [("Z", -75 - 10 * w)]
    p["R:Hand"] = [("X", -90)]
    p["Waist"] = [("Z", 3 * w)]
    p["Head"] = [("Z", -4 * w)]
    p["lift"] = 1.5 * abs(w)
    return p


def pose_surge(t):
    # 馬志士: double biceps flex, pulsing.
    p = {}
    f = 0.5 + 0.5 * wave(t, 2)
    for s in ("R", "L"):
        p[f"{s}:Arm"] = [("Z", -8 - 6 * f)]
        p[f"{s}:ForeArm"] = [("Z", -80 - 15 * f)]
        p[f"{s}:Hand"] = [("X", 90)]  # back of the fist to the front
        fist(p, s)
    p["Spine2"] = [("X", -3 * f)]
    p["Head"] = [("X", -4 * f)]
    return p


def pose_erika(t):
    # 莉佳: calm and graceful: hands held together in front, gentle sway and
    # a slight bow.
    p = {}
    s = wave(t)
    for side in ("R", "L"):
        p[f"{side}:Arm"] = [("Z", 75)]
        p[f"{side}:ForeArm"] = [("X", 50), ("Y", 80)]  # forward, then in: hands folded in front
    p["Waist"] = [("Z", 2.5 * s)]
    p["Head"] = [("Z", -5 * s), ("X", 4 + 3 * wave(t, 1, 0.25))]
    return p


def pose_engineer(t):
    # 工程師: hand on the helmet brim like a salute, the other at the side,
    # rocking on his feet.
    p = {}
    arms_down(p, "L")
    s = wave(t)
    p["R:Arm"] = [("Z", 20), ("Y", 25)]
    p["R:ForeArm"] = [("Z", -140 + 6 * s)]
    p["R:Hand"] = [("X", -60)]
    p["Waist"] = [("Z", 2 * s)]
    p["lift"] = 0.8 * abs(wave(t, 2))
    return p

def pose_swimmer(t):
    # 比基尼姐姐: both arms up in a cheerful V, swaying side to side.
    p = {}
    s = wave(t)
    for side, sign in (("R", 1), ("L", -1)):
        p[f"{side}:Arm"] = [("Z", -45 + 8 * s * sign)]
        p[f"{side}:ForeArm"] = [("Z", -15)]
        p[f"{side}:Hand"] = [("X", -90)]
    p["Waist"] = [("Z", 5 * s)]
    p["Head"] = [("Z", -6 * s)]
    p["lift"] = 1.2 * abs(wave(t, 2))
    return p

def pose_lass(t):
    # 迷你裙: a small cute wave by the face, head tilted, swaying.
    p = {}
    arms_down(p, "L", bend=20)
    w = wave(t, 2)
    p["R:Arm"] = [("Z", 55)]
    p["R:ForeArm"] = [("Z", -150 + 12 * w)]
    p["R:Hand"] = [("X", -90), ("Z", 15 * w)]
    s = wave(t)
    p["Waist"] = [("Z", 3 * s)]
    p["Head"] = [("Z", 8 + 3 * s)]
    return p

def pose_hiker(t):
    # 登山男: big hearty wave over the head, other hand on the hip, bouncing.
    p = {}
    akimbo(p, "L")
    w = wave(t, 2)
    p["R:Arm"] = [("Z", -30 + 10 * w)]
    p["R:ForeArm"] = [("Z", -40 - 25 * w)]
    p["R:Hand"] = [("X", -90)]
    p["Waist"] = [("Z", 3 * w)]
    p["lift"] = 1.5 * abs(w)
    return p

CHARACTERS = {
    # id: (pose, frames)
    "oak": (pose_oak, 24),
    "brock": (pose_brock, 30),
    "misty": (pose_misty, 24),
    "surge": (pose_surge, 24),
    "erika": (pose_erika, 36),
    "engineer": (pose_engineer, 30),
    "swimmer": (pose_swimmer, 30),
    "lass": (pose_lass, 24),
    "hiker": (pose_hiker, 24),
}

# ------------------------------------------------------------------ SMD


def read_smd(path):
    lines = open(path, encoding="utf-8", errors="replace").read().split("\n")
    i = lines.index("nodes") + 1
    parent, names = {}, {}
    while lines[i].strip() != "end":
        a = lines[i].split('"')
        b = int(a[0])
        names[b] = a[1]
        parent[b] = int(a[2])
        i += 1
    i = lines.index("skeleton") + 2  # "time 0"
    local = {}
    while lines[i].strip() != "end":
        f = lines[i].split()
        x, y, z, rx, ry, rz = map(float, f[1:7])
        local[int(f[0])] = Matrix.Translation((x, y, z)) @ Euler((rx, ry, rz), "XYZ").to_matrix().to_4x4()
        i += 1
    i = lines.index("triangles") + 1
    tris = []
    while lines[i].strip() != "end":
        mat = lines[i].strip()
        verts = []
        for k in range(3):
            f = lines[i + 1 + k].split()
            links = []
            if len(f) > 9:
                n = int(f[9])
                links = [(int(f[10 + 2 * j]), float(f[11 + 2 * j])) for j in range(n)]
            rest = 1.0 - sum(w for _, w in links)
            if rest > 1e-4:
                links.append((int(f[0]), rest))
            verts.append((tuple(map(float, f[1:4])), (float(f[7]), float(f[8])), links))
        tris.append((mat, verts))
        i += 4
    return names, parent, local, tris


def main():
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    cid = args[0]
    still = "--still" in args
    pose_fn, frames = CHARACTERS[cid]
    if still:
        frames = 4
    model = os.path.join(ROOT, "assets", "models", cid)
    smd = next(f for f in os.listdir(model) if f.endswith(".smd"))
    prefix = smd.split("_00_")[0] + "_00_"
    names, parent, local, tris = read_smd(os.path.join(model, smd))
    byname = {n: b for b, n in names.items()}
    order = sorted(names)

    def world_mats(delta, lift=0.0):
        w = {}
        for b in order:
            m = local[b]
            if b in delta:
                m = m @ delta[b]
            w[b] = w[parent[b]] @ m if parent[b] >= 0 else Matrix.Translation((0, lift, 0)) @ m
        return w

    bind = world_mats({})
    bind_inv = {b: m.inverted() for b, m in bind.items()}

    def delta_for(t):
        p = dict(pose_fn(t))
        lift = p.pop("lift", 0.0)
        hat = p.pop("hat", [])
        hat_shift = p.pop("hat_shift", 0.0)
        d = {}
        for key, rots in p.items():
            side, _, bone = key.rpartition(":")
            name = side + bone if side else bone
            if name not in byname:
                continue
            b = byname[name]
            r = bind[b].to_3x3()
            m = Matrix.Identity(3)
            for axis, deg in rots:
                if side == "L" and axis in ("Z", "Y"):
                    deg = -deg  # mirror across the YZ plane
                m = m @ Matrix.Rotation(math.radians(deg), 3, axis)
            d[b] = (r.inverted() @ m @ r).to_4x4()
        return d, lift, (hat, hat_shift)

    # ------------------------------------------------------------ mesh
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    mat_names = sorted({m for m, _ in tris})
    coords, faces, uvs, mat_idx, infl = [], [], [], [], []
    for mat, vs in tris:
        base = len(coords)
        for pos, uv, links in vs:
            coords.append(pos)
            uvs.append(uv)
            infl.append(links)
        faces.append((base, base + 1, base + 2))
        mat_idx.append(mat_names.index(mat))
    mesh = bpy.data.meshes.new(cid)
    mesh.from_pydata([(0, 0, 0)] * len(coords), [], faces)
    uv_layer = mesh.uv_layers.new(name="UV")
    for li, loop in enumerate(mesh.loops):
        uv_layer.data[li].uv = uvs[loop.vertex_index]
    mesh.polygons.foreach_set("material_index", mat_idx)
    mesh.polygons.foreach_set("use_smooth", [True] * len(faces))
    obj = bpy.data.objects.new(cid, mesh)
    scene.collection.objects.link(obj)

    for name in mat_names:
        tex_name = name.split(".")[0].lower()  # "body.002" -> body, "objB" -> objb
        m = bpy.data.materials.new(name)
        m.use_nodes = True
        nt = m.node_tree
        bsdf = nt.nodes.get("Principled BSDF")
        bsdf.inputs["Roughness"].default_value = 0.8
        path = os.path.join(model, f"{prefix}{tex_name}_col.png")
        if os.path.exists(path):
            tex = nt.nodes.new("ShaderNodeTexImage")
            tex.image = bpy.data.images.load(path)
            nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
            if tex_name == "eye":
                nt.links.new(tex.outputs["Alpha"], bsdf.inputs["Alpha"])
        else:
            print("no texture for", name, "->", path)
        obj.data.materials.append(m)

    nv = len(coords)
    P = np.array([(*c, 1.0) for c in coords], dtype=np.float64)
    bones_used = sorted({b for links in infl for b, _ in links})
    bidx = {b: i for i, b in enumerate(bones_used)}
    W = np.zeros((nv, len(bones_used)))
    for v, links in enumerate(infl):
        for b, w in links:
            W[v, bidx[b]] += w

    head = byname.get("Head")
    hat_mask = np.array([mat_names[mi].split(".")[0] == "obj" for mi in np.repeat(mat_idx, 3)]) & \
        np.array([bool(links) and all(b == head for b, _ in links) for links in infl])

    def skin(t):
        delta, lift, (hat, hat_shift) = delta_for(t)
        wm = world_mats(delta, lift)
        out = np.zeros((nv, 3))
        for b, i in bidx.items():
            col = W[:, i]
            nz = col > 0
            if nz.any():
                m = np.array(wm[b] @ bind_inv[b])
                out[nz] += col[nz, None] * (P[nz] @ m.T)[:, :3]
        if hat and hat_mask.any():
            r = Matrix.Identity(3)
            for axis, deg in hat:
                r = r @ Matrix.Rotation(math.radians(deg), 3, axis)
            pivot = np.array(wm[head].translation)
            out[hat_mask] = pivot + (out[hat_mask] - pivot) @ np.array(r).T + (hat_shift, 0, 0)
        return out

    poses = [skin(f / frames) for f in range(frames)]
    lo = np.min([p.min(axis=0) for p in poses], axis=0)
    hi = np.max([p.max(axis=0) for p in poses], axis=0)

    # ------------------------------------------------------------ scene
    engines = [e.identifier for e in bpy.types.RenderSettings.bl_rna.properties["engine"].enum_items]
    scene.render.engine = "BLENDER_EEVEE" if "BLENDER_EEVEE" in engines else "BLENDER_EEVEE_NEXT"
    scene.render.film_transparent = True
    scene.render.resolution_x, scene.render.resolution_y = WIDTH, HEIGHT
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    scene.view_settings.view_transform = "Standard"
    world = bpy.data.worlds.new("w")
    scene.world = world
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs["Color"].default_value = (1, 1, 1, 1)
    world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.55
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy = 2.4
    sun.rotation_euler = (math.radians(-35), math.radians(-20), 0)
    scene.collection.objects.link(sun)

    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    cam.data.type = "ORTHO"
    w, h = hi[0] - lo[0], hi[1] - lo[1]
    cam.data.ortho_scale = max(h, w * HEIGHT / WIDTH) * 1.06
    cam.location = ((lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, 400)
    cam.data.clip_end = 1000
    scene.collection.objects.link(cam)
    scene.camera = cam

    out_path = os.path.join(ROOT, "assets", "portraits_extra", f"{cid}_{'still' if still else 'anim'}.png")
    tmp = os.path.join(bpy.app.tempdir, f"{cid}_frames")
    os.makedirs(tmp, exist_ok=True)
    cols = 4 if still else COLS
    rows = (frames + cols - 1) // cols
    sheet = np.zeros((rows * HEIGHT, cols * WIDTH, 4), dtype=np.float32)
    for f, co in enumerate(poses):
        mesh.vertices.foreach_set("co", co.ravel())
        mesh.update()
        path = os.path.join(tmp, f"f{f:02d}.png")
        scene.render.filepath = path
        bpy.ops.render.render(write_still=True)
        img = bpy.data.images.load(path)
        px = np.array(img.pixels[:], dtype=np.float32).reshape(HEIGHT, WIDTH, 4)[::-1]
        bpy.data.images.remove(img)
        r, c = divmod(f, cols)
        sheet[r * HEIGHT:(r + 1) * HEIGHT, c * WIDTH:(c + 1) * WIDTH] = px
    out = bpy.data.images.new("sheet", cols * WIDTH, rows * HEIGHT, alpha=True)
    out.pixels = sheet[::-1].ravel()
    out.filepath_raw = out_path
    out.file_format = "PNG"
    out.save()
    print("wrote", out_path, f"{frames} frames, {cols}x{rows} grid of {WIDTH}x{HEIGHT}")


main()
