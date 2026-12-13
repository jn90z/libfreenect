# Preliminary upstream driver reliability audit

Scope: static review of core.c, usb_libusb10.c and camera initialization/teardown and stream buffer helpers in cameras.c. No upstream source changes in this commit. Findings are code-path observations, not reproduced hardware failures.

| ID | Priority | Location | Observation | Proposed validation |
| --- | --- | --- | --- | --- |
| D-01 | High | src/usb_libusb10.c, fnusb_start_iso | Buffer and transfer-array malloc results are used without checking for failure. Allocation/submit failures for individual transfers increment dead_xfers but startup still returns success even if none start. | Inject allocation and submission failures; verify cleanup and error propagation. |
| D-02 | High | src/usb_libusb10.c, fnusb_stop_iso | Cancellation loop passes every transfer pointer, including possible null entries after allocation failure. Event handling loop ignores error returns and has no explicit deadline. | Mock partial initialization, cancellation and event errors; preserve transfer ownership until callbacks finish. |
| D-03 | High | src/cameras.c, freenect_camera_teardown | Returns immediately after stopping depth or video, so when both streams are running the second stream and registration cleanup can be skipped. | Exercise close with both streams active and each stop failure; check for outstanding transfers. |
| D-04 | Medium | src/core.c, freenect_open_device | Publishes the device into the context list and output pointer before camera initialization succeeds; failure returns without rolling back the open. | Inject camera initialization failure; confirm ownership semantics and safe rollback. |
| D-05 | Medium | src/cameras.c, stream_init | Internal raw and processed allocations are not checked; function returns void. | Test allocation failures and propagate status through stream start paths. |
| D-06 | Medium | src/core.c, freenect_shutdown | Loop ignores close errors; if close fails without unlinking, shutdown may fail to advance. | Mock close failure; design bounded cleanup without freeing live transfers. |

Recommended order: add fault-injection coverage for the USB lifecycle, then fix allocation/teardown issues in a dedicated branch. Do not change cancellation semantics blindly: prematurely freeing an in-flight libusb transfer could cause use-after-free.

Sanitizer CI builds the driver and Studio, but hardware-independent tests exercise Studio modules rather than real USB transfer paths. A clean run does not clear these findings. Physical hardware and mock USB tests remain necessary.
