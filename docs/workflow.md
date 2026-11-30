# Development workflow

Work happens on branches and reaches `main` through pull requests on the forge
(Forgejo, `https://github.com/azhvibes/reliberty`). The maintainer merges; agents and
contributors never push to `main` and never merge.

## Read first

1. This file.
2. [`building.md`](building.md): toolchain, presets, the generated code.
3. [`debugging.md`](debugging.md): debug switches, live triggers, captures, frame dumps.
4. [`../test/README.md`](../test/README.md): headless runs and input replays.
5. The parts of [`engine-notes.md`](engine-notes.md) that touch your issue (search it for the
   subsystem: shadows, EDRAM, resolves, menu, input, ...). It records what was found and why the
   code looks the way it does.

## Starting an issue

API base: `https://api.github.com/repos/azhvibes/reliberty`, authenticated with an
access token (`Authorization: token $TOKEN`).

```sh
API=https://api.github.com/repos/azhvibes/reliberty
curl -s -H "Authorization: token $TOKEN" $API/issues/<n>            # the issue
curl -s -H "Authorization: token $TOKEN" $API/issues/<n>/comments   # its discussion
git fetch origin
git switch -c fix/<n>-<short-slug> origin/main    # feat/<n>-... for features
```

Issues carry a suggested order and a complexity label; their bodies list the relevant files and
dependencies on other issues.

## While working

- Commit as often as useful on your branch and push it (`git push -u origin <branch>`).
- Open the PR early and keep pushing to it:

  ```sh
  curl -s -X POST -H "Authorization: token $TOKEN" -H "Content-Type: application/json" $API/pulls \
    -d '{"head": "<branch>", "base": "main", "title": "<title>", "body": "Closes #<n>\n\n<what and why>"}'
  ```

- Post findings and test results as comments (`POST $API/issues/<n>/comments` with
  `{"body": "..."}`; PRs are issues too, by their number).
- Durable findings (causes, game internals, debug recipes) also go into `docs/engine-notes.md`
  or `docs/debugging.md` within the PR.
- Changes to submodules are kept as patches in `tools/patches/`: edit the submodule, then
  `git -C tools/<sub> diff > tools/patches/<sub>.patch`. The superproject pins the commit the
  patch is made against; when bumping a submodule, check out the new commit, regenerate the
  patch and commit the gitlink and the patch together. The build uses the pinned commit (a
  clean checkout on another commit, e.g. after `git submodule update --remote`, is restored to
  it), refreshes a checkout that still carries an older committed version of the patch, and
  stops on any other local changes or a stale patch.
- Never commit game data or binaries; the repository must stay publishable.

## Testing

- Test builds are made from the PR branch; nothing needs to be merged to test.
- Build: `tools/build/build.sh linux-x64-dev` (see `building.md`).
- Run the regression replays that touch your change (`test/replays`, `test/desktop/run-headless.sh`),
  plus a replay that reproduces the issue if you can make one (add it to `test/replays`).
- Report what was tested and with which commit in the PR.
