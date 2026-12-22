# Installing the Ray Path Tracer plugin in Unreal Engine

This zip holds **Ray Path Tracer**, a plugin that adds Ray to Unreal Engine 5's Movie Render Queue
as a render pass. Ray itself (RayCore) is already built inside it for Windows, Linux and macOS
(Apple silicon), so you don't need to build Ray. Unreal builds the plugin's own small piece of code
the first time you open your project with it.

It's made and tested with **Unreal Engine 5.8** (5.8.4). Releases before 1.0.0 were tested with 5.5.

## What you need

- Unreal Engine 5.8, from the Epic Games Launcher or built from source.
- A **C++ project**. Unreal only builds a plugin's code in a project that has code of its own.
  If yours is a Blueprint-only project, step 1 turns it into a C++ project; it still works as
  before.
- The compiler Unreal uses for C++ on your system:
  - **Windows:** Visual Studio 2022 with the "Game development with C++" workload.
  - **macOS:** Xcode.
  - **Linux:** nothing more; Unreal brings its own compiler.
- For the GPU (optional): an NVIDIA graphics card with driver R570 or later, on Windows or Linux.
  Without one, Ray renders on the processor.

## Steps

### 1. Make sure the project is a C++ project

Look in your project's folder (the one with the `.uproject` file). If it has a `Source` folder,
it is already a C++ project: go to step 2.

If not:

1. Open the project in Unreal.
2. Choose **Tools > New C++ Class...**, pick **None** (or *Actor*), and click **Create Class**.
   Any class will do; you never have to use it.
3. Unreal builds it and reopens. Close Unreal.

### 2. Copy the plugin into the project

1. Close Unreal if it is open.
2. In your project's folder, make a folder named `Plugins` if there isn't one.
3. Copy the **`RayRenderer`** folder from this zip into `Plugins`, so you have:

   ```
   MyProject/
   ├── MyProject.uproject
   ├── Source/
   └── Plugins/
       └── RayRenderer/
           ├── RayRenderer.uplugin
           ├── Resources/
           └── Source/
   ```

   Copy the whole folder: `Source/ThirdParty/RayCore` inside it is Ray itself.

### 3. Open the project and let Unreal build the plugin

1. Open the project (double-click the `.uproject`).
2. Unreal says that modules are missing or out of date and asks to rebuild them: click **Yes**.
   It takes a minute or two.
   - If it says it can't build them, open the project's solution in Visual Studio (Windows) or
     Xcode (macOS) instead (right-click the `.uproject` and choose *Generate Visual Studio project
     files*, or *Generate Xcode project*), build the *Development Editor* configuration, and then
     open the project.
3. Check **Edit > Plugins**: search for *Ray Path Tracer* and make sure it is ticked. If you tick
   it now, restart Unreal when it asks. The **Movie Render Queue** plugin must be on as well (Ray
   turns it on with itself).

### 4. Render a shot with Ray

1. Open **Window > Cinematics > Movie Render Queue** and add your level sequence.
2. Click the job's settings (the *Unsaved Config* link).
3. Under **Rendering**, click **+ Setting** and add **Ray Path Tracer**. You can remove Unreal's
   *Deferred Rendering*: Ray doesn't need it.
4. Add an output, such as **.png Sequence** or **.exr Sequence**, and accept the settings.
5. Click **Render (Local)**. The frames are written to the project's `Saved/MovieRenders` folder,
   named `Ray` for the pass.

For motion blur, open the **Anti-aliasing** setting and set **Temporal Sample Count** above 1.
The Ray pass's own settings (rays a pixel, bounce light, the GPU, the denoiser and more) are in
the guide.

## If something goes wrong

- **"The following modules are missing or built with a different engine version"** and then
  **"could not be compiled"**: the project isn't a C++ project (step 1), or the compiler isn't
  installed (Visual Studio 2022 with C++ on Windows, Xcode on macOS).
- **Ray Path Tracer isn't in the list under Rendering:** the plugin isn't enabled (step 3), or the
  `RayRenderer` folder isn't directly under `Plugins`.
- **The frames are black, or nothing is written:** open **Window > Output Log** and search for
  `LogRayRenderer`; Ray says there what went wrong.
- **"RayCore's interface is version ..." in the log:** the `Source/ThirdParty/RayCore` folder is from another
  version of Ray than the plugin. Copy the whole `RayRenderer` folder from one zip.
- **The GPU isn't used:** set the pass's **Device** to *GPU (NVIDIA)* or *GPU and CPU*. The log says why if
  it can't (no NVIDIA driver, or something in the level only the processor renders); the frame is
  then rendered on the processor.

## More

- `GUIDE.md` in this zip: everything the pass can do, what comes over from the level, and Ray's
  real cameras, lenses and film on Unreal's Cine Camera.
- `README-plugin.md`: every setting, and how to build the plugin and RayCore yourself.
- Online: https://github.com/jnaujok/Ray/blob/main/docs/guide/unreal.md
- Problems: https://github.com/jnaujok/Ray/issues
