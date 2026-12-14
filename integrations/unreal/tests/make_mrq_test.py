# Run inside the Unreal Editor (test_mrq.sh does, as a commandlet): makes the
# host project's test assets, which are never committed:
#   /Game/RayTest/Map     an empty level
#   /Game/RayTest/Seq     a level sequence of FRAMES frames at 24 fps
#   /Game/RayTest/Config  a Movie Render Queue config with only the Ray pass
#                         (rendering SCENE at WIDTHxHEIGHT) and a PNG output
#                         into OUTPUT, named Ray.<frame>.png
# Settings come from the environment: RAY_TEST_SCENE, RAY_TEST_OUTPUT,
# RAY_TEST_WIDTH, RAY_TEST_HEIGHT, RAY_TEST_FRAMES, RAY_TEST_SAMPLES and
# RAY_TEST_AOVS (1 for the albedo, normal and depth passes too).
import os
import unreal

SCENE = os.environ["RAY_TEST_SCENE"]
OUTPUT = os.environ["RAY_TEST_OUTPUT"]
WIDTH = int(os.environ.get("RAY_TEST_WIDTH", "160"))
HEIGHT = int(os.environ.get("RAY_TEST_HEIGHT", "120"))
FRAMES = int(os.environ.get("RAY_TEST_FRAMES", "3"))
SAMPLES = int(os.environ.get("RAY_TEST_SAMPLES", "4"))
AOVS = os.environ.get("RAY_TEST_AOVS", "0") == "1"
FOLDER = "/Game/RayTest"

assets = unreal.AssetToolsHelpers.get_asset_tools()
library = unreal.EditorAssetLibrary

for name in ("Map", "Seq", "Config"):
    if library.does_asset_exist(f"{FOLDER}/{name}"):
        library.delete_asset(f"{FOLDER}/{name}")

# The level.
world = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
if not world.new_level(f"{FOLDER}/Map"):
    raise RuntimeError("couldn't make the level")
world.save_current_level()

# The sequence.
sequence = assets.create_asset("Seq", FOLDER, unreal.LevelSequence, unreal.LevelSequenceFactoryNew())
sequence.set_display_rate(unreal.FrameRate(24, 1))
sequence.set_playback_start(0)
sequence.set_playback_end(FRAMES)
library.save_loaded_asset(sequence)

# The config: the Ray pass and a PNG output, nothing else.
config = assets.create_asset("Config", FOLDER, unreal.MoviePipelinePrimaryConfig, unreal.MoviePipelinePrimaryConfigFactory())
output = config.find_or_add_setting_by_class(unreal.MoviePipelineOutputSetting)
output.output_resolution = unreal.IntPoint(WIDTH, HEIGHT)
output.output_directory = unreal.DirectoryPath(OUTPUT)
output.file_name_format = "{render_pass}.{frame_number}"
output.override_existing_output = True
ray = config.find_or_add_setting_by_class(unreal.MoviePipelineRayRenderPass)
ray.set_editor_property("scene_source", unreal.RaySceneSource.RAY_SCENE_FILE)
ray.scene_file = unreal.FilePath(SCENE)
ray.samples_per_pixel = SAMPLES
ray.set_editor_property("apply_ray_color_model", os.environ.get("RAY_TEST_COLOR_MODEL", "1") == "1")
for name in ("export_ao_vs", "export_aovs"):
    try:
        ray.set_editor_property(name, AOVS)
        break
    except Exception:
        pass
else:
    raise RuntimeError("the pass has no AOV setting: " + ", ".join(n for n in dir(ray) if not n.startswith("_")))
config.find_or_add_setting_by_class(unreal.MoviePipelineImageSequenceOutput_PNG)
library.save_loaded_asset(config)
unreal.log(f"Ray test assets made: {WIDTH}x{HEIGHT}, {FRAMES} frames, {SAMPLES} samples, scene {SCENE}, into {OUTPUT}")
