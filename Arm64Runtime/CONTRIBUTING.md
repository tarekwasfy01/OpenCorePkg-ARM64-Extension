# Contribution and merge checklist

This extension is developed against the OpenCorePkg contribution guidance in
`Docs/Configuration.tex` (Contribution and Coding conventions). The repository
does not currently have a root `CONTRIBUTING.md` or a custom pull-request
template. The configuration guide is the project-specific source of truth.
The upstream copy is [Docs/Configuration.tex, Contribution and Coding
conventions](https://github.com/acidanthera/OpenCorePkg/blob/master/Docs/Configuration.tex#L632).

## Before opening a pull request

1. Raise the design or behavior with the Acidanthera Bugtracker first, as the
   upstream guide recommends for third-party contributions. Wait for maintainer
   feedback before growing a large patch.
2. Keep the extension isolated in `Arm64Runtime/`. Keep OpenCore core changes
   to a small, reviewable adapter and configuration hook.
3. If another repository is needed, prepare a separate pull request for that
   repository. Submit dependent repository changes before changes that consume
   them.
4. Make each commit buildable with the officially supported `XCODE5` toolchain;
   also run the available local toolchains and static checks. A successful
   CLANGPDB build is useful local evidence but does not replace XCODE5.
5. Do not regenerate `Docs/Configuration.pdf` while preparing an external PR.
   Ask maintainers to rebuild it after merge if the LaTeX source changed.

## Branch and commit format

The upstream guide gives internal branches the form
`author-name-date`. This work follows that shape with an author, topic, and
date, for example `tarekwasfy01-arm64-runtime-20261230`.

Prefix each commit subject with the primary module. Examples for this work:

```text
Arm64Runtime: Add CPU benchmark fixtures
OcBootManagementLib: Route supported ARM64 EFI entries
Docs: Document ARM64 runtime configuration
Build: Add ARM64 runtime checks
```

Keep commits small enough that each one builds and its tests are understandable.
Do not mix generated benchmark output, source changes, or unrelated formatting
in one commit. Keep raw measurements with the benchmark change when they support
its claim; identify host, QEMU version, workload, run count, and timing method.

## Source conventions

- Follow the EDK II C style and repository `Uncrustify.yml`.
- Use freestanding C11/C17 compatible with EDK II toolchains.
- Avoid undefined behavior. Use `OcGuardLib` for safe integral arithmetic;
  document intentional unsigned wraparound.
- Use `STATIC_ASSERT` for compile-time assumptions and `ASSERT` for invariants.
- Do not use `goto` in OpenCore code.
- Add inline documentation for each new function, including inputs, outputs,
  preconditions and postconditions. Put public function documentation in its
  header.
- Use SPDX headers and keep lines to 120 characters or less, preferably 100.
- Prefix public functions with `Oc` or another distinct module name. Prefix
  private non-static functions with `Internal`.
- Use module-prefixed debug messages and the documented OpenCore debug levels.
- Preserve existing OpenCore configuration behavior when the extension is
  absent or disabled. Never silently weaken Secure Boot or signature checks.

## Local validation before requesting review

Run the upstream build/check path from the repository root:

```sh
./build_duet.tool
./build_oc.tool
./Docs/BuildDocs.tool --check-docs
```

Also run repository CI-equivalent checks that apply to changed files:

- `uncrustify` through the repository's `Uncrustify.yml` workflow
- `shellcheck` for shell scripts
- `prospector` for Python scripts
- plist lint and normalization for `Docs/Sample.plist` and
  `Docs/SampleCustom.plist`
- the ARM64 runtime regression and benchmark smoke suites documented in
  `Benchmarks/README.md`
- XCODE5 build and at least one additional supported local build

For this prototype, the focused local regression commands currently live in
the sibling `arm64-extension` test harness:

```sh
python3 ../arm64-extension/tests/test-opencore.py
python3 ../arm64-extension/tests/test-auto-route.py \
  ../arm64-extension/build/OpenCore-patched.efi \
  --ovmf-directory ../arm64-extension/build/debian-ovmf
python3 ../arm64-extension/tests/test-arm64-uefi.py \
  --qemu ../qemu-build/qemu-system-aarch64 --timeout-seconds 60
sh ../arm64-extension/tests/test-tcg.sh
sh ../arm64-extension/tests/test-guest-ram.sh
sh ../arm64-extension/tests/test-code-pages.sh
```

These commands depend on local QEMU, firmware and build artifacts and are not
currently runnable from a clean OpenCore clone. Before proposing the benchmark
files as an upstream CI contribution, make the harness self-contained or split
the benchmark artifacts into a clearly labeled follow-up PR with reproducible
setup instructions.

Record exact commands and pass/fail results in the PR body. Separate measured
facts from design goals. Until the ARM64 TCG backend executes inside OpenCore,
label CPU results as stand-alone QEMU comparisons and do not claim macOS or
OpenCore ARM64 translation performance.

## Pull-request flow

The repository has no custom PR form or template. A normal GitHub PR should
target upstream `master` from the fork's topic branch. Include a short problem
statement, design boundary, changed files, test commands/results, benchmark
artifacts, and known limitations. Mention maintainer-owned PDF regeneration if
`Configuration.tex` changed.

The upstream build workflow runs macOS XCODE5, several Linux toolchains, a
Windows build, and documentation checks on pull requests. The analysis workflow
runs shell checks, generated-data validation, plist sample linting, Python
analysis and the Uncrustify workflow. Coverity is not run for pull requests;
the documentation analysis job is restricted to upstream `master`. Review may
request changes; a passing CI run does not establish that the design is
accepted. Push follow-up commits to the same topic branch and keep the PR
description and measurements current.

Before publishing, verify the fork default branch is current with upstream,
review the complete base-to-head diff (including generated and binary files),
and confirm every commit builds independently. Do not mark the PR ready while
required CI is pending or failing. If maintainers request changes, preserve
their feedback in the PR and update the same branch with focused commits.

## Known review boundary

The current checkout is shallow and its `origin` points to the upstream
repository. The intended user fork has not yet been created or connected, so
this branch is local preparation only. Do not publish a PR until the fork
remote and its base commit have been verified.
