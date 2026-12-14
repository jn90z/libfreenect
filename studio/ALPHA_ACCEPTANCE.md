# Kinect Studio v0.1.0-alpha — acceptance plan

Status: candidate, not released. Do not tag or publicly distribute until Windows packaging and license review are complete. The Linux integration build at 071755c passed standard, Qt and sanitizer checks; the packaging revision is pending Windows validation.

## A. Package validation (no Kinect required)

| ID | Test | Acceptance |
| --- | --- | --- |
| A01 | Extract the entire Windows x64 artifact into a writable directory | Executable, DLLs, platforms plugins, notices and checksum manifest exist |
| A02 | Run kinect-studio-qt.exe --demo | App starts without development tools or Qt installation; synthetic RGB/depth appear |
| A03 | 3D tab, orbit/pan/zoom, freeze, sampling and reset | View responds, no crashes, no invalid screen rendering |
| A04 | Record 10 seconds of demo data, stop and open the session | Manifest, calibration and paired PNG files exist; replay and seeking work |
| A05 | Export depth PNG and XYZ / RGB PLY | Depth remains 16-bit; PLY opens in a viewer, coordinates in meters and expected color properties |
| A06 | Measure two pixels on a frozen demo frame | Repeat selection gives the same result; invalid depth rejected |
| A07 | Close app during recording or export | Process exits; accepted frames drain unless a reported error occurs |

## B. Physical Kinect v1 setup

Record model number, Windows version, USB adapter/power supply, USB driver and port, CPU/RAM and package commit. Follow WINDOWS.md and upstream instructions. Do not replace unrelated drivers. Kinect v2 is not supported.

| ID | Test | Acceptance |
| --- | --- | --- |
| B01 | Rescan with sensor unplugged, then powered and attached | No-device condition is handled; sensor appears after rescan |
| B02 | Connect in camera-only mode | RGB and millimeter depth stream; note delivered FPS and errors |
| B03 | Switch RGB/IR ten times | Images recover or clear error reported; no stale registered color |
| B04 | Connect with motor enabled, test tilt and LEDs | Commands operate as supported; note firmware or model-specific limitations |
| B05 | Stream continuously for 10 minutes | No crash, steady memory after warmup; record FPS/drop metrics |
| B06 | Record 60 seconds, replay and inspect | All manifest entries resolve to paired images; accepted vs written/drop counts recorded |
| B07 | Registered color alignment | Inspect static high-contrast target at 1, 2 and 3 m; record visible edge offset |
| B08 | Distance accuracy | Compare center depth with reference target at 0.75, 1, 2 and 3 m; log five readings each |
| B09 | Two-point accuracy | Compare known 100 and 300 mm target spans at 1 and 2 m; log five readings each |
| B10 | Disconnect/reconnect normally five times | No hangs, camera can reopen |
| B11 | Unplug while streaming and while recording | Clear error or controlled process exit; verify completed session files; restart and reconnect |
| B12 | Close while streaming and exporting | No indefinite hang; check output file and process exit |

No metrology accuracy threshold is asserted before characterization. Record actual error, mean, spread and sensor conditions. The existing shutdown policy may terminate the process if USB cleanup repeatedly fails; that is a known alpha limitation, not automatic reconnect.

## C. Release gates

- Standard Linux, driver fault injection, sanitizer and Qt checks pass on candidate SHA.
- Windows x64 build, CTest and staged package smoke pass.
- Verify package on a clean Windows machine; check Visual C++ redistributable needs.
- Check dependency license notices, Qt LGPL obligations and source availability, firmware exclusion.
- Record B01–B12 results; fix crashes, data corruption, unsafe shutdown and major usability blockers before public release.
- Publish only a clearly labeled unsigned alpha with known limitations, checksums and exact source SHA after approval.

## Test result record

| Test ID | Pass / Fail / Blocked | Observed result | Evidence / log | Tester/date |
| --- | --- | --- | --- | --- |
| | | | | |

Known limitations: CPU rendering and synchronous playback decode; nominal playback timing; provisional frame skew; frozen preview export uses current frame; no automatic reconnect; no physical accuracy verification; no signed installer; no multi-frame reconstruction.
