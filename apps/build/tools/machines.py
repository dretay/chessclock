"""Construction fleet, modelled in pixel units. Run with Blender in background mode."""
import os
import math
from math import pi, sin, cos
import bpy
from mathutils import Vector

bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
sc.render.engine = 'CYCLES'
sc.cycles.samples = int(os.getenv('BUILD_SAMPLES','16'))
sc.cycles.max_bounces = 4
sc.cycles.use_denoising = True
sc.render.use_persistent_data = True
sc.render.film_transparent = True
sc.render.image_settings.color_mode = 'RGBA'
sc.render.resolution_percentage = 100
sc.view_settings.view_transform = 'AgX'
sc.view_settings.look = 'AgX - Medium High Contrast'
sc.world = bpy.data.worlds.new('Morning sky')
sc.world.color = (.41,.55,.78)
out = os.getenv('BUILD_RENDERS','/tmp/fleet')
os.makedirs(out,exist_ok=True)
bpy.ops.object.camera_add()
cam = sc.camera = bpy.context.object
cam.data.type = 'ORTHO'
pitch = .105
cam.rotation_euler=(pi/2-pitch,0,0)

def area(x,y,z,w,h,energy,color):
    bpy.ops.object.light_add(type='AREA',location=(x,y,z))
    ob=bpy.context.object
    ob.rotation_euler=(Vector((30,0,29))-ob.location).to_track_quat('-Z','Y').to_euler()
    ob.data.shape='RECTANGLE'
    ob.data.size,ob.data.size_y=w,h
    ob.data.energy,ob.data.color=energy,color

area(-100,-110,184,69,85,840000,(1,.83,.6))
area(140,-56,82,44,100,120000,(.68,.82,1))
area(90,88,124,80,35,680000,(1,.83,.62))

def paint(name,rgb,rough=.37,metal=0):
    m=bpy.data.materials.new(name)
    m.use_nodes=True
    bs=m.node_tree.nodes.get("Principled BSDF")
    bs.inputs['Base Color'].default_value=(*rgb,1)
    bs.inputs['Roughness'].default_value=rough
    bs.inputs['Metallic'].default_value=metal
    return m

yellow=paint('Safety yellow',(.92,.39,.009),.3,.24)
orange=paint('Signal orange',(.95,.112,.004),.28,.24)
grey=paint('Steel',(.086,.102,.119),.38,.56)
black=paint('Graphite',(.017,.021,.026),.34,.3)
rubber=paint('Rubber',(.009,.008,.007),.68)
rim=paint('Aluminium',(.4,.43,.44),.23,.83)
white=paint('Ivory',(.86,.81,.68),.26,.19)
blue=paint('Cab glass',(.017,.063,.11),.14,.55)
sky=paint('Sky reflection',(.10,.24,.35),.135,.65)
red=paint('Tail lamp',(.72,.018,.002),.2)
bpy.ops.mesh.primitive_plane_add(size=2000)
floor=bpy.context.object
floor.data.materials.append(paint('Ground',(.27,.17,.1)))
floor.visible_camera=False
base=set(bpy.data.objects)

def finish(m,bevel=0):
    ob=bpy.context.object
    ob.data.materials.append(m)
    if bevel:
        mod=ob.modifiers.new('Machined edge','BEVEL')
        mod.width=bevel
        mod.segments=3
        mod.harden_normals=True
    return ob

def block(x,y,z,w,d,h,m,b=.25):
    bpy.ops.mesh.primitive_cube_add(size=1,location=(x,y,z))
    ob=bpy.context.object
    ob.dimensions=(w,d,h)
    bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
    return finish(m,b)

def axle(x,y,z,r,d,m,axis='y'):
    bpy.ops.mesh.primitive_cylinder_add(vertices=40,radius=r,depth=d,location=(x,y,z),
        rotation=(pi/2 if axis=='y' else 0,pi/2 if axis=='x' else 0,0))
    return finish(m,min(.35,d*.19,r*.19))

def bar(a,b,r,m):
    u,v=Vector(a),Vector(b)
    ob=axle(*((u+v)*.5),r,(v-u).length,m,'z')
    ob.rotation_euler=(v-u).to_track_quat('Z','Y').to_euler()

def group():
    objs=set(bpy.data.objects)-base
    parent=bpy.data.objects.new('Assembly',None)
    sc.collection.objects.link(parent)
    for ob in objs:
        ob.parent=parent
    return parent

def render(name,w,h,cx,cz):
    cam.location=(cx,-280*cos(pitch),280*sin(pitch)+cz/cos(pitch))
    cam.data.ortho_scale=w
    sc.render.resolution_x,sc.render.resolution_y=w*3,h*3
    sc.render.filepath=os.path.join(out,name+'.png')
    bpy.ops.render.render(write_still=True)

def clear():
    for ob in set(bpy.data.objects)-base:
        bpy.data.objects.remove(ob,do_unlink=True)

def wheel(x):
    for s in (-1,1):
        y=11*s
        axle(x,y,11,10.7,7,rubber)
        axle(x,14*s,11,8,1.8,black)
        axle(x,15*s,11,6.1,1.3,rim)
        axle(x,15.8*s,11,4,.8,grey)
        axle(x,16.35*s,11,2.5,1.1,rim)
        for i in range(10):
            a=2*pi*i/10
            axle(x+4.87*cos(a),16*s,11+4.87*sin(a),.62,.45,black)
        for i in range(30):
            a=2*pi*i/30
            block(x+10.7*cos(a),y,11+10.7*sin(a),1,7.1,1.59,rubber,.1).rotation_euler.y=-a

def chassis(m,mixer):
    block(66,0,17,123,19,8,black,.9)
    block(65,0,21,120,26,3,grey)
    block(108,0,33,33,26,34,m,2)
    block(108,0,51,35,28,2.8,m,.84)
    block(124,0,40,1.6,24,15,blue)
    block(124,0,44,1.7,24,6,sky)
    block(125,0,23,2,26,12,black)
    for z in range(19,29,3):
        block(126,0,z,1,25,.9,rim)
    block(124,0,13,7,29,5,grey)
    for s in (-1,1):
        block(109,13*s,40,27,2,16,black,.7)
        block(109,14*s,40,24,.6,14,blue)
        block(109,14.4*s,44,24,.3,5,sky)
        block(102,14.6*s,40,1.3,.6,14,black)
        block(108,13.1*s,28,30,1.1,6,orange if mixer else black)
        block(99,14*s,30,5,.9,1.25,rim)
        block(110,13.7*s,23,23,4,2,grey)
        block(87,13*s,14,13,6,11,rim,.85)
        for z in (11,15):
            block(87,16*s,z,11,1,2,black)
        bar((121,s*11,44),(123,s*18,44),.61,black)
        block(123,18*s,41,2.4,2,7,black)
        block(126,11*s,18,1.5,5,4,white)
        block(5,12*s,16,3,3,3,red)
        block(6,s*13,8,1.5,4,10,rubber)
        block(55,s*13,24,97,1,1.5,orange)
    axle(89,-10,38,1.7,41,grey,'z')
    axle(89,-10,39,2.2,18,rim,'z')
    axle(107,0,54,2,3,orange,'z')
    for x in (20,46,110):
        wheel(x)

chassis(yellow,False)
block(45,0,36,79,28,23,yellow,.8)
block(43,0,49,87,32,4,yellow,.5)
block(81,0,50,7,32,12,yellow)
for s in (-1,1):
    block(44,s*14,26,80,3,3,orange)
    for x in range(6,87,13):
        block(x,s*15,37,3,3,23,yellow).rotation_euler.y=.18
    for x in (14,38,62):
        block(x,16*s,47,8,1,1.6,white)
group().rotation_euler.z=-.11
render('dump',144,74,65,33)
clear()

chassis(white,True)
block(18,0,28,12,25,12,grey)
block(-1,0,30,31,9,6,grey).rotation_euler.y=-.42
for s in (-1,1):
    bar((8,s*12,25),(11,s*12,53),1.8,orange)
    bar((9,s*11,51),(18,s*11,53),1,grey)
for z in range(26,53,5):
    block(9,0,z,3,25,1.4,rim)
truck=group()
truck.rotation_euler.z=pi+.1
truck.location.x=130
render('mixer',168,78,74,35)
clear()

# Revolved bowl, with two opposing helical paint stripes and steel tyres.
profile=[(-38,6),(-36,11),(-30,15),(-22,18),(-15,19),(-12,19),(3,18),(14,15),(22,12),(32,7),(36,7)]
v=[]; f=[]; n=80
for j,(x,r) in enumerate(profile):
    for i in range(n):
        a=2*pi*i/n+x*.068
        v.append((x,r*cos(a),r*sin(a)))
        if j:
            k=(j-1)*n
            l=(i+1)%n
            f.append((k+i,k+l,k+l+n,k+i+n))
me=bpy.data.meshes.new('Drum')
me.from_pydata(v,[],f)
ob=bpy.data.objects.new('Drum',me)
sc.collection.objects.link(ob)
for m in [white,orange]: me.materials.append(m)
for face in me.polygons:
    face.material_index=int(face.index%40<17)
    face.use_smooth=True
for x,r in ((-31,15),(-13,19.6),(18,14.4),(34,7.8)):
    axle(x,0,0,r,2.2,grey,'x')
drum=group()
drum.location.z=40
drum.rotation_euler.y=-.19
for i in range(10):
    drum.rotation_euler.x=i*pi/10
    render('drum%d'%i,84,48,0,40)
clear()

# Excavator undercarriage and double chain track.
block(0,0,13,71,29,10,black,1)
axle(0,0,18,19,6,grey,'z')
for s in (-1,1):
    y=15*s
    block(0,y,10,80,9,15,black,1.2)
    for x in range(-40,41,10):
        axle(x,y,10,8 if abs(x)==40 else 5.2,10,grey)
        axle(x,20*s,10,5 if abs(x)==40 else 3.3,1.25,black)
        axle(x,21*s,10,2.2,1,grey)
    for z in (1.5,18.5):
        for x in range(-39,40,4):
            block(x,y,z,3.5,11,2.5,grey,.17)
    for a in range(-90,91,24):
        t=a*pi/180
        for end in (-1,1):
            block(end*(40+8.6*cos(t)),y,10+8.6*sin(t),2.6,11,3.3,grey).rotation_euler.y=-end*t
render('tracks',108,30,0,11)
clear()

block(-6,0,24,82,39,9,black,1)
block(-7,0,33,80,39,17,yellow,2)
block(-39,0,35,19,41,21,yellow,3.6)
block(-44,0,31,9,41.3,7,black,.7)
block(-19,0,43,21,30,4,grey,.9)
for s in (-1,1):
    for x in range(-30,-11,3):
        block(x,s*19.7,36,1.5,.7,8,black)
    block(-19,s*20,27,32,.7,3,grey)
    block(13,s*10,54,27,17,29,black,1.65)
    block(13,s*18.6,55,23,1,22,blue,.6)
    block(13,s*19.2,61,23,.6,8,sky)
    block(12,s*19.6,55,1,.5,23,black)
    block(27,s*10,55,1,15,23,blue)
    block(27.3,s*10,61,1.2,15,8,sky)
    block(13,s*10,70,30,19,2.4,yellow,.86)
    block(25,s*11,68,3,5,2.5,white)
    block(-46,s*12,29,5,4,3,red)
    bar((-9,19*s,41),(-9,19*s,55),.7,black)
    bar((-9,19*s,55),(2,19*s,55),.7,black)
axle(-28,3,50,1.9,14,black,'z')
axle(-28,3,57,2.25,2,grey,'z')
axle(4,10,73,1.7,4,orange,'z')
body=group()
for i in range(17):
    body.rotation_euler.z=-pi*i/16
    render('house%d'%i,112,68,0,46)
