"""Renders the chrome artwork with Blender's Cycles engine.
Run with the bpy module installed:  python render.py <outdir> <scene> [scale] [samples]
Scenes: hero logo hub knob bigknob blades jack"""
import bpy, math, sys, random, os
from mathutils import Vector
out, which = sys.argv[1], sys.argv[2]
scale = float(sys.argv[3]) if len(sys.argv) > 3 else 1.0
samples = int(sys.argv[4]) if len(sys.argv) > 4 else 64
FONT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'Orbitron-Black.ttf')
bpy.ops.wm.read_factory_settings(use_empty=True)
S = bpy.context.scene
S.render.engine = 'CYCLES'; S.cycles.device = 'CPU'; S.cycles.samples = samples; S.cycles.use_denoising = True
S.cycles.max_bounces = 8; S.cycles.glossy_bounces = 6
S.view_settings.view_transform = 'Standard'; S.view_settings.look = 'None'
random.seed(4)

# ---- materials ------------------------------------------------------------
def material(name, colour, metal=1.0, rough=0.05, holes=0.0, brushed=0.0, emit=None, scratch=0.0, radial=False):
    m = bpy.data.materials.new(name); m.use_nodes = True
    n, l = m.node_tree.nodes, m.node_tree.links
    b = n['Principled BSDF'] if 'Principled BSDF' in n else [x for x in n if x.type == 'BSDF_PRINCIPLED'][0]
    b.inputs['Base Color'].default_value = (*colour, 1); b.inputs['Metallic'].default_value = metal; b.inputs['Roughness'].default_value = rough
    if emit: b.inputs['Emission Color'].default_value = (*emit[:3], 1); b.inputs['Emission Strength'].default_value = emit[3]
    co = n.new('ShaderNodeTexCoord')
    def math_(op, a, c=None):
        x = n.new('ShaderNodeMath'); x.operation = op
        for i, v in enumerate((a, c)):
            if v is None: continue
            if isinstance(v, (int, float)): x.inputs[i].default_value = v
            else: l.new(v, x.inputs[i])
        return x.outputs[0]
    if brushed or scratch:
        t = n.new('ShaderNodeTexNoise'); mp = n.new('ShaderNodeMapping'); l.new(co.outputs['Object'], mp.inputs[0])
        mp.inputs['Scale'].default_value = (1.5, 120, 120) if brushed else (30, 2.0, 30); mp.inputs['Rotation'].default_value = (0, 0, 0 if brushed else .7)
        l.new(mp.outputs[0], t.inputs['Vector']); t.inputs['Scale'].default_value = 3; t.inputs['Detail'].default_value = 6
        bp = n.new('ShaderNodeBump'); bp.inputs['Strength'].default_value = brushed or scratch; bp.inputs['Distance'].default_value = .01
        l.new(t.outputs[0], bp.inputs['Height']); l.new(bp.outputs[0], b.inputs['Normal'])
    if radial: b.inputs['Anisotropic'].default_value = .92; tg = n.new('ShaderNodeTangent'); tg.direction_type = 'RADIAL'; tg.axis = 'Z'; l.new(tg.outputs[0], b.inputs['Tangent'])
    if holes:                                        # hexagonal perforation
        sp = n.new('ShaderNodeSeparateXYZ'); l.new(co.outputs['Object'], sp.inputs[0])
        def cell(ox, oy):
            x = math_('SUBTRACT', math_('FRACT', math_('ADD', math_('MULTIPLY', sp.outputs[0], holes), ox)), .5)
            y = math_('MULTIPLY', math_('SUBTRACT', math_('FRACT', math_('ADD', math_('MULTIPLY', sp.outputs[1], holes / 1.732), oy)), .5), 1.732)
            return math_('SQRT', math_('ADD', math_('MULTIPLY', x, x), math_('MULTIPLY', y, y)))
        d = math_('MINIMUM', cell(0, 0), cell(.5, .5))
        r = n.new('ShaderNodeMapRange'); l.new(d, r.inputs[0]); r.inputs[1].default_value = .26; r.inputs[2].default_value = .36
        bp = n.new('ShaderNodeBump'); bp.inputs['Strength'].default_value = 1; bp.inputs['Distance'].default_value = .03
        l.new(r.outputs[0], bp.inputs['Height']); l.new(bp.outputs[0], b.inputs['Normal'])
        mx = n.new('ShaderNodeMix'); mx.data_type = 'RGBA'; l.new(r.outputs[0], mx.inputs[0]); mx.inputs[6].default_value = (.002, .004, .01, 1); mx.inputs[7].default_value = (*colour, 1)
        l.new(mx.outputs[2], b.inputs['Base Color'])
    return m
chrome  = material('chrome', (.86, .90, .96), rough=.035)
satin   = material('satin', (.55, .60, .68), rough=.24, brushed=.25)
gun     = material('gun', (.10, .12, .16), rough=.28, scratch=.15)
black   = material('black', (.012, .014, .02), metal=.3, rough=.35)
perf    = material('perf', (.62, .68, .78), rough=.16, holes=9)
cobalt  = material('cobalt', (.02, .09, .75), rough=.12)

# ---- light: a studio of hard strips, which is what makes chrome read as chrome
def world(stops, strength=1.0):
    w = bpy.data.worlds.new('w'); S.world = w; w.use_nodes = True; n, l = w.node_tree.nodes, w.node_tree.links
    bg = [x for x in n if x.type == 'BACKGROUND'][0]; co = n.new('ShaderNodeTexCoord'); sp = n.new('ShaderNodeSeparateXYZ'); r = n.new('ShaderNodeValToRGB'); m = n.new('ShaderNodeMapRange')
    m.inputs[1].default_value = -1; m.inputs[2].default_value = 1
    l.new(co.outputs['Generated'], sp.inputs[0]); l.new(sp.outputs[WORLD_AXIS], m.inputs[0]); l.new(m.outputs[0], r.inputs[0]); l.new(r.outputs[0], bg.inputs[0]); bg.inputs[1].default_value = strength
    e = r.color_ramp.elements
    while len(e) > 1: e.remove(e[-1])
    e[0].position, e[0].color = stops[0][0], (*stops[0][1], 1)
    for p, c in stops[1:]: x = e.new(p); x.color = (*c, 1)
WORLD_AXIS = 1
STUDIO = [(0, (.0, .003, .012)), (.30, (.015, .04, .14)), (.44, (.14, .34, .74)), (.485, (.88, .96, 1.)), (.50, (.0, .003, .01)), (.62, (.03, .06, .16)), (.74, (.62, .76, .95)), (.80, (1, 1, 1)), (.86, (.13, .20, .38)), (1, (.03, .05, .11))]
# Parts seen straight on reflect the middle of the ramp, so this one puts bright silver there.
FRONT = [(0, (.0, .003, .012)), (.22, (.02, .05, .16)), (.34, (.22, .34, .62)), (.40, (.92, .97, 1.)), (.43, (.03, .05, .10)), (.47, (.20, .26, .36)), (.51, (.52, .60, .72)), (.55, (.95, .98, 1.)), (.58, (.05, .08, .15)), (.70, (.10, .17, .36)), (.80, (.85, .93, 1.)), (.86, (.12, .18, .32)), (1, (.02, .03, .07))]
def strip(loc, size, colour, power, target=(0, 0, 0)):
    d = bpy.data.lights.new('a', 'AREA'); d.shape = 'RECTANGLE'; d.size, d.size_y = size; d.energy = power; d.color = colour
    o = bpy.data.objects.new('a', d); S.collection.objects.link(o); o.location = loc
    o.rotation_euler = (Vector(target) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler(); return o
def camera(loc, target=(0, 0, 0), ortho=None, lens=35, roll=0, dof=None):
    c = bpy.data.cameras.new('c'); o = bpy.data.objects.new('c', c); S.collection.objects.link(o); S.camera = o; o.location = loc
    q = (Vector(target) - Vector(loc)).to_track_quat('-Z', 'Y'); o.rotation_euler = q.to_euler(); o.rotation_euler.rotate_axis('Z', roll)
    if ortho: c.type = 'ORTHO'; c.ortho_scale = ortho
    else: c.lens = lens
    if dof: c.dof.use_dof = True; c.dof.focus_distance = dof[0]; c.dof.aperture_fstop = dof[1]

# ---- geometry -------------------------------------------------------------
def mesh(name, v, f, mat, smooth=False, bevel=0.0):
    m = bpy.data.meshes.new(name); m.from_pydata(v, [], f); m.update(); o = bpy.data.objects.new(name, m); S.collection.objects.link(o); m.materials.append(mat)
    if smooth:
        for p in m.polygons: p.use_smooth = True
    if bevel: b = o.modifiers.new('b', 'BEVEL'); b.width = bevel; b.segments = 3; b.limit_method = 'ANGLE'
    return o
def blade(points, widths, height, mat, side=.35, drop=.03, twist=0.0):
    """A sword-like strip with one sharp off-centre ridge."""
    v, n = [], len(points)
    for i, (x, y) in enumerate(points):
        a, b = points[max(0, i - 1)], points[min(n - 1, i + 1)]; t = Vector((b[0] - a[0], b[1] - a[1])).normalized(); p = Vector((-t.y, t.x)); w = widths[i]
        L, R, M = Vector((x, y)) + p * w, Vector((x, y)) - p * w, Vector((x, y)) + p * w * (side * 2 - 1) * -1
        lift = twist * i / n
        v += [(L.x, L.y, lift), (M.x, M.y, height * min(1, w / max(widths)) + lift), (R.x, R.y, -drop), (L.x, L.y, -.08), (R.x, R.y, -.08)]
    f = []
    for i in range(n - 1):
        k, j = i * 5, i * 5 + 5
        f += [(k, k + 1, j + 1, j), (k + 1, k + 2, j + 2, j + 1), (k + 3, k, j, j + 3), (k + 2, k + 4, j + 4, j + 2)]
    o = mesh('blade', v, [tuple(reversed(q)) for q in f], mat)
    for p in o.data.polygons: p.use_smooth = True
    e = o.modifiers.new('e', 'EDGE_SPLIT'); e.split_angle = math.radians(16); return o
def lathe(profile, mat, segments=160, smooth=True, teeth=None):
    v, f, n = [], [], len(profile)
    for s in range(segments):
        a = 2 * math.pi * s / segments
        for k, (r, z) in enumerate(profile):
            q = r * (1 + (teeth[1] * (1 if (s * teeth[0] // segments) % 2 else 0) if teeth and k in teeth[2] else 0)); v.append((q * math.cos(a), q * math.sin(a), z))
    for s in range(segments):
        for k in range(n - 1): a, b = s * n + k, ((s + 1) % segments) * n + k; f.append((a, b, b + 1, a + 1))
    o = mesh('lathe', v, f, mat, smooth)
    if smooth: e = o.modifiers.new('e', 'EDGE_SPLIT'); e.split_angle = math.radians(28)
    return o
def bolt(x, y, z, r, mat=None):
    v = [(x + r * math.cos(k * math.pi / 3 + .3) , y + r * math.sin(k * math.pi / 3 + .3), z) for k in range(6)]; v += [(a, b, z + r * .7) for a, b, _ in v]
    return mesh('bolt', v, [(5, 4, 3, 2, 1, 0), (6, 7, 8, 9, 10, 11)] + [(k, (k + 1) % 6, (k + 1) % 6 + 6, k + 6) for k in range(6)], mat or chrome, bevel=r * .16)
def sickle(cx, cy, r, a0, a1, w, n=70, squash=1.0, grow=0.0):
    P, W = [], []
    for i in range(n):
        t = i / (n - 1); a = a0 + (a1 - a0) * t; q = r * (1 + grow * t); P.append((cx + q * math.cos(a), cy + q * squash * math.sin(a))); W.append(w * max(.002, math.sin(math.pi * t ** .62)) ** .8)
    return P, W
def render(name, w, h, alpha=False, jpg=False):
    S.render.resolution_x, S.render.resolution_y = int(w * scale), int(h * scale); S.render.film_transparent = alpha
    S.render.image_settings.file_format = 'PNG'; S.render.image_settings.color_mode = 'RGBA' if alpha else 'RGB'; S.render.filepath = os.path.join(out, name + '.png'); bpy.ops.render.render(write_still=True)

# ---- scenes ---------------------------------------------------------------
if which == 'hero':
    WORLD_AXIS = 2; world(STUDIO, .75)
    perf2 = material('perf2', (.62, .68, .78), rough=.14, holes=13)
    N = 9
    for i in range(N):
        a = 2 * math.pi * i / N
        P = [((.55 + 3.4 * t) * math.cos(a + .62 * t ** 1.25), (.55 + 3.4 * t) * math.sin(a + .62 * t ** 1.25)) for t in [k / 60 for k in range(61)]]
        W = [.05 + .34 * (k / 60) ** .7 for k in range(61)]
        blade(P, W, .42, chrome, side=.25, twist=.5).location.z = .25
        b = a + math.pi / N                                       # perforated plate and dark rib between blades
        P = [((.8 + 3.1 * t) * math.cos(b + .62 * t ** 1.25), (.8 + 3.1 * t) * math.sin(b + .62 * t ** 1.25)) for t in [k / 40 for k in range(41)]]
        o = blade(P, [.10 + .62 * (k / 40) for k in range(41)], .10, perf2, side=.5); o.location.z = -.12
        P = [((1.0 + 2.5 * t) * math.cos(b + .05 + .62 * t ** 1.25), (1.0 + 2.5 * t) * math.sin(b + .05 + .62 * t ** 1.25)) for t in [k / 40 for k in range(41)]]
        blade(P, [.035 + .05 * (k / 40) for k in range(41)], .09, gun, side=.5).location.z = .08
        for r in (1.25, 2.0, 2.75): t = (r - .8) / 3.1; bolt(r * math.cos(b - .10 + .62 * t ** 1.25), r * math.sin(b - .10 + .62 * t ** 1.25), .0, .045 + .01 * r)
    lathe([(3.55, -.2), (3.55, .30), (3.62, .40), (3.95, .40), (4.02, .30), (4.02, -.2)], chrome); lathe([(4.1, .1), (4.1, .62), (4.25, .74), (4.7, .74), (4.85, .6), (4.85, -.2)], satin)
    lathe([(4.95, 0), (4.95, .9), (6.8, 1.6)], perf2)
    lathe([(.62, -.1), (.62, .34), (.68, .42), (.86, .42), (.94, .3), (.94, -.1)], chrome); lathe([(.99, .0), (.99, .22), (1.05, .28), (1.12, .22), (1.12, 0)], cobalt)
    for k in range(36): a = k * math.pi / 18; bolt(4.47 * math.cos(a), 4.47 * math.sin(a), .72, .06)
    bpy.ops.mesh.primitive_uv_sphere_add(radius=.50, segments=64, ring_count=32, location=(0, 0, .12)); bpy.context.object.data.materials.append(material('core', (0, 0, 0), emit=(.45, .78, 1., 26)))
    bpy.ops.mesh.primitive_plane_add(size=30, location=(0, 0, -.5)); bpy.context.object.data.materials.append(black)
    d = bpy.data.lights.new('p', 'POINT'); d.energy = 420; d.color = (.35, .68, 1); d.shadow_soft_size = .4; o = bpy.data.objects.new('p', d); o.location = (0, 0, 1.0); S.collection.objects.link(o)
    strip((-5, 5, 5), (1.0, 9), (.75, .88, 1), 900); strip((6, 2, 4), (.5, 8), (.15, .35, 1), 900); strip((1, -7, 3), (8, .4), (1, 1, 1), 420)
    camera((-1.25, -3.5, 5.0), (.10, .12, 0), lens=30, roll=.30, dof=(5.9, 1.1)); render('hero', 1240, 812)
elif which == 'logo':
    WORLD_AXIS = 1; world(FRONT, 1.1)
    c = bpy.data.curves.new('t', 'FONT'); c.font = bpy.data.fonts.load(FONT); c.body = 'HYPERTRANCE'; c.align_x = 'CENTER'; c.align_y = 'CENTER'; c.extrude = .10; c.bevel_depth = .022; c.bevel_resolution = 0; c.shear = .12; c.space_character = 1.09; c.resolution_u = 8
    t = bpy.data.objects.new('t', c); S.collection.objects.link(t); m = material('type', (.88, .92, .97), rough=.03); c.materials.append(m)
    n, l = m.node_tree.nodes, m.node_tree.links                   # painted horizon on the flat faces, real reflections on the bevels
    geo = n.new('ShaderNodeNewGeometry'); a = n.new('ShaderNodeSeparateXYZ'); l.new(geo.outputs['Normal'], a.inputs[0]); gt = n.new('ShaderNodeMath'); gt.operation = 'GREATER_THAN'; gt.inputs[1].default_value = .97; l.new(a.outputs[2], gt.inputs[0])
    p = n.new('ShaderNodeSeparateXYZ'); l.new(geo.outputs['Position'], p.inputs[0]); mr = n.new('ShaderNodeMapRange'); mr.inputs[1].default_value = -.36; mr.inputs[2].default_value = .36; l.new(p.outputs[1], mr.inputs[0])
    ra = n.new('ShaderNodeValToRGB'); l.new(mr.outputs[0], ra.inputs[0]); e = ra.color_ramp.elements; e[0].color = (.80, .92, 1, 1); e[1].color = (.42, .60, .86, 1)
    for q, col in ((.22, (.30, .55, 1)), (.42, (.02, .10, .55)), (.485, (.003, .012, .09)), (.50, (1, 1, 1)), (.75, (.80, .91, 1))): x = e.new(q); x.color = (*col, 1)
    em = n.new('ShaderNodeEmission'); l.new(ra.outputs[0], em.inputs[0]); mix = n.new('ShaderNodeMixShader'); l.new(gt.outputs[0], mix.inputs[0]); o_ = [x for x in n if x.type == 'OUTPUT_MATERIAL'][0]
    l.new([x for x in n if x.type == 'BSDF_PRINCIPLED'][0].outputs[0], mix.inputs[1]); l.new(em.outputs[0], mix.inputs[2]); l.new(mix.outputs[0], o_.inputs[0])
    strip((-3, 3, 4), (6, .5), (1, 1, 1), 220); strip((3, -3, 3), (6, .4), (.2, .45, 1), 260)
    camera((0, 0, 10), ortho=8.72); render('logo', 1200, 170, alpha=True)
elif which == 'hub':                                             # 1 unit = 100 interface pixels
    WORLD_AXIS = 0; world(FRONT, .8)
    bpy.ops.mesh.primitive_plane_add(size=5, location=(0, 0, -.12)); bpy.context.object.data.materials.append(material('perfd', (.055, .065, .09), rough=.3, holes=13))
    lathe([(1.50, -.1), (1.50, .10), (1.525, .14), (1.63, .14), (1.655, .10), (1.655, -.1)], chrome, 220); lathe([(.86, .0), (1.49, .0)], material('well', (.035, .042, .058), rough=.3, scratch=.12))
    lathe([(1.40, 0), (1.40, .03), (1.415, .045), (1.43, .03), (1.43, 0)], cobalt, 220)
    lathe([(.77, -.1), (.77, .09), (.79, .12), (.835, .12), (.86, .09), (.86, -.1)], chrome, 220); lathe([(0, -.02), (.77, -.02)], black)
    for k in range(60): a = k * math.pi / 30; bolt(1.577 * math.cos(a), 1.577 * math.sin(a), .13, .016 if k % 5 else .032)
    for s in (1, -1):
        for d in (38.5, 73, 107, 141.5):
            a = math.radians(d) * s; bend = .13 * s
            P = [((.84 + .67 * t) * math.cos(a + bend * (t - .5)), (.84 + .67 * t) * math.sin(a + bend * (t - .5))) for t in [k / 30 for k in range(31)]]
            blade(P, [.012 + .05 * (k / 30) ** 1.3 for k in range(31)], .10, chrome, side=.3)
        x = 0 if s > 0 else math.pi
        P = [((.84 + .72 * t) * math.cos(x), (.84 + .72 * t) * math.sin(x)) for t in [k / 30 for k in range(31)]]; blade(P, [.03 + .055 * (k / 30) for k in range(31)], .12, chrome, side=.5)
        for sx in (1, -1): bolt(sx * 1.55, s * 1.47, -.1, .055); 
    strip((-2, 2.5, 3), (.8, 5), (.85, .93, 1), 90); strip((3, -1, 2.4), (.4, 5), (.25, .45, 1), 60); strip((0, 3, 4), (4, .5), (1, 1, 1), 50)
    camera((0, 0, 8), ortho=3.40); render('hub', 340, 316)
elif which in ('knob', 'bigknob'):
    WORLD_AXIS = 1; world(FRONT, .8); big = which == 'bigknob'
    top = material('spun', (.80, .82, .86), rough=.24, radial=True); rubber = material('rubber', (.018, .02, .028), metal=.2, rough=.42)
    lathe([(1.0, -.2), (1.0, .0), (.97, .05), (.90, .05)], chrome); T = 44 if big else 30
    lathe([(.93, .0), (.90, .55), (.86, .62), (.80, .64)], rubber if not big else gun, T * 8, True, (T * 2, -.045, (0, 1, 2)))
    lathe([(.80, .60), (.79, .68), (.755, .73), (.70, .73)], chrome); lathe([(.70, .73), (.68, .70), (.30, .66), (0, .655)], top)
    if big: lathe([(.40, .64), (.40, .70), (.37, .73), (.34, .70), (.34, .60)], chrome)
    strip((-1.5, 3, 3.2), (2.2, .7), (1, 1, 1), 95); strip((2.5, -2.5, 3), (3, .5), (.45, .62, 1), 70); strip((-3, -1, 2.5), (.4, 3), (.6, .8, 1), 40)
    camera((0, 0, 8), ortho=2.06); render(which, 256, 256, alpha=True)
elif which == 'blades':                                          # corner ornament, mirrored in the interface
    WORLD_AXIS = 1; world(FRONT, 1.25)
    for (c, w, h) in (((0, 0, 2.3, math.radians(172), math.radians(64)), .20, .20), ((.25, -.35, 2.05, math.radians(196), math.radians(92)), .12, .13), ((.1, .1, 2.62, math.radians(150), math.radians(88)), .07, .08), ((-.2, -.5, 1.5, math.radians(185), math.radians(118)), .07, .08)):
        blade(*sickle(*c, w, squash=.62), h, chrome, side=.32).location.z = w
    strip((-3, 3, 4), (6, .5), (1, 1, 1), 240); strip((3, -3, 3), (6, .4), (.15, .38, 1), 300)
    camera((-.80, .55, 10), (-.80, .55, 0), ortho=4.1); render('blades', 440, 300, alpha=True)
elif which == 'jack':                                            # patch socket: hex nut, chrome ring, dark hole
    WORLD_AXIS = 1; world(FRONT, .85)
    v = [(1.0 * math.cos(k * math.pi / 3 + .26), 1.0 * math.sin(k * math.pi / 3 + .26), z) for z in (-.15, .16) for k in range(6)]
    mesh('nut', v, [(5, 4, 3, 2, 1, 0), (6, 7, 8, 9, 10, 11)] + [(k, (k + 1) % 6, (k + 1) % 6 + 6, k + 6) for k in range(6)], satin, bevel=.05)
    lathe([(.84, .16), (.82, .24), (.78, .26), (.74, .20)], gun); lathe([(.74, .12), (.74, .34), (.69, .42), (.58, .42), (.52, .36), (.50, .20)], chrome, 160)
    hole = material('hole', (.0, .0, .0), metal=0, rough=1); [x for x in hole.node_tree.nodes if x.type == 'BSDF_PRINCIPLED'][0].inputs['Specular IOR Level'].default_value = 0
    lathe([(.52, .36), (.50, .18), (.0, .18)], hole); lathe([(.34, .185), (.315, .21), (.29, .185)], gun)
    strip((-1.5, 3, 3.2), (2.2, .7), (1, 1, 1), 95); strip((2.5, -2.5, 3), (3, .5), (.35, .55, 1), 70)
    camera((0, 0, 8), ortho=2.1); render('jack', 160, 160, alpha=True)
