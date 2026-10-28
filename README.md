# Bloopair Motion Test

A small first-person motion-control test app for the Wii U.

Look around a simple 3D scene and compare gyroscope and accelerometer readings from the Wii U GamePad, DualShock 3, DualShock 4, or DualSense.
The controller gizmo in the upper-right corner makes rotations and gravity easier to see.

## What you need

- A Wii U running the Aroma environment.
- A devkitPro Wii U development setup, including WUT and the Wii U CMake tools, to build the app.
- The experimental Bloopair build that supports motion IPC function here : https://github.com/M-F-DS/Bloopair/tags. PR submitted : https://github.com/GaryOderNichts/Bloopair/pull/221
- A paired compatible Sony controller with motion support.

The app can still read ordinary buttons and sticks when no supported motion data is available.

The GamePad is used initially.
A connected controller can take over by pressing Plus or Start. Switching controllers automatically starts a new calibration.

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
