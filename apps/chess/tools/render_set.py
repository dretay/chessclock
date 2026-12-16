"""Build the clock's little Staunton set and photograph it under area lights.
Run with Blender in background mode. See README.md for the bake commands.
Coordinates are in display pixels. The common foot sits just below centre.
"""
import bpy
import math
import os
from math import pi, sin, cos
from mathutils import Vector

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.engine = 'CYCLES'
scene.cycles.samples = int(os.getenv('CHESS_SAMPLES', '48'))
scene.cycles.max_bounces = 5
scene.cycles.use_denoising = True
scene.render.use_persistent_data = True
scene.render.film_transparent = True
scene.render.resolution_x = scene.render.resolution_y = int(os.getenv('CHESS_RES', '240'))
scene.render.resolution_percentage = 100
scene.render.image_settings.color_mode = 'RGBA'
scene.view_settings.view_transform = 'AgX'
scene.view_settings.look = 'AgX - Medium High Contrast'

scene.world = bpy.data.worlds.new('Studio')
scene.world.color = (.13,.15,.19)
bpy.ops.object.camera_add()
cam = scene.camera = bpy.context.object
cam.data.type = 'ORTHO'
cam.data.ortho_scale = 60
elevation = math.radians(19)
cam.rotation_euler = (pi/2 - elevation, 0, 0)
cam.location = (0, -170*cos(elevation), 170*sin(elevation)+21.7)

def light(name, xyz, width, height, power, rgb):
    bpy.ops.object.light_add(type='AREA', location=xyz)
    obj = bpy.context.object
    obj.name = name
    obj.rotation_euler = (Vector((0,0,19))-obj.location).to_track_quat('-Z','Y').to_euler()
    obj.data.shape = 'RECTANGLE'
    obj.data.size, obj.data.size_y = width, height
    obj.data.energy, obj.data.color = power, rgb

light('Window', (-54,-55,93), 49,63, 122000, (1,.90,.76))
light('Softbox', (58,-39,40), 15,63, 24500, (.79,.88,1))
light('Rim', (30,35,70), 52,23, 123000, (1,.83,.56))
light('Strip', (-48,7,40), 9,57, 32000, (.76,.88,1))

def finish(name, base, roughness, metal=0, timber=False):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nodes, link = mat.node_tree.nodes, mat.node_tree.links.new
    bsdf = nodes.get('Principled BSDF')
    bsdf.inputs['Base Color'].default_value = (*base,1)
    bsdf.inputs['Metallic'].default_value = metal
    bsdf.inputs['Roughness'].default_value = roughness
    if timber:
        bsdf.inputs['Coat Weight'].default_value = .24
        bsdf.inputs['Coat Roughness'].default_value = .21
        space = nodes.new('ShaderNodeTexCoord')
        stretch = nodes.new('ShaderNodeVectorMath')
        stretch.operation = 'MULTIPLY'
        stretch.inputs[1].default_value = (.93,1.1,.102)
        link(space.outputs['Object'], stretch.inputs[0])
        n = nodes.new('ShaderNodeTexNoise')
        n.inputs['Scale'].default_value = 1.22
        n.inputs['Detail'].default_value = 3
        link(stretch.outputs[0], n.inputs[0])
        ramp = nodes.new('ShaderNodeValToRGB')
        for i, gain in enumerate((.66,1.22)):
            ramp.color_ramp.elements[i].color = tuple(v*gain for v in base)+(1,)
        link(n.outputs['Fac'], ramp.inputs[0])
        link(ramp.outputs[0], bsdf.inputs['Base Color'])
    return mat

ivory = finish('Boxwood', (.86,.68,.43), .29, timber=True)
ebony = finish('Ebonised wood', (.018,.012,.009), .245, timber=True)
brass = finish('Brass', (.84,.45,.125), .255,.88)
dark = finish('Recess', (.006,.003,.002), .42)
bpy.ops.mesh.primitive_plane_add(size=1000)
floor = bpy.context.object
floor.data.materials.append(finish('Bounce',(.125,.067,.035),.5))
floor.visible_camera = False

def mesh(name, verts, faces, mat, smooth=True):
    data = bpy.data.meshes.new(name)
    data.from_pydata(verts, [], faces)
    data.update()
    ob = bpy.data.objects.new(name, data)
    bpy.context.collection.objects.link(ob)
    ob.data.materials.append(mat)
    for p in data.polygons:
        p.use_smooth = smooth
    return ob

def bevel(ob, width):
    mod = ob.modifiers.new('Eased edge', 'BEVEL')
    mod.width, mod.segments = width, 3
    mod.harden_normals = True
    return ob

def lathe(profile, mat, name='Turned', teeth=0):
    n = 120
    verts, faces = [], []
    for j,(z,r) in enumerate(profile):
        for i in range(n):
            a = 2*pi*i/n
            height = z + (2.8*cos(teeth*a) if teeth and j in (len(profile)-2,len(profile)-3) else 0)
            verts.append((r*cos(a),r*sin(a),height))
            if j:
                b = (j-1)*n
                k = (i+1)%n
                faces.append((b+i,b+k,b+k+n,b+i+n))
    faces.append(tuple(reversed(range(n))))
    faces.append(tuple(range(len(verts)-n,len(verts))))
    return mesh(name,verts,faces,mat)

def sphere(loc, radii, mat):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=44,ring_count=28,location=loc)
    ob = bpy.context.object
    ob.scale = radii
    ob.data.materials.append(mat)
    for face in ob.data.polygons: face.use_smooth=True
    return ob

def box(loc, dims, mat, radius=.3):
    bpy.ops.mesh.primitive_cube_add(size=1,location=loc)
    ob = bpy.context.object
    ob.dimensions = dims
    bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
    ob.data.materials.append(mat)
    if radius: bevel(ob,radius)
    return ob

def subtract(ob, tool):
    bpy.context.view_layer.objects.active=ob
    mod = ob.modifiers.new('Cut','BOOLEAN')
    mod.operation, mod.object = 'DIFFERENCE', tool
    bpy.ops.object.modifier_apply(modifier=mod.name)
    bpy.data.objects.remove(tool,do_unlink=True)

def foot(s,wood):
    profile=[(0,16),(.25,17),(.8,17.8),(1.35,18),(2.5,18),(3,17.55),(3.15,16.7),
             (3.8,16.7),(4,17.5),(4.7,17.6),(5.3,17.35),(6.3,16.6),(7.6,14.7),
             (8.5,12.7),(8.85,11),(9.2,11.3),(9.75,12.4),(10.3,12.5),(11,11.9),(11.4,10)]
    lathe([(z*s,r*s) for z,r in profile],wood,'Plinth')
    lathe([(3*s,17.25*s),(3.2*s,17.7*s),(3.9*s,17.7*s),(4.1*s,17.25*s)],brass,'Fillet')

def stem(s, height, radius, wood):
    lo=11*s
    lathe([(lo,10.6*s),(lo+1,10.2*s),(lo+3,8.6*s),
           (lo+.42*(height-lo),7.2*s),(lo+.7*(height-lo),6.4*s),
           (height-2,6.35*s),(height-1,7*s),(height,8*s),(height+.5,radius-.6),
           (height+1.25,radius),(height+1.9,radius-.5),(height+2.5,8*s),
           (height+3.2,8.6*s),(height+3.8,8*s)],wood)
    lathe([(height+2,7.8*s),(height+2.4,8.7*s),(height+2.85,8.3*s)],brass)

def pawn(wood):
    foot(.806,wood)
    stem(.806,17,10,wood)
    sphere((0,0,26.6),(8.95,8.95,8.95),wood)

def rook(wood):
    foot(.974,wood)
    lathe([(10,11.3),(12,11.5),(14,10.4),(18,9.9),(23,10.2),(25,10.8),
           (25.4,12.4),(26.5,12.8),(27.3,12.1),(28,14),(29,14.4),(36.8,14.4),
           (36.8,10.1),(31.5,10.1),(31.5,.1)],wood,'Tower')
    tower=bpy.context.collection.objects[-1]
    for i in range(3):
        tool=box((0,0,36.65),(6.6,35,10),wood,0)
        tool.rotation_euler.z = i*pi/3
        subtract(tower,tool)
    bevel(tower,.34)
    lathe([(26.8,12.5),(27.1,13),(27.8,13.1)],brass)

def bishop(wood):
    foot(.92,wood)
    stem(.92,23,11.8,wood)
    head=lathe([(26,5.2),(27,7.7),(29,9),(31,9.5),(33,9.4),(35,8.7),
                (37,7.35),(39,5.4),(41,3),(42.6,1.2)],wood,'Mitre')
    slot=box((4,0,37.8),(2.9,26,15),wood,0)
    slot.rotation_euler.y=.65
    subtract(head,slot)
    bevel(head,.18)
    sphere((0,0,44.1),(2.6,2.6,2.6),wood)

def queen(wood):
    foot(1,wood)
    stem(1,26,12.1,wood)
    lathe([(29,7.2),(31,8.6),(33,9),(35,9.9),(37,11.25),
           (41.8,14.5),(41.8,12.5),(35,8)],wood,'Coronet',10)
    for i in range(10):
        a=i*pi/5
        sphere((13.6*cos(a),13.6*sin(a),44.4),(1.5,1.5,1.5),brass)
    sphere((0,0,38.8),(7.8,7.8,7.2),wood)
    sphere((0,0,47.1),(2.4,2.4,2.4),brass)

def king(wood):
    foot(1.04,wood)
    stem(1.04,27,12.6,wood)
    lathe([(30,7.4),(31,8.2),(33,8.6),(35,9.3),(37,10.8),(38.8,12.7),
           (39.8,12.95),(41,12.2),(42.2,9.1),(42.9,5),(43,2)],wood,'Crown')
    lathe([(37,10.9),(37.5,11.8),(38.3,12.45)],brass)
    # Carved cross with a narrow bevel around its silhouette.
    outline=[(-2.1,42),(2.1,42),(2.1,46),(6.2,46),(6.2,49.7),(2.1,49.7),
             (2.1,53.7),(-2.1,53.7),(-2.1,49.7),(-6.2,49.7),(-6.2,46),(-2.1,46)]
    n=len(outline)
    v=[(x,y,z) for y in (-2.1,2.1) for x,z in outline]
    faces=[tuple(range(n)),tuple(reversed(range(n,2*n)))]
    faces.extend((i,i+n,(i+1)%n+n,(i+1)%n) for i in range(n))
    bevel(mesh('Cross',v,faces,wood,False),.46)

def carving(name,sections,mat):
    # Cross-sections through the poll, cheek and neck. The last coordinate
    # rotates the section plane to follow the bridge of the nose.
    v, f, n = [], [], 24
    for j,(x,z,depth,width,angle) in enumerate(sections):
        a=math.radians(angle)
        for i in range(n):
            t=2*pi*i/n
            v.append((x+depth*cos(t)*cos(a),width*sin(t),z+depth*cos(t)*sin(a)))
            if j:
                b=(j-1)*n
                k=(i+1)%n
                f.append((b+i,b+k,b+k+n,b+i+n))
    f.extend([tuple(reversed(range(n))),tuple(range(len(v)-n,len(v)))])
    ob=mesh(name,v,f,mat)
    mod=ob.modifiers.new('Polish','SUBSURF')
    mod.levels=mod.render_levels=2

def knight(wood):
    foot(.97,wood)
    lathe([(10,11),(11,13.3),(12.5,13.3),(13.4,12)],wood)
    carving('Arched neck',[
        (0,11,12,9,0),(0,13,13.6,10,0),(1,16,12,8.7,0),(4.6,21,8,7,0),
        (5.5,26,6.8,6.5,0),(4.7,31.5,7.3,6.5,0),(2,36,8.4,6.6,0),
        (-1,39.3,7.2,5.2,0),(-3,41.8,4,3,0),(-4,42,1,1,0)],wood)
    carving('Face',[
        (2,37,1,1,96),(0,35,6.7,6.5,96),(-4,34.8,7.9,7.2,110),
        (-8,33.5,6.6,5,128),(-10,30.3,4.1,4.1,133),(-14,27,4.1,3.5,129),
        (-16,25,4.6,4.7,124),(-18,23.7,3.6,3.4,124),(-19.2,23,1.2,1.2,124)],wood)
    for side in (-1,1):
        sphere((-3,side*4.4,32),(5.45,2.75,5.15),wood)
        ear=sphere((-3+side*1.8,side*3.2,42.6),(1.9,1.5,5.45),wood)
        ear.rotation_euler.y=-.30+side*.14
        sphere((-8.5,side*5.0,36.4),(1.65,1.14,1.55),dark)
        sphere((-8.65,side*5.89,36.6),(.79,.51,.76),brass)
        brow=sphere((-7.9,side*4.95,38),(2.8,.94,.83),wood)
        brow.rotation_euler.y=-.23
        sphere((-17.15,side*3.48,26.4),(1.1,.55,.81),dark)
        for j in range(9):
            t=j/8
            x=1.8+15.1*t-2.35*t*t
            z=41.3-6*t-16*t*t
            ridge=sphere((x,side*1.5,z),(1.85,2.3,4.3-1.3*t),wood)
            ridge.rotation_euler.y=-.6+t*.17
    jaw=sphere((-14.2,0,23.35),(5.5,3.8,2.2),wood)
    jaw.rotation_euler.y=-.53

builders={'K':king,'Q':queen,'R':rook,'B':bishop,'N':knight,'P':pawn}
output=os.environ.get('CHESS_OUTPUT','/tmp/chess-set')
os.makedirs(output,exist_ok=True)
for code in os.getenv('CHESS_PIECES','KQRBNPkqrbnpFf'):
    fixed=set(bpy.data.objects)
    kind = 'K' if code.upper() == 'F' else code.upper()
    builders[kind](ivory if code.isupper() else ebony)
    pieces=set(bpy.data.objects)-fixed
    parent=bpy.data.objects.new(code,None)
    scene.collection.objects.link(parent)
    for ob in pieces:
        ob.parent=parent
    parent.rotation_euler.z=math.radians(13 if code.upper()=='N' else -9)
    parent.scale.z={'K':.904,'Q':.925,'N':.975}.get(code.upper(),1)
    if code.upper() == 'F':
        # The bevel at the foot and the upper collar touch the table.
        parent.scale.z=.88
        parent.rotation_euler=(0,math.radians(99),math.radians(-11))
        parent.location=(-21,3,18.15)
    scene.render.filepath=os.path.join(output,('light' if code.isupper() else 'dark')+code.upper()+'.png')
    bpy.ops.render.render(write_still=True)
    for ob in pieces | {parent}:
        bpy.data.objects.remove(ob,do_unlink=True)
