"""Generate the cookable Unreal map and materials in Content/Generated."""

import sys
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
from unreal_materials import ASSETS, FOLDER, build_materials
from unreal_foliage import build_foliage, build_spoil
from unreal_worker import build_worker
from unreal_audio import build_audio


def make_map():
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    path = f"{FOLDER}/Valley"
    map_file = Path(unreal.Paths.project_content_dir()) / "Generated" / "Valley.umap"
    opened = levels.load_level(path) if map_file.exists() else levels.new_level(path)
    if not opened:
        raise RuntimeError("Could not open the Valley level")

    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    existing = actors.get_all_level_actors()

    def ensure_actor(actor, location, rotation=unreal.Rotator()):
        result = next((item for item in existing if isinstance(item, actor)), None)
        if result is None:
            result = actors.spawn_actor_from_class(actor, unreal.Vector(*location), rotation)
        if result is None:
            raise RuntimeError(f"Could not spawn {actor}")
        return result

    # Cross-light the yard instead of aligning shadows with the chase camera.
    angle = unreal.Rotator(pitch=-38, yaw=-134, roll=0)
    sun = ensure_actor(unreal.DirectionalLight, (0, 0, 200), angle)
    sun.set_actor_rotation(angle, False)
    sun_light = sun.get_component_by_class(unreal.DirectionalLightComponent)
    sun_light.set_mobility(unreal.ComponentMobility.MOVABLE)
    sun_light.set_editor_property("intensity", 4.25)
    sun_light.set_light_color(unreal.LinearColor(1.0, .955, .888))
    sun_light.set_editor_property("atmosphere_sun_light", True)
    sun_light.set_editor_property("dynamic_shadow_distance_movable_light", 20500)
    # A slightly diffused solar disc. SMRT widens the penumbra with the
    # separation from the caster rather than blurring the cutting edge.
    sun_light.set_editor_property("light_source_angle", 1.08)
    sun_light.set_editor_property("volumetric_scattering_intensity", .82)
    sun_light.set_editor_property("dynamic_shadow_cascades", 4)
    sun_light.set_editor_property("cascade_distribution_exponent", 3.35)
    sun_light.set_editor_property("cascade_transition_fraction", .16)
    sun_light.set_editor_property("shadow_distance_fadeout_fraction", .18)
    # A short world-space trace fills the gap under tyres and cylinders without
    # growing into a metre-long screen-space shadow as the camera zooms out.
    sun_light.set_editor_property("contact_shadow_length_in_ws", True)
    sun_light.set_editor_property("contact_shadow_length", 8.5)
    sun_light.set_editor_property("contact_shadow_casting_intensity", .72)
    sun_light.set_editor_property("shadow_bias", .34)
    sun_light.set_editor_property("shadow_slope_bias", .46)

    sky = ensure_actor(unreal.SkyLight, (0, 0, 100))
    sky_light = sky.get_component_by_class(unreal.SkyLightComponent)
    sky_light.set_mobility(unreal.ComponentMobility.MOVABLE)
    sky_light.set_editor_property("real_time_capture", True)
    sky_light.set_editor_property("intensity", 2.48)
    # Approximate diffuse ground bounce for shaded vertical panels and steel.
    sky_light.set_editor_property("lower_hemisphere_is_black", True)
    sky_light.set_editor_property("lower_hemisphere_color", unreal.LinearColor(.183, .162, .139))
    ensure_actor(unreal.SkyAtmosphere, (0, 0, 0))

    haze = ensure_actor(unreal.ExponentialHeightFog, (0, 0, 1300))
    fog = haze.get_component_by_class(unreal.ExponentialHeightFogComponent)
    # Thin distant haze on every profile. A second much shallower stratum
    # sits at the river floor, independent of the camera's altitude.
    haze.set_actor_location(unreal.Vector(0, 0, 1300), False, False)
    fog.set_editor_property("fog_density", .013)
    fog.set_editor_property("fog_height_falloff", .083)
    fog.set_editor_property("start_distance", 1750)
    fog.set_editor_property("fog_max_opacity", .84)
    fog.set_second_fog_density(.006)
    fog.set_second_fog_height_offset(580)
    fog.set_second_fog_height_falloff(.47)
    # High shadow quality integrates the near field with shadowed sunlight.
    # Leave the cab and the first few metres ahead of the driver clear.
    fog.set_volumetric_fog(True)
    fog.set_volumetric_fog_start_distance(280)
    fog.set_volumetric_fog_near_fade_in_distance(850)
    fog.set_volumetric_fog_distance(14500)
    fog.set_volumetric_fog_scattering_distribution(.38)
    fog.set_volumetric_fog_extinction_scale(.86)
    fog.set_volumetric_fog_albedo(unreal.Color(223, 233, 241, 255))
    ensure_actor(unreal.PlayerStart, (11500, 79500, 2070))
    if not levels.save_current_level():
        raise RuntimeError("Could not save the Valley map")


def main():
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.SyncToBrowser 0")
    ASSETS.make_directory(FOLDER)
    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    build_materials(asset_tools)
    build_foliage(asset_tools)
    build_spoil(asset_tools)
    build_worker(asset_tools)
    build_audio(asset_tools)
    make_map()
    unreal.log("Mud valley assets generated.")


if __name__ == "__main__":
    main()
