# Kinect Studio (development preview)

A separate C++17 desktop application for Kinect v1, using libfreenect and OpenCV. The integration branch includes separately documented driver hardening. Not for Kinect v2.

## Features
- Side-by-side RGB and millimeter depth display.
- Device enumeration (--probe), device index selection and camera-only fallback.
- Keyboard controls for tilt and LED.
- Raw 16-bit depth PNG, RGB PNG and uncolored binary PLY export in meters.
- Five-second depth-stream watchdog and device cleanup.

## Windows
Use the Windows x64 artifact from the Kinect Studio build workflow once it passes. Connect a powered Kinect v1 with its USB adapter. Install libusbK using Zadig for the appropriate Kinect interfaces as described in the upstream README. Do not replace unrelated USB drivers. Some models need separately obtained firmware for motor control; try --camera-only if necessary. Firmware is not bundled.

## Build
Linux: install libusb-1.0-0-dev and libopencv-dev, then:
```
cmake -S studio -B build-studio -DCMAKE_BUILD_TYPE=Release
cmake --build build-studio --parallel
./build-studio/bin/kinect-studio --help
```
Windows: see the GitHub Actions workflow for the precompiled dependency download and CMake commands.

## Controls
Q/Esc quit; P exports cloud.ply; S exports rgb.png and depth-mm.png; W/X tilt by 5 degrees; 1/2/3 LED green/red/yellow. Exports overwrite prior files in the working directory. The snapshots are not guaranteed synchronized. PLY points are uncolored and in camera coordinates, not a mesh.

## Validation
CI builds and a help smoke test do not validate USB hardware. Physical tests: enumerate, stream for 10 minutes, unplug/reconnect, verify depth against a known distance, open PLY in a point cloud viewer, test motor and LED separately. Further work: IR mode, synchronized capture, color registration, replay tests, interactive 3D rendering and packaging.

## Extended preview
I switches between RGB and medium-resolution 8-bit infrared (not simultaneous). R starts/stops a timestamped session folder with lossless 16-bit depth PNGs, video PNGs and frames.csv. Recording uses bounded one-to-one timestamp pairing of frames already received, with rollover-aware distance. The provisional default maximum skew is 1,000,000 native device ticks; use --max-skew-ticks N to adjust after measuring hardware timestamps. This is not hardware synchronization. PNG compression and disk writes run on a background worker. A bounded queue of eight frame pairs drops new pairs when full; the live display reports queue drops. Stopping recording drains the queue. USB acquisition and hardware commands run on a dedicated thread; display uses immutable reference-counted snapshots. Recording receives frame pairs from the acquisition loop, not the GUI. Point cloud export runs in a single asynchronous worker using a copied calibration and immutable depth snapshot; concurrent export requests are rejected. The GUI redraws only when frames or display status change. The counter does not include frames skipped before queue submission or USB-level losses. Live FPS counters show delivered frames. Test IR mode on the actual sensor; simultaneous depth and IR support can depend on model/configuration.

## Automated tests
Run `ctest --test-dir build-studio --output-on-failure` (add `-C Release` on Windows). The recorder test checks lossless depth roundtrip, buffer ownership, draining on stop, and rejection after stop.

The cloud test checks little-endian binary PLY payload, invalid-depth filtering and coordinate scaling. Cloud exports contain XYZ only, not RGB or a mesh.

Acquisition uses two lazy fixed-capacity pools of 16 image slots each. Slots are reused only after all shared leases are released; exhausted pools drop frames rather than overwrite live data. Recorder still clones accepted pairs, and PLY export takes a private copy. Pair and pool counters are cumulative for the acquisition session; queue drops are per recording. The pairing test checks wraparound, one-to-one matching, capacity and lease ownership. Pending pairs are cleared outside recording and at video mode changes.

## Performance baseline
Run `studio-benchmark` from the build directory (Release subdirectory on multi-config builds). It reports milliseconds per operation for synthetic depth cloning, pooled copies, frame pairing and full binary PLY output. Linux CI uploads benchmark.csv. Results vary by hardware and storage; this is not a physical Kinect FPS benchmark. Recording sessions use generation tokens to prevent pending frames from leaking into a new session. Callback exceptions are captured and reported after USB event processing instead of unwinding through C callbacks.

## Sanitizers and stress tests
Linux CI includes a Debug ASan/UBSan build with leak detection. Run locally with `cmake -S studio -B build-sanitized -DCMAKE_BUILD_TYPE=Debug -DSTUDIO_SANITIZERS=ON`, build and run CTest. The concurrency stress test exercises pooled frame ownership across threads and repeated recording start/stop with concurrent submission. See [preliminary upstream audit](DRIVER_AUDIT.md) for driver-specific findings. Sanitizers do not prove race freedom; real USB paths and ThreadSanitizer coverage remain outstanding.

## Qt 6 desktop preview
Build with `-DSTUDIO_QT=ON` and Qt 6.2+ Widgets development packages installed (Ubuntu: `qt6-base-dev`). Launch `bin/kinect-studio-qt` or `bin/kinect-studio-qt --demo` for synthetic frames. The GUI includes device selection, camera-only mode, live RGB/IR and depth views, depth scale, clicked-pixel distance, recording, snapshots, binary PLY export, tilt/LED and FPS/drop diagnostics. The original OpenCV viewer remains available. Linux CI runs an offscreen synthetic GUI smoke test. The Windows workflow now builds the Qt viewer and stages its runtime dependencies. Interactive 3D is described below. Device disconnect and recording drain currently block the GUI until cleanup completes; physical device validation is required.

### Interactive 3D preview
Select the 3D point cloud tab. Left drag orbits, right/middle drag pans, wheel zooms, Reset view restores the default. Sampling step controls decimation (3 means one sample per 3×3 pixels), point size controls raster footprint, and Freeze cloud holds the current 3D image source while acquisition continues. Rendering uses CPU orthographic projection and a depth buffer, with a capped raster size. Color represents distance, not registered RGB. PLY export still uses the latest live full-resolution depth frame, not the frozen preview. The offscreen smoke test checks that synthetic depth produces visible samples. GPU rendering and hardware FPS benchmarks remain outstanding; registered RGB is described below.

### Registered color and measurements
The acquisition thread copies the device registration tables once. The GUI maps BGR into depth coordinates using the upstream fixed-point calibration convention, depth-dependent horizontal shift and nearest-depth occlusion filtering. RGB mode falls back to depth coloring when registration or a sufficiently close RGB timestamp is unavailable (provisional tick threshold). Synthetic demo uses aligned synthetic pixels only. PLY export includes RGB bytes when registered color is available and selected. Freeze / measure two points holds one depth frame and reports Euclidean XYZ separation in mm; click again to resume live depth. Accuracy depends on sensor calibration and depth noise; not a calibrated metrology instrument. Geometry tests exercise coordinate scaling, invalid depth, occlusion and bounds. Frozen cloud export still uses live data.

### Recorded session playback
Open a session folder containing frames.csv, then use Play/Pause, Previous/Next, timeline and 0.25–4x speed. Playback uses nominal 30 FPS rather than interpreting native sensor ticks; decoding is currently synchronous and actual playback rate depends on storage and CPU. New Qt recordings save calibration.txt (geometry and registration tables) for offline 3D, color and measurements. Legacy and CLI recordings without calibration still support 2D replay but not calibrated 3D. Session reader checks manifest fields, file names, image sizes/types and metadata bounds. Playback is mutually exclusive with live streaming. Session roundtrip tests cover depth preservation, metadata, legacy behavior and invalid file names.

## Portable Windows preview package
The Windows job installs Qt 6.8.3, downloads and SHA-256 verifies official OpenCV 4.12.0 and libusb 1.0.29 Windows binary archives (cached downloads; no vcpkg compilation), builds both viewers, runs CTest, stages DLLs and Qt plugins using windeployqt, and runs the staged synthetic GUI smoke test with a reduced PATH. Download the `Kinect-Studio-Windows-x64-preview` artifact only after its job passes. See [Windows setup](packaging/WINDOWS.md). This is an unsigned development package, not a released installer.

## Alpha acceptance
See [acceptance checklist](ALPHA_ACCEPTANCE.md) and [draft release notes](RELEASE_NOTES_ALPHA.md). v0.1.0-alpha is a proposed milestone, not a published release. Windows packaging and hardware validation remain gates.
