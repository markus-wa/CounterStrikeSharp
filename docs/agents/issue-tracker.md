# Issue tracker: GitHub issues

Tickets live as GitHub issues on [markus-wa/CounterStrikeSharp](https://github.com/markus-wa/CounterStrikeSharp/issues) (the fork). Specs, research and decisions stay as markdown in `.scratch/<feature-slug>/` on `hardening/plan`. Until 2026-12-04 tickets were files in `.scratch/<feature-slug>/issues/`; each migrated issue links its last file version.

## Conventions

- One feature per directory: `.scratch/<feature-slug>/spec.md`. Its tickets are issues labelled with the workstream: `hardening` plus `hardening:<letter>` (letters from the registry in `.scratch/incremental-hardening/README.md`).
- Title: `<letter><NN>: <title>`, e.g. `C20: Upstream Gamedata fixes reach the feed within hours`. A new ticket takes the next free `NN` in its workstream; refer to tickets by id and issue number (`C20 (#145)`).
- Triage state is a label (see `triage-labels.md`); resolved = closed as completed, wontfix = closed as not planned.
- Tier is a label: `tier:must` or `tier:later`. Follow-ups found during other work get `loose-end` until triaged.
- The body keeps the ticket shape: Spec link, **What to build**, **Blocked by** (issue refs), **Size / risk**, acceptance checkboxes.
- Comments and conversation history are issue comments.

## When a skill says "publish to the issue tracker"

`gh issue create -R markus-wa/CounterStrikeSharp` with the labels above.

## When a skill says "fetch the relevant ticket"

`gh issue view <number> -R markus-wa/CounterStrikeSharp --comments`. The user will normally pass the number or the ticket id.

## Wayfinding operations

Used by `/skill:wayfinder`. The **map** stays a file; its children are issues.

- **Map**: `.scratch/<effort>/map.md` (the Notes / Decisions-so-far / Fog body).
- **Child ticket**: an issue labelled with the effort, with the question in the body and a `Type:` line (`research`/`prototype`/`grilling`/`task`).
- **Blocking**: a `Blocked by: #N, #N` line near the top. A ticket is unblocked when every issue it lists is closed.
- **Frontier**: open, unblocked issues of the effort without `in-progress`; lowest number wins.
- **Claim**: add the `in-progress` label before any work.
- **Resolve**: comment the answer under an `## Answer` heading, close the issue, then append a context pointer (gist + link) to the map's Decisions-so-far in `map.md`.

## `.scratch/` lives only on `hardening/plan`

Code branches (spec, ticket, release, PR branches) must never carry `.scratch/`, in their tree or their history. Agent worktrees are created from the main checkout's HEAD, which is `hardening/plan`, so a fresh agent branch starts with `.scratch/` until it is reset onto its code base branch. Two hooks enforce this; install them once per clone (worktrees share them):

    cp docs/agents/hooks/pre-commit docs/agents/hooks/pre-push "$(git rev-parse --git-common-dir)/hooks/"

- `pre-commit` refuses a commit on any branch except `hardening/plan` while `.scratch/` is tracked.
- `pre-push` refuses to push `.scratch/` (tree or new commits) to any branch except `hardening/plan`.
