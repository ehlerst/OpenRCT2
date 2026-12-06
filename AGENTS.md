# Agent Guidelines for `ehlerst/OpenRCT2` (`-et` Fork)

## 1. Sync Upstream Before Starting Work
Before beginning any new fix or feature:
1. Fetch upstream (`OpenRCT2/OpenRCT2`):
   ```bash
   git fetch upstream
   ```
2. Merge (or rebase) `upstream/develop` into your working branch so we stay up to date with upstream fixes and avoid duplicating solved work. Keep our `-et` fork commits intact (`src/openrct2/Version.h` and `.github/workflows/ci.yml`).
3. **Check open/recent upstream PRs first:** Before writing new code for an issue, check `OpenRCT2/OpenRCT2` PRs (e.g., via `gh pr list --repo OpenRCT2/OpenRCT2 --search "<issue or keyword>"`) to see if an upstream PR already fixes it. If a clean PR exists, prefer merging/cherry-picking that PR into our fork rather than reimplementing from scratch.

## 2. Fork PR & Merge Workflow (`ehlerst/OpenRCT2` Only)
- Work on a branch (e.g. `fix/server-issues` or `bead/<id>`) and push it to `origin` (`ehlerst/OpenRCT2`).
- For every completed `Impl:` bead, create a Pull Request **against our fork's `develop` branch** and merge it so each fix has a clean PR record (making it easy to cherry-pick or PR upstream later):
  ```bash
  gh pr create --repo ehlerst/OpenRCT2 --base develop --head "$(git branch --show-current)" --fill
  gh pr merge --repo ehlerst/OpenRCT2 --merge
  ```
- **CRITICAL:** Always pass `--repo ehlerst/OpenRCT2`. **NEVER** open a Pull Request against `OpenRCT2/OpenRCT2`.

## 3. Track & Close Issues in `UPSTREAM_ISSUES.md`
- `UPSTREAM_ISSUES.md` tracks upstream `OpenRCT2/OpenRCT2` issues we are investigating or have fixed in this fork.
- When you solve an issue, **mark its checkbox `[x]` in `UPSTREAM_ISSUES.md`** and record the commit SHA, branch, and brief fix note before closing the bead.

## 4. General Rules
- Preserve the `-et` version suffix so builds and multiplayer servers are clearly distinguishable from upstream releases.
- Keep tool outputs concise (use `rg -n` + `sed -n` on <=100 lines for large files).
