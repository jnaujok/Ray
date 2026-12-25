# Run inside the Unreal Editor (test_mrq.sh does, as a commandlet): makes a
# level for the Ray pass to render from the level itself (0.36.3), never
# committed:
#   /Game/RayTest/LevelMap     a box (Unreal's basic cube, scaled unevenly and
#                              turned about all three axes) in red plastic, a
#                              gold sphere, a blue cone, a small glowing cube
#                              and a floor, a cine camera, a directional light,
#                              a warm point light, a spot light and a sky
#                              light, and a post process volume fixing the
#                              exposure at EV100 (so Ray's can be the same)
#   /Game/RayTest/LevelMaterial and its instances: base color, metallic,
#                              roughness and emissive parameters
#   /Game/RayTest/LevelSeq     FRAMES frames at 24 fps cutting to the camera;
#                              the sphere holds still to frame 1, then slides
#                              (so frame 2 blurs) and the camera dollies in
#   /Game/RayTest/LevelConfig  the Ray pass (Level, its AOVs), 4 temporal
#                              samples, a PNG output, and with
#                              RAY_TEST_UNREAL=1 Unreal's own deferred pass too
# RAY_TEST_GLOW_LIGHT=n makes the glowing cube a light (n shadow rays), and
# RAY_TEST_BOUNCES=n bounces light between surfaces n times
# (RAY_TEST_BOUNCE_SAMPLES rays an object, default 4).
# Settings from the environment, as make_mrq_test.py: RAY_TEST_OUTPUT,
# RAY_TEST_WIDTH, RAY_TEST_HEIGHT, RAY_TEST_FRAMES, RAY_TEST_SAMPLES; and
# RAY_TEST_EV100 (the exposure, 2), RAY_TEST_DENOISE=1 (Open Image Denoise)
# and RAY_TEST_EXR=1 (a multi-layer EXR output too).
# The camera and the box are where test_mrq.sh's check expects them
# (LEVEL_* below, repeated there).
import os
import unreal

OUTPUT = os.environ["RAY_TEST_OUTPUT"]
WIDTH = int(os.environ.get("RAY_TEST_WIDTH", "320"))
HEIGHT = int(os.environ.get("RAY_TEST_HEIGHT", "240"))
FRAMES = int(os.environ.get("RAY_TEST_FRAMES", "3"))
SAMPLES = int(os.environ.get("RAY_TEST_SAMPLES", "4"))
UNREAL_PASS = os.environ.get("RAY_TEST_UNREAL", "0") == "1"
EV100 = float(os.environ.get("RAY_TEST_EV100", "2.0"))
DENOISE = os.environ.get("RAY_TEST_DENOISE", "0") == "1"   # Open Image Denoise
EXR = os.environ.get("RAY_TEST_EXR", "0") == "1"           # a multi-layer EXR beside the PNGs
LOOK = os.environ.get("RAY_TEST_LOOK", "")                 # a Ray Camera on the cine camera: "summicron", "helios", "pye" or "technicolor"
STOPS = float(os.environ.get("RAY_TEST_STOPS", "0"))       # its medium's exposure, in stops more than its own
GLOW_LIGHT = int(os.environ.get("RAY_TEST_GLOW_LIGHT", "0"))  # shadow rays to the glowing cube, so it lights the level
BOUNCES = int(os.environ.get("RAY_TEST_BOUNCES", "0"))     # light bounced between surfaces (color bleeding)
BOUNCE_SAMPLES = int(os.environ.get("RAY_TEST_BOUNCE_SAMPLES", "4"))
PATH_TRACE = os.environ.get("RAY_TEST_PATH", "0") == "1"   # Ray's path tracer for the level (0.38.5.4)
DEVICE = os.environ.get("RAY_TEST_DEVICE", "cpu")          # "cpu", "gpu", "hybrid" or "farm" (1.7.2)
FARM = os.environ.get("RAY_TEST_FARM", "default")           # with "farm", its name
FOLDER = "/Game/RayTest"

CAMERA_LOCATION = unreal.Vector(-520.0, -260.0, 230.0)
CAMERA_ROTATION = unreal.Rotator(roll=0.0, pitch=-14.0, yaw=24.0)
FOCAL_LENGTH = 24.0
SENSOR = (24.0, 18.0)   # 4:3, so the image isn't letterboxed
if os.environ.get("RAY_TEST_FILMBACK", "") == "full":
    FOCAL_LENGTH, SENSOR = 35.0, (36.0, 24.0)    # full frame, 3:2 (render at 3:2)
BOX_LOCATION = unreal.Vector(0.0, 0.0, 110.0)
BOX_ROTATION = unreal.Rotator(roll=10.0, pitch=20.0, yaw=35.0)
BOX_SCALE = unreal.Vector(1.5, 0.8, 1.2)

assets = unreal.AssetToolsHelpers.get_asset_tools()
library = unreal.EditorAssetLibrary
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)

for name in ("LevelMap", "LevelSeq", "LevelConfig", "LevelMaterial", "Red", "Gold", "Blue", "Glow", "Floor"):
    if library.does_asset_exist(f"{FOLDER}/{name}"):
        library.delete_asset(f"{FOLDER}/{name}")

if not levels.new_level(f"{FOLDER}/LevelMap"):
    raise RuntimeError("couldn't make the level")


def shape(path, location, rotation=unreal.Rotator(), scale=unreal.Vector(1, 1, 1)):
    # (spawn_actor_from_object needs the placement subsystem, which a
    # commandlet doesn't have.)
    actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, location, rotation)
    actor.static_mesh_component.set_static_mesh(unreal.load_asset(path))
    actor.set_actor_scale3d(scale)
    actor.set_mobility(unreal.ComponentMobility.MOVABLE)
    return actor


# A material with the usual parameters, and instances of it.
mel = unreal.MaterialEditingLibrary
material = assets.create_asset("LevelMaterial", FOLDER, unreal.Material, unreal.MaterialFactoryNew())
for kind, name, prop, y in ((unreal.MaterialExpressionVectorParameter, "BaseColor", unreal.MaterialProperty.MP_BASE_COLOR, 0),
                            (unreal.MaterialExpressionScalarParameter, "Metallic", unreal.MaterialProperty.MP_METALLIC, 150),
                            (unreal.MaterialExpressionScalarParameter, "Roughness", unreal.MaterialProperty.MP_ROUGHNESS, 300),
                            (unreal.MaterialExpressionVectorParameter, "Emissive", unreal.MaterialProperty.MP_EMISSIVE_COLOR, 450)):
    node = mel.create_material_expression(material, kind, -400, y)
    node.set_editor_property("parameter_name", name)
    if kind == unreal.MaterialExpressionScalarParameter:
        node.set_editor_property("default_value", 0.5 if name == "Roughness" else 0.0)
    else:
        node.set_editor_property("default_value", unreal.LinearColor(0.5, 0.5, 0.5, 1.0) if name == "BaseColor" else unreal.LinearColor(0, 0, 0, 1))
    mel.connect_material_property(node, "", prop)
mel.recompile_material(material)
library.save_loaded_asset(material)


def instance(name, color, metallic=0.0, roughness=0.5, emissive=(0.0, 0.0, 0.0)):
    made = assets.create_asset(name, FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    made.set_editor_property("parent", material)
    mel.set_material_instance_vector_parameter_value(made, "BaseColor", unreal.LinearColor(*color, 1.0))
    mel.set_material_instance_scalar_parameter_value(made, "Metallic", metallic)
    mel.set_material_instance_scalar_parameter_value(made, "Roughness", roughness)
    mel.set_material_instance_vector_parameter_value(made, "Emissive", unreal.LinearColor(*emissive, 1.0))
    library.save_loaded_asset(made)
    return made


red = instance("Red", (0.6, 0.04, 0.03), roughness=0.35)
gold = instance("Gold", (1.0, 0.78, 0.34), metallic=1.0, roughness=0.25)
blue = instance("Blue", (0.05, 0.15, 0.55), roughness=0.6)
glow = instance("Glow", (0.0, 0.0, 0.0), emissive=(40.0, 25.0, 6.0))
floor = instance("Floor", (0.55, 0.55, 0.5), roughness=0.8)

box = shape("/Engine/BasicShapes/Cube.Cube", BOX_LOCATION, BOX_ROTATION, BOX_SCALE)
sphere = shape("/Engine/BasicShapes/Sphere.Sphere", unreal.Vector(60.0, 230.0, 60.0))
cone = shape("/Engine/BasicShapes/Cone.Cone", unreal.Vector(220.0, -200.0, 75.0), scale=unreal.Vector(1.0, 1.0, 1.5))
ground = shape("/Engine/BasicShapes/Plane.Plane", unreal.Vector(0.0, 0.0, 0.0), scale=unreal.Vector(12.0, 12.0, 1.0))
lamp = shape("/Engine/BasicShapes/Cube.Cube", unreal.Vector(-120.0, 120.0, 20.0), scale=unreal.Vector(0.2, 0.2, 0.2))
for actor, worn in ((box, red), (sphere, gold), (cone, blue), (ground, floor), (lamp, glow)):
    actor.static_mesh_component.set_material(0, worn)

sun = actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 500), unreal.Rotator(roll=0, pitch=-45, yaw=-35))
sun.light_component.set_intensity(10.0)                                   # lux
warm = actors.spawn_actor_from_class(unreal.PointLight, unreal.Vector(-150.0, 150.0, 120.0))
warm.point_light_component.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
warm.point_light_component.set_intensity(6.0)
warm.point_light_component.set_light_color(unreal.LinearColor(1.0, 0.6, 0.3, 1.0))
spot = actors.spawn_actor_from_class(unreal.SpotLight, unreal.Vector(220.0, -200.0, 420.0), unreal.Rotator(roll=0, pitch=-90, yaw=0))
spot.spot_light_component.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
spot.spot_light_component.set_intensity(60.0)
spot.spot_light_component.set_outer_cone_angle(18.0)
spot.spot_light_component.set_inner_cone_angle(12.0)
actors.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 600))

# Unreal's exposure fixed at EV100 (no eye adaptation), as Ray's will be.
volume = actors.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 0))
volume.set_editor_property("unbound", True)
post = volume.settings
post.set_editor_property("override_auto_exposure_method", True)
post.set_editor_property("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL)
post.set_editor_property("override_auto_exposure_apply_physical_camera_exposure", True)
post.set_editor_property("auto_exposure_apply_physical_camera_exposure", False)
post.set_editor_property("override_auto_exposure_bias", True)
post.set_editor_property("auto_exposure_bias", -EV100)
volume.settings = post

camera = actors.spawn_actor_from_class(unreal.CineCameraActor, CAMERA_LOCATION, CAMERA_ROTATION)
lens = camera.get_cine_camera_component()
filmback = lens.filmback
filmback.sensor_width = SENSOR[0]
filmback.sensor_height = SENSOR[1]
lens.filmback = filmback
lens.current_focal_length = FOCAL_LENGTH
focus = lens.focus_settings
focus.focus_method = unreal.CameraFocusMethod.MANUAL
focus.manual_focus_distance = 580.0      # the box, in centimeters
lens.focus_settings = focus
lens.current_aperture = 2.0

if LOOK:
    # A Ray Camera component on the cine camera: Ray's own lens and medium.
    subobjects = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    root = subobjects.k2_gather_subobject_data_for_instance(camera)[0]
    handle, reason = subobjects.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=root, new_class=unreal.RayCameraComponent))
    if not reason.is_empty():
        raise RuntimeError(f"couldn't add the Ray Camera: {reason}")
    ray_camera = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle))
    ray_camera.set_editor_property("exposure_stops", STOPS)
    if LOOK == "summicron":
        # Leica's 1958 Summicron 35 mm wide open on Kodachrome 25, on the cine camera's own 36 x 24 mm
        # filmback at 35 mm (RAY_TEST_FILMBACK=full), so both frame alike.
        ray_camera.set_editor_property("lens", "summicron-35mm")
        ray_camera.set_editor_property("medium", unreal.RayMedium.FILM)
        ray_camera.set_editor_property("film_stock", "kodachrome-25")
        ray_camera.set_editor_property("blades", 10)
        lens.current_aperture = 2.8      # a stop down from wide open, as the Summicron vignettes at f/2
    elif LOOK == "helios":
        # The Soviet Helios-44-2 58 mm wide open (its swirling bokeh) on Kodachrome 25.
        ray_camera.set_editor_property("lens", "helios-44-2-58mm")
        ray_camera.set_editor_property("medium", unreal.RayMedium.FILM)
        ray_camera.set_editor_property("film_stock", "kodachrome-25")
        ray_camera.set_editor_property("blades", 8)
    elif LOOK == "pye":
        # The BBC's Pye Mk III studio camera of 1963: its image orthicon on 405 lines behind a Cooke Ortal.
        ray_camera.set_editor_property("body", "pye-mk3")
    elif LOOK == "technicolor":
        # Technicolor three-strip with its print remixed (0.38.4.22.1): deeper cyan, no silver key,
        ray_camera.set_editor_property("medium", unreal.RayMedium.FILM)
        ray_camera.set_editor_property("film_stock", "technicolor")
        ray_camera.set_editor_property("print_cyan", 1.5)
        ray_camera.set_editor_property("print_key", 0.0)
        # and through the lab (0.38.4.22.2): half bleach-bypassed, printed warmer.
        ray_camera.set_editor_property("lab_bleach_bypass", 0.5)
        ray_camera.set_editor_property("printer_blue", 28.0)
    else:
        raise RuntimeError(f"unknown look {LOOK}")
levels.save_current_level()

sequence = assets.create_asset("LevelSeq", FOLDER, unreal.LevelSequence, unreal.LevelSequenceFactoryNew())
sequence.set_display_rate(unreal.FrameRate(24, 1))
sequence.set_playback_start(0)
sequence.set_playback_end(FRAMES)

camera_binding = sequence.add_possessable(camera)
cuts = sequence.add_track(unreal.MovieSceneCameraCutTrack)
cut = cuts.add_section()
cut.set_range(0, FRAMES)
cut.set_camera_binding_id(sequence.get_portable_binding_id(sequence, camera_binding))


def keyed(binding, keys):
    """Keys a binding's location: keys is [(frame, unreal.Vector)], rotation and scale held."""
    track = binding.add_track(unreal.MovieScene3DTransformTrack)
    section = track.add_section()
    section.set_range(0, FRAMES)
    channels = section.get_all_channels()
    for frame, location in keys:
        for axis, value in enumerate((location.x, location.y, location.z)):
            channels[axis].add_key(unreal.FrameNumber(frame), value, interpolation=unreal.MovieSceneKeyInterpolation.LINEAR)
    return channels


# The camera holds still, then dollies in over the last frame; its turn is kept.
channels = keyed(camera_binding, [(0, CAMERA_LOCATION), (1, CAMERA_LOCATION),
                                  (FRAMES, CAMERA_LOCATION + unreal.Vector(60.0, 30.0, 0.0))])
for axis, value in enumerate((CAMERA_ROTATION.roll, CAMERA_ROTATION.pitch, CAMERA_ROTATION.yaw)):
    channels[3 + axis].add_key(unreal.FrameNumber(0), value)
for axis in range(3):
    channels[6 + axis].add_key(unreal.FrameNumber(0), 1.0)

# The sphere holds still to frame 1, then slides fast along y.
sphere_location = sphere.get_actor_location()
channels = keyed(sequence.add_possessable(sphere), [(0, sphere_location), (1, sphere_location),
                                                    (FRAMES, sphere_location + unreal.Vector(0.0, -400.0, 0.0))])
for axis in range(3):
    channels[3 + axis].add_key(unreal.FrameNumber(0), 0.0)
    channels[6 + axis].add_key(unreal.FrameNumber(0), 1.0)
library.save_loaded_asset(sequence)

config = assets.create_asset("LevelConfig", FOLDER, unreal.MoviePipelinePrimaryConfig, unreal.MoviePipelinePrimaryConfigFactory())
output = config.find_or_add_setting_by_class(unreal.MoviePipelineOutputSetting)
output.output_resolution = unreal.IntPoint(WIDTH, HEIGHT)
output.output_directory = unreal.DirectoryPath(OUTPUT)
output.file_name_format = "{render_pass}.{frame_number}"
output.override_existing_output = True
aa = config.find_or_add_setting_by_class(unreal.MoviePipelineAntiAliasingSetting)
aa.spatial_sample_count = 1
aa.temporal_sample_count = 4
aa.override_anti_aliasing = True
aa.anti_aliasing_method = unreal.AntiAliasingMethod.AAM_NONE
ray = config.find_or_add_setting_by_class(unreal.MoviePipelineRayRenderPass)
ray.set_editor_property("scene_source", unreal.RaySceneSource.LEVEL)
ray.samples_per_pixel = SAMPLES
ray.set_editor_property("apply_ray_color_model", True)
ray.set_editor_property("export_ao_vs", True)
ray.set_editor_property("auto_exposure", False)
ray.set_editor_property("exposure_ev100", EV100)
ray.set_editor_property("light_samples", 8)
ray.set_editor_property("sky_samples", 16)
ray.set_editor_property("denoise", DENOISE)
ray.set_editor_property("denoiser", unreal.RayDenoiser.OPEN_IMAGE_DENOISE)
ray.set_editor_property("emissive_light_samples", GLOW_LIGHT)
ray.set_editor_property("indirect_bounces", BOUNCES)
ray.set_editor_property("indirect_samples", BOUNCE_SAMPLES)
ray.set_editor_property("path_trace", PATH_TRACE)
ray.set_editor_property("device", {"gpu": unreal.RayDevice.GPU, "hybrid": unreal.RayDevice.GPU_AND_CPU,
                                   "farm": unreal.RayDevice.FARM}.get(DEVICE, unreal.RayDevice.CPU))
ray.set_editor_property("farm_name", FARM)
ray.set_editor_property("farm_priority", 7)
if UNREAL_PASS:
    config.find_or_add_setting_by_class(unreal.MoviePipelineDeferredPassBase)
config.find_or_add_setting_by_class(unreal.MoviePipelineImageSequenceOutput_PNG)
if EXR:
    exr = config.find_or_add_setting_by_class(unreal.MoviePipelineImageSequenceOutput_EXR)
    exr.set_editor_property("multilayer", True)
library.save_loaded_asset(config)
unreal.log(f"Ray level test made: {WIDTH}x{HEIGHT}, {FRAMES} frames, {SAMPLES} samples, Unreal's pass {UNREAL_PASS}, into {OUTPUT}")
