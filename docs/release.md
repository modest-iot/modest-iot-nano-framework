# Release Process

This document describes the complete release process for the Modest IoT Nano Framework, from preparation to registry publishing.

## Table of Contents

- [Overview](#overview)
- [Git Flow Helper Plugin Process](#git-flow-helper-plugin-process)
- [Automated Release Workflow](#automated-release-workflow)
- [Documentation Alignment](#documentation-alignment)
- [Release Readiness Checklist](#release-readiness-checklist)
- [Version Bump](#version-bump)
- [Registry Publishing](#registry-publishing)
- [Post-Release](#post-release)

## Overview
<!--! @anchor overview -->

The Modest IoT Nano Framework uses [Git Flow](https://nvie.com/posts/a-successful-git-branching-model/) with the **Git Flow Helper Plugin** in CLion for release management. This guide describes the repeatable process and acceptance gates; it is not a status log for a particular release. Record release-specific checkoffs, workflow URLs, commit SHAs, and open decisions in the release pull request or tracking issue, not in this guide.

### Release Flow

```
Release Start
    ↓
Prepare and review release/vX.Y.Z
    ↓
Release Publish (push release branch)
    ↓
Release-branch CI passes on the latest pushed commit
    ↓
Merge release/vX.Y.Z into develop in CLion
    ↓
Release Finish (merge into main; create and push vX.Y.Z tag)
    ↓
Tag workflow generates Doxygen and creates the GitHub Release
    ↓
Publish to PlatformIO; verify both registries
```

## Git Flow Helper Plugin Process
<!--! @anchor git-flow-helper-plugin-process -->

The release flow uses these Git Flow Helper commands and merge actions in CLion:

| Command | Description | When |
|---------|-------------|------|
| **Release Start** | Creates the release branch from `develop` and specifies the version tag | Begin release preparation |
| **Release Publish** | Pushes the release branch to the remote (or creates it on first publish) | After finalizing changes |
| **Merge to develop** | Merge the validated release branch into `develop` in CLion | After release-branch CI passes |
| **Release Finish** | Completes the merge into `main`, creates and pushes the release tag, and closes the release branch | After merging to `develop` |

### Step-by-Step

1. **Release Start**
   - In CLion: `Git → Git Flow → Release Start`
   - Specify the version tag (for example, `vX.Y.Z`)
   - This creates the matching `release/vX.Y.Z` branch from `develop`

2. **Prepare the Release**
   - Update version numbers (see [Version Bump](#version-bump))
   - Update `CHANGELOG.md` — move `[Unreleased]` section to the new version
   - Review documentation alignment (see [Documentation Alignment](#documentation-alignment))
   - Run the host tests, coverage, supported example-build matrix, lint, and documentation checks listed in this guide.
   - Decide and document the SemVer impact of public API or behavior changes.
   - Commit all changes

3. **Release Publish**
   - In CLion: `Git → Git Flow → Release Publish`
   - This pushes the release branch to the remote

4. **Merge to `develop`**
   - Merge `release/vX.Y.Z` into `develop` in CLion.
   - Resolve any conflicts and verify the resulting `develop` branch before finishing the release.

5. **Release Finish**
   - In CLion: `Git → Git Flow → Release Finish`
   - Select the release branch (`release/vX.Y.Z`)
   - Follow the plugin prompts to merge the release into `main`, create and push tag `vX.Y.Z`, and close/delete the release branch.
   - **The pushed tag triggers the automated Release workflow.**

6. **Publish to PlatformIO Registry**
   - Wait for the Release workflow to complete (Doxygen + GitHub Release)
   - Publish to PlatformIO Registry (see [Registry Publishing](#registry-publishing))
   - Verify the version is available through both registries

## Automated Release Workflow
<!--! @anchor automated-release-workflow -->

The release process uses two phases of automated checks:

### Phase 1: Release Branch Validation (existing CI)

When you push the release branch in step 3 (**Release Publish**), the existing CI workflows automatically run on the `release/*` branch:

| Workflow | Purpose |
|----------|---------|
| **Host Unit Tests** | Runs the host test runner with AddressSanitizer and UndefinedBehaviorSanitizer on the configured operating systems |
| **Code Coverage** | Runs the coverage runner and enforces its configured coverage threshold |
| **Compile Examples** | Builds the maintained examples across the board and Arduino-core matrix configured in the workflow |
| **Lint** | Validates library metadata against the configured Arduino Library Manager compliance level |

**Important:** Verify every required CI workflow passes on the latest pushed release-branch commit before merging into `develop`. Workflow definitions are the source of truth for the test inventory, toolchain versions, and build matrix; this guide intentionally avoids duplicating values that change with CI configuration. If a job fails, fix the issue on the release branch, push again, and verify the new branch head.

### Phase 2: Tag Release (release.yml)

When the tag is pushed by **Release Finish**, the `.github/workflows/release.yml` workflow runs automatically. It assumes the validation checks from Phase 1 passed, and focuses on generating documentation and creating the release:

| Job | Purpose | Dependencies |
|-----|---------|--------------|
| **doxygen** | Generates HTML API reference using Doxyfile | None |
| **release** | Creates GitHub Release with changelog and artifacts | doxygen |

### Job Flow

```
Tag push (vX.Y.Z)
  │
  ├──→ doxygen ──→ release
  │    (HTML)      (GitHub Release)
  │
  └──→ (Validation already passed on release branch via existing CI)
```

### Artifacts

The tag-triggered release workflow publishes two permanent assets on the GitHub Release:

| Release asset | Description |
|-------------|-------------|
| **Modest-IoT-Nano-Framework.zip** | Library source ZIP following `library.json` export rules |
| **doxygen-html.zip** | Complete HTML API reference with Doxygen Awesome theme |

These are distinct from temporary GitHub Actions workflow artifacts, which are used to pass or inspect outputs between workflow jobs and runs:

| Workflow artifact | Produced by | Purpose | Retention |
|-------------------|-------------|---------|-----------|
| **doxygen-html** | Release workflow (`doxygen` job) | Intermediate HTML downloaded by the `release` job to create `doxygen-html.zip` | 30 days |
| **coverage-report** | Host Tests workflow | gcov/lcov HTML coverage report; not a release asset | 14 days |

## Documentation Alignment
<!--! @anchor documentation-alignment -->

Before finalizing the release, review all documentation for effects of the changes being released. A version bump alone is not enough — decisions made during the release (e.g., API migration, dependency removal, new features) may affect other documentation files.

### What to Review

| Document | Review for |
|----------|-----------|
| **docs/adrs.md** | Stale references to removed dependencies or old APIs; mark superseded ADRs if decisions were reversed; record new architectural decisions where warranted and verify the ADR index and count |
| **docs/class-diagram.puml** | Current classes, APIs, member types, relationships, ownership, and cardinality match the codebase |
| **Doxygen API documentation** (`docs/doxygen-mainpage.md` and public headers) | Documented behavior, API details, and module grouping match the current implementation; generated reference builds successfully |
| **CONTRIBUTING.md** | Dependency changes, version management updates, bug report template |
| **docs/quick-start.md** | Minimum version requirements, hardware prerequisites, BLE simulation limits |
| **CHANGELOG.md** | Versioned release entry, migration notes, and a fresh `[Unreleased]` heading |
| **docs/dependencies.md** | Added/removed dependencies, monitoring changes |
| **docs/evolution.md** | New W-items or resolutions that should be documented |
| **docs/improvements.md** | Comparison tables, current-state accuracy |
| **docs/user-stories.md** | Implementation status and method name updates; verify acceptance criteria against current API behavior and constraints |
| **docs/migration.md** | Breaking or behavior-changing API migrations from the latest release, with before/after guidance and required setup changes |
| **docs/troubleshooting.md** | New error patterns, platform-specific issues |
| **docs/coverage.md** | Coverage numbers, current suite inventory, report date, and exclusions match the generated report |
| **docs/benchmarks.md** | Historical benchmark baseline is labeled accurately; distinguish current software-validation evidence from new physical measurements |

### Common Triggers

- **API migration** (e.g., ESP32 4.0.0 BLE): Check class diagram, ADRs, quick-start, CONTRIBUTING.md
- **Dependency removal** (e.g., ArduinoJson): Check ADRs, CONTRIBUTING.md, SECURITY.md, dependencies.md
- **New feature** (e.g., EventAggregator): Check class diagram, user stories, evolution.md, improvements.md
- **CI changes** (e.g., Node.js 24): Check benchmarks.md, dependencies.md
- **Coverage changes**: Check coverage.md, benchmarks.md

### Review Process

1. Identify the changes in the release branch
2. For each change, determine which documentation files reference the affected code
3. Update the documentation to reflect the current state
4. Mark historical ADRs as superseded if decisions were reversed
5. Ensure all version references are consistent

## Release Readiness Checklist
<!--! @anchor release-readiness-checklist -->

Use this reusable checklist for each release. It describes acceptance gates; it does not record the status of the current release. Track checkoffs, evidence links, tested commit SHAs, exceptions, and unresolved decisions in that release’s pull request or tracking issue. Verify the latest workflow definitions rather than relying on counts or toolchain versions copied into this guide.

### Prepare and review

- [ ] Confirm the release scope, support claims, and SemVer version before changing release metadata.
- [ ] Create `release/vX.Y.Z` from `develop` with **Release Start** in Git Flow Helper.
- [ ] Synchronize package/build version metadata and release-facing references (see [Version Bump](#version-bump)).
- [ ] Move the intended changes from `[Unreleased]` into a dated changelog entry and retain a fresh `[Unreleased]` section.
- [ ] Review documentation affected by APIs, behavior, dependencies, security, examples, validation evidence, and hardware-support claims (see [Documentation Alignment](#documentation-alignment)).
- [ ] Confirm migration guidance for public API or behavior changes and resolve compatibility decisions before release.

### Validate the release branch

- [ ] Run the local host test suite and coverage workflow; confirm coverage meets the configured threshold.
- [ ] Run the supported example-build matrix and library lint.
- [ ] Generate Doxygen and validate the class diagram and other release documentation artifacts.
- [ ] Run applicable Wokwi scenarios. Identify service-dependent tests that are blocked separately; do not present blocked checks as passing.
- [ ] Confirm every required GitHub workflow passed for the latest pushed `release/vX.Y.Z` commit. If fixes are pushed, verify the new commit’s workflows before proceeding.
- [ ] Record any physical or deployment validation deferred to later hardware as an explicit limitation; do not claim qualification from host or simulator results.

### Merge, tag, and publish

- [ ] Use **Release Publish** to push the release branch and wait for its required validation to pass.
- [ ] Merge the validated release branch into `develop` using the project’s Git Flow process.
- [ ] Use **Release Finish** to merge into `main`, create and push tag `vX.Y.Z`, and close the release branch.
- [ ] Confirm the tag-triggered Release workflow succeeds and verify the GitHub Release notes and assets.
- [ ] Publish to PlatformIO and verify availability in PlatformIO and Arduino Library Manager.

### Complete post-release follow-up

- [ ] Update `SECURITY.md` and other current-version/support statements only after publication is complete.
- [ ] Start the next development cycle with a fresh `[Unreleased]` section and separately agreed development version.
- [ ] Announce the release and retain release-specific validation evidence with its tracking record.

## Version Bump
<!--! @anchor version-bump -->

The release version is managed in four package/build metadata files and several release-facing documents. Keep them synchronized; do not relabel historical benchmark measurements as current-release measurements.

**Core version files:**

| File | Field | Example |
|------|-------|---------|
| `library.properties` | `version=X.Y.Z` | Arduino Library Manager |
| `library.json` | `"version": "X.Y.Z"` | PlatformIO Registry |
| `docs/Doxyfile` | `PROJECT_NUMBER = X.Y.Z` | Doxygen API reference |
| `CMakeLists.txt` | `VERSION X.Y.Z` | CMake host test builds |

**Documentation version references:**

| File | Field | Example |
|------|-------|---------|
| `README.md` | `**Version**: X.Y.Z` | Front matter version |
| `README.md` | Current release-preparation date | Front matter date |
| `CHANGELOG.md` | `[X.Y.Z] - YYYY-MM-DD` | Versioned release notes and fresh `[Unreleased]` heading |
| `SECURITY.md` | Supported Versions table | Current version row |
| `docs/doxygen-mainpage.md` | Current release scope | API reference and qualification statement |
| `docs/migration.md` | Previous release → current release | API and behavior migration |
| `docs/coverage.md` | Current report date, toolchain, methodology, and exclusions | Coverage evidence and scope |
| `docs/benchmarks.md` | Historical baselines and current release measurements | Keep estimates and software validation distinct |
| `docs/class-diagram.puml` | Current API structure | Architecture diagram |

### Version Bump Rules

Follow [Semantic Versioning 2.0.0](https://semver.org/):

| Version Part | When to Bump | Example |
|-------------|--------------|---------|
| **MAJOR** | Incompatible API changes | `1.0.0` → `2.0.0` |
| **MINOR** | Backward-compatible features | `1.0.0` → `1.1.0` |
| **PATCH** | Backward-compatible bug fixes | `1.0.0` → `1.0.1` |

Commit the reviewed version and documentation updates to the release branch using the repository’s normal contribution and commit conventions.

## Registry Publishing
<!--! @anchor registry-publishing -->

After the Release workflow completes (Doxygen + GitHub Release), publish to both registries:

| Registry | Automation | Timing |
|----------|-----------|--------|
| **Arduino Library Manager** | Automatically indexed after a tag | Indexing time varies |
| **PlatformIO Registry** | **Manual step required** | After Release workflow completes |

### Arduino Library Manager

**Automatic indexing.** The Arduino Library Manager indexer checks repositories for new tags. After the tag is pushed:

1. The Arduino indexer detects the new tag (`vX.Y.Z`)
2. The library is validated against the Arduino Library Manager requirements
3. Verify that the new version appears in the Library Manager; indexing time can vary.

No manual submission is needed for routine updates after the library has been accepted into the index.

### PlatformIO Registry
<!--! @anchor platformio-registry -->

**Manual step required.** PlatformIO does not auto-index GitHub tags. You must explicitly publish after the Release workflow completes:

#### Option 1: Manual Publish (recommended)

After the GitHub Release is created:

```bash
# Install PlatformIO CLI if not already installed
pip install platformio

# Login with a PlatformIO account authorized to publish under modest-iot
pio account login

# Publish the library
cd /path/to/Modest-IoT-Nano-Framework
pio pkg publish --owner modest-iot
```

> **Owner**: Publish this package under the `modest-iot` organization, as shown by the README registry badge and package URL. The publishing account must have permission to publish for that owner; arrange organization access before the release if needed.

#### Option 2: Automated with Token

To automate PlatformIO publishing in CI:

1. Generate a personal access token for an account authorized to publish under `modest-iot`: [PlatformIO Account Settings](https://account.platformio.org/)
2. Add the token as a repository secret: `PLATFORMIO_ACCOUNT_TOKEN`
3. Add a job to the release workflow:

```yaml
- name: Publish to PlatformIO
  env:
    PLATFORMIO_ACCOUNT_TOKEN: ${{ secrets.PLATFORMIO_ACCOUNT_TOKEN }}
  run: |
    pip install platformio
    pio account login --token $PLATFORMIO_ACCOUNT_TOKEN
    pio pkg publish --owner modest-iot
```

## Post-Release
<!--! @anchor post-release -->

After the release is complete:

1. **Publish to PlatformIO Registry** (required): Follow the steps in [PlatformIO Registry](#platformio-registry) above. This is the only manual registry step — Arduino Library Manager updates automatically.
2. **Verify Arduino Library Manager**: Check that the new version appears in the Library Manager; indexing time can vary.
3. **Verify PlatformIO Registry**: Check that the new version is available at [registry.platformio.org](https://registry.platformio.org/libraries/modest-iot/Modest-IoT-Nano-Framework).
4. **Update CHANGELOG.md**: Add a new `[Unreleased]` section at the top for future changes.
5. **Prepare the next development cycle**: Choose its version separately; update development metadata and release-facing docs only after that version is agreed. Preserve the just-published changelog and migration history.
6. **Announce the release**: Update any relevant communication channels (GitHub Discussions, social media, etc.).

### Post-Release Version Bump on develop

After the release, update `develop` to the separately selected next development version. Keep package metadata, release-facing documentation, and the changelog consistent with that decision, then commit and push through the project’s normal Git Flow process.

## Troubleshooting

### Release branch CI fails

- Check the GitHub Actions run log for the specific workflow that failed on the `release/*` branch.
- Fix the issues on the release branch and push again: `git push origin release/vX.Y.Z`
- **Do not merge to `main` or `develop` until all CI checks pass on the release branch.**
- If host tests fail, fix the tests and push the fix to the release branch.
- If example compilation fails, verify the example compiles locally with `arduino-cli`.
- If lint fails, check the [Arduino Library Manager requirements](https://github.com/arduino/arduino-lint-action).

### Release workflow (tag) fails

- The tag workflow only generates Doxygen and creates the GitHub Release.
- If Doxygen generation fails, check the `docs/Doxyfile` configuration and ensure all source files are properly documented.
- If the GitHub Release creation fails, verify the `GITHUB_TOKEN` has `contents: write` permissions.

### Arduino Library Manager doesn't pick up the tag

- Indexing time can vary; check the Arduino Library Manager status if the version does not appear.
- Verify the tag exists: `git ls-remote --tags origin`
- Check the [Arduino Library Manager status](https://github.com/arduino/Arduino-Library-Index).

### PlatformIO publish fails

- Verify you are logged in: `pio account info`
- Confirm the logged-in account has permission to publish under the `modest-iot` owner; contact `support@platformio.org` if organization access is missing.
