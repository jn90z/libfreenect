# Kinect Studio Windows x64 — development preview

1. Download the [verified Kinect-Studio-Windows-x64-preview artifact](https://github.com/jn90z/libfreenect/actions/runs/49189943060/artifacts/16708216348) (46.35 MB, source a11090a) or use the latest successful GitHub Actions run and extract the complete ZIP to a writable folder.
2. Start kinect-studio-qt.exe. Keep the DLLs and platforms folder next to the executable. If the Visual C++ runtime is missing, install Microsoft's current x64 Visual C++ Redistributable.
3. To test without hardware, run kinect-studio-qt.exe --demo from PowerShell.
4. For Kinect v1, connect its external power/USB adapter. Follow upstream README Windows libusbK instructions using Zadig; do not replace unrelated USB drivers. Try Camera only if motor firmware is unavailable. Kinect v2 is unsupported.
5. Rescan, select the device, connect, test RGB/depth, IR, tilt/LED, recording/playback, export and unplug/reconnect. Use a known target distance for measurement checks.

This is an unsigned development artifact, not a validated installer. No firmware is bundled. Build uses Qt 6.8.3 dynamically linked, OpenCV and libusb; dependency notices are collected where available. Review complete redistribution obligations (including Qt LGPL notices/source availability) before publishing a public release. SHA256SUMS.txt records package-file hashes, not a signature. A successful synthetic smoke test does not certify real hardware operation.

Windows CI uses official OpenCV 4.12.0 and libusb 1.0.29 precompiled x64 binaries, with pinned archive SHA-256 checksums. Qt 6.8.3 remains precompiled. The package is Release-only and the staged runtime is smoke-tested independently of the SDK paths. See fetch-windows-deps.ps1 for reproducible dependency retrieval.

The first Windows portable package passed CI compilation, seven CTest tests and staged runtime smoke verification. Physical hardware validation is still required.
