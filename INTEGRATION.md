# Studio / hardened driver integration

This branch combines the independently tested Studio and driver-hardening histories. Neither source branch nor master is modified.

Shutdown: the application detaches camera callbacks and user data before closing. It retries failed closure during cleanup. If both attempts fail, it terminates the process rather than destroying live callback state and continuing with potentially outstanding USB operations. This is a conservative preview policy, not a final reconnect design. Normal shutdown errors are reported to the application. A physical unplug/reconnect test is mandatory before release.

API review: the driver diff changes one public header comment only; no public declarations or data structures changed. This is a source-level review, not a binary ABI verification. CI should compare exported symbols separately.

Validation: source a11090a passed integrated Linux and Windows Studio builds, regression tests, Qt smoke tests, Linux ASan/UBSan, and separate driver mocked fault checks. The Windows portable package passed staged runtime verification. Physical device behavior and binary ABI comparison remain unverified.
