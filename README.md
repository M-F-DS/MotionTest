# Bloopair Motion Test

A small first-person motion-control playground for the Wii U.

Move around a checkerboard floor, look at five cubes, and compare gyroscope and accelerometer readings from the Wii U GamePad, DualShock 3, DualShock 4, or DualSense.
The controller gizmo in the upper-right corner makes rotations and gravity easier to see.
The application uses GX2 for graphics and keeps the usual HOME menu behavior.

**This is a motion test, not a game.**
It is intended to be easy to read and modify, even if this is your first Wii U homebrew project.

## What you need

- A Wii U running the Aroma environment.
- A devkitPro Wii U development setup, including WUT and the Wii U CMake tools, to build the app.
- The experimental Bloopair build that supports motion IPC function **12**, with standardized GamePad-style XYZ motion coordinates, to read Sony controller motion.
- A Wii U GamePad, or a compatible Bluetooth controller connected through Bloopair.

The normal Bloopair release may not support this experimental motion command.
The app can still read ordinary buttons and sticks when no supported motion data is available.
An older *experimental* motion build may answer the same command while using different axis meanings, so install the matching XYZ-normalized Bloopair build.

## Controls

| Input | Action |
| --- | --- |
| Left stick | Walk around at about four metres per second. |
| Right stick | Look around. |
| D-pad Up / Down | Select one of four settings. |
| D-pad Left / Right | Change the selected setting. |
| Plus / Start | Select the controller that pressed the button. |
| Minus / Select | Start the three-second calibration again. |
| HOME | Open the normal Wii U HOME menu. |

The GamePad is used initially.
A connected wireless controller can take over by pressing Plus or Start, and the GamePad can take over again with Plus.
Switching controllers automatically starts a new calibration.

## What you see

The 1280 × 720 display contains a 42 × 42 metre finite checkerboard, five stationary cubes, and a crosshair.
The upper-left settings are **Look Sensitivity** (1–10, default 5), **Look Acceleration** (1–10, default 2), **Gyro Sensitivity** (0–10, default 5), and **Gyro Smoothing** (0–10, default 5).

The upper-right golden cube shows the controller's **relative orientation**.
Its red X arrow means right, its green Y arrow means up, and its blue Z arrow means forward.
The purple arrow shares the same origin and shows the measured accelerometer force, including gravity.
An accelerometer can therefore show approximately one g even when the controller is lying still.

The bottom of the screen displays the three gyro components in degrees per second and the three acceleration components in g.

## How calibration works

Place the active controller on a still surface while the countdown runs for three seconds.
Movement restarts the countdown.
The app averages the tiny gyro readings while the controller is resting and subtracts that **bias** from later measurements.
Its current pose becomes the neutral reference, and the gizmo's forward Z direction is aligned with the camera's direction at that moment.

Once calibrated, the app makes gentle corrections while the controller appears stationary.
The accelerometer provides a reference for what counts as up and down.
Gravity cannot reveal a compass heading, so the app does **not** automatically reset left/right heading.
Slow yaw drift over a long period can still occur.

The DS3 has only one actual gyro axis.
Bloopair places that measurement in the normalized Y channel and marks X and Z unavailable.
The app uses accelerometer tilt to help with DS3 vertical aiming, but it cannot reconstruct three independent gyro axes that do not exist.

## Build for Wii U

Open a devkitPro MSYS2 terminal in the project folder and run:

```sh
./build.sh --clean
```

This uses the precompiled shader in `generated/SceneShader.hpp`.
**No Windows shader compiler is built or required.**

The app is packaged at:

```text
dist/sd/wiiu/apps/bloopair-motion-test/bloopair-motion-test.wuhb
```

Copy the `dist/sd` contents to your SD card so the `.wuhb` ends up at `sd:/wiiu/apps/bloopair-motion-test/bloopair-motion-test.wuhb`.
Install the matching motion-enabled Bloopair module in Aroma separately, then fully reboot the Wii U.

## Where to start reading

| File | What it teaches |
| --- | --- |
| `src/main.cpp` | Starting the app, drawing frames, and keeping HOME working. |
| `src/MotionTypes.hpp` | How one sensor reading and one controller input frame are represented. |
| `src/ControllerInput.cpp` | Reading buttons, selecting controllers, and requesting Bloopair motion data. |
| `src/MotionOrientation.cpp` | Why calibration, gravity correction, and quaternions are needed. |
| `src/MotionScene.cpp` | Turning sticks and sensor rates into camera movement. |
| `src/SceneRender.cpp` | Turning floors, cubes, labels, and arrows into triangles. |
| `src/GpuRenderer.cpp` | Sending the triangles to GX2 for the TV and GamePad. |
| `src/GizmoFrame.hpp` | Making the small cube's forward direction match the calibrated camera direction. |
| `shaders/` | Source code for the two simple GPU shaders. |
| `generated/` | Their already-compiled GX2 shader data. |

Each C++ function has a short Doxygen-style explanation.
Complicated calculations also have comments explaining the numbers involved.
The comments use full sentences so you can learn what a step is doing before changing it.

## A few concepts explained

**An axis** is one direction in 3D space.
X goes from left to right, Y goes from down to up, and Z points forward.

**A gyroscope** measures how quickly something turns, not the direction it is currently facing.
Integrating a gyro means accumulating many tiny rotations over time.

**An accelerometer** measures specific force, which includes the effect of supporting the controller against gravity.
That is why a resting controller can still show a non-zero acceleration reading.

**A quaternion** uses four numbers to represent rotation so a controller can turn around multiple axes without the awkward limitations of three independent angles.

**A vertex** is a corner of a triangle.
The GX2 renderer draws colored triangles directly, instead of building every screen pixel on the CPU.

**A shader** is a tiny program run by the GPU.
The provided shader passes triangle positions and colors through, which keeps the scene inexpensive to render.
If you change the shader source, you must rebuild the compiled shader assets separately before the Wii U app will reflect that change.

## Development notes

- The experimental Bloopair IPC motion report is exactly 20 bytes, and the app checks that size at compile time.
- Bloopair gyroscope integers use 16 counts per degree per second, and accelerometer integers use 8192 counts per g.
- GamePad gyro values come from VPAD in revolutions per second, and the app converts them to radians per second.
- Some low-level Bloopair channel lookup code depends on Wii U WPAD internals and may need updating if that interface changes.
- The UI and world are built as vertices on the CPU, but the image itself is rendered by the GX2 GPU.
- The HOME callbacks keep controller selection and input setup working when the app returns to the foreground.

The source is ready to upload to GitHub.
Before publishing, confirm the license and attribution you want to apply, including the permissions for any code or shaders you have incorporated.
