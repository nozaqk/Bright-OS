# ADR 0014: AI platform: providers, permissions and audited requests

Status: Proposed (drafted for milestone 0.0.14, roadmap stage 14). Pending review.

## Context

Stage 14 asks for a local and cloud provider abstraction, permissions and application
integration. The kernel has no model runtime, no accelerator driver and no network transport
beyond the ARP resolution of ADR 0009. A real local model or a cloud API cannot run here yet.
The stage therefore builds the platform those providers will plug into, and says clearly
which providers are real.

## Decision

1. **Providers.** A fixed table of at most four providers (`kernel/ai_core.c`). Each has a name,
   a kind and a capability set, and an availability flag:
   - `local-test` (kind TEST): a built-in responder that answers with a fixed sentence,
     "test provider: no model loaded". It exists to exercise the routing and audit path. It is
     not an AI model and is labelled as such everywhere it appears.
   - `local-model` (kind LOCAL): present but unavailable. No model is in the image.
   - `cloud-api` (kind CLOUD): present but unavailable. No network transport exists.
2. **Routing.** `ai_route` chooses a provider for a capability:
   - a cloud request needs the CLOUD permission and a CLOUD provider;
   - a local request needs the QUERY permission and a LOCAL provider, else a TEST provider;
   - no permission gives DENY_PERMISSION; no suitable available provider gives DENY_NO_PROVIDER.
   Deny is the default. A request is never routed to a provider the caller is not permitted to
   use, and a cloud provider is never chosen for a local request.
3. **Permissions.** A grant mask per application, fixed in `kernel/apps.c`: the Terminal may
   query local providers; no application has the CLOUD permission. Grants are not yet
   changeable from the UI or persisted; that comes with input (see Not in this stage).
4. **Audit.** Every decision (allowed or denied) is appended as a line
   `app capability verdict provider` to the volume file `audit`. The file keeps the newest
   512 bytes, trimmed on line boundaries. Writes go through `bfs_write_file`, so an audit line
   survives only if the volume commit succeeds.
5. **Application integration.** The Terminal gains two commands in its script:
   - `ask <text>`: a local request. Result: the provider's response, from `local-test`.
   - `cloud ask <text>`: a cloud request. Result: denied (no CLOUD permission), recorded in the audit.

## Not in this stage

- A real model runtime or accelerator. `local-model` is a placeholder until one exists.
- Any cloud call. No TLS, no HTTP client, no credentials handling.
- A permission UI, persisted grants, and prompt input beyond the scripted terminal.
- Provider health checks and fallback over time: availability is a static flag.

## Consequences

- The route and audit logic is independent of any model, so a real provider only needs an
  entry in the table and a response function.
- Nothing here claims that AI inference works. The boot test checks routing and audit records.
- The audit file is capped, so old decisions are discarded. A full volume makes the audit write
  fail, and the terminal then reports it.

## Verification

- `make unit`: routing outcomes (no grant, local preference, unavailable cloud, capability
  mismatch), response text, and audit line formatting.
- `make all` with no warnings.
- `tests/qemu/run.sh` at 256 MiB and `QEMU_MEM=2G`: the terminal transcript shows the local
  answer and the cloud denial, and the audit holds two entries.
