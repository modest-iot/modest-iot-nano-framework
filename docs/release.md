# Release Process

This document describes the complete release process for the Modest IoT Nano Framework, from preparation to registry publishing.

## Table of Contents

- [Overview](#overview)
- [Git Flow Helper Plugin Process](#git-flow-helper-plugin-process)
- [Automated Release Workflow](#automated-release-workflow)
- [Documentation Alignment](#documentation-alignment)
- [Pre-Release Checklist](#pre-release-checklist)
- [Version Bump](#version-bump)
- [Registry Publishing](#registry-publishing)
- [Post-Release](#post-release)

## Overview
<!--! @anchor overview -->

The Modest IoT Nano Framework uses [Git Flow](https://nvie.com/posts/a-successful-git-branching-model/) with the **Git Flow Helper Plugin** in CLion for release management. The release process combines manual Git Flow steps with automated GitHub Actions workflows. Validation runs on the release branch via existing CI workflows, and a tag-triggered workflow generates documentation and creates the GitHub Release.

### Release Architecture

```
Git Flow Helper Plugin                    GitHub Actions CI (on release/* push)
─────────────────────────                 ───────────────────────────────────
                                         
1. Release Start                          (Existing workflows validate)
   - Create release branch               - Host tests (54 suites)
   - Specify version tag                 - Code coverage (gcov/lcov)
                                         
2. Release Publish                        - Compile examples (28 × 4 board/core combinations)
   - Push release branch to remote       - Lint (strict compliance)
   → Triggers CI validation              - Dependency status (weekly)
                                        
3. Manual merge:                          (All must pass before merging)
   - git checkout main
   - git merge release/vX.X.X
   - git checkout develop
   - git merge release/vX.X.X
                                        
4. Release Finish                         GitHub Actions Release (on tag push)
   - Close and delete branch             ───────────────────────────────────
   - Create tag vX.X.X                   - Generate Doxygen HTML
   - Push tag to remote                  - Create GitHub Release
                                          - Upload ZIP + Doxygen artifacts
                                         
5. Publish to PlatformIO                 (Manual step after tag workflow)
   - pio pkg publish                     - Library available on PlatformIO Registry
```

## Git Flow Helper Plugin Process
<!--! @anchor git-flow-helper-plugin-process -->

The Git Flow Helper Plugin in CLion provides the following release commands:

| Command | Description | When |
|---------|-------------|------|
| **Release Start** | Creates the release branch from `develop` and specifies the version tag | Begin release preparation |
| **Release Publish** | Pushes the release branch to the remote (or creates it on first publish) | After finalizing changes |
| **Manual merge** | Merge the release branch into `main` and `develop` | After Release Publish |
| **Release Finish** | Closes the release branch, creates the tag, and deletes the branch | Final step — triggers automated workflow |

### Step-by-Step

1. **Release Start**
   - In CLion: `Git → Git Flow → Release Start`
   - Specify the version tag (for example, `vX.Y.Z`)
   - This creates the matching `release/vX.Y.Z` branch from `develop`

2. **Prepare the Release**
   - Update version numbers (see [Version Bump](#version-bump))
   - Update `CHANGELOG.md` — move `[Unreleased]` section to the new version
   - Review documentation alignment (see [Documentation Alignment](#documentation-alignment))
   - Verify all tests pass: `bash tests/run_all.sh`
   - Verify Doxygen generates: `doxygen docs/Doxyfile`
   - Commit all changes

3. **Release Publish**
   - In CLion: `Git → Git Flow → Release Publish`
   - This pushes the release branch to the remote

4. **Manual Merge**
   ```bash
   # Merge into main
   git checkout main
   git merge --no-ff release/vX.Y.Z
   
   # Merge into develop
   git checkout develop
   git merge --no-ff release/vX.Y.Z
   
   # Push both branches
   git push origin main develop
   ```

5. **Release Finish**
   - In CLion: `Git → Git Flow → Release Finish`
   - Select the release branch (`release/vX.Y.Z`)
   - This closes the branch, creates the tag (`vX.Y.Z`), and deletes the branch
   - **The tag push triggers the automated Release workflow**

6. **Publish to PlatformIO Registry**
   - Wait for the Release workflow to complete (Doxygen + GitHub Release)
   - Publish to PlatformIO Registry (see [Registry Publishing](#registry-publishing))
   - Verify the new version is available on both registries

## Automated Release Workflow
<!--! @anchor automated-release-workflow -->

The release process uses two phases of automated checks:

### Phase 1: Release Branch Validation (existing CI)

When you push the release branch (step 2: Release Publish), the existing CI workflows automatically run on the `release/*` branch:

| Workflow | Purpose |
|----------|---------|
| **Host Unit Tests** | Runs all 54 suites enumerated by `tests/run_all.sh`, including `I2cBus`, with AddressSanitizer and UBSan (Ubuntu + macOS) |
| **Code Coverage** | Runs all 54 test runners, including `I2cBus`, and generates a filtered gcov/lcov report |
| **Compile Examples** | Compiles all 28 examples for esp32 and esp32s3 on ESP32 Arduino cores 3.3.13 and 4.0.0 |
| **Lint** | Validates library metadata with strict compliance |

**Important:** Verify all CI workflows pass on the release branch before proceeding to the manual merge step. If any job fails, fix the issues on the release branch and push again.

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

## Pre-Release Checklist
<!--! @anchor pre-release-checklist -->

Current checklist for preparing the v2.1.0 release, based on evidence reviewed on 2026-12-09. Recheck every item against the final release-branch commit; local results do not substitute for hosted release-branch CI.

- [x] Remote `release/v2.1.0` points to `f3fc5e8ed898e5ab54109fb2be3c8b4a3005ccfd` and `develop` points to `086d17194cc120e0e0317ba0c231bf7bb0e7c9f4`. Local `release/v2.1.0` is at `5ec51350b84fd0c0aef0db22f647c9fd598db60f`, six documentation-only commits ahead of the remote release head.
- [x] `CHANGELOG.md` contains a dated `[2.1.0]` release entry and retains a fresh `[Unreleased]` section; confirm the date/section when the release is finalized.
- [ ] Confirm all required workflows pass on the current `develop` and `release/v2.1.0` heads. On remote release commit `f3fc5e8ed898e5ab54109fb2be3c8b4a3005ccfd`, Host Unit Tests (Ubuntu and macOS tests plus Code Coverage on Ubuntu), Lint, and Compile Examples completed successfully. `develop` remains at `086d17194cc120e0e0317ba0c231bf7bb0e7c9f4`; its latest Host Unit Tests run failed, while Lint and Compile Examples passed. Local `release/v2.1.0` is six documentation-only commits ahead at `5ec51350b84fd0c0aef0db22f647c9fd598db60f`, and has no hosted workflow result; push and rerun CI before signing off.
- [x] The checkout contains 27 scenario files across 26 examples; recorded deterministic local scenario runs pass. Live broker/API integrations for `RemoteLedController`, `ClimateDataUploader`, and `MqttTlsDevice` remain blocked without isolated test fixtures. Wokwi results are not physical-hardware validation.
- [x] Physical-only validation is explicitly deferred to a later hardware-enabled release; do not describe this software release as hardware-qualified.
- [x] `library.properties`, `library.json`, `docs/Doxyfile`, and `CMakeLists.txt` identify v2.1.0.
- [x] CMake/CTest, `tests/run_all.sh`, and `tests/run_coverage.sh` include all 54 suites, including `I2cBus`.
- [x] Local release-preparation host run passed 54/54 suites with ASan/UBSan; local filtered coverage measured 89.2% line and 85.6% function on 2026-12-09.
- [x] `README.md` identifies v2.1.0 and the 2026-12-09 preparation date.
- [x] `SECURITY.md` continues to list only published v2.0.0 as supported; update the table after v2.1.0 is actually released.
- [x] `docs/doxygen-mainpage.md` identifies the v2.1.0 release scope and retains the physical-qualification caveat.
- [x] `docs/migration.md` documents v1.3.0→v2.0.0 and v2.0.0→v2.1.0 changes. The BME subclass identifier and `DeliveryDisposition` ordinal compatibility warnings remain unresolved and are tracked as a SemVer release blocker below.
- [x] Regenerated Doxygen after the latest documentation edits on 2026-12-09 with Doxygen 1.18.0. The canonical run completed without warnings or errors and generated a non-empty `docs/build/html/index.html`.
- [x] `docs/benchmarks.md` preserves historical v1.3.0/v2.0.0 records and reports v2.1.0 build/coverage evidence separately.
- [x] Updated and reviewed `docs/class-diagram.puml` for current network configuration, parser results, gas-input polarity, and delivery APIs; PlantUML validation passed on 2026-12-09.
- [x] Updated `keywords.txt` for current public MQTT, parser, and gas-polarity APIs; no duplicate keywords found.
- [x] Completed final documentation alignment review on 2026-12-09 across release/version metadata, API and migration guidance, coverage/benchmarks, class diagram, keywords, troubleshooting, and example-learning documentation. Doxygen 1.18.0 generated the current documentation without warnings or errors.
- [x] Checked GitHub on 2026-12-09; no open issues or pull requests were found. The SemVer/API compatibility decision below remains a separate release blocker.
- [x] Dependency status badges reflect MQTT 2.6.0 and ESP32 core 4.0.0 (checked in the `develop` badge data on 2026-12-09).
- [ ] Decide SemVer compatibility: the current v2.1.0 changes remove protected BME subclass identifiers and change existing `DeliveryDisposition` ordinals. Preserve compatibility or select a major version before publishing v2.1.0.

**Observed branch state on 2026-12-09:** Remote `release/v2.1.0` is at `f3fc5e8ed898e5ab54109fb2be3c8b4a3005ccfd`, and `develop` is at `086d17194cc120e0e0317ba0c231bf7bb0e7c9f4`. The release-branch Host Unit Tests workflow (Ubuntu, macOS, and Code Coverage), Lint, and Compile Examples all completed successfully on `f3fc5e8`. The latest Host Unit Tests workflow on `develop` failed on `086d171` because its macOS job was cancelled; Ubuntu tests and coverage passed, and its Lint and Compile Examples workflows passed. Local `release/v2.1.0` is at `5ec51350b84fd0c0aef0db22f647c9fd598db60f`, six documentation-only commits ahead of the remote head, with no hosted CI result for the local head. The latest published GitHub Release remains v2.0.0. Doxygen 1.18.0 generated the current local documentation successfully without warnings or errors. A GitHub query on 2026-12-09 found no open issues or pull requests. The SemVer decision remains open.

**After pushing the release branch (Release Publish), verify:**

- [ ] All CI workflows pass on the pushed `release/*` branch
- [ ] Host CI: all 54 `tests/run_all.sh` runner entries pass on Ubuntu and macOS
- [ ] Code coverage: 80% threshold met
- [ ] Compile examples: All 28 examples compile for esp32 and esp32s3 on ESP32 Arduino cores 3.3.13 and 4.0.0
- [ ] Lint: Strict compliance passes

**Do not proceed to manual merge/tag/publish until every release gate above is resolved and CI passes on the pushed release branch.**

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
| `docs/coverage.md` | Current report date/toolchain | Complete 54-suite coverage evidence |
| `docs/benchmarks.md` | Historical baselines and current release measurements | Keep estimates and software validation distinct |
| `docs/class-diagram.puml` | Current API structure | Architecture diagram |

### Version Bump Rules

Follow [Semantic Versioning 2.0.0](https://semver.org/):

| Version Part | When to Bump | Example |
|-------------|--------------|---------|
| **MAJOR** | Incompatible API changes | `1.0.0` → `2.0.0` |
| **MINOR** | Backward-compatible features | `1.0.0` → `1.1.0` |
| **PATCH** | Backward-compatible bug fixes | `1.0.0` → `1.0.1` |

After updating the version files, commit:

```bash
git add library.properties library.json docs/Doxyfile CMakeLists.txt README.md CHANGELOG.md SECURITY.md docs/doxygen-mainpage.md docs/migration.md docs/coverage.md docs/benchmarks.md docs/class-diagram.puml
git commit -m "chore(release): prepare vX.Y.Z documentation and metadata"
```

## Registry Publishing
<!--! @anchor registry-publishing -->

After the Release workflow completes (Doxygen + GitHub Release), publish to both registries:

| Registry | Automation | Timing |
|----------|-----------|--------|
| **Arduino Library Manager** | Fully automatic | Within ~1 hour after tag push |
| **PlatformIO Registry** | **Manual step required** | After Release workflow completes |

### Arduino Library Manager

**Fully automatic.** The Arduino Library Manager indexer checks repositories hourly for new tags. After the tag is pushed:

1. The Arduino indexer detects the new tag (`vX.Y.Z`)
2. The library is validated against the Arduino Library Manager requirements
3. The new version appears in the Library Manager within ~1 hour

**No manual action needed** for updates — the library is already approved since v1.1.2.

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
2. **Verify Arduino Library Manager**: Check that the new version appears in the Library Manager within ~1 hour.
3. **Verify PlatformIO Registry**: Check that the new version is available at [registry.platformio.org](https://registry.platformio.org/libraries/modest-iot/Modest-IoT-Nano-Framework).
4. **Update CHANGELOG.md**: Add a new `[Unreleased]` section at the top for future changes.
5. **Prepare the next development cycle**: Choose its version separately; update development metadata and release-facing docs only after that version is agreed. Preserve the just-published changelog and migration history.
6. **Announce the release**: Update any relevant communication channels (GitHub Discussions, social media, etc.).

### Post-Release Version Bump on develop

After the release, update `develop` to the separately selected next development version:

```bash
git checkout develop
# Replace <next-version>-dev with the agreed development version in package metadata and release-facing docs.
git add library.properties library.json docs/Doxyfile CMakeLists.txt README.md SECURITY.md docs/doxygen-mainpage.md docs/benchmarks.md
git commit -m "chore: prepare next development version"
git push origin develop
```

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

- The Arduino indexer runs hourly. Wait up to 1 hour.
- Verify the tag exists: `git ls-remote --tags origin`
- Check the [Arduino Library Manager status](https://github.com/arduino/Arduino-Library-Index).

### PlatformIO publish fails

- Verify you are logged in: `pio account info`
- Confirm the logged-in account has permission to publish under the `modest-iot` owner; contact `support@platformio.org` if organization access is missing.
