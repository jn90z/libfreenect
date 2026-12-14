# Driver modernization audit — first source pass

Baseline: ff2b5f9 (working Studio master). Original upstream preserved in archive/original-libfreenect. No public API changes intended. Static findings below are not hardware reproductions.

| ID | Priority | Source | Finding | Status / verification |
| --- | --- | --- | --- | --- |
| M01 | Critical | audio.c iso_in_callback | Unvalidated channel indexes last_seen_window[channel-1], including zero and out-of-range values | Guard before callback/state changes; malformed packet tests needed |
| M02 | High | usb_libusb10.c enumeration | Unchecked malloc and strdup | Free partial list and return allocation error; fault injection needed |
| M03 | High | loader.c firmware search | Fixed-size sprintf and unchecked path allocations | Bound filename and check allocations; path tests needed |
| M04 | High | loader.c file upload | Unchecked seek/read/allocation, leaked file buffer and file handle | Validate size/read and release ownership; fixture tests needed |
| M05 | High | loader.c memory upload | Null/oversized/truncated image and address arithmetic | Reject before USB writes; mock firmware tests needed |
| M06 | High | loader.c / tilt.c reply | Successful transport with short reply incorrectly returns success; alternate tilt parses short data | Reject short reply; protocol fixtures needed |
| M07 | High | flags.c send_cmd | Short output/input transfer treated as success; negative reply length/null buffer | Validate lengths and pointers; mock control tests needed |
| M08 | High | flags.c / USB control | Unbounded retry loop and libusb control timeout zero | Deferred: characterize device timing before bounding |
| M09 | High | cameras.c stream_process | Partial packets/loss may retain stale data; review alignment, packet counter and callback bounds | Deferred: synthetic packet replay and fuzzing |
| M10 | High | loader.c | Firmware acknowledgement status and page replies not consistently propagated; CEMD binary mode/cleanup | Deferred: protocol and hardware characterization |
| M11 | Medium | tilt.c | Process-global motor tags, endian conversion and multi-device behavior | Deferred: device-specific state design |
| M12 | Medium | audio.c | Output callback branch unimplemented; missing channel data can be stale | Deferred: clarify API contract and audio fixtures |
| M13 | High | CMake | Legacy flags override configuration and GCC options passed to MSVC | Deferred: target-based compiler policy and wrapper matrix |
| M14 | High | public headers/platform/wrappers | ABI, C/Python compatibility, Windows and ARM64 | Deferred: exported symbols and platform matrix |
| M15 | High | registration.c | Review all mapping bounds, invalid depths and calibration fixtures | Deferred: differential testing against Studio and upstream |

First-pass edits intentionally avoid changing camera packet layout, transfer timing, motor tags or firmware acknowledgement policy. Existing Linux, Windows Studio and driver CI enabled for the modernization branch. Previous master remains unchanged. Hardware validation, full module review and dedicated new regression tests are still required.

## Protocol regression harness
Added a sanitizer-enabled mocked transport harness exercising all 65,527 invalid uint16 audio channel values, nine supported channel copies, invalid camera command buffers, short output/input transfers, transport errors, valid camera reply, null/truncated/overflowing firmware images, and short/valid firmware status replies. Fixed the invalid-memory-image path to return deterministic -EINVAL rather than potentially zero when errno is unset. The harness extracts production function bodies and uses mock structures; real USB, enumeration allocation injection, firmware file I/O and ABI/layout verification remain outstanding. CI verification pending.

## Compiler modernization — first stage
At 10bd026 the standalone driver protocol checks and all Studio Windows/Linux/sanitizer/Qt workflows passed (runs 49203140398 and 49203140248). Root CMake now requires 3.16, uses native configuration flags instead of overriding global C/C++ flags, and applies C11 with platform extensions, Debug definition and compiler-specific warnings to the shared/static driver targets only. The optional FREENECT_STRICT_WARNINGS flag is deliberately OFF until legacy warnings are resolved. Static archive uses CMake PIC property. Driver CI now checks GCC Release and Clang Debug and uploads warning logs and compile databases. Existing wrapper switches, version, output names, and installation layout are retained. This is a first build-policy pass, not a complete dependency/package refactor. New matrix and MSVC C11 compatibility await CI verification.

## Compiler warning cleanup and analysis baseline
Both GCC Release and Clang Debug passed at 41294a0 (49204069524); Linux Studio, Qt and sanitizer jobs passed, Windows still running at inspection. Addressed ten distinct GCC driver warning locations: unused internal helpers/parameters, intentional switch fallthrough, signed/unsigned comparisons and unused mode constant. Removed unused private firmware version query (history retains it). No public API changes intended. Enabled strict warnings in the Linux driver matrix; MSVC warnings remain nonfatal pending separate audit. New static-analysis job runs Clang analyzer checks and Cppcheck, uploading diagnostic logs; findings are initially informational, not a claim of clean analysis. New commit requires CI verification.

## Static analysis triage — first fixes
Strict GCC/Clang and static-analysis job passed at ee0a07f (49204357703); reports include findings. Initialized alternate motor command structures, reject odd camera response lengths, reject too-short register/CMOS reads and register writes, avoid logging uninitialized response words, and propagate default mode setup errors in camera initialization. Added mocked short register response and odd payload tests. Generic Annex K recommendations are not automatically defects; endian identity self-assignments are intentional on little-endian hosts. The va_list reports require further investigation (both branches visibly call va_start). Firmware ACK propagation and CEMD cleanup remain next. No hardware validation yet.

## Firmware acknowledgement and CEMD ownership
At 07ffdf5 both strict Linux compiler jobs, static analysis, Windows packaging and Linux Studio/sanitizer/Qt passed (49204526975, 49204527009). Firmware loader now rejects nonzero bootloader status and propagates page and final acknowledgement failures rather than reporting success. CEMD opens in binary mode, checks the existing protocol-declared 0x64014 file length before initiating USB writes, closes the file on transfer/acknowledgement failures, checks read completion, and propagates final status. Added mocked firmware success, page rejection and final acknowledgement rejection tests. CEMD fixture tests and actual hardware validation remain outstanding; the stricter status and length rules must be validated on real devices before merging. No firmware bundled or protocol command layout changed.

## Camera packet bounds and randomized replay
At 5ebbeec all seven workflow jobs passed (49205128323, 49205128326). Camera parser now copies the packet header into aligned local storage, checks raw storage and packet indices before pointer arithmetic, bounds payload by remaining frame capacity, avoids zero-frame division in diagnostics, initializes library-owned raw storage and zeroes the missing tail of short fixed-size packets in the default copy path. Existing packet-loss recovery and chunk callback behavior are intentionally retained; lost whole packets can still retain previous data and cross-frame recovery can mix frames. Added deterministic replay with sequence rollover and unaligned input plus 400,000 randomized fixed/variable packets under ASan/UBSan. Synthetic harness is not a hardware capture or coverage-guided fuzzer. New CI pending.
