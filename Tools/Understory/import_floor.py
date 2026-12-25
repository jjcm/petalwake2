"""Import the surveyed forest meshes and the full-resolution surface bakes.

Run with bash Tools/build.sh wilds. PETAL_GROVE can restrict the set by name.
PETAL_REIMPORT_MESHES uses object names like SM_Snag and Snag_Relief.
"""
import os
from pathlib import Path
import sys

import unreal as u

here = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir())) / "Tools/Understory"
sys.path[:0] = [str(here), str(here.parent / "Joinery"), str(here.parent)]
from fieldbook import all_props as species, dock, brood, winter, table
import import_props as kit

kit.dest = "/Game/Woodland"
kit.src = here.parents[1] / "Saved/Review/Understory/Import"
graph = kit.graph


def surface(name, spec):
    pier = name in dock or name in brood or name in winter or name in table
    graph.mat("Grove_" + name, instanced=not pier)
    leaf = name in ("Fern", "Cyclamen", "Flag", "Caltha", "Butterbur", "Saxifrage", "Willowherb", "WinterRose", "StonePine")
    kit.properties(graph.m, two_sided=leaf or name in brood or name in winter or name in ('Kingfisher', 'Creel'), dithered_lod_transition=True)
    for j, (slot, kind, top) in enumerate([
        ("Paint", "BC7", spec.cap), ("Fittings", "MASKS", 1024),
        ("Relief", "NORMALMAP", spec.cap), ("Irradiance", "MASKS", min(2048, spec.cap)),
    ]):
        asset = name + "_" + slot
        kit.texture(kit.src / (asset + ".png"), asset, kind, top, slot, j)
    graph.textures(Grain=spec.grain)
    for i, key in enumerate(("Plane", "Height", "Slope"), 1):
        graph.inputs[key] = (graph.node("TextureCoordinate", -1120, 580 + i * 160, coordinate_index=i), "")
    if name in table:
        params = (f"const bool woven = {str(name == 'Nook').lower()};\n"
                  f"const bool cup = {str(name == 'Edelweiss').lower()};\n")
        graph.custom(params + graph.code("tea"), "BASE_COLOR", "UV Height Paint Fittings Relief Irradiance",
                     outputs=[("Polish", 1, "ROUGHNESS"), ("Shade", 1, "AMBIENT_OCCLUSION"),
                              ("Carving", 3, "NORMAL")])
        graph.constant("SPECULAR", .263 if name == "Nook" else .437)
        graph.save()
        return graph.m
    if name in brood:
        graph.vector("DownTint", (1., 1., 1.))
        graph.deform("Look")
        graph.deform("Glide")
        graph.deform("Facing")
        x, y, z = spec.size
        params = (f"const float3 dims=float3({x:.5f},{y:.5f},{z:.5f});\n"
                  f"const bool young={str(name == 'Duckling').lower()};\n")
        graph.custom(params + graph.code("paddling"), "WORLD_POSITION_OFFSET",
                     "Plane Height Glide Look Facing")
        graph.custom(params + graph.code("down"), "BASE_COLOR",
                     "Plane Height UV Paint Fittings Relief Irradiance DownTint",
                     outputs=[("Polish", 1, "ROUGHNESS"), ("Shade", 1, "AMBIENT_OCCLUSION"),
                              ("Carving", 3, "NORMAL")])
        graph.constant("SPECULAR", .376)
        graph.save()
        return graph.m
    if pier:
        # Keep wood grain fixed when the hull rolls. Individual pieces
        # are conventional static meshes with no instance stream.
        graph.inputs["Seed"] = (graph.node("Constant", -1320, 1260, r=.472), "")
    else:
        graph.inputs["Seed"] = (graph.node("PerInstanceRandom", -1320, 1260), "")
        graph.inputs["Fade"] = (graph.node("PerInstanceFadeAmount", -1320, 1400), "")
    bank = name in ("Gneiss", "Schist", "FellMoss", "BrookBed", "Riven", "Skerry", "Torrent", "Quartzite", "Driftwood", "Wash", "Marble", "Strata", "Gravel")
    if bank:
        graph.runtime_map("ChannelHeight", 1740)
    params = (f"const float tall = {spec.size[2]:.4f};\n"
              f"const bool isWood = {str(spec.wood).lower()};\n"
              f"const bool fungi = {str(name == 'Bonnets').lower()};\n"
              f"const bool silver = {str(name == 'Birch').lower()};\n"
              f"const bool sawn = {str(name == 'Sawcut').lower()};\n"
              f"const bool split = {str(name == 'Splitwood').lower()};\n"
              f"const bool fallen = {str(name in ('NursePine', 'Hollow')).lower()};\n"
              f"const bool leaf = {str(leaf).lower()};\n"
              f"const bool snowy = {str(name in ('Icecap', 'SnowBreak', 'StonePine', 'WinterRose')).lower()};\n"
              f"const bool isMoss = {str(spec.moss).lower()};\n"
              f"const bool streamStone = {str(name in ('FellMoss','BrookBed','Torrent','Skerry','Driftwood','Wash','Marble','Gravel')).lower()};\n")
    style = graph.code("woodland").replace("/* WATER MARK */", graph.code("wetted") if bank else "")
    if pier:
        # Preserve the colours of the drying hemp and painted trim.
        # The hull and pilings take up water below their splash line.
        cord = name in ("Creel", "Netting", "Hawser")
        crest = {"Kingfisher": .301, "Piling": .597}.get(name, -1.)
        finish = f"""const float splash = {crest:.3f};
        const bool twine = {str(cord).lower()};
        float moisture = 1. - smoothstep(splash-.034, splash+.059, p.z + .088*accent + .037*(light.b-.5));
        float glint = saturate(.512 - .29*fissure + accent);
        base *= (twine ? 1.31 : 1.16) * lerp(1.,.622,moisture);
        Polish = lerp(lerp(Polish,.719,twine ? .731 : .231),.268 + .142*glint,moisture);
        Carving = normalize(lerp(Carving, float3(.0,.0,1.),.116));"""
        if name in winter:
            finish = """
            float skim=1.-smoothstep(.005,.093,p.z+.024*accent);
            base*=lerp(1.18,.776,skim);
            Polish=lerp(Polish,.216,skim*.612);
            Carving=normalize(lerp(Carving,float3(0.,0.,1.),.105));"""
        if name == "Toboggan":
            # A little worn madder on two planks, scuffed along their grain.
            finish += """
            float lane = abs(abs(p.y+.004*sin(7.1*p.x))-.122);
            float faded = smoothstep(-.07,.064,.045-lane+.28*accent-.118*fissure);
            float stripe = (1.-smoothstep(.043,.059,lane))*smoothstep(.335,.378,p.z)*
                         (1.-smoothstep(.493,.51,p.x))*(.348+.63*faded);
            base *= lerp(float3(1.03,.91,.848),float3(1.182,.188,.128),stripe);
            Polish = lerp(Polish,.365,stripe);"""
        style = graph.code("woodland").replace("/* WATER MARK */", finish)
    graph.custom(params + style, "BASE_COLOR",
                 "UV Plane Height Slope Seed Paint Fittings Relief Irradiance Grain" +
                 (" Pos ChannelHeight" if bank else ""),
                 outputs=[("Polish", 1, "ROUGHNESS"), ("Shade", 1, "AMBIENT_OCCLUSION"),
                          ("Carving", 3, "NORMAL")])
    graph.constant("SPECULAR", .33)
    # Submerge the silhouette over the last 18% of the instance's visible range.
    # The maximum follows the largest authored scale and the local slope.
    offset = f"float3 hide = float3(0., 0., {280. * spec.size[2]:.3f} * (saturate(Fade) - 1.));"
    if leaf:
        # Share the wind field and previous frame data with the overstorey.
        # Only the live blades move. The rooted moss stays fixed.
        for data in ("Passing", "Velocity", "Trail"):
            graph.deform(data)
        height = spec.size[2]
        weight = {"Fern": .228, "Flag": .324, "Butterbur": .173, "Saxifrage": .078, "Willowherb": .41, "WinterRose": .19, "StonePine": .033}.get(name, .113)
        weather = "float wx=Pos.x*.01, wy=Pos.y*.01, wt=Sec;\n" + (
            here.parents[1] / "Source" / "Petalwake" / "Breeze.inl").read_text()
        weather += f"float Plant=Seed, localScale={weight:.3f}, Flex=smoothstep(.13,.99,Height.x/{height:.4f});\n"
        graph.custom(offset + weather + graph.code("wind").replace(
            "return (breeze+rush)", "return hide + (breeze+rush)"),
            "WORLD_POSITION_OFFSET", "Pos Sec Seed Height Passing Velocity Trail Fade")
    elif not pier:
        graph.custom(offset + "return hide;", "WORLD_POSITION_OFFSET", "Fade")
    graph.save()
    return graph.m


if __name__ == "__main__":
    for name in os.getenv("PETAL_GROVE", "").split() or species:
        lods = [(1., 1.), (.34, .214), (.105, .089), (.029, .033), (.008, .012)]
        kit.install(name, surface(name, species[name]), lods)
        mesh = kit.L.load_asset(kit.dest + "/SM_" + name)
        assert kit.S.get_num_uv_channels(mesh, 0) == 4, name
