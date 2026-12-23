"""Optional art bake: blender -b -P tools/render_box.py -- --page=VINYL|GRIT|SPACE|HANDS|MASTER|desk [--state=0|1] [--draft]
(Blender 5.x), after python tools/desk_wood.py. Results are checked in under tools/chassis/; the MPC build never calls
Blender. All geometry, materials and lighting are original. --state=1 lights every key; make_skin.py cuts the lit keys out.
"""
import math
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Vector

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import face_geom as G  # noqa: E402

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []


def sarg(name, default):
    return next((a.split("=", 1)[1] for a in ARGS if a.startswith("--%s=" % name)), default)


PAGE, STATE, DRAFT = sarg("page", "VINYL"), int(sarg("state", "0")), "--draft" in ARGS
OUT = TOOLS / "chassis"
T = math.radians(G.TILT)

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.engine = "CYCLES"
scene.cycles.samples = 32 if DRAFT else 260
scene.cycles.use_denoising = True
prefs = bpy.context.preferences.addons["cycles"].preferences
for backend in ("OPTIX", "CUDA", "HIP", "METAL"):
    try:
        prefs.compute_device_type = backend
        prefs.refresh_devices()
        if any(dev.type == backend for dev in prefs.devices):
            for dev in prefs.devices:
                dev.use = dev.type == backend
            scene.cycles.device = "GPU"
            break
    except (TypeError, RuntimeError):
        continue
scene.render.resolution_x, scene.render.resolution_y = G.W, G.H
scene.render.resolution_percentage = 100
scene.render.image_settings.color_mode = "RGB"
scene.world = bpy.data.worlds.new("Soft studio")
scene.world.use_nodes = True
scene.world.node_tree.nodes["Background"].inputs[0].default_value = (0.42, 0.42, 0.44, 1)
scene.world.node_tree.nodes["Background"].inputs[1].default_value = 0.40
scene.view_settings.view_transform = "Standard"
scene.view_settings.look = "None"


def srgb(c):
    return tuple(((v / 255.0) / 12.92) if v / 255.0 <= 0.04045 else (((v / 255.0) + 0.055) / 1.055) ** 2.4 for v in c)


def material(name, color, metal=0.0, rough=0.4, coat=0.0, sss=0.0, emit=None, power=0.0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    p = m.node_tree.nodes["Principled BSDF"]
    p.inputs["Base Color"].default_value = (*color, 1)
    p.inputs["Metallic"].default_value = metal
    p.inputs["Roughness"].default_value = rough
    if coat:
        p.inputs["Coat Weight"].default_value = coat
        p.inputs["Coat Roughness"].default_value = 0.08
    if sss:
        p.inputs["Subsurface Weight"].default_value = sss
        p.inputs["Subsurface Radius"].default_value = (0.08, 0.07, 0.06)
    if emit:
        p.inputs["Emission Color"].default_value = (*emit, 1)
        p.inputs["Emission Strength"].default_value = power
    return m


def grain(mat, scale, strength, dist=0.004):
    """A fine powder-coat texture."""
    nt = mat.node_tree
    n, b = nt.nodes.new("ShaderNodeTexNoise"), nt.nodes.new("ShaderNodeBump")
    n.inputs["Scale"].default_value = scale
    n.inputs["Detail"].default_value = 3
    b.inputs["Strength"].default_value = strength
    b.inputs["Distance"].default_value = dist
    nt.links.new(n.outputs["Fac"], b.inputs["Height"])
    nt.links.new(b.outputs["Normal"], nt.nodes["Principled BSDF"].inputs["Normal"])
    return mat



def brushed(name, color, metal, rough, sx, sy, amount):
    """Metal with fine lines along x."""
    m = material(name, color, metal, rough)
    nt = m.node_tree
    p = nt.nodes["Principled BSDF"]
    tc, mp, n = nt.nodes.new("ShaderNodeTexCoord"), nt.nodes.new("ShaderNodeMapping"), nt.nodes.new("ShaderNodeTexNoise")
    mp.inputs["Scale"].default_value = (sx, sy, 1)
    n.inputs["Scale"].default_value = 1.0
    n.inputs["Detail"].default_value = 4
    ramp = nt.nodes.new("ShaderNodeMapRange")
    ramp.inputs["To Min"].default_value, ramp.inputs["To Max"].default_value = 1 - amount, 1 + amount
    mul = nt.nodes.new("ShaderNodeVectorMath")
    mul.operation = "SCALE"
    mul.inputs[0].default_value = color
    nt.links.new(tc.outputs["Object"], mp.inputs["Vector"])
    nt.links.new(mp.outputs["Vector"], n.inputs["Vector"])
    nt.links.new(n.outputs["Fac"], ramp.inputs["Value"])
    nt.links.new(ramp.outputs["Result"], mul.inputs["Scale"])
    nt.links.new(mul.outputs["Vector"], p.inputs["Base Color"])
    return m


shell = grain(material("Charcoal case", srgb((62, 65, 72)), 0.0, 0.46, 0.15), 46.0, 0.30)
alu = brushed("Brushed plate", srgb((196, 199, 203)), 0.45, 0.42, 0.7, 60.0, 0.16)
panel = material("Black panel", (0.0065, 0.0065, 0.0075), 0.0, 0.34, 0.25)
red = material("Red bar", srgb((206, 30, 38)), 0.0, 0.35, 0.3)
skirt = material("Knob", (0.012, 0.012, 0.013), 0.0, 0.30, 0.35)
captop = material("Knob top", (0.020, 0.020, 0.022), 0.0, 0.22, 0.6)
nickel = material("Nickel", (0.66, 0.66, 0.67), 1.0, 0.22)
chrome = material("Chrome", (0.80, 0.80, 0.82), 1.0, 0.10)
rubber = material("Rubber", (0.010, 0.010, 0.011), 0.0, 0.55)
well = material("Well", (0.006, 0.006, 0.007), 0.0, 0.6)
glass = material("Digit window", (0.012, 0.002, 0.002), 0.0, 0.12, 0.6)
ice = material("Ice key", srgb((150, 190, 214)), 0.0, 0.30, 0.45, 0.25, srgb((150, 205, 240)), 0.10)
pink = material("Lit key", srgb((255, 150, 152)), 0.0, 0.30, 0.45, 0.25, srgb((255, 96, 104)), 0.42)


def finish(o, name, mat, bevel=0.0, segments=4):
    o.name = name
    o.data.materials.append(mat)
    if bevel:
        mod = o.modifiers.new("Rolled edge", "BEVEL")
        mod.width, mod.segments = bevel, segments
        o.modifiers.new("Machined normals", "WEIGHTED_NORMAL").keep_sharp = True
    return o


def box(name, loc, dims, mat, bevel=0.035, segments=4):
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc)
    o = bpy.context.object
    o.dimensions = dims
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    return finish(o, name, mat, bevel, segments)


def cyl(name, loc, r, h, mat, bevel=0.012, n=96):
    bpy.ops.mesh.primitive_cylinder_add(vertices=n, radius=r, depth=h, location=loc)
    o = bpy.context.object
    for f in o.data.polygons:
        f.use_smooth = len(f.vertices) == 4
    return finish(o, name, mat, bevel)


def lathe(name, x, y, z0, profile, mat, seg=128):
    bm = bmesh.new()
    loops = [[bm.verts.new((r * math.cos(i * math.tau / seg), r * math.sin(i * math.tau / seg), z)) for i in range(seg)] for z, r in profile]
    for la, lb in zip(loops, loops[1:]):
        for i in range(seg):
            j = (i + 1) % seg
            bm.faces.new((la[i], la[j], lb[j], lb[i]))
    bm.faces.new(loops[-1])
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    for f in me.polygons:
        f.use_smooth = len(f.vertices) == 4
    o = bpy.data.objects.new(name, me)
    o.location = (x, y, z0)
    scene.collection.objects.link(o)
    me.materials.append(mat)
    return o


def fluted(name, x, y, z0, r, h, flutes, depth, mat):
    bm = bmesh.new()
    seg = flutes * 6
    prof = [(0, 1.05), (h * 0.12, 1.03), (h * 0.92, 0.965), (h, 0.93)]
    loops = []
    for z, k in prof:
        loops.append([bm.verts.new((r * k * (1 - depth * (0.5 + 0.5 * math.cos(flutes * i * math.tau / seg))) * math.cos(i * math.tau / seg),
                                    r * k * (1 - depth * (0.5 + 0.5 * math.cos(flutes * i * math.tau / seg))) * math.sin(i * math.tau / seg), z)) for i in range(seg)])
    for la, lb in zip(loops, loops[1:]):
        for i in range(seg):
            j = (i + 1) % seg
            bm.faces.new((la[i], la[j], lb[j], lb[i]))
    bm.faces.new(loops[-1])
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    for f in me.polygons:
        f.use_smooth = len(f.vertices) == 4
    o = bpy.data.objects.new(name, me)
    o.location = (x, y, z0)
    scene.collection.objects.link(o)
    me.materials.append(mat)
    return o


ZT = G.BOX_H


def mx(px):
    return (px - G.W / 2.0) / G.PPI


def my(py):
    """Screen y of a point on the top face -> model y."""
    return (G.H / 2.0 - py) / (G.PPI * math.cos(T))


# ---- the desk (tools/desk_wood.py)
wood = bpy.data.materials.new("Butcher block")
wood.use_nodes = True
wn = wood.node_tree
wb = wn.nodes["Principled BSDF"]
wtc, wmp = wn.nodes.new("ShaderNodeTexCoord"), wn.nodes.new("ShaderNodeMapping")
wmp.inputs["Location"].default_value = (0.5, 0.5, 0)
wmp.inputs["Scale"].default_value = (1 / 18.0, 1 / 10.0, 1)
wcol, whgt = wn.nodes.new("ShaderNodeTexImage"), wn.nodes.new("ShaderNodeTexImage")
wcol.image = bpy.data.images.load(str(OUT / "desk_albedo.png"))
whgt.image = bpy.data.images.load(str(OUT / "desk_height.png"))
whgt.image.colorspace_settings.name = "Non-Color"
wbump = wn.nodes.new("ShaderNodeBump")
wbump.inputs["Strength"].default_value = 0.22
wbump.inputs["Distance"].default_value = 0.012
wn.links.new(wtc.outputs["Object"], wmp.inputs["Vector"])
wn.links.new(wmp.outputs["Vector"], wcol.inputs["Vector"])
wn.links.new(wmp.outputs["Vector"], whgt.inputs["Vector"])
wn.links.new(wcol.outputs["Color"], wb.inputs["Base Color"])
wn.links.new(whgt.outputs["Color"], wbump.inputs["Height"])
wn.links.new(wbump.outputs["Normal"], wb.inputs["Normal"])
wb.inputs["Roughness"].default_value = 0.55
wb.inputs["Coat Weight"].default_value = 0.10
bpy.ops.mesh.primitive_plane_add(size=80, location=(0, 0, 0))
bpy.context.object.data.materials.append(wood)

if PAGE != "desk":
    def slab(name, r, z, h, mat, bevel=0.02, seg=4):
        a, b, c, d = r
        return box(name, ((mx(a) + mx(c)) / 2, (my(b) + my(d)) / 2, z + h / 2), (mx(c) - mx(a), my(b) - my(d), h), mat, bevel, seg)

    def knob(name, px, py):
        x, y, R, Rc = mx(px), my(py), G.KNOB_R / G.PPI, G.CAP_R / G.PPI
        lathe("Skirt " + name, x, y, ZT, [(0, R), (0.05, R), (0.075, R * 0.94), (0.085, R * 0.88)], skirt)
        fluted("Grip " + name, x, y, ZT + 0.08, Rc * 1.06, 0.25, 22, 0.05, skirt)
        lathe("Cap " + name, x, y, ZT + 0.325, [(0, Rc), (0.02, Rc), (0.034, Rc * 0.95), (0.038, Rc * 0.86), (0.030, Rc * 0.45), (0.028, 0.004)], captop)

    def key(name, k, lift=0.13, bevel=0.03):
        x, y, w, h = k
        slab("Well " + name, (x - 2, y - 2, x + w + 2, y + h + 2), ZT - 0.02, 0.028, well, 0.004)
        slab("Key " + name, (x + 1, y + 3, x + w - 1, y + h + 1), ZT - 0.02, lift, pink if STATE else ice, bevel, 5)

    for nm, bx, pl in (("Sampler", G.DEV, G.DEV_PLATE), ("Deck", G.DECK, G.DECK_PLATE)):
        x0, y0, x1, y1 = bx
        slab(nm, bx, 0.06, ZT - 0.06 - 0.006, shell, 0.09, 8)
        slab(nm + " plate", pl, ZT - 0.02, 0.020, alu, 0.006)
        for fx in (x0 + 40, x1 - 40):
            cyl("Foot", (mx(fx), my(y1 - 40), 0.04), 0.3, 0.1, rubber)
    for jx in (66, 102, 384):                                 # jacks at the back
        cyl("Jack", (mx(jx), my(20) + 0.10, ZT - 0.24), 0.105, 0.32, nickel, 0.01).rotation_euler = (math.radians(90), 0, 0)

    slab("Panel", G.PANEL, ZT - 0.01, 0.014, panel, 0.004)
    slab("Digits", G.LED, ZT - 0.01, 0.022, glass, 0.006)
    slab("Bar", G.BAR, ZT - 0.01, 0.013, red, 0.004)
    for i, x in enumerate(G.FK_X):
        knob("F%d" % i, x, G.FK_Y)
    for i, k in enumerate(G.face_keys()):
        key("face %d" % i, k, 0.12 if 8 <= i < 14 else 0.17, 0.028 if 8 <= i < 14 else 0.045)
    sx, sy = mx(G.STOMP[0]), my(G.STOMP[1])
    q = G.STOMP_S
    lathe("Washer", sx, sy, ZT, [(0, 0.32 * q), (0.025, 0.32 * q), (0.03, 0.31 * q)], nickel)
    cyl("Nut", (sx, sy, ZT + 0.065), 0.285 * q, 0.07, chrome, 0.012, 6)
    lathe("Collar", sx, sy, ZT + 0.10, [(0, 0.225 * q), (0.04, 0.225 * q), (0.05, 0.215 * q), (0.05, 0.20 * q)], chrome)
    lathe("Plunger", sx, sy, ZT + 0.10, [(0, 0.19 * q), (0.12, 0.19 * q)] + [(0.12 + 0.04 * math.sin(t / 8 * math.pi / 2), 0.19 * q * (0.25 + 0.75 * math.cos(t / 8 * math.pi / 2))) for t in range(1, 9)], chrome)
    lathe("Lamp bezel", mx(G.LAMP[0]), my(G.LAMP[1]), ZT, [(0, 0.105), (0.03, 0.105), (0.04, 0.095), (0.04, 0.08), (0.01, 0.078)], nickel)
    lathe("Lamp", mx(G.LAMP[0]), my(G.LAMP[1]), ZT, [(0, 0.075), (0.03, 0.075), (0.055, 0.055), (0.065, 0.02)], material("Lamp", srgb((92, 16, 16)), 0.0, 0.15, 0.8))

    for c, x in enumerate(G.COL_X):
        slab("Column %d" % c, (round(x), G.CP_Y0, round(x) + G.COL_W, G.CP_Y1), ZT - 0.01, 0.014, panel, 0.004)
        for r in range(G.ROWS[PAGE][c]):
            knob("D%d%d" % (c, r), *G.knob_centre(c, r))
    for i, k in enumerate(G.header_keys(PAGE)):
        key("head %d" % i, k)


def area(name, loc, power, color, size, height, aim=(0, 0, 1.0)):
    bpy.ops.object.light_add(type="AREA", location=loc)
    ob = bpy.context.object
    ob.name = name
    ob.rotation_euler = (Vector(aim) - ob.location).to_track_quat("-Z", "Y").to_euler()
    ob.data.energy, ob.data.color = power, color
    ob.data.shape, ob.data.size, ob.data.size_y = "RECTANGLE", size, height


area("Key softbox", (-8.5, 6.5, 13), 2100, (1.0, 0.97, 0.92), 9, 6)
area("Front fill", (1.5, -11, 8.0), 520, (1.0, 0.98, 0.95), 12, 3)
area("Right edge", (11, 2, 6.5), 480, (0.86, 0.92, 1.0), 4, 6)
area("Back strip", (0, 12, 7.0), 520, (1.0, 0.92, 0.82), 12, 1.2)

target = Vector((0, 0, ZT))
bpy.ops.object.camera_add(location=target + Vector((0, -math.sin(T) * 30, math.cos(T) * 30)))
cam = bpy.context.object
cam.rotation_euler = (T, 0, 0)
cam.data.type = "ORTHO"
cam.data.ortho_scale = G.W / G.PPI
scene.camera = cam
name = "desk.png" if PAGE == "desk" else "box_%s_%d.png" % (PAGE.lower(), STATE)
scene.render.filepath = str(OUT / name)
bpy.ops.render.render(write_still=True)
