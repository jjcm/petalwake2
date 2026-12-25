"""First frame for two-view riding reference. Run from AnyMove with Blender."""
import math
import os
from pathlib import Path
import sys

import bpy
from mathutils import Matrix, Vector

root = Path.cwd()
os.environ["MOCAP_CREATURE"] = "assets/lark"
sys.path.insert(0,str(root/"blender"))
import common

bpy.ops.wm.open_mainfile(filepath=str(root/"assets/lark/rigged/rigged.blend"))
rig = bpy.data.objects["rig"]
bones = rig.pose.bones
for b in bones:
    b.rotation_mode="QUATERNION"
    b.matrix_basis.identity()
bpy.context.view_layer.update()


def aim(name,direction):
    b=bones[name]
    rot=(b.tail-b.head).normalized().rotation_difference(Vector(direction).normalized())
    b.matrix=Matrix.Translation(b.head) @ rot.to_matrix().to_4x4() @ Matrix.Translation(-b.head) @ b.matrix
    bpy.context.view_layer.update()


aim("pelvis",[0,-.38,.94])
aim("spine",[0,-.53,.81])
aim("torso",[0,-.51,.82])
aim("nape",[0,-.24,.96])
aim("skull",[0,-.05,1.])
for side,sign in [("_L",1),("_R",-1)]:
    aim("thigh"+side,[.043*sign,-.178,-.294])
    aim("shin"+side,[.0,.302,-.216])
    aim("hpaw"+side,[.012*sign,-.151,-.132])
    wrist=Vector([.045*sign,-.373-.047*sign,.919])
    upper,lower=bones["upperarm"+side],bones["forearm"+side]
    delta=wrist-upper.head
    direction=delta.normalized()
    pole=Vector([.97*sign,.65,-.2])
    pole=(pole-direction*direction.dot(pole)).normalized()
    along=(upper.length**2-lower.length**2+delta.length_squared)/(2*delta.length)
    aim(upper.name,direction*along+pole*math.sqrt(max(.0001,upper.length**2-along**2)))
    aim(lower.name,wrist-lower.head)
    aim("hand"+side,[-.038*sign,-.065,-.117])
# The neutral spar gives the video model the two hand contacts and seat.
bpy.ops.mesh.primitive_cylinder_add(vertices=20,radius=.026,depth=1.65,
    location=(0,0,.826),rotation=(math.pi/2,0,0))
mat=bpy.data.materials.new("Guide")
mat.use_nodes=True
mat.node_tree.nodes.get('Principled BSDF').inputs['Base Color'].default_value = (.174,.091,.056,1.)
bpy.context.object.data.materials.append(mat)
common.studio(bpy.context.scene,samples=44)
d=root/"runs/lark/seat"
d.mkdir(exist_ok=True)
common.render_views(d,"ref")
