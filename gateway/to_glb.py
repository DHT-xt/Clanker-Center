# Runs inside Blender: converts one model to GLB without touching the original.
# Scripts, drivers and add-ons stored in the file stay disabled (--disable-autoexec, use_scripts=False).
import sys

import bpy

source, target = sys.argv[sys.argv.index('--') + 1:]
kind = source.rsplit('.', 1)[-1].lower()
if kind == 'blend':
    bpy.ops.wm.open_mainfile(filepath=source, load_ui=False, use_scripts=False)
else:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    run = {
        'fbx': lambda: (bpy.ops.wm.fbx_import if hasattr(bpy.types, 'WM_OT_fbx_import') else bpy.ops.import_scene.fbx)(filepath=source),
        'obj': lambda: bpy.ops.wm.obj_import(filepath=source),
        'stl': lambda: bpy.ops.wm.stl_import(filepath=source),
        'ply': lambda: bpy.ops.wm.ply_import(filepath=source),
        'glb': lambda: bpy.ops.import_scene.gltf(filepath=source),
        'gltf': lambda: bpy.ops.import_scene.gltf(filepath=source),
    }
    run[kind]()
bpy.ops.export_scene.gltf(filepath=target, export_format='GLB', export_apply=True, use_renderable=kind == 'blend')
