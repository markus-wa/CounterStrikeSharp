# 17: Gamedata Feed: IPv4 fallback after an IPv6 connect timeout

Spec: `.scratch/hardening-c-fast-fix/spec.md` (Transport). Found during ticket 09's laptop boot.

**What to build:** cpp-httplib 0.22's `create_socket` tries every address `getaddrinfo` returns and moves on after an instant failure (refused, unreachable), so hosts with no IPv6 route already fall back to IPv4. A connect timeout (3 s) stops at the first address instead (`quit = true` on ConnectionTimeout). A host whose IPv6 silently drops packets never tries IPv4 and boots on cache or bundled Gamedata with "Gamedata Feed unreachable". Options: patch the vendored httplib to continue after a timeout, or retry once with `AF_INET` after a timeout.

**Blocked by:** None

**Status:** needs-triage

**Tier:** later

**Size / risk:** S · med. A vendored-library change or a new retry path; a native test needs control over name resolution.

- [ ] A feed host whose first (IPv6) address times out is reached over IPv4 in the same boot
- [ ] Native test with controlled name resolution (one address that drops packets, one that answers)
