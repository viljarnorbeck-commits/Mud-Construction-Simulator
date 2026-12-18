"""Layered vehicle finishes. All mapping is fixed to mesh UV0, including the moving tracks."""
import unreal


# Linear reflectance, roughness, exposed metal, relief, scour, ingrained soil.
FINISHES = {
    "Amber":    ((.69,.351,.023), .315, 0, .13, .13, .022),
    "Ochre":    ((.51,.224,.015), .37, 0, .16, .21, .033),
    "Teal":     ((.158,.256,.049), .29, 0, .11, .13, .021),
    "Chassis":  ((.047,.055,.063), .44, 0, .23, .25, .048),
    "Steel":    ((.34,.355,.37), .42, .94, .24, .45, .05),
    "WornSteel": ((.315,.286,.247), .48, .85, .42, .86, .10),
    "CuttingEdge": ((.53,.52,.49), .30, .98, .30, .99, .047),
    "DozerMouldboard": ((.435,.429,.397), .36, .96, .31, .75, .065),
    "BedLiner": ((.26,.237,.205), .55, .81, .40, .90, .14),
    "CylinderRod": ((.65,.66,.68), .195, 1, .034, .0, .0),
    "Rubber":   ((.014,.016,.018), .59, 0, .40, 0, .025),
    "Tyre":     ((.023,.024,.026), .725, 0, .66, 0, .09),
    "CabTrim":  ((.052,.059,.067), .57, 0, .38, 0, .0),
    "CabFloor": ((.024,.027,.031), .78, 0, .56, 0, .012),
    "CabLiner": ((.211,.209,.191), .89, 0, .43, 0, .0),
    "CabCloth": ((.059,.072,.089), .91, 0, .74, 0, .0),
}


def make_finishes(asset_tools, folder, mud_maps):
    from unreal_materials import Graph, PROPERTY, custom_node, import_texture
    masks = import_texture(asset_tools, folder / "Machine_Masks.png", linear=True)
    grain = import_texture(asset_tools, folder / "Machine_Normal.png", normal=True)
    vec = unreal.CustomMaterialOutputType.CMOT_FLOAT3
    for name, (color, roughness, metal, relief, scuff, grime) in FINISHES.items():
        g = Graph(asset_tools, name)
        g.enable_instances()
        # CPD 0..2 are the same in C++ and the optional JSON field. CPD 4 is
        # a relative size correction for the engine's unit primitives.
        state = g.node("VectorParameter", parameter_name="Deposit", use_custom_primitive_data=True,
                       primitive_data_index=0, default_value=unreal.LinearColor(0,0,0,0))
        correction = g.node("ScalarParameter", parameter_name="MetricCorrection",
                            use_custom_primitive_data=True, primitive_data_index=4, default_value=0.)
        scale = .625
        if name.startswith("Cab") or name == "Rubber":
            scale = 2.45
        if name == "CylinderRod":
            scale = 1.15
        uv = custom_node(g, "return UV * clamp(1.+Delta,.045,5.);",
                         unreal.CustomMaterialOutputType.CMOT_FLOAT2,
                         {"UV":g.uv(scale), "Delta":correction})
        packed = g.node("TextureSample", texture=masks,
                        sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        g.connect(uv, packed, "UVs")
        # Work surfaces have directional scuffing and burnished steel. Paint
        # only exposes bare metal at scratches. Soil always covers the metal.
        extra = ""
        if name == "DozerMouldboard":
            extra = """
float height=LocalUV.y+.085*(M.r-.5);
float paint=smoothstep(.86,1.19,height);
oxide+=.17*smoothstep(.68,1.1,height)+.13*(1.-smoothstep(.06,.16,height));
worn=max(worn,.66*(1.-smoothstep(.17,.61,height)));
bare*=1.-paint;
"""
        finish = custom_node(g, """
float wet=saturate(State.g);
float scratch=smoothstep(.035,.68,M.b);
float worn=saturate(scratch*Scuff);
float bare=Metal;
float oxide=BaseDirt*(.36+M.r*1.36);
""" + extra + """
float carried=saturate(State.r*(.32+1.24*M.r)+State.b*(.20+.57*M.r));
float mud=smoothstep(.54,.91,M.r+.59*Bits+.27*State.r);
float coverage=saturate(oxide+carried*.33+mud*State.r*.86);
float amount=saturate(coverage*(1.-.61*worn));
float r=Rough+(M.g-.5)*(.08+.27*Rough)+.045*(M.r-.5);
r=lerp(r,.235,worn*.75);
r=lerp(r,.865-.55*wet,amount);
r=lerp(r,.19,.56*wet*(1.-amount));
return float4(amount,saturate(r),saturate(lerp(bare,.97,worn)*(1.-amount)),worn);
""", unreal.CustomMaterialOutputType.CMOT_FLOAT4,
            {"State":state,"M":packed,"Bits":(packed[0],"A"),"Metal":g.scalar(metal),
             "BaseDirt":g.scalar(grime),"Scuff":g.scalar(scuff),"Rough":g.scalar(roughness),
             "LocalUV":g.uv(1)})
        def channel(key):
            out = g.node("ComponentMask", **{c:c==key for c in "rgba"})
            g.connect(finish,out,"")
            return out
        coverage, rough, metallic, abrasion = [channel(c) for c in "rgba"]
        pigment = g.color(color)
        if name == "DozerMouldboard":
            pigment = custom_node(g, "return lerp(Base,float3(.62,.304,.021),smoothstep(.86,1.19,P.y+.085*(M.r-.5)));",
                                  vec, {"Base":pigment,"P":g.uv(1),"M":packed})
        if name == "CabCloth":
            # Use filtered texture rather than sub-pixel sine waves on the upholstery.
            pigment = g.multiply(pigment,g.lerp(g.scalar(.83),g.scalar(1.17),(packed[0],"G")))
        dirt, clods, _ = g.surface(mud_maps,uv)
        base = custom_node(g, """
float3 substrate=lerp(Base*(.875+.25*M.g),float3(.49,.484,.46),Wear);
float3 powder=lerp(float3(.195,.126,.069),float3(.34,.257,.16),saturate(State.b*1.7));
float3 clay=lerp(powder,float3(.121,.066,.032),State.g);
float3 soil=clay*(.58+1.25*Earth+.46*M.g);
return lerp(substrate*(1.-.19*State.g),soil,Cover);
""",vec,{"Base":pigment,"M":packed,"Earth":dirt,"State":state,"Wear":abrasion,"Cover":coverage})
        normal = custom_node(g, """
float2 xy=Grain.xy*Strength+Clods.xy*Cover*.53;
return normalize(float3(xy,sqrt(saturate(1.-dot(xy,xy)))));
""",vec,{"Grain":g.sample(grain,uv,True),"Strength":g.scalar(relief),"Clods":clods,"Cover":coverage})
        g.bind(base,PROPERTY.MP_BASE_COLOR)
        g.bind(rough,PROPERTY.MP_ROUGHNESS)
        g.bind(metallic,PROPERTY.MP_METALLIC)
        g.bind(normal,PROPERTY.MP_NORMAL)
        g.bind(g.scalar(.34 if name in ("Rubber","Tyre") else .5),PROPERTY.MP_SPECULAR)
        g.finish()
