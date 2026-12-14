# Studio / hardened driver integration

This branch combines the independently tested Studio and driver-hardening histories. Neither source branch nor master is modified.

Shutdown: the application detaches camera callbacks and user data before closing. It retries failed closure during cleanup. If both attempts fail, it terminates the process rather than destroying live callback state and continuing with potentially outstanding USB operations. This is a conservative preview policy, not a final reconnect design. Normal shutdown errors are reported to the application. A physical unplug/reconnect test is mandatory before release.

API review: the driver diff changes one public header comment only; no public declarations or data structures changed. This is a source-level review, not a binary ABI verification. CI should compare exported symbols separately.

Validation: Linux Studio and driver standalone checks passed before integration, including Studio ASan/UBSan and driver mocked fault cases. Integrated builds and physical device behavior are not yet verified. Windows dependency installation is still in progress on the Studio branch.
