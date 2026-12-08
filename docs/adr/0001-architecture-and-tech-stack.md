# ADR-0001: Application Architecture, Technology Stack, and Separation of Concerns

- **Status:** Accepted
- **Date:** 2026-12-08
- **Decision Makers:** Anthony Oliveira
- **Application Name:** `oma-apps` (Display Name: **Oma Apps**)
- **Target Ecosystem:** Omarchy (Arch Linux + Hyprland)

---

## 1. Context and Problem Statement

Omarchy currently provides package and application management primarily through terminal-based tools (`pacman`, `yay`, `omarchy-pkg-remove`, `omarchy-webapp-remove`, `omarchy-update`). While fast for CLI workflows, there is no dedicated desktop utility comparable to Windows `appwiz.cpl` ("Programs and Features") that gives users a clear, unified visual inventory of everything installed on their machine.

We want to build a public, open-source desktop application for Omarchy with the following goals and constraints:

1. **Clear visibility & control:** View installed software, inspect details (size, version, source, dependencies), uninstall programs safely, and check/apply package updates.
2. **Two-tab mental model:** Separate user-facing **Applications** (GUI apps, Omarchy web apps) from system-level **Packages** (Arch official repos, AUR, explicit vs. dependencies, pending updates) into dedicated tabs.
3. **First-class Omarchy citizenship:** Live theme synchronization (light & dark palettes, accent colors, Hyprland window corner rounding), live language/RTL switching, keyboard-first navigation, and fast startup.
4. **Strict Single Responsibility Principle (SRP):** Every layer and class must have one clear reason to change, enabling clean maintainability and high testability.
5. **Public release quality:** Automated unit and offscreen UI tests, linting/static analysis, CI on Arch Linux, clear documentation, and packaging readiness for `omarchy-pkgs`.

---

## 2. Decision Drivers

- **Native Omarchy integration:** Must seamlessly follow `~/.local/state/omarchy/current/theme/colors.toml`, Hyprland's `configreloaded` socket events, and `~/.config/omarchy/language` without polling or manual restarts.
- **Minimal runtime footprint:** Should reuse libraries already shipped with Omarchy and launch in well under 500 ms.
- **Strict Separation of Concerns:** Clear boundaries between domain data, OS/pacman command execution, privilege elevation, Qt presentation models, and declarative UI.
- **Testability without system side effects:** Business logic, parsers, models, and UI interactions must be testable in headless CI without touching the host's real pacman database or requiring root.
- **Arch Linux safety:** Package operations must respect Arch Linux invariants (e.g., avoiding unsupported partial upgrades, surfacing reverse dependencies before removal, handling pacman lock/conflict errors cleanly).

---

## 3. Considered Options (Language & UI Stack)

| Option | Pros | Cons |
| :--- | :--- | :--- |
| **Option A: C++20 + Qt 6 / Qt Quick (QML) + CMake** *(Recommended)* | Matches all official Omarchy desktop apps (`Omacut`, `Folio`, `Plain`, `Hype`, `Omawrite`, `Omacalc`); zero extra runtime deps on Omarchy (`qt6-base`, `qt6-declarative`, `qt6-svg`, `qt6-wayland`); single native binary; proven `Theme` & `Translator` patterns; built-in `QAbstractListModel` + `QSortFilterProxyModel`; offscreen UI testing via `QtTest` & `omarchy agent look app`. | C++ memory/build discipline required (mitigated by modern C++20, RAII, smart pointers, Qt parent ownership, `-Wall -Wextra -Wpedantic`, and `clang-tidy`). |
| **Option B: Rust + GTK4 / Relm4 or Slint** | Strong memory safety; great Cargo tooling and unit testing. | Breaks consistency with Omarchy's Qt Quick app suite; no shared `Theme`/`Translator` scaffold or `omarchy agent look app` offscreen harness; GTK4 theming requires custom CSS generation from `colors.toml`; heavier compile/packaging story for `omarchy-pkgs`. |
| **Option C: Python + PySide6 (Qt Quick)** | Fast prototyping; retains Qt Quick UI. | Slower startup; adds Python + PySide6 runtime packaging overhead; harder to distribute as a single fast binary in `omarchy-pkgs`; diverges from Omarchy app conventions. |
| **Option D: TypeScript + Tauri / Electron** | Familiar web UI ecosystem. | High memory overhead (WebKitGTK/Chromium); poor native Wayland/Hyprland/Omarchy theme fidelity; unnecessary web toolchain for a lightweight system utility. |

### Decision

Adopt **Option A: C++20 + Qt 6 / Qt Quick (QML) + CMake**.

It aligns 100% with Omarchy's official desktop application standard, yields a single fast binary using system-provided Qt 6 libraries, and gives us native MVVM-style separation (`QAbstractListModel` / `QObject` in C++ vs. declarative QML views) out of the box.

---

## 4. Architectural Design (Separation of Concerns & SRP)

The architecture is organized into **unidirectional layers** around a shared core. Both the GUI (`Main.qml` + ViewModels) and the headless CLI (`CliRunner`) sit on top of the same Services and Domain layers. Dependencies point inward/downward toward pure domain types and abstract interfaces; neither the GUI nor the CLI executes shell commands directly, and domain parsers never depend on UI widgets.

```mermaid
flowchart TD
    UI["Presentation Layer (QML)<br/>Layout, Navigation, Keyboard Shortcuts"]
    CLI["Headless CLI Layer (C++)<br/>CliRunner (list apps/packages, updates, --json)"]
    VM["ViewModel / Qt Model Layer (C++ QObject)<br/>AppController, ListModels, FilterProxyModels"]
    SVC["Application Services Layer (C++)<br/>DesktopEntryScanner, PackageCatalog, UpdateChecker, MutationService"]
    INFRA["Infrastructure / OS Adapters (C++)<br/>ProcessRunner, PackageDbWatcher, PrivilegeElevator"]
    OMARCHY["Omarchy Integration Layer (C++)<br/>Theme (colors.toml + Hyprland), Translator (i18n)"]
    DOMAIN["Domain Layer (Pure C++ Value Objects)<br/>InstalledApp, InstalledPackage, UpdateCandidate, OperationResult"]

    UI --> VM
    UI --> OMARCHY
    CLI --> SVC
    CLI --> DOMAIN
    VM --> SVC
    VM --> DOMAIN
    SVC --> INFRA
    SVC --> DOMAIN
    INFRA --> DOMAIN
```

### 4.1 Layer Breakdown & Single Responsibilities

#### 1. Domain Layer (`src/domain/`) — *Pure Data & Rules*
Zero dependencies on Qt Quick, processes, or the filesystem. Pure C++20 structs/enums with value semantics.

| Type | Single Responsibility |
| :--- | :--- |
| `InstalledApp` | Represents a user-facing application: `id`, `name`, `comment`, `iconName`, `desktopFilePath`, `execCommand`, `categories`, `sourceKind` (`NativePackage`, `AurPackage`, `OmarchyWebApp`, `LocalDesktop`), `owningPackage`, `version`, `installedBytes`. |
| `InstalledPackage` | Represents a system package: `name`, `version`, `description`, `repository` (`Official`, `Aur`, `Local`), `installReason` (`Explicit`, `Dependency`), `installedBytes`, `installDate`, `requiredBy`, `optionalFor`, `availableVersion` (optional). |
| `UpdateCandidate` | Represents a pending update: `packageName`, `currentVersion`, `targetVersion`, `source` (`Official`, `Aur`). |
| `RemovalPlan` | Pre-flight safety analysis before uninstalling: target package/app, cascade packages to be removed, reverse dependencies that would be affected, total reclaimed bytes, and whether removal is blocked or destructive. |
| `OperationResult` | Structured outcome of a mutation: `status` (`Succeeded`, `Cancelled`, `Failed`), `exitCode`, `errorSummary`, `outputLog`. |

#### 2. Infrastructure / Ports Layer (`src/infra/`) — *Testable OS Boundaries*
Every external OS interaction sits behind a small, focused C++ interface so services can be unit-tested with deterministic fakes.

| Interface & Default Implementation | Single Responsibility |
| :--- | :--- |
| `IProcessRunner` / `QtProcessRunner` | Runs external commands asynchronously via `QProcess` (never blocking the GUI thread), streaming stdout/stderr chunks and returning exit status. |
| `IPrivilegeRunner` / `PkexecPrivilegeRunner` | Executes privileged commands via `pkexec` (Polkit) or delegates conflict recovery to a terminal fallback. Isolated so privilege policy changes affect only one class. |
| `IFilesystemWatcher` / `PackageSystemWatcher` | Reacts to filesystem events (`QFileSystemWatcher`) on `/var/lib/pacman/local`, `~/.local/share/applications`, and `/usr/share/applications` (debounced) so the app refreshes on external installs/removals without polling. |

#### 3. Services Layer (`src/services/`) — *Focused Read & Write Use Cases*
Each service handles exactly **one** domain concern and accepts injected interfaces in its constructor.

| Service | Single Responsibility |
| :--- | :--- |
| `DesktopEntryParser` | Pure parser that converts `.desktop` file text into structured metadata, applying freedesktop visibility rules (`NoDisplay`, `Hidden`, `Type=Application`) and detecting Omarchy web apps (`omarchy-launch-webapp` / `omarchy-webapp-handler`). |
| `ApplicationDiscoveryService` | Scans XDG application directories using `DesktopEntryParser` and enriches each entry with owning package info from `PackageCatalogService`. |
| `PackageCatalogService` | Queries installed packages via `pacman`/`expac` (parsing `LC_ALL=C` output), classifies Official vs. AUR (`pacman -Qm`) and Explicit vs. Dependency (`pacman -Qe`), and maps `.desktop` file ownership in a single batch query (`pacman -Qo`). |
| `UpdateCheckService` | Checks pending official updates (`checkupdates --nocolor`) and AUR updates (`yay -Qua` when available) without modifying the system sync database. |
| `RemovalAnalyzerService` | Runs dry-run dependency impact checks (`pacman -Rnsp` / reverse dependency lookup) to build a `RemovalPlan` before the user confirms an uninstall. |
| `PackageMutationService` | Executes confirmed uninstalls (`pacman -Rns --noconfirm`) and system/AUR updates asynchronously via `IPrivilegeRunner` / `IProcessRunner`, streaming live progress logs and preventing concurrent mutations (mutex/state machine + pacman db lock check). |
| `WebAppMutationService` | Removes Omarchy web apps cleanly (delegating to `omarchy-webapp-remove <name>` or removing the `.desktop` file, icon, and refreshing the desktop database). |

#### 4. Presentation Adapter / ViewModel Layer (`src/models/`, `src/controllers/`) — *Qt Bindings Only*
Translates domain objects into reactive Qt models and coordinates UI state. Contains **no** command parsing or OS execution logic.

| Class | Single Responsibility |
| :--- | :--- |
| `ApplicationListModel` | `QAbstractListModel` holding `QVector<InstalledApp>` with typed roles for QML. |
| `ApplicationFilterModel` | `QSortFilterProxyModel` handling text search, source filter (`All`, `Native`, `Web Apps`), and sorting (`Name`, `Size`). |
| `PackageListModel` | `QAbstractListModel` holding `QVector<InstalledPackage>` with typed roles for QML. |
| `PackageFilterModel` | `QSortFilterProxyModel` handling text search, scope filter (`Explicit`, `All`, `Updatable`, `AUR`, `Orphans`), and sorting (`Name`, `Size`, `Install Date`). |
| `AppController` | Thin `QObject` facade exposed to QML. Coordinates refresh workflows, tracks active tab / busy / error / operation progress properties (`Q_PROPERTY … NOTIFY`), manages `QEventLoopLocker` so in-flight operations complete safely if the window closes, and delegates all work to services. |

#### 5. Omarchy Integration Layer (`src/omarchy/`) — *Desktop Parity*
Directly follows Omarchy's shared app conventions:

| Class | Single Responsibility |
| :--- | :--- |
| `Theme` | Reads `~/.local/state/omarchy/current/theme/colors.toml` (light/dark detection, `accent`, `accentForeground`, `background`, `foreground`, full `colors` map), re-arms watchers across symlink/file replacements, and queries Hyprland corner rounding via `hyprctl` + Hyprland's `configreloaded` event socket. |
| `Translator` | Follows `~/.config/omarchy/language` live, loads bundled `src/i18n/<code>.json` catalogs with fallback chain (`pt-BR` -> `pt` -> `en`), and updates `QLocale` and RTL `LayoutMirroring`. |

#### 6. Declarative UI Layer (`src/ui/`) — *Layout & Keyboard Interaction Only*
QML owns layout, visual styling, and shortcuts — never business logic.

- `Main.qml`: `ApplicationWindow` using Qt Quick Controls Material style bound to `theme`, hosting the top tab bar (**Applications** | **Packages**), search/filter bar, two-pane master-detail view (list on left, detail inspector on right), status/operation banner, and keyboard shortcuts.
- `ApplicationsView.qml` & `PackagesView.qml`: Dedicated tab views bound to `applicationFilterModel` and `packageFilterModel`.
- `ItemDetailPane.qml`: Displays selected application or package metadata (version, source badge, size, install date, owning package / reverse dependencies, and primary actions).
- `ConfirmRemovalDialog.qml`: Displays the `RemovalPlan` (affected packages, warnings if removing a shared package, reclaimed disk space) before executing any uninstall.
- `OperationLogDialog.qml`: Streams real-time stdout/stderr output of running uninstall or update jobs and reports clear actionable errors on failure.
- `ShortcutOverlay.qml`: `?` help overlay documenting all keyboard shortcuts.

#### 7. Headless CLI Layer (`src/cli/`) — *Agent & Script Interface*
Provides display-free subcommands following Omarchy's CLI convention (`QCoreApplication` or `QT_QPA_PLATFORM=offscreen` selected *before* instantiating `QGuiApplication`, so commands work over SSH and in headless CI):

- `oma-apps list apps [--json]` — Lists discovered native `.desktop` apps and Omarchy web apps.
- `oma-apps list packages [--explicit|--aur|--orphans|--all] [--json]` — Lists installed Arch/AUR packages.
- `oma-apps updates [--json]` — Reports pending official repository and AUR updates.
- `oma-apps inspect <name> [--json]` — Shows metadata and removal impact (`RemovalPlan`) for an app or package.
- `oma-apps open` (or bare `oma-apps`) — Launches the Qt Quick desktop window.
- Standard exit codes (`0` on success, `1` on operational failure, `2` on invalid arguments) with errors written to `stderr`.

---

## 5. Key Domain Decisions & Arch Linux Safety

### 5.1 Applications vs. Packages Tab Semantics
- **Applications Tab** answers: *"What programs can I launch and remove like Windows `appwiz.cpl`?"*
  - Scope for v1: **Native Arch/AUR desktop applications** (`.desktop` entries) and **Omarchy Web Apps**. Additional sources (e.g., Flatpak, AppImage) can be added later as new discovery/mutation providers without altering existing layers.
  - Uninstalling an Omarchy Web App removes only its launcher and icon (no root needed).
  - Uninstalling a native application shows its owning package and full `RemovalPlan` (e.g., warning if removing a package also removes other apps or dependencies).
- **Packages Tab** answers: *"What system packages are installed, how much space do they take, and what updates are pending?"*
  - Defaults to **Explicitly Installed** packages (matching `pacman -Qe` / `omarchy-pkg-remove`) with quick filter chips for **Updates Available**, **AUR**, **Orphans**, and **All Packages**.
  - Provides **Check for Updates** and **Update All (Official + AUR)** actions.

### 5.2 Preventing Arch Linux Partial Upgrades
On Arch Linux, upgrading a single official repository package (`pacman -S <pkg>`) without syncing the whole system (`pacman -Syu`) is unsupported and can break shared library ABI compatibility.

- **Full System + AUR Update Workflow:** Updates always run a full official repository upgrade (`pacman -Syu`) followed by AUR updates (`yay -Sua` when AUR packages are present and AUR is reachable). The Packages tab clearly lists every pending update beforehand for transparency while keeping the update action simple and Arch-safe.
- **Privilege Elevation & Interactive Fallback:** Privileged mutations (`pacman -Rns`, `pacman -Syu`) execute in-app via `pkexec` (Polkit) with live streaming stdout/stderr in an in-app log drawer. If `pacman` fails due to an interactive conflict or manual intervention requirement (e.g., package replacement prompts or file ownership conflicts), the UI surfaces a clear **Open in Terminal** fallback action (via `omarchy-launch-floating-terminal-with-presentation`) so the user can resolve it safely.
- **Orphan / Safe Removal:** Uninstalls run `pacman -Rns` after a dry-run preview (`RemovalAnalyzerService`), never `--nodeps`.

### 5.3 Asynchronous Execution & Event-Driven Updates
- **Never block the GUI thread:** All `pacman`, `checkupdates`, `yay`, and directory scans run asynchronously via `QProcess` or worker threads (`QtConcurrent`).
- **No polling timers:** System changes are detected via `QFileSystemWatcher` on `/var/lib/pacman/local` and XDG application directories, and theme/language changes via Omarchy's file/socket watchers.
- **Safe shutdown:** Active mutations acquire a `QEventLoopLocker` (or prompt before quitting) so an active `pacman` transaction is never abruptly terminated mid-write.

### 5.4 Keyboard-First Ergonomics
Following Omarchy conventions, single-key shortcuts are disabled automatically while the search input or any modal dialog has focus:
- `1` / `2`: Switch between **Applications** and **Packages** tabs
- `/`: Focus search field (`Escape` clears/unfocuses)
- `Up` / `Down` (or `J` / `K`): Navigate list
- `Delete` / `Backspace`: Open uninstall confirmation for selected item
- `U`: Check / apply updates
- `R`: Refresh catalogs
- `?`: Toggle shortcut overlay
- `Q`: Quit (prompts if an operation is running)

---

## 6. Code Quality, Testing, and Public Release Standards

### 6.1 Directory Layout

```text
oma-apps/
├── CMakeLists.txt
├── bin/
│   ├── build                        # Builds into build/
│   └── test                         # Runs ctest offscreen
├── docs/
│   ├── adr/                         # Architecture Decision Records
│   └── architecture.md              # Contributor-facing module guide
├── .github/workflows/
│   └── test.yml                     # Build, lint, and test on Arch Linux
├── src/
│   ├── main.cpp                     # Composition root (wires DI graph + QML)
│   ├── domain/                      # Pure C++ value objects
│   ├── infra/                       # Process, privilege, and fs-watcher adapters
│   ├── services/                    # Focused read/write services & parsers
│   ├── models/                      # QAbstractListModel & FilterProxyModels
│   ├── controllers/                 # Thin QObject facade for QML
│   ├── cli/                         # Headless CLI commands & JSON formatters
│   ├── omarchy/                     # Theme & Translator
│   ├── ui/                          # Main.qml and focused QML components
│   ├── i18n/                        # en.json + translated locale catalogs
│   └── resources.qrc
├── tests/
│   ├── fixtures/                    # Sample pacman/expac/checkupdates/.desktop files
│   ├── test_desktop_parser.cpp      # Pure unit tests
│   ├── test_package_catalog.cpp     # Service tests with fake IProcessRunner
│   ├── test_removal_analyzer.cpp    # Dry-run & safety checks
│   ├── test_models.cpp              # Search, filter, and sort proxy tests
│   ├── test_cli.cpp                 # Headless CLI & JSON contract tests
│   ├── test_theme_translator.cpp    # Omarchy live theme & i18n tests
│   ├── test_catalogs.cpp            # i18n completeness checks
│   └── test_ui.cpp                  # Offscreen Main.qml tests against fake controller
├── share/
│   ├── oma-apps.desktop
│   └── oma-apps.svg
├── .clang-format
├── .clang-tidy
├── README.md
├── CONTRIBUTING.md
└── LICENSE
```

> **Note on `CMakeLists.txt`:** Each architectural layer can be built as a CMake `OBJECT` or `STATIC` library (`domain`, `infra`, `services`, `models`, `omarchy`) linked into the single final binary and into the test targets. This lets the compiler **enforce** dependency boundaries at build time (e.g., `domain` cannot include Qt Quick or `services`).

### 6.2 Testing Strategy (Test Pyramid)
1. **Pure Unit Tests (Fast, Deterministic):** Test `.desktop` parsing, `pacman`/`expac`/`checkupdates` output parsing, version comparison, and `RemovalPlan` construction against real-world fixtures in `tests/fixtures/`.
2. **Service & Model Tests (Injected Fakes):** Inject `FakeProcessRunner` and `FakePrivilegeRunner` to test discovery, update checks, error handling (e.g., locked pacman db, missing `yay`, user cancelled `pkexec`), and `QSortFilterProxyModel` filtering/sorting.
3. **Omarchy Integration Tests:** Use isolated temp directories, fake `hyprctl`, local Hyprland event socket, and temp language files to verify live theme/rounding/i18n updates.
4. **Offscreen QML UI Tests:** Load real `qrc:/Main.qml` against a fake/controlled backend via `QTest`, driving tab switching, search, keyboard navigation, and confirmation dialogs, and **failing on any QML warning**.
5. **Visual Verification:** Verify rendered screenshots via `omarchy agent look app` across dark theme, light theme (`catppuccin-latte`), long-string locale (`da`), and RTL (`ar`).

### 6.3 Static Analysis & CI
- Compiler warnings treated strictly: `-Wall -Wextra -Wpedantic` (and `-Werror` in CI).
- `qmllint --unqualified disable src/ui/*.qml` checked in CI.
- `clang-format` and `clang-tidy` configuration checked in for public contributors.
- GitHub Actions running on an Arch Linux container on every push and pull request.
- Release packaging via a separate recipe in `omacom/omarchy-pkgs` (keeping `PKGBUILD` out of the app repo, per Omarchy convention).

---

## 7. Consequences

### Positive
- **True Omarchy look and feel:** Live theming, corner rounding, i18n, and native Wayland performance with zero visual mismatch.
- **Enforced SRP:** CMake library boundaries + interface-based DI prevent business logic from leaking into QML or OS calls from leaking into domain parsers.
- **Safe, deterministic testing:** 100% of core logic and UI flows run headlessly without touching the host package manager.
- **Public contributor friendly:** Clear ADRs, strict formatting/linting, and modular structure make external PRs straightforward to review.

### Negative / Trade-offs
- **Slightly more initial scaffolding:** Defining interfaces (`IProcessRunner`, `IPrivilegeRunner`) and layered CMake targets adds upfront boilerplate compared to a single monolithic `backend.cpp`, though it pays off immediately in testability and clarity.
- **Arch-specific backend:** Initial implementation targets Arch Linux (`pacman`, `checkupdates`, `yay`) and Omarchy web apps; supporting additional sources (e.g., Flatpak) requires adding a new provider implementation behind the existing discovery/mutation interfaces (which the architecture explicitly accommodates).

---

## 8. Confirmed Decisions

| Topic | Final Decision |
| :--- | :--- |
| **Application Name** | `oma-apps` (binary, package, `.desktop` file, icon, and Wayland app ID; Display Name: **Oma Apps**) |
| **Privilege Elevation** | In-app `pkexec` with a live log drawer, plus interactive terminal fallback (`omarchy-launch-floating-terminal-with-presentation`) when `pacman` requires conflict resolution |
| **Update Model** | Full official system updates (`pacman -Syu`) + AUR updates (`yay -Sua`) |
| **v1 Application Sources** | Native Arch/AUR `.desktop` apps + Omarchy Web Apps (pluggable provider design for future sources such as Flatpak) |
| **Headless CLI** | Included (`list apps`, `list packages`, `updates`, `inspect`, all supporting `--json` without requiring a display) |
