# Run inside the Unreal Editor (test_mrq.sh does, as a commandlet): makes a
# level for the Ray pass to render from the level itself (0.36.3), never
# committed:
#   /Game/RayTest/LevelMap     a box (Unreal's basic cube, scaled unevenly and
#                              turned about all three axes), a sphere, a cone
#                              and a floor, a cine camera, a directional light
#                              and a sky light (for Unreal's own render)
#   /Game/RayTest/LevelSeq     FRAMES frames at 24 fps cutting to the camera;
#                              the sphere holds still to frame 1, then slides
#                              (so frame 2 blurs) and the camera dollies in
#   /Game/RayTest/LevelConfig  the Ray pass (Level, its AOVs), 4 temporal
#                              samples, a PNG output, and with
#                              RAY_TEST_UNREAL=1 Unreal's own deferred pass too
# Settings from the environment, as make_mrq_test.py: RAY_TEST_OUTPUT,
# RAY_TEST_WIDTH, RAY_TEST_HEIGHT, RAY_TEST_FRAMES, RAY_TEST_SAMPLES.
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
FOLDER = "/Game/RayTest"

CAMERA_LOCATION = unreal.Vector(-520.0, -260.0, 230.0)
CAMERA_ROTATION = unreal.Rotator(roll=0.0, pitch=-14.0, yaw=24.0)
FOCAL_LENGTH = 24.0
SENSOR = (24.0, 18.0)   # 4:3, so the image isn't letterboxed
BOX_LOCATION = unreal.Vector(0.0, 0.0, 110.0)
BOX_ROTATION = unreal.Rotator(roll=10.0, pitch=20.0, yaw=35.0)
BOX_SCALE = unreal.Vector(1.5, 0.8, 1.2)

assets = unreal.AssetToolsHelpers.get_asset_tools()
library = unreal.EditorAssetLibrary
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)

for name in ("LevelMap", "LevelSeq", "LevelConfig"):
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


box = shape("/Engine/BasicShapes/Cube.Cube", BOX_LOCATION, BOX_ROTATION, BOX_SCALE)
sphere = shape("/Engine/BasicShapes/Sphere.Sphere", unreal.Vector(60.0, 230.0, 60.0))
shape("/Engine/BasicShapes/Cone.Cone", unreal.Vector(220.0, -200.0, 75.0), scale=unreal.Vector(1.0, 1.0, 1.5))
shape("/Engine/BasicShapes/Plane.Plane", unreal.Vector(0.0, 0.0, 0.0), scale=unreal.Vector(12.0, 12.0, 1.0))
actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 500), unreal.Rotator(roll=0, pitch=-45, yaw=-35))
actors.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 600))

camera = actors.spawn_actor_from_class(unreal.CineCameraActor, CAMERA_LOCATION, CAMERA_ROTATION)
lens = camera.get_cine_camera_component()
filmback = lens.filmback
filmback.sensor_width = SENSOR[0]
filmback.sensor_height = SENSOR[1]
lens.filmback = filmback
lens.current_focal_length = FOCAL_LENGTH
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
if UNREAL_PASS:
    config.find_or_add_setting_by_class(unreal.MoviePipelineDeferredPassBase)
config.find_or_add_setting_by_class(unreal.MoviePipelineImageSequenceOutput_PNG)
library.save_loaded_asset(config)
unreal.log(f"Ray level test made: {WIDTH}x{HEIGHT}, {FRAMES} frames, {SAMPLES} samples, Unreal's pass {UNREAL_PASS}, into {OUTPUT}")
