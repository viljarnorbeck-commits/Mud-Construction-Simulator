"""Build reusable foliage and loose rock meshes for the valley."""

import math
import random
import tempfile
from pathlib import Path

import unreal

from unreal_materials import ASSETS, FOLDER


def pine_canopy(seed, slender):
    """Folded, forked boughs. UVs run across and along each spray."""
    rng = random.Random(seed)
    vertices, faces, uv = [], [], []
    def spray(angle, base, span, width, lift, droop, start=0):
        c, s = math.cos(angle), math.sin(angle)
        first = len(vertices)
        bank = rng.uniform(-.45,.45)
        # A curved rachis and asymmetric tips keep the card edges out of the
        # silhouette. Keep a second random stream so the tree layout and all
        # its existing tier/branch variations survive the extra section.
        bend = math.sin(angle*5.2+base*.097)*.13
        sections = ((0,.12),(.25,.91),(.51,1.),(.78,.68),(1,.07))
        local = random.Random(seed+first)
        for t, half in sections:
            x = start + span*t
            z = base + lift*t - droop*t*t
            for side in (-1, 0, 1):
                jitter = local if t==.51 else rng
                y = width*half*side*jitter.uniform(.78, 1.14)
                sway = y + span*bend*t*t
                vertices.append((c*x-s*sway, s*x+c*sway,
                                 z-abs(y)*(.41+.32*t)+bank*y+jitter.uniform(-4, 4)))
                uv.append((.5+.5*side, t))
        for row in range(len(sections)-1):
            for side in range(2):
                a = first+3*row+side
                faces.extend(((a,a+3,a+1), (a+1,a+3,a+4)))
    count = 11 if slender else 9
    for tier in range(count):
        f = tier/count
        base = (135 if slender else 223) + (720 if slender else 625)*f
        radius = (175 if slender else 222)*(1-f)**.66
        branches = max(4, 9-int(f*4)+rng.randint(-1,1))
        for branch in range(branches):
            angle = math.tau*(branch/branches+tier*.382)+rng.uniform(-.13,.13)
            length = radius*rng.uniform(.74,1.14)
            z = base+rng.uniform(-24,23)
            spray(angle,z,length,length*rng.uniform(.31,.43),rng.uniform(62,115)+f*31,
                  rng.uniform(116,176)-f*84)
            # Uneven side shoots break the whorls without a solid cone silhouette.
            if (tier+branch)%2==0:
                spray(angle+rng.choice((-.37,.37)),z+17,length*.74,length*.23,65,112,length*.19)
    for i in range(5):
        spray(i*2.4,805,40,20,165,25)
    return vertices,faces,uv


def rings(profile, sides, seed, stone=False):
    rng = random.Random(seed)
    vertices, faces, uv = [], [], []
    flutes = [rng.uniform(.86,1.10) for _ in range(sides)]
    for layer,(z,radius) in enumerate(profile):
        for j in range(sides+1):
            k = j%sides
            theta = math.tau*k/sides
            if j==sides:
                vertices.append(vertices[-sides])
            else:
                r = radius*flutes[k]*rng.uniform(.90 if stone else .975,1.04)
                if layer==0 and not stone and k%3==0:
                    r *= 1.48
                vertices.append((r*math.cos(theta),r*math.sin(theta),
                                 z+(rng.uniform(-5,5) if stone else 0)))
            uv.append((j/sides,(z+50)/100))
            if layer and j:
                a=len(vertices)-sides-3
                faces.extend(((a,a+1,a+sides+1),(a+1,a+sides+2,a+sides+1)))
    last=(len(profile)-1)*(sides+1)
    for j in range(1,sides-1):
        faces.extend(((0,j+1,j),(last,last+j,last+j+1)))
    return vertices,faces,uv


def meadow_tuft():
    vertices, faces, uv = [], [], []
    rng = random.Random(619)
    for blade in range(62):
        angle = blade*2.4+rng.uniform(-.35,.35)
        c,s = math.cos(angle),math.sin(angle)
        reach = rng.uniform(1,32)
        height = rng.uniform(18,44)*(1-.34*reach/32)
        width = rng.uniform(.59,1.47)
        start = len(vertices)
        for t, half in ((0,width),(.58,width*.67)):
            for side in (-1,1):
                x = reach+height*.56*t*t
                vertices.append((x*c-s*side*half,x*s+c*side*half,t*height-5))
                uv.append(((side+1)*.5,t))
        vertices.append(((reach+height*.68)*c,(reach+height*.68)*s,height-5))
        uv.append((.5,1))
        faces.extend(((start,start+1,start+2),(start+1,start+3,start+2),(start+2,start+3,start+4)))
    return vertices,faces,uv


def spoil_clump():
    # Rounded, low-contrast crumbs for soft earth; aggregate keeps its angular mesh.
    vertices, faces, uvs = [], [], []
    sides, rings = 14, 8
    for j in range(rings + 1):
        v = j / rings
        angle = math.pi * v
        for i in range(sides + 1):
            u = i / sides
            theta = math.tau * u
            radius = 46 * math.sin(angle) * (1 + .045 * math.sin(theta * 3 + angle))
            vertices.append((radius * math.cos(theta), radius * math.sin(theta), 35 * math.cos(angle)))
            uvs.append((u,v))
            if i and j:
                n = j * (sides + 1) + i
                faces.extend(((n-sides-2,n-1,n-sides-1),(n-sides-1,n-1,n)))
    return vertices, faces, uvs


def quarry_fragment():
    bottom = [(-43, -28, -9), (16, -39, -14), (44, -12, -8),
              (36, 26, -11), (-12, 40, -14), (-46, 16, -6)]
    crown = [(-29, -23, 20), (11, -27, 28), (32, -9, 17),
             (20, 19, 23), (-11, 27, 35), (-32, 13, 17)]
    ring = len(bottom)
    faces = [(0, i + 1, i) for i in range(1, ring - 1)]
    faces += [(ring, ring + i, ring + i + 1) for i in range(1, ring - 1)]
    for i in range(ring):
        j = (i + 1) % ring
        faces.extend(((i, j, j + ring), (i, j + ring, i + ring)))
    return bottom + crown, faces


def cargo_surface():
    vertices, faces, uvs = [], [], []
    columns, rows = 49, 33
    for row in range(rows):
        for column in range(columns):
            u, v = column / (columns - 1), row / (rows - 1)
            x, y = u - 0.5, v - 0.5
            profile = max(0.0, 1.0 - abs(x * 2) ** 2.8 - abs(y * 2) ** 2.2)
            shape = 0.70 + 0.025 * math.sin(x * 11 + y * 9) + 0.012 * math.sin(x * 21 - y * 15)
            vertices.append((x * 100, y * 100, 100 * profile ** 0.87 * shape))
            uvs.append((u, v))
            if row and column:
                index = row * columns + column
                faces.extend(((index - columns - 1, index - columns, index - 1),
                              (index - columns, index, index - 1)))
    return vertices, faces, uvs


def import_mesh(asset_tools, directory, name, mesh, smooth=False):
    vertices, faces, *uvs = mesh
    # Unreal's OBJ translator flips Y. Keep every mesh pivot at ground level.
    lines = [f"o {name}"]
    lines.extend(f"v {x:.4f} {-y:.4f} {z:.4f}" for x, y, z in vertices)
    max_height = max(z for _, _, z in vertices)
    coordinates = uvs[0] if uvs else [((x + 240) / 480, z / max_height) for x, _, z in vertices]
    lines.extend(f"vt {u:.4f} {v:.4f}" for u, v in coordinates)
    if smooth:
        lines.append("s 1")
    # MeshDescription computes the face normal with the reversed cross product.
    lines.extend("f " + " ".join(f"{index + 1}/{index + 1}" for index in reversed(face)) for face in faces)
    file = directory / f"{name}.obj"
    file.write_text("\n".join(lines) + "\n", encoding="ascii")
    options = unreal.FbxImportUI()
    options.set_editor_property("import_as_skeletal", False)
    options.set_editor_property("import_materials", False)
    options.set_editor_property("import_textures", False)
    mesh_options = options.get_editor_property("static_mesh_import_data")
    mesh_options.set_editor_property("combine_meshes", True)
    mesh_options.set_editor_property("auto_generate_collision", False)
    mesh_options.set_editor_property("generate_lightmap_u_vs", False)
    task = unreal.AssetImportTask()
    for key, value in {
        "filename": str(file), "destination_path": FOLDER, "options": options,
        "automated": True, "replace_existing": True, "save": False,
    }.items():
        task.set_editor_property(key, value)
    asset_tools.import_asset_tasks([task])
    mesh = ASSETS.load_asset(f"{FOLDER}/{name}")
    if not isinstance(mesh, unreal.StaticMesh):
        raise RuntimeError(f"Could not import mesh {name}")
    bounds = mesh.get_bounding_box()
    if bounds.max.z < max_height * 0.95 or bounds.max.z > max_height * 1.05 or bounds.min.z < min(z for _, _, z in vertices)-3:
        raise RuntimeError(f"Unexpected orientation or scale for {name}: {bounds}")
    editor = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    if name in ("PineCanopy", "SpruceCanopy", "ValleyTrunk", "ValleyBoulder"):
        options = unreal.StaticMeshReductionOptions()
        options.set_editor_property("auto_compute_lod_screen_size", False)
        levels = []
        for ratio, screen in ((1.,1.), (.53,.17), (.22,.065)):
            level = unreal.StaticMeshReductionSettings()
            level.set_editor_property("percent_triangles", ratio)
            level.set_editor_property("screen_size", screen)
            levels.append(level)
        options.set_editor_property("reduction_settings", levels)
        editor.set_lods(mesh, options)
        if editor.get_lod_count(mesh) != 3:
            raise RuntimeError(f"Missing environment LODs for {name}")
    if name == "ValleyBoulder":
        editor.remove_collisions(mesh)
        if editor.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.NDOP26) < 0:
            raise RuntimeError("Missing boulder collision")
    if not ASSETS.save_loaded_asset(mesh, only_if_is_dirty=False):
        raise RuntimeError(f"Could not save mesh {name}")
    unreal.log(f"Terrain mesh verified: {name}, {len(faces)} triangles, {bounds.max.z:.0f} cm high.")


def build_foliage(asset_tools):
    # The commandlet has no content browser to synchronize with.
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.SyncToBrowser 0")
    with tempfile.TemporaryDirectory(prefix="MudFoliage-") as folder:
        directory = Path(folder)
        import_mesh(asset_tools, directory, "PineCanopy", pine_canopy(495,False),smooth=True)
        import_mesh(asset_tools, directory, "SpruceCanopy", pine_canopy(913,True),smooth=True)
        import_mesh(asset_tools, directory, "ValleyTrunk",
                    rings([(-54,74),(-48,59),(-41,49),(-17,41),(17,26),(40,12),(50,4)],15,30),True)
        import_mesh(asset_tools, directory, "ValleyBoulder",
                    rings([(-39,24),(-21,45),(1,50),(20,43),(32,30),(38,14)],11,425,True))
        import_mesh(asset_tools, directory, "MeadowTuft", meadow_tuft())


def build_spoil(asset_tools):
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.SyncToBrowser 0")
    with tempfile.TemporaryDirectory(prefix="MudSpoil-") as folder:
        import_mesh(asset_tools, Path(folder), "SpoilClump", spoil_clump(), smooth=True)
        import_mesh(asset_tools, Path(folder), "QuarryFragment", quarry_fragment())
        import_mesh(asset_tools, Path(folder), "CargoSurface", cargo_surface(), smooth=True)
