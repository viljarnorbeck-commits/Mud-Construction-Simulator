"""Material compilation for the procedural valley."""

import math
import random
import subprocess
import struct
import tempfile
import zlib
from pathlib import Path

import unreal

FOLDER = "/Game/Generated"
ASSETS = unreal.EditorAssetLibrary
EDIT = unreal.MaterialEditingLibrary
PROPERTY = unreal.MaterialProperty


def import_texture(asset_tools, file, normal=False, linear=False):
    task = unreal.AssetImportTask()
    for key, value in {
        "filename": str(file), "destination_path": FOLDER, "automated": True,
        "replace_existing": True, "save": False,
    }.items():
        task.set_editor_property(key, value)
    asset_tools.import_asset_tasks([task])
    imported = task.get_editor_property("imported_object_paths")
    if not imported:
        raise RuntimeError(f"Could not import {file}")
    texture = ASSETS.load_asset(imported[0])
    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP
                                if normal else unreal.TextureCompressionSettings.TC_BC7)
    texture.set_editor_property("srgb", not (normal or linear))
    texture.set_editor_property("flip_green_channel", False)
    # World projection on procedural meshes does not expose a baked UV density
    # to the streamer. Keep prepared, tiled BC5/BC7 pairs resident.
    if file.parent.name in ("surfaces", "Prepared"):
        texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE)
        texture.set_editor_property("filter", unreal.TextureFilter.TF_DEFAULT)
        texture.set_editor_property("never_stream", True)
    if not ASSETS.save_loaded_asset(texture, only_if_is_dirty=False):
        raise RuntimeError(f"Could not save {file}")
    return texture


class Graph:
    def __init__(self, asset_tools, name, folder=FOLDER):
        unreal.log(f"Material graph: {name}")
        self.name = name
        path = f"{folder}/{name}"
        self.material = ASSETS.load_asset(path) if ASSETS.does_asset_exist(path) else None
        if self.material is None:
            self.material = asset_tools.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
        if self.material is None:
            raise RuntimeError(f"Could not create {name}")
        # Unreal removes nodes while iterating the expression list and can skip some.
        remaining = EDIT.get_num_material_expressions(self.material)
        while remaining:
            EDIT.delete_all_material_expressions(self.material)
            count = EDIT.get_num_material_expressions(self.material)
            if count >= remaining:
                raise RuntimeError(f"{name}: could not clear the existing material graph")
            remaining = count

    def node(self, kind, **properties):
        expression = EDIT.create_material_expression(self.material, getattr(unreal, "MaterialExpression" + kind), 0, 0)
        for key, value in properties.items():
            expression.set_editor_property(key, value)
        return expression, ""

    def connect(self, source, target, pin):
        if not EDIT.connect_material_expressions(*source, target[0], pin):
            inputs = tuple(EDIT.get_material_expression_input_names(target[0]))
            raise RuntimeError(f"{self.name}: cannot connect {source[0].get_name()} {source[1]!r} to {pin}; inputs {inputs}")

    def bind(self, source, prop):
        if not EDIT.connect_material_property(*source, prop):
            raise RuntimeError(f"{self.name}: cannot connect material property {prop}")

    def scalar(self, value):
        return self.node("Constant", r=value)

    def color(self, rgb):
        return self.node("Constant3Vector", constant=unreal.LinearColor(*rgb, 1.0))

    def lerp(self, low, high, alpha):
        node = self.node("LinearInterpolate")
        self.connect(low, node, "A")
        self.connect(high, node, "B")
        self.connect(alpha, node, "Alpha")
        return node

    def multiply(self, left, right):
        node = self.node("Multiply")
        self.connect(left, node, "A")
        self.connect(right, node, "B")
        return node

    def uv(self, x_scale, y_scale=None):
        return self.node("TextureCoordinate", u_tiling=x_scale, v_tiling=x_scale if y_scale is None else y_scale)

    def sample(self, texture, uv, normal=False, linear=False):
        kind = unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL if normal else unreal.MaterialSamplerType.SAMPLERTYPE_COLOR
        if linear:
            kind = unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR
        node = self.node("TextureSample", texture=texture, sampler_type=kind)
        self.connect(uv, node, "UVs")
        return node

    def surface(self, maps, uv):
        encoded = self.sample(maps[0], uv)
        relief = self.sample(maps[1], uv, normal=True)
        return encoded, relief, (encoded[0], "A")

    def finish(self):
        unreal.log(f"Compiling material: {self.name}")
        errors = EDIT.recompile_material(self.material)
        unreal.log(f"Compiled material: {self.name}")
        if errors:
            raise RuntimeError(f"{self.name}: {errors}")
        if not ASSETS.save_loaded_asset(self.material, only_if_is_dirty=False):
            raise RuntimeError(f"Could not save {self.name}")

    def enable_instances(self):
        EDIT.set_material_usage(self.material, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)


def blend(graph, left, right, factor):
    return tuple(graph.lerp(a, b, factor) for a, b in zip(left, right))


def attenuate_normal(g, normal, strength):
    depth = g.node("PixelDepth")
    subtract = g.node("Subtract")
    g.connect(g.scalar(8500), subtract, "A")
    g.connect(depth, subtract, "B")
    fade = g.node("Saturate")
    g.connect(g.multiply(subtract, g.scalar(1 / 7000)), fade, "")
    return g.lerp(g.color((0, 0, 1)), normal, g.multiply(fade, g.scalar(strength)))


def custom_node(g, code, output, values):
    inputs=[]
    for name in values:
        entry=unreal.CustomInput(); entry.set_editor_property("input_name",name); inputs.append(entry)
    result=g.node("Custom",code=code,output_type=output,inputs=inputs)
    for name,value in values.items(): g.connect(value,result,name)
    return result


def ground_surface(g, maps, scale, strength, weight, field):
    # Identical warping, phase blend and gradients for BC7 colour/roughness
    # and BC5 relief. Take gradients outside divergent material branches.
    common = """
float3 p=World*.01;
p.xy+=float2(Field.x+.24*Field.y, Field.y-.36*Field.x)*.23;
p*=Scale;
// Rotate the second projection instead of repeating the same marks on two
// parallel grids. Derivatives and tangent-space slopes use the same basis.
float2x2 turn=float2x2(.6,-.8,.8,.6);
float2 altP=mul(turn,p.xy)*.79+float2(.37,.71);
float footprint=1.0+1.45*smoothstep(650.,5200.,Depth);
float3 dx=ddx(p)*footprint, dy=ddy(p)*footprint;
float2 altX=mul(turn,dx.xy)*.79,altY=mul(turn,dy.xy)*.79;
float phase=.08+.84*smoothstep(-.67,.67,Field.y+.44*Field.x);
float3 w=pow(abs(N),6); w/=max(w.x+w.y+w.z,.0001);
"""
    inputs={"World":g.node("WorldPosition"),"N":g.node("VertexNormalWS"),"Field":field,
            "Scale":g.scalar(scale),"Weight":weight,"Depth":g.node("PixelDepth")}
    encoded=custom_node(g,common+"""
[branch] if(Weight<.0001) return 0;
float4 c=Texture2DSampleGrad(Tex,View.MaterialTextureBilinearWrapedSampler,p.xy,dx.xy,dy.xy);
float4 alt=Texture2DSampleGrad(Tex,View.MaterialTextureBilinearWrapedSampler,altP,altX,altY);
c=lerp(c,alt,phase);
[branch] if(w.z<.999) c=c*w.z+
 Texture2DSampleGrad(Tex,View.MaterialTextureBilinearWrapedSampler,p.yz,dx.yz,dy.yz)*w.x+
 Texture2DSampleGrad(Tex,View.MaterialTextureBilinearWrapedSampler,p.xz,dx.xz,dy.xz)*w.y;
return c;
""",unreal.CustomMaterialOutputType.CMOT_FLOAT4,
        dict(inputs,Tex=g.node("TextureObject",texture=maps[0])))
    relief=custom_node(g,common+"""
float fade=(1.-smoothstep(420.,3700.,Depth))*Strength;
[branch] if(Weight<.0001 || fade<.002) return float3(0,0,1);
float2 a=Texture2DSampleGrad(Tex,View.MaterialTextureBilinearWrapedSampler,p.xy,dx.xy,dy.xy).rg;
float2 b=Texture2DSampleGrad(Tex,View.MaterialTextureBilinearWrapedSampler,altP,altX,altY).rg;
float3 slope=float3(lerp(a*2.-1.,mul(b*2.-1.,turn),phase),0)*w.z;
[branch] if(w.z<.999) {
 slope.yz+=(Texture2DSampleGrad(Tex,View.MaterialTextureBilinearWrapedSampler,p.yz,dx.yz,dy.yz).rg*2.-1.)*w.x;
 slope.xz+=(Texture2DSampleGrad(Tex,View.MaterialTextureBilinearWrapedSampler,p.xz,dx.xz,dy.xz).rg*2.-1.)*w.y;
}
// Same basis as BuildTile. Project the blended surface gradient only once.
float3 T=normalize(float3(N.z,0,-N.x));
return float3(float2(dot(slope,T),dot(slope,cross(N,T)))*fade,1);
""",unreal.CustomMaterialOutputType.CMOT_FLOAT3,
        dict(inputs,Tex=g.node("TextureObject",texture=maps[1],sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL),
             Strength=g.scalar(strength)))
    color=g.node("ComponentMask",r=True,g=True,b=True,a=False)
    roughness=g.node("ComponentMask",r=False,g=False,b=False,a=True)
    g.connect(encoded,color,""); g.connect(encoded,roughness,"")
    return color,relief,roughness


def make_ground(asset_tools, surfaces):
    g=Graph(asset_tools,"Ground")
    vertex=g.node("VertexColor")[0]
    cover, gravel, rut, moisture=((vertex,name) for name in ("R","G","B","A"))
    work=g.node("TextureCoordinate",coordinate_index=1)
    minerals=g.node("TextureCoordinate",coordinate_index=2)
    rock_coord=g.node("TextureCoordinate",coordinate_index=3)
    def component(source, channel):
        node=g.node("ComponentMask",r=channel==0,g=channel==1,b=False,a=False)
        g.connect(source,node,""); return node
    packing=component(rock_coord,1)
    field=custom_node(g,"""
struct GroundNoise {
 float hash(float2 u) {
  float3 q=frac(u.xyx*float3(.1031,.1030,.0973));
  q+=dot(q,q.yzx+33.33);
  return frac((q.x+q.y)*q.z)*2.-1.;
 }
 float value(float2 p) {
  float2 i=floor(p),f=frac(p); f=f*f*(3.-2.*f);
  return lerp(lerp(hash(i),hash(i+float2(1,0)),f.x),
              lerp(hash(i+float2(0,1)),hash(i+1.),f.x),f.y);
 }
};
GroundNoise noise;
float2 p=World.xy*.01;
float2 q=float2(.8*p.x-.6*p.y,.6*p.x+.8*p.y);
float metres=noise.value(q*.051)+.38*noise.value(p*.144);
return float3(.78*metres+.55*noise.value(p*.016),
              noise.value(p*.42)+.37*noise.value(q*1.17),
              noise.value(q*3.4)*(1.-smoothstep(1700.,5100.,Depth))+
              .41*noise.value(p*8.6)*(1.-smoothstep(550.,2150.,Depth)));
""",unreal.CustomMaterialOutputType.CMOT_FLOAT3,{"World":g.node("WorldPosition"),"Depth":g.node("PixelDepth")})
    scalar=unreal.CustomMaterialOutputType.CMOT_FLOAT1
    wet=custom_node(g,"return saturate(M+M*(1-M)*(.68*F.y+.38*F.z+.4*R));",
                    scalar,{"M":moisture,"F":field,"R":rut})
    # Perturb only mixed edges. Renormalise after vertex colour quantisation.
    raw=[cover,gravel,component(minerals,0),component(minerals,1),component(rock_coord,0)]
    def plus(a,b):
        add=g.node("Add"); g.connect(a,add,"A"); g.connect(b,add,"B"); return add
    total=raw[0]
    for v in raw[1:]: total=plus(total,v)
    raw.append(custom_node(g,"return saturate(1.-Total);",scalar,{"Total":total}))
    weights=[custom_node(g,"return W*(1.+(1.-W)*clamp((F.z+.42*F.y)*Bias,-.74,.74));",
                         scalar,{"W":v,"F":field,"Bias":g.scalar(bias)})
             for v,bias in zip(raw,(.88,-.62,.49,-.41,.7,-.85))]
    total=weights[0]
    for v in weights[1:]: total=plus(total,v)
    inv=custom_node(g,"return rcp(max(Total,.001));",scalar,{"Total":total})
    dry=g.node("OneMinus"); g.connect(wet,dry,"")
    earth=weights[-1]
    soil=ground_surface(g,surfaces["Soil"],.54,.69,g.multiply(earth,dry),field)
    # Saturated clay exposes the wet scan's small folds and water film while
    # keeping its parent mineral tint. Share the mud read with damp soil.
    slurry=custom_node(g,"return W*W*.76;",scalar,{"W":wet})
    mud_weight=plus(g.multiply(earth,wet),g.multiply(weights[3],slurry))
    mud=ground_surface(g,surfaces["Mud"],.48,.61,mud_weight,field)
    soil=(g.multiply(soil[0],g.color((.54,.57,.60))),soil[1],soil[2])
    entries=[(blend(g,soil,mud,wet),earth)]
    for weight,(name,scale,strength) in zip(weights,(
            ("Grass",.46,.30),("Gravel",.76,.39),("Sand",.55,.34),
            ("Clay",.45,.53),("Rock",.32,.56))):
        layer=ground_surface(g,surfaces[name],scale,strength,weight,field)
        if name=="Clay":
            layer=blend(g,layer,mud,slurry)
        entries.append((layer,weight))
    result=[]
    for channel in range(3):
        summed=None
        for surface,weight in entries:
            value=g.multiply(surface[channel],weight)
            summed=value if summed is None else plus(summed,value)
        result.append(g.multiply(summed,inv))
    color,normal,roughness=result
    # Pore space is open in aggregate and grass. Clay and compacted wheel
    # tracks can support a much more continuous film at equal soil moisture.
    state={"F":field,"Wet":wet,"Rut":rut,"Pack":packing,"Work":work}
    film=custom_node(g,"""
float permeability=saturate(.67*Grass+.52*Gravel+.44*Sand+.23*Rock);
float retention=saturate(.76+.18*Clay+.12*Rut+.15*Pack-.14*F.y-.16*F.z);
return smoothstep(.19,1.,Wet)*retention*(1.-permeability);
""",scalar,dict(state,Grass=cover,Gravel=gravel,Sand=raw[2],Clay=raw[3],Rock=raw[4]))
    state["Film"]=film
    g.bind(custom_node(g,"""
float3 tone=1.+float3(.24,.205,.16)*F.x+.135*F.y+.045*F.z;
float3 churn=1.-Work.x*float3(.20,.24,.27)+Work.y*float3(.065,.04,.015);
float firm=1.-.15*Rut-.10*Pack;
return saturate(Base*tone*churn*firm*(1.-Wet*float3(.34,.32,.29)-Film*.08));
""",unreal.CustomMaterialOutputType.CMOT_FLOAT3,dict(state,Base=color)),PROPERTY.MP_BASE_COLOR)
    g.bind(custom_node(g,"""
float amplitude=(1.-.39*Pack)*(1.-.17*Rut)*(1.+.12*Work.y)*(1.-.30*Film);
return normalize(float3(Relief.xy*amplitude,Relief.z));
""",unreal.CustomMaterialOutputType.CMOT_FLOAT3,dict(state,Relief=normal)),PROPERTY.MP_NORMAL)
    g.bind(custom_node(g,"""
float r=R-.058*Pack-.04*Rut+.028*Work.y+.042*F.y+.019*F.z-.095*Wet;
return clamp(lerp(r,.17+.22*R,Film),.28,.97);
""",scalar,dict(state,R=roughness)),PROPERTY.MP_ROUGHNESS)
    # Only the small hollows of the granulation field. Large-scale contact
    # and terrain shading are handled by the scene's dynamic lighting.
    g.bind(custom_node(g,"""
float cavity=smoothstep(.04,.90,-F.z)*(1.-.68*Pack)*(1.-.82*Film);
return 1.-cavity*(.064+.052*Work.y+.043*Gravel);
""",scalar,dict(state,Gravel=gravel)),PROPERTY.MP_AMBIENT_OCCLUSION)
    g.bind(g.lerp(g.scalar(.33),g.scalar(.255),film),PROPERTY.MP_SPECULAR)
    g.finish()


def make_cargo(asset_tools, name, maps, tint, scale, strength, film, instanced=True):
    g = Graph(asset_tools, name)
    if instanced:
        g.enable_instances()
    # Bed and bucket coordinates are in metres, attached to the moving mesh.
    # Individual small clods have one UV island per piece instead.
    uv = g.uv(.61 if instanced else scale)
    color, relief, roughness = g.surface(maps, uv)
    if not instanced:
        wet = (g.node("VertexColor")[0], "R")
        patch = custom_node(g,"""
return .41+.28*sin(UV.x*4.83+UV.y*2.9)+.19*sin(UV.y*6.16-UV.x*3.1);
""",unreal.CustomMaterialOutputType.CMOT_FLOAT1,{"UV":uv})
        color,relief,roughness = blend(g,(color,relief,roughness),g.surface(maps,g.uv(scale*.71)),patch)
        color = g.multiply(color, g.lerp(g.color((1,1,1)), g.color((.59,.62,.65)), wet))
        roughness = g.lerp(roughness, g.multiply(roughness,g.scalar(film)), wet)
        g.bind(g.lerp(g.scalar(.33),g.scalar(.265),wet),PROPERTY.MP_SPECULAR)
    g.bind(g.multiply(color, g.color(tint)), PROPERTY.MP_BASE_COLOR)
    g.bind(attenuate_normal(g, relief, strength), PROPERTY.MP_NORMAL)
    g.bind(roughness, PROPERTY.MP_ROUGHNESS)
    g.finish()


def make_cargo_materials(asset_tools, surfaces):
    # Lit contact plumes. Vertex alpha fades with age, UV gives each quad a soft edge.
    g = Graph(asset_tools, "GroundContact")
    g.material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    g.material.set_editor_property("two_sided", True)
    v = g.node("VertexColor")[0]
    g.bind((v, ""), PROPERTY.MP_BASE_COLOR)
    opacity = custom_node(g, """
float2 p = Coord * 2 - 1;
float r = dot(p,p);
return Fade * saturate(1-r) * saturate(1.3-r);
""", unreal.CustomMaterialOutputType.CMOT_FLOAT1, {"Coord":g.uv(1.), "Fade":(v,"A")})
    g.bind(opacity, PROPERTY.MP_OPACITY)
    g.finish()

    for material, deposit, maps, tint, scale, strength, film in (
        ("Loose", "PayloadSoil", surfaces["Soil"], (.61,.62,.62), .54,.67,.52),
        ("LooseGravel", "PayloadGravel", surfaces["Gravel"], (1.06,1.04,1.00), .76,.43,.72),
        ("LooseRock", "PayloadRock", surfaces["Rock"], (.97,.99,1.00), .32,.56,.63),
        ("LooseSand", "PayloadSand", surfaces["Sand"], (1.04,1.01,.94), .55,.34,.69),
        ("LooseClay", "PayloadClay", surfaces["Clay"], (.96,.89,.83), .45,.53,.42),
    ):
        make_cargo(asset_tools, material, maps, tint, scale, strength, film)
        make_cargo(asset_tools, deposit, maps, tint, scale, strength, film, instanced=False)


def water_texture():
    size = 512
    # Several directions and wavelengths break up the repeating highlights at the ford.
    ripples = (
        (1, 3, 0.031, 0.3),
        (-2, 5, 0.018, 1.1),
        (4, 3, 0.010, 2.7),
        (3, -7, 0.009, 2.0),
        (-6, 8, 0.005, 0.6),
        (11, 7, 0.003, 1.4),
    )
    # Non-harmonic directions at shorter wavelengths break the regular crests.
    ripples += tuple((i, j, .029/math.hypot(i,j), (i*2.39+j*1.72)%math.tau)
                     for i,j in ((-7,13),(13,8),(3,17),(-17,5),(21,13),(-8,23),
                                 (16,29),(-31,12),(37,27),(-12,46),(55,21),(24,63)))
    rows = bytearray()
    for y in range(size):
        rows.append(0)
        for x in range(size):
            u, v = x * math.tau / size, y * math.tau / size
            dx, dy = 0.0, 0.0
            for i, j, strength, phase in ripples:
                wave = math.cos(i * u + j * v + phase) * strength
                dx -= i * wave
                dy -= j * wave
            length = math.sqrt(1 + dx * dx + dy * dy)
            rows.extend(round(127.5 * (1 + axis / length)) for axis in (dx, dy, 1))

    return rgb_png(size, rows)


def rgb_png(size, rows):
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    return (bytes.fromhex("89504e470d0a1a0a")
            + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def focus_texture():
    """Seamless light concentration ridges. G and B bend the second moving layer."""
    rng = random.Random(1857)
    size, cells = 256, 8
    points = [(.15+.7*rng.random(), .15+.7*rng.random()) for _ in range(cells*cells)]
    rows = bytearray()
    for y in range(size):
        rows.append(0)
        for x in range(size):
            u, v = x / size, y / size
            a, b = math.tau*u, math.tau*v
            dx = .72*math.sin(2*a+3*b) + .28*math.sin(5*a-4*b)
            dy = .72*math.sin(3*a-b) + .28*math.sin(4*a+7*b)
            px, py = cells*u+.35*dx, cells*v+.35*dy
            ix, iy = math.floor(px), math.floor(py)
            nearest, second = 20., 20.
            for j in range(iy-1, iy+2):
                for i in range(ix-1, ix+2):
                    sx, sy = points[(j % cells)*cells + i % cells]
                    d = (i+sx-px)**2 + (j+sy-py)**2
                    if d < nearest:
                        nearest, second = d, nearest
                    elif d < second:
                        second = d
            ridge = math.exp(-86*(math.sqrt(second)-math.sqrt(nearest))**2)
            rows.extend((round(255*ridge), round(127.5*(1+dx)), round(127.5*(1+dy))))
    return rgb_png(size, rows)


def make_bed_light(asset_tools, pattern):
    # A deferred light function modulates only the direct sun. Shadow maps,
    # occluding geometry and the actual light intensity apply to this pass.
    g = Graph(asset_tools, "BedSun")
    g.material.set_editor_property("material_domain", unreal.MaterialDomain.MD_LIGHT_FUNCTION)
    linear = unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR
    g.bind(custom_node(g, """
float3 p=World*.01;
float2 uv=(p.xy-Grid.xy)*Grid.z;
float margin=.5-max(abs(uv.x-.5),abs(uv.y-.5));
float distanceM=length(p-Eye*.01);
[branch] if(margin<=0. || Strength<=0. || distanceM>=30.) return 1.;
float2 levelSilt=Texture2DSampleLevel(Channel,ChannelSampler,uv,0).rg;
float depth=levelSilt.x-p.z;
float visible=smoothstep(.03,.16,depth)*(1.-smoothstep(.42,1.35,depth));
visible*=1.-smoothstep(.15,.80,levelSilt.y);
visible*=smoothstep(.015,.09,margin)*(1.-smoothstep(14.,30.,distanceM));
[branch] if(visible<.002) return 1.;
// Receiver-anchored projected ripples, moving at a few cm/s. A normalized
// light function can dim the gaps between bright ridges but never add light.
float2 pos=p.xy+depth*float2(.51,.52);
float2 a=pos*.31-Seconds*float2(.018,.034);
float lod=clamp(log2(max(distanceM*.19,1.)),0.,3.);
float3 wave=Texture2DSampleLevel(Pattern,PatternSampler,a,lod).rgb;
float2 b=float2(.8*pos.x-.6*pos.y,.6*pos.x+.8*pos.y)*.45;
b+=Seconds*float2(.027,-.023)+.064*(wave.gb-.5);
float other=Texture2DSampleLevel(Pattern,PatternSampler,b,lod+.5).r;
float ridge=saturate(.90*wave.r+.74*other);
return 1.-Strength*visible*(1.-ridge);
""", unreal.CustomMaterialOutputType.CMOT_FLOAT1, {
        "Grid":g.node("VectorParameter",parameter_name="Grid",default_value=unreal.LinearColor(0,0,0,0)),
        "World":g.node("WorldPosition"),"Eye":g.node("CameraPositionWS"),"Seconds":g.node("Time"),
        "Strength":g.node("ScalarParameter",parameter_name="Strength",default_value=.24),
        "Channel":g.node("TextureObjectParameter",parameter_name="Channel",texture=pattern,sampler_type=linear),
        "Pattern":g.node("TextureObject",texture=pattern,sampler_type=linear),
    }),PROPERTY.MP_EMISSIVE_COLOR)
    g.finish()


def make_water(asset_tools):
    with tempfile.TemporaryDirectory(prefix="MudWaves-") as folder:
        file = Path(folder) / "RiverWaves.png"
        file.write_bytes(water_texture())
        waves = import_texture(asset_tools, file, normal=True)
        file = Path(folder) / "RiverFocus.png"
        file.write_bytes(focus_texture())
        focus = import_texture(asset_tools, file, linear=True)
    for texture in (focus, waves):
        texture.set_editor_property("never_stream", True)
        texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE)
        if not ASSETS.save_loaded_asset(texture, only_if_is_dirty=False):
            raise RuntimeError(f"Could not persist water texture {texture.get_name()}")
    make_bed_light(asset_tools, focus)
    g = Graph(asset_tools, "River")
    g.material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_SINGLE_LAYER_WATER)
    g.material.set_editor_property("tangent_space_normal", False)
    water = g.node("SingleLayerWaterMaterialOutput")
    # UV1 holds signed local depth (metres) and the bed's suspended silt tint.
    # UV2 is the cross-section flow factor and the tributary flag.
    data={"Bed":g.node("TextureCoordinate",coordinate_index=1),
          "Flow":g.node("TextureCoordinate",coordinate_index=2)}
    scalar=unreal.CustomMaterialOutputType.CMOT_FLOAT1
    vec=unreal.CustomMaterialOutputType.CMOT_FLOAT3
    g.connect(custom_node(g,"""
float s=Bed.y*(1.-smoothstep(.15,2.4,Bed.x)*.48);
return lerp(float3(.00056,.00098,.00090),float3(.00235,.00202,.00115),s);
""",vec,data),water,"ScatteringCoefficients")
    g.connect(custom_node(g,"return lerp(float3(.0048,.0026,.0029),float3(.0051,.0055,.0078),Bed.y);",
                          vec,data),water,"AbsorptionCoefficients")
    g.connect(g.scalar(.16),water,"PhaseG")
    g.connect(g.color((.94,.97,.94)),water,"ColorScaleBehindWater")
    seconds=g.multiply(g.node("Time"),g.node("ScalarParameter",parameter_name="WaveRate",default_value=1.))
    normal=custom_node(g,"""
float2 p=UV;
// Advect in channel coordinates, with a second wind-driven train of capillary waves.
// A constant speed per channel avoids stretching UVs as game time increases.
float2 q=p+float2(.31*sin(.83*p.y+.4*p.x)+.115*sin(2.17*p.y-.61*p.x),
                  .25*sin(.7*p.x-.24*p.y)+.075*sin(1.63*p.x+1.45*p.y));
float2 drift=float2(.032,lerp(.29,.48,Flow.y))*Seconds;
float2 a=(q-drift)*float2(.25,.33);
float2 b=float2(.8*q.x+.6*q.y,.8*q.y-.6*q.x)*.73-Seconds*float2(.053,.081);
float2 c=(p-drift*.63)*1.59;
float2 x=Texture2DSample(Tex,TexSampler,a).rg*2.-1.;
float2 y=Texture2DSample(Tex,TexSampler,b).rg*2.-1.;
float2 z=Texture2DSample(Tex,TexSampler,c).rg*2.-1.;
float2 slope=.47*x+.31*float2(.8*y.x-.6*y.y,.6*y.x+.8*y.y)+.16*z;
float amp=(.28+.57*Flow.x)*smoothstep(.0,.24,Bed.x)*(1.-.82*smoothstep(1200.,7600.,Depth));
return normalize(Up+float3(lerp(slope,float2(slope.y,-slope.x),Flow.y)*amp,0));
""",vec,dict(data,UV=g.uv(1),Seconds=seconds,Depth=g.node("PixelDepth"),Up=g.node("VertexNormalWS"),
            Tex=g.node("TextureObject",texture=waves,sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)))
    g.bind(normal,PROPERTY.MP_NORMAL)
    g.bind(custom_node(g,"return lerp(float3(.017,.051,.041),float3(.086,.073,.038),Bed.y);",vec,data),PROPERTY.MP_BASE_COLOR)
    # Dielectric water F0 ≈ .0204. SingleLayerWater provides the grazing Fresnel.
    g.bind(g.scalar(.255),PROPERTY.MP_SPECULAR)
    g.bind(custom_node(g,"return .095+.105*Flow.x+.034*Bed.y+.066*smoothstep(1400.,6800.,Depth);",
                       scalar,dict(data,Depth=g.node("PixelDepth"))),PROPERTY.MP_ROUGHNESS)
    g.bind(custom_node(g,"return lerp(.012,.14+.076*Bed.y,smoothstep(.01,1.15,Bed.x));",scalar,data),PROPERTY.MP_OPACITY)
    g.finish()


def branch_texture():
    """Coverage, needle brightness and exposed wood, in the local UV of one bough."""
    rng = random.Random(9351)
    size = 512
    stride = 3*size+1
    rows = bytearray(stride*size)

    def shoot(x, y, dx, dy, radius, value, wood=False):
        steps = int(math.hypot(dx,dy)*1.3)+1
        ink = bytes((255, value, 255 if wood else 0))
        for i in range(steps):
            f = i/steps
            px, py = round(x+dx*f), round(y+dy*f)
            r = round(radius*(1-.83*f))
            for v in range(max(1,py-r),min(size-1,py+r+1)):
                a, b = max(1,px-r), min(size-1,px+r+1)
                if b>a:
                    rows[stride*v+1+3*a:stride*v+1+3*b] = ink*(b-a)

    shoot(256,511,0,-511,11,190,True)
    for side in (-1,1):
        for j in range(13):
            y = 501-j*38+rng.uniform(-8,8)
            dx = side*min(y*1.42,rng.uniform(136,210))
            dy = -min(y*.76,rng.uniform(74,126))
            shoot(256,y,dx,dy,4,162,True)
            for i in range(28):
                t = (i+rng.random())/28
                x0,y0 = 256+dx*t,y+dy*t
                length = rng.uniform(14,39)*(1-.32*t)
                ex,ey = side*length,(-1 if i%2 else .55)*length*rng.uniform(.52,1.3)
                tone = rng.randrange(137,221)
                shoot(x0,y0,ex,ey,3,tone)
                for n in range(11):
                    f = n/11
                    shoot(x0+ex*f,y0+ey*f,ex*.35+rng.uniform(-8,8),ey*.35+rng.uniform(-12,12),
                          1,min(250,tone+rng.randrange(-17,32)))
    return rgb_png(size,rows)


def make_palette(asset_tools, bark_maps, stone_maps):
    with tempfile.TemporaryDirectory(prefix="MudBranch-") as folder:
        file = Path(folder) / "ConiferSpray.png"
        file.write_bytes(branch_texture())
        spray = import_texture(asset_tools,file,linear=True)
    palette = {
        "Fieldstone": ((.23,.25,.24),.83,0),
        "Pine": ((0.032, 0.095, 0.042), 0.91, 0),
        "Bark": ((0.088, 0.051, 0.032), 0.91, 0),
        "Meadow": ((0.11, 0.17, 0.052), 0.91, 0),
        "Glass": ((0.014, 0.025, 0.031), 0.19, 0.0),
        "GoldMarker": ((0.76, 0.48, 0.026), 0.55, 0),
        "RedMarker": ((0.80, 0.11, 0.04), 0.55, 0),
        "Headlight": ((0.86, 0.80, 0.64), 0.31, 0.2),
        "AmberLamp": ((0.79, 0.26, 0.019), 0.26, 0.0),
        "RedLamp": ((0.43, 0.021, 0.012), 0.27, 0.0),
    }
    for name, (color, roughness, metallic) in palette.items():
        g = Graph(asset_tools, name)
        # The yard batches signs, windows and lamps as instanced meshes too.
        g.enable_instances()
        base = g.color(color)
        rough = g.scalar(roughness)
        metal = g.scalar(metallic)
        vec=unreal.CustomMaterialOutputType.CMOT_FLOAT3
        if name=="Fieldstone":
            g.material.set_editor_property("dithered_lod_transition", True)
            g.material.set_editor_property("tangent_space_normal", False)
            # Boulder caps have degenerate UVs. Sample all three planes and
            # project their gradients onto the actual world-space rock face.
            basis="""
float3 p=World*.0038;
float3 w=pow(abs(N),4);w/=max(.001,w.x+w.y+w.z);
"""
            frame={"World":g.node("WorldPosition"),"N":g.node("VertexNormalWS")}
            packed=custom_node(g,basis+"""
return Texture2DSample(Tex,TexSampler,p.xy)*w.z+
 Texture2DSample(Tex,TexSampler,p.xz)*w.y+Texture2DSample(Tex,TexSampler,p.yz)*w.x;
""",unreal.CustomMaterialOutputType.CMOT_FLOAT4,dict(frame,Tex=g.node("TextureObject",texture=stone_maps[0])))
            normal=custom_node(g,basis+"""
float3 slope=float3((Texture2DSample(Tex,TexSampler,p.xy).rg*2.-1.)*w.z,0);
slope.xz+=(Texture2DSample(Tex,TexSampler,p.xz).rg*2.-1.)*w.y;
slope.yz+=(Texture2DSample(Tex,TexSampler,p.yz).rg*2.-1.)*w.x;
return normalize(N+(slope-N*dot(slope,N))*.73*(1.-smoothstep(600.,4500.,Depth)));
""",vec,dict(frame,Depth=g.node("PixelDepth"),Tex=g.node("TextureObject",texture=stone_maps[1],
            sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)))
            g.bind(normal,PROPERTY.MP_NORMAL)
            base=custom_node(g,basis+"""
float3 v=Albedo.rgb;
float vein=sin(p.z*18.+p.y*6.+sin(p.x*4.)+v.r*7.);
float3 lichen=lerp(float3(1.,.98,.97),float3(.68,.81,.39),smoothstep(.57,.74,N.z)*smoothstep(.2,.37,v.r));
return v*lichen*(.62+.42*Seed+.075*vein);
""",vec,dict(frame,Albedo=packed,Seed=g.node("PerInstanceRandom")))
            rough=custom_node(g,"return clamp(Albedo.a+.04*N.z,.46,.96);",
                              unreal.CustomMaterialOutputType.CMOT_FLOAT1,dict(frame,Albedo=packed))
        if name=="Bark":
            g.material.set_editor_property("dithered_lod_transition", True)
            base,relief,rough=g.surface(bark_maps,g.uv(1.,5.))
            g.bind(attenuate_normal(g,relief,.72),PROPERTY.MP_NORMAL)
            # Roughest texels are the grooves in the generated height field.
            g.bind(custom_node(g,"return 1.-.14*smoothstep(.835,.93,R);",
                               unreal.CustomMaterialOutputType.CMOT_FLOAT1,{"R":rough}),PROPERTY.MP_AMBIENT_OCCLUSION)
        if name in ("Pine","Meadow"):
            g.material.set_editor_property("two_sided", True)
            g.material.set_editor_property("shading_model",unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
            g.material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
            g.material.set_editor_property("dithered_lod_transition", True)
            foliage={"UV":g.uv(1),"Seed":g.node("PerInstanceRandom"),"Depth":g.node("PixelDepth")}
            if name=="Pine":
                foliage["Branch"]=g.sample(spray,foliage["UV"],linear=True)
                base=custom_node(g,"""
float d=abs(UV.x-.5)*2.;
float t=1.-UV.y;
float3 hue=lerp(float3(.029,.069,.038),float3(.075,.118,.032),Seed);
float needles=Branch.g/max(.17,Branch.r);
float3 leaf=hue*(.50+.53*t+.20*d)*(.30+1.05*needles);
return lerp(leaf,float3(.070,.046,.026),saturate(Branch.b/max(.14,Branch.r)));
""",vec,foliage)
                transmission=custom_node(g,"""
float wood=saturate(Branch.b/max(.14,Branch.r));
return Base*float3(.68,.93,.46)*(1.-wood);
""",vec,dict(foliage,Base=base))
                rough=custom_node(g,"return lerp(.69,.86,saturate(Branch.b+.35*UV.y));",
                                  unreal.CustomMaterialOutputType.CMOT_FLOAT1,foliage)
                edge=custom_node(g,"""
float d=abs(UV.x-.5)*2.;
float lodFade=smoothstep(1200.,5000.,Depth);
// Keep mips from joining opposite edges across the UV seam at branch tips.
float serration=.83+.11*sin(72.*UV.y-8.*d)+.06*sin(129.*UV.y+3.*d);
float fringe=1.-smoothstep(serration-.055,serration+.035,d);
float coverage=saturate((Branch.r-.11)*(1.28+.54*lodFade))*fringe;
return lerp(coverage,saturate(1.40-d),lodFade*.34);
""",unreal.CustomMaterialOutputType.CMOT_FLOAT1,foliage)
            else:
                base=custom_node(g,"""
float3 blade=lerp(float3(.097,.154,.034),float3(.31,.296,.091),Seed);
return blade*(.45+.84*(1.-UV.y))*(1.-.17*abs(UV.x*2.-1.));
""",vec,foliage)
                edge=g.scalar(1.)
                transmission=g.multiply(base,g.color((.85,1.08,.54)))
                rough=custom_node(g,"return .66+.18*UV.y+.05*Seed;",
                                  unreal.CustomMaterialOutputType.CMOT_FLOAT1,foliage)
            # Let backlighting follow the actual light and shadow maps.
            g.bind(transmission,PROPERTY.MP_SUBSURFACE_COLOR)
            fade = g.node("MaterialFunctionCall")
            fade_function = ASSETS.load_asset("/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA")
            fade[0].set_material_function(fade_function)
            alpha = next(pin for pin in EDIT.get_material_expression_input_names(fade[0])
                         if str(pin).replace(" ", "").lower().startswith("alphathreshold"))
            g.connect(g.multiply(g.node("PerInstanceFadeAmount"),edge), fade, alpha)
            g.bind(fade, PROPERTY.MP_OPACITY_MASK)
        if name == "Glass":
            # Dark optical covers and depot glazing share the dielectric BRDF.
            # Do not brighten their pigment with another view-angle response.
            g.bind(g.scalar(.51), PROPERTY.MP_SPECULAR)
        g.bind(base, PROPERTY.MP_BASE_COLOR)
        g.bind(rough, PROPERTY.MP_ROUGHNESS)
        g.bind(metal, PROPERTY.MP_METALLIC)
        if name in ("GoldMarker", "RedMarker", "Headlight", "AmberLamp", "RedLamp"):
            glow = 0.20 if name in ("AmberLamp", "RedLamp") else 0.38
            g.bind(g.multiply(base, g.scalar(glow)), PROPERTY.MP_EMISSIVE_COLOR)
        g.finish()


def make_cab_glazing(asset_tools):
    g = Graph(asset_tools, "CabGlazing")
    g.material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    g.material.set_editor_property("two_sided", True)
    g.material.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    g.material.set_editor_property("screen_space_reflections", True)
    edge = g.node("Fresnel")
    # Surface lighting supplies dielectric Fresnel. Only the optical path
    # through the glass varies here. Avoid a second rim or constant glow.
    sign = g.node("TwoSidedSign")
    opacity = custom_node(g, "return lerp(.052,.15,saturate(Face)) + Fresnel*lerp(.082,.235,saturate(Face));",
                          unreal.CustomMaterialOutputType.CMOT_FLOAT1,{"Face":sign,"Fresnel":edge})
    tint = g.color((.068,.105,.112))
    g.bind(tint, PROPERTY.MP_BASE_COLOR)
    g.bind(opacity, PROPERTY.MP_OPACITY)
    g.bind(g.scalar(.132), PROPERTY.MP_ROUGHNESS)
    g.bind(g.scalar(.51), PROPERTY.MP_SPECULAR)
    g.finish()


def make_cab_interiors(asset_tools):
    # Keep the actual TextRender readout legible in shadow. The engine
    # binds each distance-field font page to the font parameter at runtime.
    g = Graph(asset_tools, "CabDigits")
    g.material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    g.material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    g.material.set_editor_property("opacity_mask_clip_value", .3333)
    glyph = g.node("FontSampleParameter", parameter_name="Font",
                   font=ASSETS.load_asset("/Engine/EngineFonts/RobotoDistanceField"))
    # Match the signed-distance ramp of UE's DefaultTextMaterialOpaque.
    # Clipping the raw field below its midpoint fills in 0, 6 and 8.
    coverage = g.node("LinearInterpolate", const_a=-90., const_b=90.)
    g.connect((glyph[0], "A"), coverage, "Alpha")
    g.bind(coverage, PROPERTY.MP_OPACITY_MASK)
    g.bind(g.multiply(g.node("VertexColor"), g.scalar(.56)), PROPERTY.MP_EMISSIVE_COLOR)
    g.finish()

    g = Graph(asset_tools, "CabLCD")
    base = g.color((.018,.035,.053))
    # Backlight remains on for the digital instruments. The work-light
    # switch dims the panel and lights the separate green telltale.
    switched = g.node("ScalarParameter", parameter_name="WorkLights",
                      use_custom_primitive_data=True, primitive_data_index=5, default_value=0.)
    backlight = g.lerp(g.scalar(1.16),g.scalar(.67),switched)
    g.bind(g.multiply(base,backlight),PROPERTY.MP_EMISSIVE_COLOR)
    g.bind(base,PROPERTY.MP_BASE_COLOR)
    g.bind(g.scalar(.31),PROPERTY.MP_ROUGHNESS)
    g.finish()


def build_materials(asset_tools):
    folder = Path(__file__).resolve().parent.parent / "art" / "surfaces"
    subprocess.run(["node", str(Path(__file__).with_name("prepare-surfaces.mjs"))], check=True)
    def normal_path(name):
        if name in ("Sand", "Clay", "Rock"):
            return folder / "Prepared" / f"{name}_Normal.png"
        return folder / f"{name}_Normal.jpg"
    surfaces = {
        name: (import_texture(asset_tools, folder / "Prepared" / f"{name}_Color.png"),
               import_texture(asset_tools, normal_path(name), normal=True))
        for name in ("Soil", "Mud", "Grass", "Gravel", "Sand", "Clay", "Rock")
    }
    make_ground(asset_tools, surfaces)
    make_cargo_materials(asset_tools, surfaces)
    make_water(asset_tools)
    bark=(import_texture(asset_tools,folder/"Prepared"/"Bark_Color.png"),
          import_texture(asset_tools,folder/"Prepared"/"Bark_Normal.png",normal=True))
    make_palette(asset_tools, bark, surfaces["Rock"])
    from unreal_machine_materials import make_finishes
    make_finishes(asset_tools, folder / "Prepared", surfaces["Mud"])
    make_cab_glazing(asset_tools)
    make_cab_interiors(asset_tools)
