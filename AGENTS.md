# Agent Guidelines for `ehlerst/OpenRCT2` (`-et` Fork)

## 1. Sync Upstream Before Starting Work
Before beginning any new fix or feature:
1. Fetch upstream (`OpenRCT2/OpenRCT2`):
   ```bash
   git fetch upstream
   ```
2. Merge (or rebase) `upstream/develop` into your working branch so we stay up to date with upstream fixes and avoid duplicating solved work. Keep our `-et` fork commits intact (`src/openrct2/Version.h` and `.github/workflows/ci.yml`).
3. **Check open/recent upstream PRs first:** Before writing new code for an issue, check `OpenRCT2/OpenRCT2` PRs (e.g., via `gh pr list --repo OpenRCT2/OpenRCT2 --search "<issue or keyword>"` or GitHub API) to see if an upstream PR already fixes it. If a clean PR exists, prefer merging/cherry-picking that PR into our fork rather than reimplementing from scratch.

## 2. Track & Close Issues in `UPSTREAM_ISSUES.md`
- `UPSTREAM_ISSUES.md` tracks upstream `OpenRCT2/OpenRCT2` issues we are investigating or have fixed in this fork.
- When you solve an issue, **mark its checkbox `[x]` in `UPSTREAM_ISSUES.md`** and record the commit SHA, branch, and brief fix note in the same commit (or a follow-up commit) before closing the bead.

## 3. Fork-Only Rules
- **NEVER open a Pull Request against `OpenRCT2/OpenRCT2`** (`gh pr create` is forbidden).
- All work stays on `ehlerst/OpenRCT2` (`origin`).
- Preserve the `-et` version suffix so builds and multiplayer servers are clearly distinguishable from upstream releases.
- Keep tool outputs concise (use `rg -n` + `sed -n` on <=100 lines for large files).
