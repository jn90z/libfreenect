# Kinect Studio — development preview

Kinect Studio is a C++17 application for Kinect v1, with a Qt 6 desktop interface and an OpenCV keyboard-driven viewer. It uses the integrated hardened libfreenect driver. Kinect v2 is not supported.

## Download and start

- [Windows x64 portable preview (46.35 MB)](https://github.com/jn90z/libfreenect/actions/runs/49189943060/artifacts/16708216348)
- [Successful CI run](https://github.com/jn90z/libfreenect/actions/runs/49189943060)
- [Windows hardware setup](packaging/WINDOWS.md)

Extract all files, then run `kinect-studio-qt.exe`. For a hardware-independent demo:

```powershell
.\kinect-studio-qt.exe --demo
```

Actions artifacts expire; use the latest successful integration-branch build if the above download is unavailable. This is an unsigned preview, not an installer or tagged release.

## Qt desktop controls

| Control | Function |
| --- | --- |
| Rescan / Connect | Enumerate devices and start streaming |
| Camera only | Skip motor interface |
| Live cameras | RGB or IR alongside depth |
| RGB / IR | Switch video mode; not simultaneous RGB and IR |
| Depth scale | Adjust depth visualization, not raw measurements |
| Freeze / measure two points | Freeze depth, click A and B, read XYZ and total distance in mm; toggle to resume |
| 3D point cloud | Left drag orbit, right/middle drag pan, wheel zoom |
| Sampling step / Point size | Adjust preview density and point footprint |
| Registered RGB | Color points using calibration and suitable RGB frame |
| Freeze cloud / Reset view | Hold preview frame or restore camera orientation |
| Start recording | Select output parent folder and capture paired PNGs |
| Open session | Load frames.csv and optional calibration metadata |
| Play / Pause / Previous / Next | Playback and frame navigation; timeline and nominal speed selection |
| Save snapshots / Export PLY | Save images and full-resolution point cloud |
| Motor / LED | Tilt and LED controls when supported |

Pixel depth and two-point distance are not calibrated metrology claims. Point cloud coloring falls back to depth colors when registration or usable RGB is unavailable. Export uses the current frame, not the frozen cloud.

## Build

Ubuntu 24.04:

```bash
sudo apt-get install -y build-essential cmake libusb-1.0-0-dev libopencv-dev qt6-base-dev
cmake -S studio -B build-studio -DCMAKE_BUILD_TYPE=Release -DSTUDIO_QT=ON
cmake --build build-studio --parallel
ctest --test-dir build-studio --output-on-failure
./build-studio/bin/kinect-studio-qt --demo
```

Without Qt, omit `-DSTUDIO_QT=ON` to build the OpenCV viewer. Windows CI downloads precompiled OpenCV 4.12.0 and libusb 1.0.29 (SHA-256 checked), plus Qt 6.8.3. See [workflow](../.github/workflows/kinect-studio.yml) and [packaging scripts](packaging/). No vcpkg source compilation is required.

## OpenCV viewer

`kinect-studio --help` lists command-line options. Q/Esc quits; I switches RGB/IR; R starts/stops recording; P exports uncolored cloud.ply; S saves PNG snapshots; W/X changes tilt; 1/2/3 selects green/red/yellow LED. Fixed output filenames may overwrite existing files. Snapshots are not guaranteed synchronized.

## Architecture

```mermaid
flowchart LR
    USB[Kinect / libfreenect] --> A[Acquisition worker]
    A --> B[Bounded frame pools]
    B --> S[Immutable snapshots]
    B --> P[Timestamp pairing]
    P --> R[Recording worker]
    R --> D[Session files]
    D --> L[Playback reader]
    L --> G[Qt interface]
    S --> G
    G --> C[CPU point cloud renderer]
    G --> E[Async PLY export]
```

| Module | Responsibility |
| --- | --- |
| Acquisition | USB event processing, device commands, calibration copies |
| FramePipeline | Two 16-slot frame pools, bounded one-to-one timestamp pairing |
| Recorder | Background PNG writes, eight-pair queue, generation tokens |
| Geometry | Depth-to-world projection and registered color mapping |
| PointCloud | Binary XYZ/XYZRGB export, asynchronous worker |
| Session | Manifest parsing, calibration metadata and image loading |
| qt/MainWindow and CloudView | Desktop controls, measurement, playback and CPU rasterization |

Pool exhaustion drops frames rather than overwriting leased images. Recorder copies accepted pairs; queue overflow drops new submissions. Counters do not represent all USB-level losses. Timestamp pairing uses a provisional maximum skew of 1,000,000 native ticks, not hardware synchronization. Shutdown drains accepted recording frames; repeated USB cleanup failure can terminate the process. See [integration notes](../INTEGRATION.md).

## Session format

```text
session-.../
  calibration.txt
  frames.csv
  00000000-depth.png
  00000000-video.png
  ...
```

Depth PNG is lossless uint16 millimeters. RGB video PNG is three-channel; IR is grayscale. frames.csv stores sequence, native depth/video timestamps, mode and filenames. New Qt sessions include camera geometry and registration tables in calibration.txt; legacy and CLI sessions without calibration support 2D playback only. Playback uses nominal 30 FPS and selectable speed, not sensor-clock timing.

Binary PLY positions are in meters, invalid depths are excluded, and optional RGB adds three uchar fields. Preview decimation does not reduce full-resolution export.

## Verification

At source commit `a11090a`, the [Studio workflow](https://github.com/jn90z/libfreenect/actions/runs/49189943060) passed Windows and Linux compilation, Windows and Linux Qt smoke tests, regression tests, and Linux ASan/UBSan. The Windows package also passed its staged runtime smoke test with a reduced PATH. Driver mocked fault-injection CI passed separately.

Run `ctest --test-dir build-studio --output-on-failure` (add `-C Release` on Windows). Tests cover recorder ownership and roundtrip, binary PLY, timestamp pairing and frame pools, concurrency stress, geometry registration, session roundtrip and optional Qt smoke.

For instrumented Linux tests, configure `-DSTUDIO_SANITIZERS=ON -DCMAKE_BUILD_TYPE=Debug`. Run studio-benchmark to measure synthetic copy, pairing and export operations; CI uploads benchmark.csv. These are not physical sensor performance measurements.

## Limitations and release gates

- Real Kinect detection, streaming, motor/LED, unplug recovery and accuracy remain unverified.
- CPU rendering and synchronous decoding can limit UI throughput; cleanup can block the GUI.
- No automatic reconnect, GPU renderer or multi-frame reconstruction.
- Firmware not included; some models need it for motor support.
- Public redistribution and licensing review are outstanding.

See [alpha acceptance](ALPHA_ACCEPTANCE.md), [draft release notes](RELEASE_NOTES_ALPHA.md) and [driver audit](DRIVER_AUDIT.md).
