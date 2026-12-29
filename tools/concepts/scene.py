# Concept renders for the camera-controlled space shooter (working name Quantum Wing).
# Usage: python3 scene.py <shot> <out.png> [samples]
import sys, math, random
import bpy
from mathutils import Vector, Euler

shot = sys.argv[1]
out = sys.argv[2]
samples = int(sys.argv[3]) if len(sys.argv) > 3 else 48
random.seed(7)

bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
sc.render.engine = 'CYCLES'
sc.cycles.device = 'CPU'
sc.cycles.samples = samples
sc.cycles.use_denoising = True
sc.render.resolution_x = int(sys.argv[4]) if len(sys.argv)>4 else 1600
sc.render.resolution_y = sc.render.resolution_x*9//16
sc.render.film_transparent = False
try:
    sc.view_settings.view_transform = 'Filmic'
    sc.view_settings.look = 'Medium High Contrast'
except Exception:
    sc.view_settings.view_transform = 'AgX'
sc.cycles.max_bounces = 4


def mat(name, base=(0.6, 0.6, 0.6), metal=0.6, rough=0.35, emit=None, strength=0.0, alpha=1.0, panels=False):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*base, 1)
    b.inputs["Metallic"].default_value = metal
    b.inputs["Roughness"].default_value = rough
    if emit:
        b.inputs["Emission Color"].default_value = (*emit, 1)
        b.inputs["Emission Strength"].default_value = strength
    if alpha < 1:
        b.inputs["Alpha"].default_value = alpha
    if panels:
        nt = m.node_tree
        tc = nt.nodes.new("ShaderNodeTexCoord")
        v = nt.nodes.new("ShaderNodeTexVoronoi"); v.feature = 'DISTANCE_TO_EDGE'; v.inputs["Scale"].default_value = 3.5
        v.voronoi_dimensions = '3D'
        nt.links.new(tc.outputs["Object"], v.inputs["Vector"])
        cr = nt.nodes.new("ShaderNodeValToRGB")
        cr.color_ramp.elements[0].position = 0.0; cr.color_ramp.elements[0].color = (0, 0, 0, 1)
        cr.color_ramp.elements[1].position = 0.025; cr.color_ramp.elements[1].color = (1, 1, 1, 1)
        nt.links.new(v.outputs["Distance"], cr.inputs[0])
        bp = nt.nodes.new("ShaderNodeBump"); bp.inputs["Strength"].default_value = 0.6
        nt.links.new(cr.outputs[0], bp.inputs["Height"]); nt.links.new(bp.outputs[0], b.inputs["Normal"])
        mx = nt.nodes.new("ShaderNodeMix"); mx.data_type = 'RGBA'; mx.blend_type = 'MULTIPLY'
        mx.inputs["Factor"].default_value = 0.7
        mx.inputs[6].default_value = (*base, 1)
        nt.links.new(cr.outputs[0], mx.inputs[7]); nt.links.new(mx.outputs[2], b.inputs["Base Color"])
    return m


def emissive(name, col, strength):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()
    e = nt.nodes.new("ShaderNodeEmission")
    e.inputs["Color"].default_value = (*col, 1)
    e.inputs["Strength"].default_value = strength
    o = nt.nodes.new("ShaderNodeOutputMaterial")
    nt.links.new(e.outputs[0], o.inputs[0])
    return m


def shield_mat(name, col):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()
    o = nt.nodes.new("ShaderNodeOutputMaterial")
    lw = nt.nodes.new("ShaderNodeLayerWeight")
    lw.inputs["Blend"].default_value = 0.25
    pw = nt.nodes.new("ShaderNodeMath"); pw.operation = 'POWER'; pw.inputs[1].default_value = 2.2
    nt.links.new(lw.outputs["Facing"], pw.inputs[0])
    hexn = nt.nodes.new("ShaderNodeTexVoronoi"); hexn.inputs["Scale"].default_value = 7
    hexn.feature = 'DISTANCE_TO_EDGE'
    cr = nt.nodes.new("ShaderNodeValToRGB")
    cr.color_ramp.elements[0].position = 0.0; cr.color_ramp.elements[0].color = (1, 1, 1, 1)
    cr.color_ramp.elements[1].position = 0.06; cr.color_ramp.elements[1].color = (0, 0, 0, 1)
    nt.links.new(hexn.outputs["Distance"], cr.inputs[0])
    add = nt.nodes.new("ShaderNodeMath"); add.operation = 'ADD'
    mul = nt.nodes.new("ShaderNodeMath"); mul.operation = 'MULTIPLY'; mul.inputs[1].default_value = 0.10
    nt.links.new(cr.outputs[0], mul.inputs[0])
    nt.links.new(pw.outputs[0], add.inputs[0]); nt.links.new(mul.outputs[0], add.inputs[1])
    e = nt.nodes.new("ShaderNodeEmission"); e.inputs["Color"].default_value = (*col, 1)
    sm = nt.nodes.new("ShaderNodeMath"); sm.operation = 'MULTIPLY'; sm.inputs[1].default_value = 3
    nt.links.new(add.outputs[0], sm.inputs[0]); nt.links.new(sm.outputs[0], e.inputs["Strength"])
    t = nt.nodes.new("ShaderNodeBsdfTransparent")
    mix = nt.nodes.new("ShaderNodeMixShader")
    clamp = nt.nodes.new("ShaderNodeClamp")
    nt.links.new(add.outputs[0], clamp.inputs[0])
    nt.links.new(clamp.outputs[0], mix.inputs[0])
    nt.links.new(t.outputs[0], mix.inputs[1]); nt.links.new(e.outputs[0], mix.inputs[2])
    nt.links.new(mix.outputs[0], o.inputs[0])
    return m


def world(neb_a=(0.001, 0.0015, 0.006), neb_b=(0.07, 0.012, 0.08), neb_c=(0.006, 0.03, 0.05), star=1.0):
    w = bpy.data.worlds.new("W"); sc.world = w
    w.use_nodes = True
    nt = w.node_tree; nt.nodes.clear()
    o = nt.nodes.new("ShaderNodeOutputWorld")
    tc = nt.nodes.new("ShaderNodeTexCoord")
    # stars
    v = nt.nodes.new("ShaderNodeTexVoronoi"); v.inputs["Scale"].default_value = 260
    v.inputs["Randomness"].default_value = 1.0
    nt.links.new(tc.outputs["Generated"], v.inputs["Vector"])
    cr = nt.nodes.new("ShaderNodeValToRGB")
    cr.color_ramp.elements[0].position = 0.0; cr.color_ramp.elements[0].color = (star * 60, star * 60, star * 70, 1)
    cr.color_ramp.elements[1].position = 0.03; cr.color_ramp.elements[1].color = (0, 0, 0, 1)
    nt.links.new(v.outputs["Distance"], cr.inputs[0])
    # keep only some cells
    rnd = nt.nodes.new("ShaderNodeMath"); rnd.operation = 'GREATER_THAN'; rnd.inputs[1].default_value = 0.72
    sep = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(v.outputs["Color"], sep.inputs[0]); nt.links.new(sep.outputs[0], rnd.inputs[0])
    sm = nt.nodes.new("ShaderNodeMix"); sm.data_type = 'RGBA'; sm.blend_type = 'MULTIPLY'
    sm.inputs["Factor"].default_value = 1
    nt.links.new(cr.outputs[0], sm.inputs[6]); nt.links.new(rnd.outputs[0], sm.inputs[7])
    # nebula
    n = nt.nodes.new("ShaderNodeTexNoise"); n.inputs["Scale"].default_value = 1.6
    n.inputs["Detail"].default_value = 8; n.inputs["Roughness"].default_value = 0.62
    nt.links.new(tc.outputs["Generated"], n.inputs["Vector"])
    nr = nt.nodes.new("ShaderNodeValToRGB")
    el = nr.color_ramp.elements
    el[0].position = 0.38; el[0].color = (*neb_a, 1)
    el[1].position = 0.72; el[1].color = (*neb_b, 1)
    e3 = el.new(0.58); e3.color = (*neb_c, 1)
    nt.links.new(n.outputs["Fac"], nr.inputs[0])
    add = nt.nodes.new("ShaderNodeMix"); add.data_type = 'RGBA'; add.blend_type = 'ADD'
    add.inputs["Factor"].default_value = 1
    nt.links.new(nr.outputs[0], add.inputs[6]); nt.links.new(sm.outputs[2], add.inputs[7])
    bg = nt.nodes.new("ShaderNodeBackground"); bg.inputs["Strength"].default_value = 1.0
    nt.links.new(add.outputs[2], bg.inputs[0]); nt.links.new(bg.outputs[0], o.inputs[0])


def obj_from(op, **kw):
    op(**kw)
    return bpy.context.active_object


def prim(kind, loc, scale, rot=(0, 0, 0), m=None, **kw):
    ops = {'cube': bpy.ops.mesh.primitive_cube_add, 'cyl': bpy.ops.mesh.primitive_cylinder_add,
           'cone': bpy.ops.mesh.primitive_cone_add, 'sphere': bpy.ops.mesh.primitive_uv_sphere_add,
           'ico': bpy.ops.mesh.primitive_ico_sphere_add, 'torus': bpy.ops.mesh.primitive_torus_add}
    o = obj_from(ops[kind], location=loc, rotation=rot, **kw)
    o.scale = scale
    if m:
        o.data.materials.append(m)
    return o


def bevel(o, w=0.04, seg=2):
    md = o.modifiers.new("b", 'BEVEL'); md.width = w; md.segments = seg
    return o


def sub(o, lv=2):
    o.modifiers.new("s", 'SUBSURF').levels = lv
    o.modifiers["s"].render_levels = lv
    for p in o.data.polygons:
        p.use_smooth = True
    return o


def group(objs, name, loc=(0, 0, 0), rot=(0, 0, 0), scale=1.0):
    e = bpy.data.objects.new(name, None)
    sc.collection.objects.link(e)
    for o in objs:
        o.parent = e
    e.location = loc; e.rotation_euler = rot; e.scale = (scale, scale, scale)
    return e


HULL = {}


def ship(kind, loc, rot, scale=1.0, hull=(0.75, 0.77, 0.8), accent=(0.95, 0.68, 0.18), glow=(1.0, 0.62, 0.2)):
    key = (kind, hull, accent)
    hm = mat("hull", hull, 0.75, 0.3, panels=True)
    am = mat("acc", accent, 0.4, 0.35)
    dm = mat("dark", (0.05, 0.06, 0.08), 0.6, 0.45)
    gm = mat("glass", (0.02, 0.05, 0.1), 0.1, 0.05, emit=(0.1, 0.4, 0.9), strength=0.6)
    em = emissive("eng", glow, 9)
    lt = emissive("lt", (0.3, 0.8, 1.0), 8)
    P = []
    if kind == 'saqr':  # falcon interceptor, forward-swept wings
        P.append(sub(bevel(prim('cube', (0, 0, 0), (0.32, 1.7, 0.22), m=hm), 0.06)))
        P.append(prim('cone', (0, 2.15, 0), (0.32, 0.22, 0.9), rot=(-math.pi / 2, 0, 0), m=hm, vertices=6))
        P.append(sub(prim('cube', (0, 0.6, 0.24), (0.2, 0.7, 0.12), m=gm)))
        P.append(bevel(prim('cube', (0, -0.6, 0.0), (0.12, 1.1, 0.24), m=am)))
        for s in (-1, 1):
            w = bevel(prim('cube', (s * 1.25, -0.2, -0.02), (1.15, 0.42, 0.045), rot=(0, s * 0.10, s * 0.38), m=hm), 0.03)
            P.append(w)
            P.append(prim('cube', (s * 1.3, -0.15, 0.03), (0.9, 0.08, 0.02), rot=(0, s * 0.10, s * 0.38), m=am))
            P.append(prim('cyl', (s * 2.25, 0.55, -0.02), (0.07, 0.07, 0.9), rot=(math.pi / 2, 0, 0), m=dm))
            P.append(prim('sphere', (s * 2.25, 1.45, -0.02), (0.05, 0.05, 0.05), m=lt))
            P.append(prim('cyl', (s * 0.55, -1.55, 0), (0.22, 0.22, 0.45), rot=(math.pi / 2, 0, 0), m=dm))
            P.append(prim('cyl', (s * 0.55, -2.02, 0), (0.17, 0.17, 0.02), rot=(math.pi / 2, 0, 0), m=em))
            P.append(bevel(prim('cube', (s * 0.33, -1.45, 0.32), (0.03, 0.32, 0.16), rot=(0, s * 0.45, 0), m=am), 0.02))
    elif kind == 'raad':  # heavy gunship, wide body, wing pods
        P.append(sub(bevel(prim('cube', (0, 0, 0), (0.6, 1.6, 0.3), m=hm), 0.1)))
        P.append(sub(prim('cube', (0, 1.75, -0.05), (0.42, 0.6, 0.2), m=hm)))
        P.append(sub(prim('cube', (0, 1.0, 0.32), (0.3, 0.5, 0.12), m=gm)))
        P.append(bevel(prim('cube', (0, -0.3, 0.32), (0.45, 0.9, 0.06), m=am)))
        for s in (-1, 1):
            P.append(bevel(prim('cube', (s * 1.35, -0.3, 0), (1.0, 0.7, 0.06), m=hm), 0.04))
            P.append(bevel(prim('cyl', (s * 2.35, -0.1, 0), (0.28, 0.28, 1.3), rot=(math.pi / 2, 0, 0), m=dm), 0.05))
            P.append(prim('cyl', (s * 2.35, -1.42, 0), (0.22, 0.22, 0.02), rot=(math.pi / 2, 0, 0), m=em))
            P.append(prim('cyl', (s * 2.35, 1.3, 0), (0.06, 0.06, 0.5), rot=(math.pi / 2, 0, 0), m=dm))
            P.append(prim('cube', (s * 1.5, 0.1, 0.07), (0.7, 0.06, 0.02), m=am))
        P.append(prim('cyl', (0, -1.65, 0), (0.38, 0.38, 0.02), rot=(math.pi / 2, 0, 0), m=em))
    elif kind == 'noor':  # ring-wing scout
        P.append(bevel(prim('cyl', (0, 0, 0), (0.28, 0.28, 1.8), rot=(math.pi / 2, 0, 0), m=hm, vertices=8), 0.05))
        P.append(prim('cone', (0, 2.25, 0), (0.28, 0.28, 0.9), rot=(-math.pi / 2, 0, 0), m=hm, vertices=8))
        P.append(sub(prim('cube', (0, 0.9, 0.22), (0.16, 0.55, 0.1), m=gm)))
        ring = prim('torus', (0, -0.9, 0), (1, 1, 1), rot=(math.pi / 2, 0, 0), m=am,
                    major_radius=1.35, minor_radius=0.09, major_segments=64)
        ring.scale = (1, 1, 2.2)
        P.append(ring)
        P.append(prim('torus', (0, -0.9, 0), (1, 1, 1), rot=(math.pi / 2, 0, 0), m=lt,
                      major_radius=1.35, minor_radius=0.02, major_segments=64))
        for a in (0, math.pi / 2, math.pi, 3 * math.pi / 2):
            P.append(prim('cube', (math.cos(a) * 0.75, -0.9, math.sin(a) * 0.75), (0.6, 0.12, 0.03),
                          rot=(0, -a, 0), m=hm))
        P.append(prim('cyl', (0, -1.82, 0), (0.22, 0.22, 0.02), rot=(math.pi / 2, 0, 0), m=em))
    for p in P:
        bpy.ops.object.shade_smooth() if False else None
    return group(P, kind, loc, rot, scale)


def shard(loc, rot, scale=1.0, core=(1.0, 0.1, 0.6)):
    cm = mat("crys", (0.06, 0.03, 0.08), 0.3, 0.12)
    em = emissive("core", core, 9)
    P = []
    b = prim('ico', (0, 0, 0), (0.7, 1.2, 0.5), m=cm, subdivisions=1)
    P.append(b)
    P.append(prim('ico', (0, 0.2, 0), (0.26, 0.26, 0.26), m=em, subdivisions=2))
    for i in range(6):
        a = i * math.pi / 3 + 0.3
        d = Vector((math.cos(a), 0.15, math.sin(a)))
        c = prim('cone', d * 0.9, (0.12, 0.12, 0.9), m=cm, vertices=4)
        c.rotation_euler = d.to_track_quat('Z', 'Y').to_euler()
        P.append(c)
    P.append(prim('sphere', (0, 1.15, 0), (0.08, 0.08, 0.08), m=em))
    return group(P, "shard", loc, rot, scale)


def carrier(loc, rot, scale=1.0):
    cm = mat("carr", (0.09, 0.08, 0.11), 0.7, 0.35, panels=True)
    em = emissive("clt", (1.0, 0.15, 0.55), 6)
    P = [bevel(prim('cyl', (0, 0, 0), (2.2, 2.2, 9), rot=(math.pi / 2, 0, 0), m=cm, vertices=6), 0.2)]
    P.append(prim('cone', (0, 10.5, 0), (2.2, 2.2, 3), rot=(-math.pi / 2, 0, 0), m=cm, vertices=6))
    for s in (-1, 1):
        P.append(bevel(prim('cube', (s * 4, -2, 0), (2.2, 4.5, 0.4), rot=(0, 0, s * 0.25), m=cm), 0.15))
        for k in range(7):
            P.append(prim('cube', (s * 2.25, -6 + k * 2.1, 0.4), (0.04, 0.5, 0.06), m=em))
    P.append(prim('cyl', (0, -9.05, 0), (1.6, 1.6, 0.05), rot=(math.pi / 2, 0, 0), m=em))
    return group(P, "carrier", loc, rot, scale)


def bolt(a, b, col, r=0.05, strength=9):
    a, b = Vector(a), Vector(b)
    d = b - a
    o = prim('cyl', (a + b) / 2, (r, r, d.length / 2), m=emissive("bolt", col, strength), vertices=10)
    o.rotation_euler = d.to_track_quat('Z', 'Y').to_euler()
    return o


def flash(loc, size, col=(1.0, 0.35, 0.04), strength=4):
    o = prim('ico', loc, (size, size, size), m=emissive("fl", col, strength), subdivisions=3)
    d = o.modifiers.new("d", 'DISPLACE')
    t = bpy.data.textures.new("ct", 'CLOUDS'); t.noise_scale = 0.4
    d.texture = t; d.strength = size * 0.6
    return o


def debris(center, n, spread, size):
    m = mat("deb", (0.08, 0.07, 0.07), 0.5, 0.6)
    for i in range(n):
        p = Vector(center) + Vector((random.uniform(-1, 1), random.uniform(-1, 1), random.uniform(-1, 1))) * spread
        s = size * random.uniform(0.3, 1)
        prim('ico', p, (s, s * 0.6, s * 0.4), rot=(random.random() * 3, random.random() * 3, 0), m=m, subdivisions=1)


def trail(points, col=(0.9, 0.9, 1.0), r=0.04, strength=8):
    cu = bpy.data.curves.new("tr", 'CURVE'); cu.dimensions = '3D'
    cu.bevel_depth = r; cu.bevel_resolution = 2
    sp = cu.splines.new('BEZIER'); sp.bezier_points.add(len(points) - 1)
    for i, p in enumerate(points):
        bp = sp.bezier_points[i]; bp.co = p; bp.handle_left_type = bp.handle_right_type = 'AUTO'
        bp.radius = 0.2 + 0.8 * i / (len(points) - 1)
    o = bpy.data.objects.new("tr", cu); sc.collection.objects.link(o)
    o.data.materials.append(emissive("trm", col, strength))
    return o


def planet(loc, r, c1, c2, rim=(0.3, 0.6, 1.0)):
    m = bpy.data.materials.new("pl"); m.use_nodes = True
    nt = m.node_tree; b = nt.nodes["Principled BSDF"]
    n = nt.nodes.new("ShaderNodeTexNoise"); n.inputs["Scale"].default_value = 3; n.inputs["Detail"].default_value = 10
    w = nt.nodes.new("ShaderNodeTexWave"); w.inputs["Scale"].default_value = 1.2; w.inputs["Distortion"].default_value = 8
    w.wave_type = 'BANDS'; w.bands_direction = 'Z'
    nt.links.new(n.outputs["Fac"], w.inputs["Vector"])
    cr = nt.nodes.new("ShaderNodeValToRGB")
    cr.color_ramp.elements[0].color = (*c1, 1); cr.color_ramp.elements[1].color = (*c2, 1)
    nt.links.new(w.outputs["Fac"], cr.inputs[0]); nt.links.new(cr.outputs[0], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.8
    lw = nt.nodes.new("ShaderNodeLayerWeight"); lw.inputs["Blend"].default_value = 0.15
    nt.links.new(lw.outputs["Fresnel"], b.inputs["Emission Strength"])
    b.inputs["Emission Color"].default_value = (*rim, 1)
    o = prim('sphere', loc, (r, r, r), m=m, segments=96, ring_count=48)
    bpy.ops.object.shade_smooth()
    return o


def sun(rot, energy=3.0, col=(1.0, 0.92, 0.82)):
    l = bpy.data.lights.new("sun", 'SUN'); l.energy = energy; l.color = col; l.angle = 0.05
    o = bpy.data.objects.new("sun", l); sc.collection.objects.link(o); o.rotation_euler = rot


def point(loc, col, energy):
    l = bpy.data.lights.new("pt", 'POINT'); l.energy = energy; l.color = col; l.shadow_soft_size = 0.5
    o = bpy.data.objects.new("pt", l); sc.collection.objects.link(o); o.location = loc


def camera(loc, look, lens=32):
    c = bpy.data.cameras.new("cam"); c.lens = lens; c.clip_end = 3000
    o = bpy.data.objects.new("cam", c); sc.collection.objects.link(o)
    o.location = loc
    o.rotation_euler = (Vector(look) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler()
    sc.camera = o


def speedlines(n, box_min, box_max, length, col=(0.6, 0.8, 1.0)):
    m = emissive("sl", col, 1.2)
    for i in range(n):
        p = Vector([random.uniform(a, b) for a, b in zip(box_min, box_max)])
        o = prim('cyl', p, (0.012, 0.012, length * random.uniform(0.5, 1)), rot=(math.pi / 2, 0, 0), m=m, vertices=6)


def smooth_all():
    for o in sc.objects:
        if o.type == 'MESH':
            for p in o.data.polygons:
                p.use_smooth = False


GOLD = (1.0, 0.5, 0.05)
PINK = (1.0, 0.12, 0.55)

if shot == 'battle':
    world()
    sun((0.9, 0.2, 0.6), 3.5)
    planet((-300, 800, 230), 85, (0.03, 0.08, 0.2), (0.3, 0.45, 0.6), rim=(0.25, 0.55, 1.0))
    me = ship('saqr', (0, 0, 0), (0.05, -0.18, 0.04))
    camera((1.0, -8.6, 2.0), (0.0, 14, 1.2), lens=30)
    # twin laser bolts from wingtip cannons
    for s in (-1, 1):
        for k in range(3):
            y0 = 4 + k * 6
            bolt((s * 2.1, y0, -0.3 + s * 0.4), (s * 1.6, y0 + 3.0, -0.2 + s * 0.4 + 0.1), GOLD, 0.06, 5)
    enemies = [((-6, 34, 3), 2.0), ((7, 40, -2), 2.2), ((2, 55, 6), 2.0), ((-12, 60, -4), 2.0), ((11, 24, 4), 1.6)]
    for (p, s) in enemies:
        shard(p, (random.uniform(-.4, .4), 0, math.pi + random.uniform(-.5, .5)), s)
    flash((3.0, 30, 1.5), 1.4)
    debris((3.0, 30, 1.5), 14, 2.5, 0.25)
    for (a, b) in [((-6, 32, 3), (-4, 24, 2.2)), ((7, 38, -2), (5.8, 31, -1.4))]:
        bolt(a, b, PINK, 0.06)
    carrier((40, 160, 18), (0.05, 0.1, math.pi + 0.5), 2.2)
    speedlines(30, (-14, 2, -7), (14, 40, 9), 1.4)
elif shot == 'missiles':
    world(neb_b=(0.08, 0.015, 0.04), neb_c=(0.01, 0.02, 0.06))
    sun((0.6, -0.3, -0.8), 3.0)
    planet((-380, 900, 260), 110, (0.35, 0.12, 0.05), (0.8, 0.45, 0.2), rim=(1.0, 0.5, 0.2))
    me = ship('raad', (1.0, 0, 0), (0.06, 0.22, 0.0))
    sh = prim('sphere', (1.0, -0.1, 0), (3.3, 3.0, 2.0), m=shield_mat("sh", (0.3, 0.8, 1.0)), segments=64, ring_count=32)
    bpy.ops.object.shade_smooth()
    camera((-2.6, -13.5, 3.4), (1.5, 14, 1.8), lens=30)
    carrier((30, 150, 14), (0.1, 0.2, math.pi - 0.6), 2.4)
    targets = [(-7, 34, 6), (5, 40, 7), (12, 30, 1), (-2, 46, 0)]
    for t in targets:
        shard(t, (0.2, 0, math.pi + random.uniform(-.5, .5)), 1.9)
    for i, t in enumerate(targets):
        start = Vector((1.0 + (i - 1.5) * 0.9, 2.5, -0.3))
        d = Vector(t) - start
        mid = start + d * 0.35 + Vector(((i - 1.5) * 3.0, 0, 2.5 - (i % 2) * 4))
        tip = start + d * 0.78
        trail([start, mid, tip], (0.85, 0.9, 1.0), 0.05, 2.5)
        prim('ico', tip, (0.22, 0.22, 0.22), m=emissive("mh", (1.0, 0.6, 0.2), 10), subdivisions=2)
    for p in [(3.2, 2.0, 0.8), (-1.0, 2.2, 0.6)]:
        flash(p, 0.3, PINK, 5)
        bolt(p, (p[0] + 3, p[1] + 14, p[2] + 2), PINK, 0.05)
    flash((12, 30, 1), 1.6)
    debris((12, 30, 1), 12, 2.0, 0.25)
elif shot == 'nova':
    world()
    sun((0.9, 0.2, 0.6), 2.5)
    planet((-520, 900, 330), 110, (0.08, 0.2, 0.15), (0.4, 0.6, 0.5), rim=(0.3, 1.0, 0.7))
    me = ship('noor', (0, 0, 0), (0.08, -0.25, 0))
    camera((1.6, -11, 2.8), (0, 14, 2.2), lens=28)
    c = Vector((0, 22, 2))
    prim('torus', c, (1, 1, 1), rot=(math.pi / 2, 0, 0), m=emissive("nv", (0.35, 0.75, 1.0), 6),
         major_radius=13, minor_radius=0.35, major_segments=160)
    prim('torus', c, (1, 1, 1), rot=(math.pi / 2, 0, 0), m=emissive("nv2", (1.0, 0.6, 0.15), 4),
         major_radius=9.5, minor_radius=0.12, major_segments=160)
    prim('cyl', c, (13, 13, 0.01), rot=(math.pi / 2, 0, 0), m=shield_mat("nd", (0.25, 0.5, 1.0)), vertices=128)
    for i in range(10):
        a = i * 2 * math.pi / 10 + 0.2
        p = (math.cos(a) * 13, 24 + random.uniform(-2, 4), 2 + math.sin(a) * 9)
        flash(p, random.uniform(0.9, 1.5))
        debris(p, 6, 1.8, 0.22)
    for i in range(4):
        a = i * math.pi / 2 + 0.7
        shard((math.cos(a) * 19, 40, 2 + math.sin(a) * 12), (0, 0, math.pi), 1.8)
    bolt((0, 2.5, 0), c, (0.4, 0.8, 1.0), 0.14, 6)
elif shot == 'hangar':
    world(star=0.6)
    sun((0.8, 0.0, 0.5), 2.0)
    floor = prim('cyl', (0, 0, -1.4), (14, 14, 0.1), m=mat("fl", (0.04, 0.05, 0.08), 0.8, 0.25), vertices=64)
    for i, (k, x) in enumerate([('noor', -6.4), ('saqr', 0), ('raad', 6.4)]):
        pad = prim('cyl', (x, 0, -1.25), (2.6, 2.6, 0.08), m=mat("pad", (0.08, 0.1, 0.14), 0.8, 0.3), vertices=64)
        prim('torus', (x, 0, -1.15), (1, 1, 1), m=emissive("pr", GOLD if k == 'saqr' else (0.3, 0.6, 1.0), 12),
             major_radius=2.6, minor_radius=0.04, major_segments=96)
        s = ship(k, (x, 0, 0.1), (0.12, 0, math.pi + (0.55 if x < 0 else (-0.55 if x > 0 else 0.5))), 1.15 if k != 'raad' else 1.0)
    point((0, -4, 6), (1, 0.9, 0.8), 800)
    point((-7, -3, 2), (0.4, 0.6, 1.0), 300)
    point((7, -3, 2), (0.4, 0.6, 1.0), 300)
    camera((0, -18.5, 4.8), (0, 0, 0.3), lens=33)

bpy.ops.object.select_all(action='DESELECT')
sc.render.filepath = out
bpy.ops.render.render(write_still=True)
print("done", out)
