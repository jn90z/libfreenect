# Kinect Studio v0.1.0-alpha — draft release notes

Unreleased candidate. A CI-built Windows preview exists; no release tag has been created.

Initial Kinect v1 desktop preview:
- Qt 6 interface with RGB, IR and millimeter depth views, device discovery and camera-only mode.
- Independent USB acquisition, bounded frame pools, timestamp pairing and background recording.
- Interactive CPU point cloud viewport with registered RGB, binary XYZ/XYZRGB PLY and frozen-frame dimensional measurement.
- Lossless PNG recording, calibration metadata, session playback and navigation.
- Hardened driver allocation, teardown and cancellation paths.
- Synthetic demo, automated regression tests, sanitizer builds and portable Windows packaging workflow.

Known limitations: hardware operation and measurement accuracy are not verified; Kinect v2 unsupported; firmware not bundled; USB cleanup failure can terminate the preview; playback nominal 30 FPS and synchronous decoding; GPU rendering and reconstruction not implemented. Windows package passed CI at a11090a; redistribution review and physical testing remain pending.

See ALPHA_ACCEPTANCE.md for test gates. No release should be tagged automatically from this draft.
