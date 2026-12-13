# Driver hardening, first pass

Changes: camera teardown stops both active streams before final registration cleanup; device initialization failures clear the output and close the partially initialized device; USB transfer startup validates sizes, checks allocations, releases failed submissions and rejects all-failed startup. Camera and audio callers release their buffers on startup failure; audio stops a successfully started input stream if output startup fails. Null transfer entries are skipped during cancellation/free.

Tests: the Linux workflow compiles the full driver and runs an isolated fault harness using extracted production function bodies and mocked libusb. It covers invalid sizes, allocation failure, all transfer allocation/submit failures and successful teardown with both streams active. It does not execute actual USB transfers, partial cancellation, or device open rollback. No ABI changes intended. No hardware validation yet.

Deferred: stream/registration/audio allocation checks beyond USB transport, partial-transfer mock coverage, event handling errors/timeouts, close/shutdown failure ownership, real hardware and Windows tests. Do not free in-flight transfers before callbacks complete.
