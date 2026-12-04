# 02: Spike: plain HTTP on a GitHub Pages custom domain

Spec: `.scratch/hardening-c-fast-fix/spec.md` (Hosting and publishing). ADR-0006.

**What to build:** Decide where the Gamedata Feed is hosted. Choose a domain or subdomain the fork controls. Publish a throwaway Pages site on it with "Enforce HTTPS" off, and confirm with a plain-HTTP client (curl over `http://`, and the core's cpp-httplib without TLS) that:

- files are served over HTTP with no redirect to HTTPS
- `ETag` is returned and `If-None-Match` yields 304
- a small JSON file and a binary signature file come back byte-identical

If any check fails, fall back to Cloudflare R2 behind a custom domain with "Always Use HTTPS" off (upstream's proven setup) and record that decision. Note any Pages limits that matter (bandwidth, publish rate).

**Blocked by:** None (can start immediately)

**Status:** resolved

**Tier:** 0 standalone · must

- [x] Domain chosen and recorded in the spec's hosting section (`cssharp-gamedata.saiko.tech`, Markus 2026-12-04)
- [x] The three checks pass on Pages, with curl output recorded in the ticket's comments, or R2 is chosen with the reason recorded (Pages; results below)
- [x] Throwaway site removed or repurposed for ticket 09 (no throwaway: checked on the production site of 09)

## Comments

- 2026-12-04 (main): Resolved by live checks against the production feed of ticket 09 (`http://cssharp-gamedata.saiko.tech`, GitHub Pages, custom domain, Enforce HTTPS off), so no throwaway site was needed and R2 is not used. `index.json`: 200 with no redirect. `ETag: "6b12504d-216"`; the same request with `If-None-Match` gives 304. `index.json.sig`: 72 B, verified with openssl against the production public key. Snapshots: the linux and windows files' sha256 match the index entries. The core's cpp-httplib fetch over plain HTTP: ticket 09's laptop boot (exact build from the feed, seq 1).
