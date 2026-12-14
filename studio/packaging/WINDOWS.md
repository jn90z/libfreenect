# Kinect Studio Windows x64 — development preview

1. Download the Kinect-Studio-Windows-x64-preview artifact from a successful GitHub Actions run and extract the complete ZIP to a writable folder.
2. Start kinect-studio-qt.exe. Keep the DLLs and platforms folder next to the executable. If the Visual C++ runtime is missing, install Microsoft's current x64 Visual C++ Redistributable.
3. To test without hardware, run kinect-studio-qt.exe --demo from PowerShell.
4. For Kinect v1, connect its external power/USB adapter. Follow upstream README Windows libusbK instructions using Zadig; do not replace unrelated USB drivers. Try Camera only if motor firmware is unavailable. Kinect v2 is unsupported.
5. Rescan, select the device, connect, test RGB/depth, IR, tilt/LED, recording/playback, export and unplug/reconnect. Use a known target distance for measurement checks.

This is an unsigned development artifact, not a validated installer. No firmware is bundled. Build uses Qt 6.8.3 dynamically linked, OpenCV and libusb; dependency notices are collected where available. Review complete redistribution obligations (including Qt LGPL notices/source availability) before publishing a public release. SHA256SUMS.txt records package-file hashes, not a signature. A successful synthetic smoke test does not certify real hardware operation.
