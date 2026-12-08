# ADR-0002: Implementation Plan, Milestones, and Verification Strategy

- **Status:** Accepted
- **Date:** 2026-12-08
- **Decision Makers:** Project Author
- **Depends On:** [ADR-0001: Application Architecture, Technology Stack, and Separation of Concerns](0001-architecture-and-tech-stack.md)

---

## 1. Context

[ADR-0001](0001-architecture-and-tech-stack.md) defines the architecture, technology stack (C++20 + Qt 6 / Qt Quick + CMake), strict Single Responsibility Principle (SRP) layer boundaries, and product scope for **`oma-apps`**.

Because `oma-apps` interacts with privileged system package management (`pacman`, `yay`, `pkexec`) and is intended for public release on Omarchy, we need a structured, incremental implementation plan that:

- Keeps the repository building and passing tests after every milestone (**always-green trunk**).
- Enforces SRP dependency boundaries at **compile time** from Phase 1 onward.
- Builds and verifies core domain logic and safety checks *before* wiring privileged actions or UI surfaces.
- Defines concrete, repeatable verification gates for every phase.

---

## 2. Engineering & Delivery Strategy

### 2.1 Compile-Time Layer Enforcement
Instead of compiling all C++ files into a single flat target where any file can include any header, `CMakeLists.txt` will define focused static libraries mirroring ADR-0001's layers:

```mermaid
flowchart BT
    domain["oma_domain<br/>(Qt6::Core only)"]
    infra["oma_infra<br/>(Qt6::Core)"]
    services["oma_services<br/>(oma_domain, oma_infra)"]
    models["oma_models<br/>(oma_domain, oma_services)"]
    omarchy["oma_omarchy<br/>(Qt6::Gui, Qt6::Network)"]
    cli["oma_cli<br/>(oma_domain, oma_services)"]
    app["oma-apps<br/>(Qt6::Quick, Qt6::QuickControls2, Qt6::Svg)"]

    infra --> domain
    services --> domain
    services --> infra
    models --> domain
    models --> services
    cli --> domain
    cli --> services
    app --> models
    app --> omarchy
    app --> cli
```

This guarantees that `oma_domain` and `oma_services` can never accidentally depend on QML/GUI types, and `oma_cli` can run completely headlessly without linking UI view logic.

### 2.2 Always-Green Incremental Delivery
1. Initialize from Omarchy's official app scaffold so `Theme`, `Translator`, `bin/build`, `bin/test`, and CI work on day one.
2. Refactor into the layered CMake targets immediately before adding domain code.
3. Build **bottom-up** (`Domain & Infra` -> `Read Services` -> `Mutation Services` -> `CLI` -> `Models & QML UI` -> `Docs & Release Prep`), verifying each layer with automated tests before building the next layer on top.
4. Keep commits small, scoped to one responsibility, warning-free (`-Wall -Wextra -Wpedantic`), and passing `bin/test`.

---

## 3. Implementation Milestones

### Phase 1: Repository Scaffold, Layered Build & Omarchy Foundations
**Goal:** Establish a clean, warning-free, CI-ready repository with Omarchy's live theming and localization working end to end.

**Deliverables:**
- Initialize git repository and Omarchy app baseline (`oma-apps`, display name **Oma Apps**).
- Configure `CMakeLists.txt` with layered static libraries (`oma_domain`, `oma_infra`, `oma_services`, `oma_models`, `oma_omarchy`, `oma_cli`), executable target `oma-apps`, install rules, and CTest registration.
- Add developer & CI tooling:
  - `bin/build`, `bin/test` (offscreen `ctest`).
  - `.github/workflows/test.yml` (Arch Linux container build, `qmllint`, `bin/test`).
  - `.clang-format`, `.clang-tidy`, `.gitignore`, `LICENSE` (MIT).
- Add Omarchy integration (`src/omarchy/theme.{h,cpp}`, `src/omarchy/translator.{h,cpp}`) and base desktop metadata (`share/oma-apps.desktop`, `share/oma-apps.svg`, `src/i18n/en.json`, `src/resources.qrc`).
- Port baseline tests: `tests/test_theme_translator.cpp`, `tests/test_catalogs.cpp`, and minimal smoke `tests/test_ui.cpp`.

**Exit Criteria:**
- `bin/build` compiles cleanly with zero warnings.
- `bin/test -V` passes all Theme, Translator, catalog completeness, and smoke UI tests offscreen.
- `/usr/lib/qt6/bin/qmllint --unqualified disable src/ui/*.qml` reports zero actionable warnings.

---

### Phase 2: Domain Models, Infrastructure Ports & Discovery Services
**Goal:** Implement all read-only data discovery (apps, packages, updates, and live filesystem watching) with 100% deterministic unit test coverage.

**Deliverables:**
- **Domain (`src/domain/`):**
  - `installed_app.h` (`InstalledApp`, `AppSourceKind`)
  - `installed_package.h` (`InstalledPackage`, `PackageRepoKind`, `InstallReason`)
  - `update_candidate.h` (`UpdateCandidate`, `UpdateSource`)
  - `removal_plan.h` (`RemovalPlan`, `RemovalImpact`)
  - `operation_result.h` (`OperationResult`, `OperationStatus`)
- **Infrastructure (`src/infra/`):**
  - `i_process_runner.h` + `qt_process_runner.{h,cpp}` (async `QProcess`, `LC_ALL=C` environment control, streaming output, cancellation).
  - `i_filesystem_watcher.h` + `package_system_watcher.{h,cpp}` (debounced `QFileSystemWatcher` on `/var/lib/pacman/local`, `~/.local/share/applications`, `/usr/share/applications` — no polling).
- **Services (`src/services/`):**
  - `desktop_entry_parser.{h,cpp}`: Parses `.desktop` files, applies `Type=Application`, `NoDisplay`, `Hidden`, `OnlyShowIn`/`NotShowIn`, and detects Omarchy web apps (`omarchy-launch-webapp` / `omarchy-webapp-handler`).
  - `package_catalog_service.{h,cpp}`: Queries installed packages (`pacman -Qi` / `expac`), classifies Explicit (`-Qe`), Foreign/AUR (`-Qm`), Orphans (`-Qdtq`), and resolves `.desktop` file ownership via a **single batched** `pacman -Qo` call.
  - `application_discovery_service.{h,cpp}`: Scans XDG directories and enriches each `.desktop` entry with owning package metadata (version, size, repo source).
  - `update_check_service.{h,cpp}`: Runs `checkupdates --nocolor` (official) and `yay -Qua` (AUR, gracefully skipped if `yay` is absent or offline).
- **Tests & Fixtures:**
  - `tests/fixtures/` containing realistic `.desktop`, `pacman`, `expac`, `checkupdates`, and `yay` outputs.
  - `tests/fakes/fake_process_runner.h`
  - `tests/test_desktop_parser.cpp`, `tests/test_package_catalog.cpp`, `tests/test_app_discovery.cpp`, `tests/test_update_check.cpp`, `tests/test_system_watcher.cpp`.

**Exit Criteria:**
- All read-only services parse edge cases (missing fields, localized desktop keys, unowned `.desktop` files, AUR unavailable, empty orphan list) cleanly.
- `bin/test -V` passes with zero real `pacman`/`yay` invocations during tests.

---

### Phase 3: Safety Analysis & Privileged Mutation Services
**Goal:** Implement safe uninstall pre-flight analysis, serialized in-app privileged execution (`pkexec`), Omarchy web app removal, and interactive terminal fallback.

**Deliverables:**
- **Infrastructure (`src/infra/`):**
  - `i_privilege_runner.h` + `pkexec_privilege_runner.{h,cpp}` (runs privileged commands via `pkexec`, detects Polkit cancellation exit code `126`/`127`, streams stdout/stderr live).
  - `i_terminal_launcher.h` + `omarchy_terminal_launcher.{h,cpp}` (launches `omarchy-launch-floating-terminal-with-presentation` for interactive conflict fallback).
- **Services (`src/services/`):**
  - `removal_analyzer_service.{h,cpp}`: Builds a `RemovalPlan` via dry-run dependency analysis (`pacman -Rnsp` + reverse dependency inspection) to show cascade packages, affected applications, reclaimed size, and safety warnings before confirming removal.
  - `package_mutation_service.{h,cpp}`:
    - Enforces single active mutation at a time (state machine + `/var/lib/pacman/db.lck` detection).
    - Uninstalls packages via `pkexec pacman -Rns --noconfirm <pkg>`.
    - Runs full official upgrade (`pkexec pacman -Syu --noconfirm`) followed by AUR upgrade (`yay -Sua --noconfirm --cleanafter` as regular user).
    - Detects interactive conflict / manual intervention errors from pacman output and exposes a structured `requiresTerminalFallback` flag on `OperationResult`.
  - `webapp_mutation_service.{h,cpp}`: Removes Omarchy web apps without root (delegating to `omarchy-webapp-remove <name>` when available, with safe direct cleanup fallback).
- **Tests:**
  - `tests/fakes/fake_privilege_runner.h`, `tests/fakes/fake_terminal_launcher.h`.
  - `tests/test_removal_analyzer.cpp`, `tests/test_package_mutation.cpp`, `tests/test_webapp_mutation.cpp` covering: successful remove/update, Polkit user cancellation, pacman db lock error, conflict -> terminal fallback trigger, and concurrent mutation rejection.

**Exit Criteria:**
- All mutation workflows and error paths are verified deterministically via fakes.
- No unsafe pacman flags (e.g., `--nodeps`, partial `-S <pkg>` upgrades) exist anywhere in the codebase.

---

### Phase 4: Headless CLI & JSON Contract
**Goal:** Provide a fast, script- and agent-friendly CLI that works without a graphical session.

**Deliverables:**
- **CLI Layer (`src/cli/`):**
  - `cli_parser.{h,cpp}`: Parses subcommands (`list apps`, `list packages`, `updates`, `inspect <name>`, `open`, `--help`, `--version`) and flags (`--json`, `--explicit`, `--aur`, `--orphans`, `--all`).
  - `json_serializer.{h,cpp}`: Pure serializers converting `InstalledApp`, `InstalledPackage`, `UpdateCandidate`, and `RemovalPlan` to stable, well-documented JSON schemas.
  - `cli_runner.{h,cpp}`: Orchestrates service calls and formats human-readable table or `--json` output to stdout, errors to stderr, and standard exit codes (`0`, `1`, `2`).
- **Entry Point (`src/main.cpp`):**
  - Inspects `argc`/`argv` *before* constructing `QGuiApplication`.
  - Uses `QCoreApplication` (no display required) for CLI commands and `--help`/`--version`.
  - Constructs `QGuiApplication` + `QQmlApplicationEngine` for bare `oma-apps` or `oma-apps open`.
- **Tests:**
  - `tests/test_cli.cpp`: Unit tests for argument parsing & JSON schema stability, plus subprocess smoke tests running `./build/oma-apps --help`, `--version`, and invalid subcommands with `DISPLAY` and `WAYLAND_DISPLAY` unset.

**Exit Criteria:**
- All CLI commands run cleanly without a display server and emit valid JSON when `--json` is passed.
- Exit codes and stderr messages match the contract.

---

### Phase 5: Presentation Models, Controller & Omarchy QML UI
**Goal:** Build the two-tab `appwiz.cpl`-style Qt Quick interface with live Omarchy theming, keyboard-first navigation, i18n/RTL support, and offscreen UI tests.

**Deliverables:**
- **Models (`src/models/`):**
  - `application_list_model.{h,cpp}` + `application_filter_model.{h,cpp}` (search by name/comment/package; filter All / Native / Web Apps; sort Name / Size).
  - `package_list_model.{h,cpp}` + `package_filter_model.{h,cpp}` (search by name/description; filter Explicit / Updatable / AUR / Orphans / All; sort Name / Size / Install Date).
- **Controller (`src/controllers/`):**
  - `app_controller.{h,cpp}`: Thin `QObject` facade exposing reactive `Q_PROPERTY ... NOTIFY` state (loading flags, counts, update count, active operation status/log lines, error banner, fallback availability) and `Q_INVOKABLE` user actions. Holds a `QEventLoopLocker` while a mutation is in flight and connects `PackageSystemWatcher` to debounced catalog refreshes.
- **QML Views (`src/ui/`):**
  - `Main.qml`: `ApplicationWindow` bound to `theme` (`Material.theme`, `Material.accent`, `Material.background`, `Material.foreground`, `theme.radius`), RTL `LayoutMirroring`, top tab bar (**Applications** | **Packages** with pending update badge), and single-key shortcuts disabled during text input/dialogs.
  - `ApplicationsView.qml` & `PackagesView.qml`: Two-pane master-detail views with search bar, filter chips, sort selector, empty states, and virtualized `ListView`.
  - `ItemDetailPane.qml`: Metadata inspector (icon, version, source badge, installed size, install date, owning package, dependencies, Uninstall / Update actions).
  - `ConfirmRemovalDialog.qml`: Displays `RemovalPlan` cascade impact, warnings, and reclaimed disk space before uninstalling.
  - `OperationLogDialog.qml`: Modal/drawer streaming live stdout/stderr output of running uninstalls/updates, with **Open in Terminal** button when `requiresTerminalFallback` is true.
  - `ShortcutOverlay.qml`: `?` help overlay listing every shortcut.
- **Localization (`src/i18n/`):**
  - Complete `src/i18n/en.json` covering every `qsTr`/`tr` string, plus initial verification catalogs (`da.json` for long strings, `ar.json` for RTL layout verification).
- **Tests & Visual Verification:**
  - `tests/test_models.cpp` (filtering, sorting, search).
  - `tests/test_controller.cpp` (state transitions, refresh on fs event, event-loop locking).
  - `tests/test_ui.cpp` (loads real `qrc:/Main.qml` offscreen with fake controller, drives tab switches, search, selection, dialogs, and fails on any QML warning).
  - Visual review via `omarchy agent look app -- ./build/oma-apps` across:
    1. Default dark theme
    2. Light theme (`--theme catppuccin-latte`)
    3. Danish (`--language da`)
    4. Arabic RTL (`--language ar`)
    5. Dialog states (`ConfirmRemovalDialog`, `OperationLogDialog`, `ShortcutOverlay`) via `--keys`.

**Exit Criteria:**
- `bin/test -V` and `qmllint` pass with zero warnings.
- All visual screenshots verified free of clipping, contrast issues, or RTL mirroring defects.
- Cold window launch measured under 500 ms.

---

### Phase 6: Documentation, Quality Hardening & Public Release Prep
**Goal:** Polish documentation, static analysis, local launcher installation, and upstream packaging readiness for public release.

**Deliverables:**
- `README.md`: Opens with an offscreen screenshot (default accent, synthetic/safe sample data), feature summary, keyboard shortcuts table, CLI reference, and build/test guide.
- `docs/architecture.md`: Contributor guide explaining the layered CMake targets, data flow, and how to add a new app source (e.g., Flatpak) without modifying existing services.
- `CONTRIBUTING.md`: SRP expectations, code formatting (`clang-format`), linting (`clang-tidy`, `qmllint`), testing requirements, and ADR workflow.
- Local desktop verification: `cmake --install build --prefix ~/.local` to verify launcher icon, Wayland app ID matching, and desktop integration.
- Documented `omarchy-pkgs` recipe template (kept out of the app repo per Omarchy convention) ready for tagging `v0.1.0`.

**Exit Criteria:**
- Clean `clang-format` and `clang-tidy` pass across `src/` and `tests/`.
- Fresh clean build (`rm -rf build && bin/test -V`) succeeds.
- Git history is clean and ready for public publication.

---

## 4. Verification Matrix

| Gate | Automated Tool / Command | Scope | When Run |
| :--- | :--- | :--- | :--- |
| **Build & Warnings** | `bin/build` (`-Wall -Wextra -Wpedantic`) | All C++ targets | Every change & CI |
| **QML Static Check** | `/usr/lib/qt6/bin/qmllint --unqualified disable src/ui/*.qml` | All QML views | Every QML change & CI |
| **Unit & UI Tests** | `bin/test -V` (offscreen `ctest`) | Domain, Services, Models, CLI, Omarchy, QML UI | Every change & CI |
| **Code Style & Lint** | `clang-format --dry-run --Werror`, `clang-tidy` | All C++ sources | Pre-commit & Phase 6 |
| **Visual & i18n QA** | `omarchy agent look app` (dark, light, `da`, `ar`, dialogs) | Rendered GUI | Phase 5 & UI edits |
| **Headless CLI QA** | `env -u DISPLAY -u WAYLAND_DISPLAY ./build/oma-apps ...` | CLI subcommands | Phase 4 & CI |

---

## 5. Risk Register & Mitigations

| Risk | Impact | Mitigation |
| :--- | :--- | :--- |
| **Locale-dependent `pacman` output** | Parsers break on non-English systems | `QtProcessRunner` always injects `LC_ALL=C` for structured pacman/expac/checkupdates queries. |
| **Slow `pacman -Qo` per `.desktop` file** | Multi-second startup when 100+ apps are installed | Batch all `.desktop` paths into a single `pacman -Qo <paths...>` call asynchronously off the GUI thread. |
| **Pacman interactive prompts / conflicts during upgrade** | Non-interactive `pkexec pacman -Syu --noconfirm` fails | Parse conflict/error patterns in `PackageMutationService` and offer a one-click **Open in Terminal** fallback via `OmarchyTerminalLauncher`. |
| **Missing `yay` or AUR downtime** | Update check crashes or hangs | `UpdateCheckService` treats AUR checks as optional/isolated with a timeout and surfaces a non-blocking status notice. |
| **Pacman DB lock during external update** | Failed uninstall or update | Check `/var/lib/pacman/db.lck` pre-flight and surface a clear actionable error message instead of silently failing. |
| **Qt Quick / RTL layout regressions** | Clipped labels or broken dialogs in light/RTL themes | Enforce `qmllint`, `test_ui` (zero QML warnings), and `omarchy agent look app` across dark, `catppuccin-latte`, `da`, and `ar`. |

---

## 6. Consequences

### Positive
- Every phase yields a testable, self-contained milestone with objective exit criteria.
- Separating Phase 2–4 (headless core + CLI) from Phase 5 (GUI) validates all parsing, safety, and mutation logic before any QML is written.
- Compile-time CMake target boundaries prevent architectural drift as public contributors submit pull requests.

### Trade-offs
- The GUI does not appear in its full two-tab form until Phase 5; Phases 1–4 prioritize rock-solid, tested foundations and a working headless CLI first.
