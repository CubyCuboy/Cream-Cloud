# LAN voluntary close (CreamCloud 0.9.8 / Android and PC)

A manual dismissal of a verified peer is different from an expired heartbeat. Both Wii U and the shared Android/Windows HTTP host keep a closure record by the verified peer's address, device name and device type for the life of the application process. Stopping and restarting the listener in that process does not clear it.

* GET /api/v1/verify-status returns mutual_verified=false, closed_by_server=true and a one-use reconnect_challenge to the retired address. Discovery is still possible.
* A probe, duplicate ping, stale report, transfer retry or automatic recovery cannot consume the challenge. Only the explicit connect flow submits it in a valid test packet, after confirming the server identity. The receiving host checks the recorded sender identity and current challenge before reopening the connection; stale generations are rejected.
* When the client learns of a manual close, it retires the connection and its queued/active peer-specific work. Ordinary network loss does not create a closure record.
* Updated callers can reconnect manually without restarting the listener. Older callers cannot reopen a retired connection by sending ordinary test packets; both sides should be updated. A renamed/replaced device does not silently inherit the blocked address's approval.
* This is session control on the existing LAN protocol, not cryptographic network authentication. No changes to the wire schema version or existing discovery addresses are required.

Regression coverage: native tombstone fixture + actual native status parsing/retirement/geometry fixtures; shared Kotlin loopback tests for Windows and Android hosts with Wii U identity, blocked automatic recovery, explicit reconnect, stale challenge, listener restart, and isolated cancellation of queued/active transfer work. Physical Wii U/PC/Android pair testing is still needed.
