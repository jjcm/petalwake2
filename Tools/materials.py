"""Headless Unreal material build. The custom HLSL is editable in Tools/Shaders.
Default builds update every graph. PETAL_MATERIALS can restrict development builds.
"""

import os
from pathlib import Path

import unreal as u

A = u.AssetToolsHelpers.get_asset_tools()
L = u.EditorAssetLibrary
E = u.MaterialEditingLibrary
ROOT = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir())) / "Tools"
D = "/Game/"
T = {}
SELECT = os.environ.get("PETAL_MATERIALS", "").split()
REFRESH = os.environ.get("PETAL_REIMPORT", "").split()
linear = {
    "Drift",
    "Penumbra",
    "Bubbles",
    "Spindrift",
    "Spindle",
    "Venation",
    "ArchStone",
    "CrossSea",
    "Crust",
    "CloudShadow",
    "Summit",
    "Eddy",
    "Horizon",
    "Sowing",
    "Hydrology",
    "Wavefield",
    "Cloudbank",
    "CloudVolumes",
    "Shoals",
    "Fetch",
    "Cataract",
}
png = linear | {"Chart", "Relief", "Botany", "Cloudbank", "Canopy", "Grassland", "Weave"}


def load(name):
    if name in T:
        return T[name]
    if not L.does_asset_exist(D + name) or name in REFRESH:
        ext = ".hdr" if name.endswith("Sky") else ".png" if name in png else ".jpg"
        task = u.AssetImportTask()
        path = ROOT / "Scans" / (name + ext)
        assert path.exists(), path
        settings = dict(
            filename=str(path),
            destination_path="/Game",
            automated=True,
            save=True,
            replace_existing=True,
            replace_existing_settings=True,
        )
        for k, v in settings.items():
            task.set_editor_property(k, v)
        A.import_asset_tasks([task])
    tex = L.load_asset(D + name)
    assert tex, name
    if name.endswith("nor_dx"):
        tex.set_editor_property("compression_settings", u.TextureCompressionSettings.TC_NORMALMAP)
    if name.endswith(("nor_dx", "Rough")) or name in linear:
        tex.set_editor_property("srgb", False)
    if name in (
        "Penumbra",
        "Crust",
        "CloudShadow",
        "Summit",
        "Eddy",
        "Horizon",
        "Hydrology",
        "Relief",
        "Wavefield",
        "Cloudbank",
        "CloudVolumes",
        "Fetch",
        "Cataract",
    ):
        tex.set_editor_property("compression_settings", u.TextureCompressionSettings.TC_DEFAULT)
        tex.set_editor_property("srgb", name == "Relief")
        tex.set_editor_property("never_stream", True)
    if name in ("Drift", "Bubbles", "Spindrift", "Spindle", "CrossSea", "Venation"):
        tex.set_editor_property("compression_settings", u.TextureCompressionSettings.TC_BC7)
        tex.set_editor_property("never_stream", True)
    if name == "Chart":
        tex.set_editor_property("compression_settings", u.TextureCompressionSettings.TC_BC7)
        tex.set_editor_property("never_stream", True)
        tex.set_editor_property("srgb", True)
    if name in ("Shoals", "ArchStone"):
        tex.set_editor_property(
            "compression_settings", u.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP
        )
        tex.set_editor_property("never_stream", True)
    # Runtime-generated geometry can cross a new tile in a fraction of
    # a second. These small, heavily reused sources stay at full resolution.
    if name in ("Botany", "Sowing") or name.startswith(
        ("Bark", "Powder", "AlpineD", "Alpinenor", "Sward", "Ledge", "Fault", "Gravel", "Loam", "Trampled")
    ):
        tex.set_editor_property("never_stream", True)
    L.save_loaded_asset(tex)
    T[name] = tex
    return tex


def node(cls, x=-900, y=0, **kw):
    n = E.create_material_expression(m, getattr(u, "MaterialExpression" + cls), x, y)
    for k, v in kw.items():
        n.set_editor_property(k, v)
    return n


def prop(n, p):
    assert E.connect_material_property(n, "", getattr(u.MaterialProperty, "MP_" + p)), p


def mat(name, unlit=False, mode="OPAQUE", world_normal=False, instanced=False):
    global m, inputs, row
    m = (
        L.load_asset(D + name)
        if L.does_asset_exist(D + name)
        else A.create_asset(name, "/Game", u.Material, u.MaterialFactoryNew())
    )
    E.delete_all_material_expressions(m)
    m.set_editor_property("two_sided", True)
    m.set_editor_property(
        "shading_model", getattr(u.MaterialShadingModel, "MSM_UNLIT" if unlit else "MSM_DEFAULT_LIT")
    )
    m.set_editor_property("blend_mode", getattr(u.BlendMode, "BLEND_" + mode))
    m.set_editor_property("tangent_space_normal", not world_normal)
    if instanced:
        m.set_editor_property("used_with_instanced_static_meshes", True)
    if mode == "MASKED":
        m.set_editor_property("opacity_mask_clip_value", 0.34)
    c = node("VertexColor", -1330, -220)
    inputs = {"C": (c, ""), "Flex": (c, "A")}
    for j, (key, cls) in enumerate(
        [("Pos", "WorldPosition"), ("V", "CameraVectorWS"), ("Sec", "Time"), ("UV", "TextureCoordinate")]
    ):
        inputs[key] = (node(cls, -1310, 205 * j), "")
    row = -430


def vector(key, value=(0, 0, 0)):
    inputs[key] = (
        node(
            "VectorParameter",
            -1300,
            len(inputs) * 150,
            parameter_name=key,
            default_value=u.LinearColor(*value, 1),
        ),
        "",
    )


def code(key):
    return (ROOT / "Shaders" / (key + ".ush")).read_text()


def custom(src, p, args, scalar=False, opacity=False, outputs=()):
    global row
    ins = []
    for key in args.split():
        i = u.CustomInput()
        i.set_editor_property("input_name", key)
        ins.append(i)
    n = node(
        "Custom",
        -460,
        row,
        code=src,
        description=p,
        inputs=ins,
        output_type=u.CustomMaterialOutputType.CMOT_FLOAT1
        if scalar
        else u.CustomMaterialOutputType.CMOT_FLOAT3,
    )
    if opacity:
        outputs = (("Thickness", 1, "OPACITY"),)
    ports = []
    for label, size, slot in outputs:
        extra = u.CustomOutput()
        extra.set_editor_property("output_name", label)
        extra.set_editor_property(
            "output_type", getattr(u.CustomMaterialOutputType, "CMOT_FLOAT" + str(size))
        )
        ports.append(extra)
    if ports:
        n.set_editor_property("additional_outputs", ports)
    row += 160 + len(ins) * 22
    for key in args.split():
        a, b = inputs[key]
        assert E.connect_material_expressions(a, b, n, key), key
    prop(n, p)
    for label, size, slot in outputs:
        assert E.connect_material_property(n, label, getattr(u.MaterialProperty, "MP_" + slot))


def constant(p, val):
    global row
    prop(node("Constant", -410, row, r=val), p)
    row += 150


def save():
    L.save_loaded_asset(m, False)
    u.log("Updated graph " + m.get_name())


def textures(**bindings):
    for i, (key, name) in enumerate(bindings.items()):
        typ = (
            "NORMAL"
            if "nor" in name
            else "LINEAR_COLOR"
            if name.endswith(("Rough", "Sky")) or name in linear
            else "COLOR"
        )
        inputs[key] = (
            node(
                "TextureObject",
                -1770 - (i // 7) * 360,
                -400 + (i % 7) * 250,
                texture=load(name),
                sampler_type=getattr(u.MaterialSamplerType, "SAMPLERTYPE_" + typ),
            ),
            "",
        )


def runtime_map(key, y):
    inputs[key] = (
        node(
            "TextureObjectParameter",
            -1770,
            y,
            parameter_name=key,
            texture=load("Wavefield"),
            sampler_type=u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR,
        ),
        "",
    )


def footsteps():
    for name in ("Balcony", "BootL", "BootR", "Paws", "HostL", "HostR"):
        vector(name, (0, 0, -2400))
    return " Balcony BootL BootR Paws HostL HostR"


def contact_map():
    runtime_map("Footing", 1483)
    for j in range(6):
        vector(f"Home{j}")
    return " Footing Home0 Home1 Home2 Home3 Home4 Home5" + footsteps()


def wanted(name):
    return not SELECT or name in SELECT


if wanted("Chart"):
    load("Chart")

if wanted("Ground"):
    mat("Ground", world_normal=True)
    textures(
        Survey="Relief",
        SnowData="Crust",
        Drift="Drift",
        Snow="PowderDiffuse",
        IceN="Powdernor_dx",
        Channel="Hydrology",
        Turf="AlpineDiffuse",
        Blade="SwardDiffuse",
        Sowing="Sowing",
        Layer="LedgeDiffuse",
        Crack="FaultDiffuse",
        Boulder="RockDiffuse",
        Pebble="GravelDiffuse",
        TurfN="Alpinenor_dx",
        CliffN="Ledgenor_dx",
        RockN="Rocknor_dx",
        ChipN="Gravelnor_dx",
        FaultN="Faultnor_dx",
        EarthMap="LoamDiffuse",
        EarthN="Loamnor_dx",
        VergeMap="TrampledDiffuse",
        VergeN="Tramplednor_dx",
    )
    inputs["Wear"] = (node("TextureCoordinate", -1290, 735, coordinate_index=1), "")
    inputs["Press"] = (node("TextureCoordinate", -1290, 817, coordinate_index=2), "")
    inputs["Eye"] = (node("CameraPositionWS", -1290, 885), "")
    runtime_map("Blossoms", 1282)
    runtime_map("Harvest", 2380)
    vector("Regrowth")
    runtime_map("Meltbeds", 1960)
    runtime_map("Riffles", 1720)
    runtime_map("ChannelHeight", 1860)
    runtime_map("Rollers", 2110)
    inputs["SeaTime"] = (
        node("ScalarParameter", -1320, 2280, parameter_name="SeaTime", default_value=0.0),
        "",
    )
    custom(
        code("soles") + code("footing") + code("geology") + code("rock_color").replace("// HARVEST", code("harvest")),
        "BASE_COLOR",
        "C Flex Pos V Sec Survey SnowData Drift Meltbeds Snow Channel Turf Blade Sowing Layer Crack Boulder Pebble Eye UV Blossoms Riffles ChannelHeight Rollers SeaTime Harvest Regrowth Wear Press EarthMap VergeMap"
        + contact_map(),
    )
    custom(
        code("geology") + code("rock_normal"),
        "NORMAL",
        "C Flex UV Pos V Survey SnowData Drift Meltbeds IceN Channel TurfN CliffN RockN ChipN FaultN Wear Press EarthN VergeN",
    )
    custom(
        """float2 uv=Pos.xy/512200.+.5;
float wet=smoothstep(.45,.52,Texture2DSample(Channel,ChannelSampler,uv).g);
wet*=1.-smoothstep(128.,453.,Pos.z)*smoothstep(68000.,93300.,Pos.x);
float water=Texture2DSampleLevel(ChannelHeight,ChannelHeightSampler,saturate(uv),0.).r*1638.375;
float edge=(1.-smoothstep(.034,.38,Pos.z*.01-water))*smoothstep(.21,1.89,water);
return lerp(.896,.39,max(edge,wet))-.217*Wear.y;""",
        "ROUGHNESS",
        "Pos Channel ChannelHeight Wear",
        True,
    )
    constant("SPECULAR", 0.29)
    save()

if wanted("Shale"):
    mat("Shale", instanced=True)
    textures(Cast="FaultDiffuse", Spall="GravelDiffuse", Ledge="RockDiffuse", Rind="Rocknor_dx")
    inputs["Variant"] = (node("PerInstanceRandom", -1350, 1145), "")
    inputs["Side"] = (node("TwoSidedSign", -1300, 830), "")
    custom(code("shale"), "BASE_COLOR", "C Flex UV Pos Variant Cast Spall Ledge")
    custom(
        """
float2 coord=Pos.xy*.0047+float2(-.66,.747)*Pos.z*.0043;
float2 n=UnpackNormalMap(Texture2DSample(Rind,RindSampler,coord)).xy;
return normalize(float3(.827*n,Side));
""",
        "NORMAL",
        "Pos Side Rind",
    )
    custom("return .286+.496*Flex;", "ROUGHNESS", "Flex", True)
    constant("SPECULAR", 0.318)
    save()


def moving_mesh():
    # Extra UV channels store the displacement back to the prior pose.
    inputs["FormerXY"] = (node("TextureCoordinate", -1310, 1300, coordinate_index=1), "")
    inputs["FormerZ"] = (node("TextureCoordinate", -1310, 1470, coordinate_index=2), "")
    previous = node("PreviousFrameSwitch", -862, 1780)
    for pin, weight in [("Current Frame", 0.0), ("Previous Frame", 1.0)]:
        flag = node("Constant", -1310, 1660 + int(weight) * 147, r=weight)
        assert E.connect_material_expressions(flag, "", previous, pin)
    inputs["Previous"] = (previous, "")
    custom(
        "return float3(FormerXY,FormerZ.x)*Previous;", "WORLD_POSITION_OFFSET", "FormerXY FormerZ Previous"
    )


if wanted("Paint"):
    mat("Paint")
    prop(inputs["C"][0], "BASE_COLOR")
    constant("ROUGHNESS", 0.83)
    constant("SPECULAR", 0.25)
    save()

if wanted("Glow"):
    mat("Glow", True)
    textures(Tissue="Venation")
    custom(code("flake"), "EMISSIVE_COLOR", "C UV Tissue")
    moving_mesh()
    save()


def deform(name):
    # Supply the actual previous bend to Unreal's velocity pass. This
    # avoids dragging bright edges across the background during a bank.
    vector(name)
    vector("Old" + name)
    switch = node("PreviousFrameSwitch", -862, len(inputs) * 147)
    assert E.connect_material_expressions(inputs[name][0], "", switch, "Current Frame")
    assert E.connect_material_expressions(inputs["Old" + name][0], "", switch, "Previous Frame")
    inputs[name] = (switch, "")


for name in ["Canopy", "Breeze", "Potted", "Verdure"]:
    if not wanted(name):
        continue
    leafy = name == "Canopy"
    grass = name == "Verdure"
    mat(name, mode="MASKED" if leafy or grass else "OPAQUE", instanced=True)
    m.set_editor_property("shading_model", u.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    inputs["Eye"] = (node("CameraPositionWS", -1290, 877), "")
    inputs["Side"] = (node("TwoSidedSign", -1300, 830), "")
    inputs["Plant"] = (node("PerInstanceRandom", -1350, 1145), "")
    if leafy:
        textures(Frond="Botany", Bark="BarkDiffuse", Rind="Barknor_dx")
        src = "float4 b=Texture2DSample(Frond,FrondSampler,UV); if(UV.y<.0025)b=1.;"
        custom(src + code("canopy"), "BASE_COLOR", "C Frond Bark UV Pos Plant")
        custom(
            """
float2 n=UnpackNormalMap(Texture2DSample(Rind,RindSampler,UV+float2(Plant,Plant*.27))).xy;
return normalize(float3(n*.796*(1.-step(-.5,UV.y)),Side));
""",
            "NORMAL",
            "UV Side Rind Plant",
        )
        custom(
            src
            + """
float range=length(Eye-Pos)*.01;
float leaf=step(.0025,UV.y);
float shot=smoothstep(.56+leaf*.53,1.82+leaf*1.132,range);
// Use the actual bent plane for this test. The artist's normals on
// soft crowns deliberately point away from the centre of each cluster.
float3 face=cross(ddx(Pos),ddy(Pos));
float cosine=abs(dot(face,Eye-Pos))*rsqrt(max(1.e-10,dot(face,face)*dot(Eye-Pos,Eye-Pos)));
float slot=floor(UV.x*4.)+4.*floor(UV.y*4.);
float shoots=leaf*float((slot>=2. && slot<=5.) || slot==10. || slot==15.);
float side=1.-smoothstep(.034,.241,cosine);
shot*=1.-shoots*side*(1.-smoothstep(7.,34.,range));
float dither=frac(52.982*frac(dot(floor(Pos.xy*.39)+floor(Pos.z*.48),float2(.06711,.005837))));
return b.a*step(dither,shot);
""",
            "OPACITY_MASK",
            "Frond UV Pos Eye",
            True,
        )
        custom(src + "return C*b.rgb*(.031+step(-.5,UV.y)*.29);", "SUBSURFACE_COLOR", "C Frond UV")
        custom(
            src
            + """
float pink=step(.0025,UV.y)*smoothstep(.097,.391,b.r-b.g);
return C*b.rgb*(.022+step(-.5,UV.y)*.035+.068*pink);
""",
            "EMISSIVE_COLOR",
            "C Frond UV",
        )
    elif grass:
        textures(Frond="Botany")
        custom("return float3(0,0,Side);", "NORMAL", "Side")
        custom(code("grass"), "BASE_COLOR", "C UV Plant Frond Pos")
        custom(
            "float4 bunch=Texture2DSample(Frond,FrondSampler,UV);return UV.y>.5?bunch.a:1.;",
            "OPACITY_MASK",
            "UV Frond",
            True,
        )
        src = "float3 b=Texture2DSample(Frond,FrondSampler,UV).rgb;float3 col=C*(UV.y>.5?b:1.);"
        custom(src + "return col*.376;", "SUBSURFACE_COLOR", "C Frond UV")
        custom(src + "return col*.051;", "EMISSIVE_COLOR", "C Frond UV")
    else:
        textures(Tissue="Venation")
        fabric = code("tissue")
        custom(
            fabric
            + """
float2 slope=(veins.xy*2.-1.)*detail*(leaf>.5?.69:.61);
return normalize(float3(slope*Side,Side));
""",
            "NORMAL",
            "UV Plant Side Tissue",
        )
        custom(fabric + code("floret"), "BASE_COLOR", "C UV Plant Tissue")
        custom(
            fabric
            + """
float transmission=.396-detail*(veins.a-.452)*.494-.069*leaf;
return C*transmission;
""",
            "SUBSURFACE_COLOR",
            "C UV Plant Tissue",
        )
        custom("return C*(.048+.013*step(4.,UV.y));", "EMISSIVE_COLOR", "C UV")
    meadow = name in ("Breeze", "Verdure")
    # Compile the same gust function used by the courier, smoke, pollen
    # and loose leaves into the foliage vertex shader.
    weather = (
        "float wx=Pos.x*.01, wy=Pos.y*.01, wt=Sec;\n"
        + (ROOT.parent / "Source" / "Petalwake" / "Breeze.inl").read_text()
    )
    if meadow:
        runtime_map("BentStems", 1910)
        deform("BendGrid")
        for contact in ("Underfoot", "Walker", "Handle", "Kitten"):
            deform(contact)
        # Instance space keeps the pivot at a single plant's roots even
        # when a whole plot shares the same rendering component.
        origin = node("Constant3Vector", -1730, 2070, constant=u.LinearColor(0, 0, 0, 0))
        pivot = node(
            "TransformPosition",
            -1360,
            2070,
            transform_source_type=u.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_INSTANCE,
            transform_type=u.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD,
        )
        assert E.connect_material_expressions(origin, "", pivot, "")
        inputs["Root"] = (pivot, "")
        inputs["Fade"] = (node("PerInstanceFadeAmount", -1360, 2230), "")
        wind = weather + ("bool flower=false;" if grass else "bool flower=true;") + code("leeward")
        params = "Pos Sec Flex BendGrid BentStems Eye Plant Root Fade Underfoot Walker Handle Kitten"
        if not grass:
            runtime_map("Harvest", 2490)
            deform("Regrowth")
            wind = wind.replace("// HARVEST", code("harvest") + "\ncover*=flowering*flowering;")
            params += " Harvest Regrowth"
        custom(wind, "WORLD_POSITION_OFFSET", params)
    else:
        for data in ("Passing", "Velocity", "Trail"):
            deform(data)
        wind = weather + ("float localScale=.79;" if leafy else "float localScale=.43;") + code("wind")
        custom(wind, "WORLD_POSITION_OFFSET", "Pos Sec Flex Passing Velocity Trail Plant")
    constant("SPECULAR", 0.19)
    constant("ROUGHNESS", 0.83)
    save()

if wanted("Daylight"):
    mat("Daylight", True)
    m.set_editor_property("material_domain", u.MaterialDomain.MD_LIGHT_FUNCTION)
    m.set_editor_property("two_sided", False)
    textures(CloudCover="CloudShadow", Penumbra="Penumbra")
    vector("Cirrus")
    vector("AirShift")
    runtime_map("RidgeDepth", 1179)
    custom(
        code("daylight").replace("/* PROJECTION */", code("sunlight")),
        "EMISSIVE_COLOR",
        "Pos CloudCover AirShift RidgeDepth Penumbra Cirrus",
    )
    save()

if wanted("Firmament"):
    mat("Firmament", True)
    textures(Env="AlpineSky", Banks="Horizon", Waves="Wavefield")
    vector("Cirrus")
    inputs["Eye"] = (node("CameraPositionWS", -1330, 975), "")
    m.set_editor_property("is_sky", True)
    custom(code("sky") + code("banks") + code("sun"), "EMISSIVE_COLOR", "V Env Sec Banks Eye Waves Cirrus")
    save()

if wanted("Tide"):
    # The bathymetry reflection, sky and sun lobe are all evaluated by the
    # surface shader. A second specular lobe washes out the grazing angles.
    mat("Tide", True, world_normal=True)
    inputs["Eye"] = (node("CameraPositionWS", -1300, 880), "")
    textures(
        Env="AlpineSky",
        WaterMap="Hydrology",
        Waves="Wavefield",
        Land="Relief",
        Shingle="GravelDiffuse",
        Isles="Shoals",
        Train="Fetch",
        Bubbles="Bubbles",
        CrossSea="CrossSea",
        Banks="Horizon",
        CloudCover="CloudShadow",
        Penumbra="Penumbra",
        Gate="ArchStone",
    )
    vector("Cirrus")
    vector("GateOrigin")
    vector("AirShift")
    runtime_map("DepthGrid", 630)
    runtime_map("Reefs", 1061)
    runtime_map("Rollers", 1992)
    runtime_map("RidgeDepth", 1471)
    runtime_map("Riffles", 1247)
    runtime_map("Waterline", 1285)
    vector("Sections")
    vector("Keel", (139.75, 188.394, .03665))
    flock = "Hen Chick1 Chick2 Chick3 Chick4 HenFlow Young1 Young2 Young3 Young4"
    for label in flock.split():
        vector(label)
    runtime_map("Tracks", 875)
    runtime_map("Reflection", 1790)
    # The map can stop the simulation mid-flight. Feed the material
    # the same clock as the spray integrator, including for velocities.
    time_switch = node("PreviousFrameSwitch", -845, 2210)
    for pin, key, y in [("Current Frame", "SeaTime", 2180), ("Previous Frame", "LastSeaTime", 2320)]:
        value = node("ScalarParameter", -1300, y, parameter_name=key, default_value=0.0)
        assert E.connect_material_expressions(value, "", time_switch, pin)
    inputs["Sec"] = (time_switch, "")
    vector("MirrorForward")
    vector("MirrorRight")
    vector("MirrorUp")
    vector("MirrorPlane")
    vector("WakeGrid")
    vector("Skimmer")
    vector("FlightAxis")
    custom(code("swell"), "WORLD_POSITION_OFFSET", "C Pos Sec Rollers")
    surface = code("waves") + code("water").replace("/* REFLECTED_BANKS */", code("banks"))
    surface = surface.replace("/* PROJECTION */", code("sunlight"))
    surface = surface.replace("/* ROCK_SECTIONS */", code("waterline") + "\n" + code("duckwake"))
    custom(
        surface,
        "EMISSIVE_COLOR",
        "C Flex Pos Sec V Waves Env WaterMap Land DepthGrid Tracks WakeGrid UV Shingle Eye Isles Train CrossSea Banks Skimmer FlightAxis Reefs Riffles Waterline Sections Keel CloudCover AirShift Gate GateOrigin RidgeDepth Reflection MirrorForward MirrorRight MirrorUp MirrorPlane Rollers Bubbles Penumbra Cirrus " + flock,
    )
    save()

for name in ["Tailor", "Drape", "Thatch", "Millinery"]:
    if not wanted(name):
        continue
    mat(name, world_normal=True)
    inputs["Local"] = (node("LocalPosition", -1300, 818), "")
    inputs["Edge"] = (node("Fresnel", -1300, 1050, exponent=3.2, base_reflect_fraction=0.014), "")
    textures(Fiber="Spindle")
    cloth = (
        "bool cap="
        + ("true;" if name == "Millinery" else "false;")
        + "bool explicitSeams="
        + ("false;" if name == "Thatch" else "true;")
        + code("velvet")
    )
    if name == "Thatch":
        deform("Bend")
        deform("Motion")
        cloth = code("rushes")
    material_inputs = "C Flex Local UV Pos V Fiber"
    if name == "Millinery":
        # Glue the nap to the undeformed felt. PreviousFrameSwitch
        # supplies the same bend to the shading and motion passes.
        inputs["Local"][0].set_editor_property(
            "included_offsets", u.PositionIncludedOffsets.EXCLUDE_OFFSETS
        )
        inputs["Pos"][0].set_editor_property(
            "world_position_shader_offset", u.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE
        )
        bend = "Tip Curl Scallop Wave Crease"
        for key in bend.split():
            deform(key)
        material_inputs += " " + bend
        basis = code("brim")
        assert cloth.count("// FELT_NORMAL") == 1
        cloth = cloth.replace("// FELT_NORMAL", "{\n" + basis + code("felt_normal") + "}\n")
    custom(
        cloth,
        "BASE_COLOR",
        material_inputs,
        outputs=(("StitchNormal", 3, "NORMAL"), ("SurfaceRoughness", 1, "ROUGHNESS")),
    )
    custom("return 1.-smoothstep(.16,.31,Flex);", "METALLIC", "Flex", True)
    if name == "Thatch":
        custom(code("sunlit_straw"), "EMISSIVE_COLOR", "C Edge UV V Motion Sec")
    else:
        custom("return C*(.054+.39*Edge)+float3(.096,.061,.03)*Edge;", "EMISSIVE_COLOR", "C Edge")
    if name == "Drape":
        moving_mesh()
    if name == "Thatch":
        custom(code("straw"), "WORLD_POSITION_OFFSET", "Sec UV Local Bend Motion")
    if name == "Millinery":
        custom(
            basis + "return TransformLocalVectorToWorld(Parameters,offset);",
            "WORLD_POSITION_OFFSET", "Local " + bend,
        )
    save()

if wanted("Pollen"):
    mat("Pollen", True, "TRANSLUCENT")
    textures(Vortex="Spindrift")
    vector("ToSaddle")
    inputs["Puff"] = (node("TextureCoordinate", -1240, 1250, coordinate_index=1), "")
    custom(code("spindrift"), "EMISSIVE_COLOR", "UV C Flex V Puff Vortex ToSaddle", opacity=True)
    save()

for name in ["Mist", "Motes", "Foam"]:
    if not wanted(name):
        continue
    mat(name, True, "ADDITIVE" if name == "Motes" else "TRANSLUCENT")
    if name == "Foam":
        textures(Waves="Wavefield", Airy="Cataract")
        custom(code("foam"), "OPACITY", "UV Waves Airy Flex Sec", True)
        custom("return C*1.59;", "EMISSIVE_COLOR", "C")
    else:
        custom("float2 d=UV*2.-1.;return Flex*pow(saturate(1.-dot(d,d)),1.91);", "OPACITY", "UV Flex", True)
        custom("return C*" + ("3.4;" if name == "Motes" else "1.35;"), "EMISSIVE_COLOR", "C")
    save()

if wanted("Foundry"):
    mat("Foundry", world_normal=True)
    textures(
        Grain="BeechDiffuse",
        GrainN="Beechnor_dx",
        Split="HewnDiffuse",
        SplitN="Hewnnor_dx",
        SplitR="HewnRough",
        Stucco="RoughcastDiffuse",
        StuccoN="Roughcastnor_dx",
        Shingle="SlateDiffuse",
        ShingleN="Slatenor_dx",
        Block="BlocksDiffuse",
        BlockN="Blocksnor_dx",
        Glazing="AlpineSky",
        Fiber="Spindle",
    )
    runtime_map("Footing", 1483)
    custom(
        code("soles") + code("joinery") + code("joinery_color"),
        "BASE_COLOR", "C Flex Pos UV Grain Shingle Block Footing Fiber Split Stucco" + footsteps(),
    )
    custom(code("joinery") + code("joinery_normal"), "NORMAL", "Flex UV Pos V GrainN ShingleN BlockN Fiber SplitN StuccoN")
    custom(code("joinery") + "return .86*metal;", "METALLIC", "Flex", True)
    custom(
        code("joinery") + """
float pores=Texture2DSample(SplitR,SplitRSampler,UV.yx).r;
return .87-.63*glass-.54*metal-.17*timber-.14*roof+hewn*(pores-.5)*.47;
""", "ROUGHNESS", "Flex UV SplitR", True
    )
    custom(code("joinery") + code("window"), "EMISSIVE_COLOR", "C Flex UV Pos V Glazing")
    save()

if wanted("Causeway"):
    mat("Causeway", world_normal=True)
    textures(Court="CourtDiffuse", CourtN="Courtnor_dx", Crag="CobbleDiffuse",
             CragN="Cobblenor_dx", Cut="QuarryDiffuse", CutN="Quarrynor_dx")
    custom(code("soles")+code("footing")+code("causeway"),
           "BASE_COLOR", "C Flex Pos UV V Court Crag Cut CourtN CragN CutN"+contact_map(),
           outputs=(("Patina",3,"NORMAL"),("Polish",1,"ROUGHNESS")))
    constant("SPECULAR",.31)
    save()

if wanted("Firn"):
    mat("Firn")
    textures(Snow="PowderDiffuse", IceN="Powdernor_dx")
    # SnowOrigin follows the courtyard. The boot atlas uses a finer
    # projection than the tileable texture on the roof and log piles.
    runtime_map("Imprints", 1781)
    vector("SnowOrigin")
    vector("SnowAxis")
    custom(code("soles") + code("footing") + code("firn"), "BASE_COLOR",
           "C Flex UV Snow IceN Pos Imprints SnowOrigin SnowAxis" + contact_map(),
           outputs=(("Frost", 3, "NORMAL"), ("Slick", 1, "ROUGHNESS")))
    constant("SPECULAR", 0.31)
    custom(
        """
float2 tile=UV*374.;
float speck=frac(52.982*frac(dot(floor(tile),float2(.06711,.005837))));
float3 halfV=normalize(V+float3(.545,-.733,.407));
float flash=pow(saturate(halfV.z),5.)*smoothstep(.987,.999,speck);
flash*=1.-smoothstep(.31,1.14,max(fwidth(tile.x),fwidth(tile.y)));
return C*(float3(.044,.057,.074)*(.67+.33*Flex)+flash*.53);
""",
        "EMISSIVE_COLOR",
        "V C UV Flex",
    )
    save()

if wanted("Hinterland"):
    mat("Hinterland", world_normal=True)
    textures(Layer="LedgeDiffuse", Crack="FaultDiffuse", Beds="Ledgenor_dx", Cast="Faultnor_dx")
    custom(code("range"), "BASE_COLOR", "C Flex Pos Layer Crack")
    custom(code("range_normal"), "NORMAL", "C UV Pos Beds Cast")
    constant("ROUGHNESS", 1.0)
    constant("SPECULAR", 0.0)
    save()

if wanted("Wisp"):
    mat("Wisp", True, "TRANSLUCENT")
    textures(Waves="Wavefield")
    custom(code("wisp"), "OPACITY", "UV Sec Waves Flex", True)
    custom(
        """
// Cool spray scatters a thin primary bow about the anti-solar direction.
// Smoke is warmer, with no refracted component.
float spray=smoothstep(.063,.18,C.b-C.r);
float azimuth=dot(V,normalize(float3(.545,-.733,.407)));
float3 angle=(azimuth-float3(.742,.752,.763))*82.;
float3 spectrum=exp(-angle*angle);
return C*1.28+spray*spectrum*float3(.981,.788,.956);
""",
        "EMISSIVE_COLOR",
        "C V",
    )
    save()

if wanted("Falls"):
    mat("Falls", True, "TRANSLUCENT")
    textures(Waves="Wavefield", Airy="Cataract")
    vector("Courier", (0, 0, -2400))
    inputs["Eye"] = (node("CameraPositionWS", -1270, 993), "")
    custom(code("runoff"), "EMISSIVE_COLOR", "UV Sec Waves Airy Flex C Pos Eye Courier", opacity=True)
    custom(
        """
float lane=round(C.r*255.);
float time=Sec*(.88+.29*frac(lane*.71))-UV.y*2.7;
float t=saturate(UV.y);
float sway=smoothstep(.035,.796,t)*lerp(1.,.61,step(63.,lane));
sway*=1.-.487*step(94.5,lane);
float eddy=sin(time*2.708+UV.x*4.11+lane*2.643)+.486*cos(time*3.183+lane);
return float3(36.*sin(time*1.483+lane)+24.*eddy,26.*cos(time*1.937+lane)+13.*eddy,
               6.*sin(time*3.+lane))*sway;

""",
        "WORLD_POSITION_OFFSET",
        "UV Sec C",
    )
    save()


if wanted("Airlight"):
    mat("Airlight", True, "TRANSLUCENT")
    m.set_editor_property("two_sided", False)
    m.set_editor_property("use_translucency_vertex_fog", False)
    m.set_editor_property("disable_depth_test", True)
    textures(CloudCover="CloudShadow", Penumbra="Penumbra")
    vector("Cirrus")
    vector("AirShift")
    runtime_map("RidgeDepth", 1273)
    for j, (key, cls) in enumerate(
        [("Eye", "CameraPositionWS"), ("OpaqueDepth", "SceneDepth"), ("ExitDepth", "PixelDepth")]
    ):
        inputs[key] = (node(cls, -1373, 905 + 192 * j), "")
    custom(
        code("airlight"),
        "EMISSIVE_COLOR",
        "Pos Eye V OpaqueDepth ExitDepth CloudCover RidgeDepth AirShift Penumbra Cirrus",
        opacity=True,
    )
    save()

if wanted("Cumulus"):
    mat("Cumulus", True, "TRANSLUCENT")
    m.set_editor_property("two_sided", False)
    m.set_editor_property("use_translucency_vertex_fog", False)
    m.set_editor_property("disable_depth_test", True)
    textures(Volumes="Summit", Waves="Wavefield", Turbulence="Eddy")
    for key in ("Passing", "Velocity", "Trail"):
        vector(key)
    for j, (key, cls) in enumerate(
        [
            ("Center", "ObjectPositionWS"),
            ("Eye", "CameraPositionWS"),
            ("OpaqueDepth", "SceneDepth"),
            ("ExitDepth", "PixelDepth"),
        ]
    ):
        inputs[key] = (node(cls, -1373, 1035 + 192 * j), "")
    custom(
        code("volume"),
        "EMISSIVE_COLOR",
        "Pos Eye V Center UV C Sec OpaqueDepth ExitDepth Volumes Waves Turbulence Passing Velocity Trail Flex",
        opacity=True,
    )
    save()
