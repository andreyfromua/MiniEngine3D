import bpy
import json
import os

EXPORT_DIR = "/Users/YOUR_NAME/Desktop/blender_export"

GLB_FILE = os.path.join(EXPORT_DIR, "scene.glb")
PATHS_FILE = os.path.join(EXPORT_DIR, "scene_paths.json")

os.makedirs(EXPORT_DIR, exist_ok=True)


def vec3(v):
    return [float(v.x), float(v.y), float(v.z)]


def export_curve_path(obj):
    result = {
        "name": obj.name,
        "object_type": "path",
        "matrix_world": [list(row) for row in obj.matrix_world],
        "splines": []
    }

    for spline in obj.data.splines:
        spline_data = {
            "type": spline.type,
            "closed": bool(spline.use_cyclic_u),
            "points": []
        }

        if spline.type == "BEZIER":
            for p in spline.bezier_points:
                spline_data["points"].append({
                    "co": vec3(obj.matrix_world @ p.co),
                    "handle_left": vec3(obj.matrix_world @ p.handle_left),
                    "handle_right": vec3(obj.matrix_world @ p.handle_right),
                    "handle_left_type": p.handle_left_type,
                    "handle_right_type": p.handle_right_type
                })

        elif spline.type in {"POLY", "NURBS"}:
            for p in spline.points:
                co = obj.matrix_world @ p.co.xyz
                spline_data["points"].append({
                    "co": vec3(co),
                    "weight": float(p.co.w)
                })

        result["splines"].append(spline_data)

    return result


# Collect paths
paths = []

for obj in bpy.context.scene.objects:
    if obj.type == "CURVE" and "Path" in obj.name:
        paths.append(export_curve_path(obj))

# Write path JSON
with open(PATHS_FILE, "w", encoding="utf-8") as f:
    json.dump({"paths": paths}, f, indent=2)

# Export full scene as GLB
bpy.ops.export_scene.gltf(
    filepath=GLB_FILE,
    export_format="GLB",
    export_extras=True,
    export_animations=True,
    export_lights=True,
    export_cameras=True
)

print("Export complete:")
print(GLB_FILE)
print(PATHS_FILE)

