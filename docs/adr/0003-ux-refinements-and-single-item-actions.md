# ADR-0003: Post-Validation UX Refinements, Single-Item Actions, and AUR Update Fix

- **Status:** Accepted
- **Date:** 2026-12-08
- **Decision Makers:** Project Author
- **Depends On:**
  - [ADR-0001: Application Architecture, Technology Stack, and Separation of Concerns](0001-architecture-and-tech-stack.md)
  - [ADR-0002: Implementation Plan, Milestones, and Verification Strategy](0002-implementation-plan.md)

---

## 1. Context

During the first local end-to-end validation of `oma-apps` after Phase 5, four concrete user experience gaps and one bug were identified:

1. **Bug — AUR updates not showing up (observed with `antigravity-ide`):** An update available for Antigravity IDE did not appear in the app.
2. **Per-item update check:** Users want to check whether a single selected application or package has an update directly from the detail pane, rather than only via the global header button.
3. **Launch / Open application action:** Users want an **Open** button on the Applications tab to launch the selected application directly.
4. **Ambiguous uninstall completion feedback:** After confirming an uninstall, it was not immediately obvious whether the program was truly removed from the system.

This ADR documents the root causes and proposed architectural solutions for all four items—preserving strict Single Responsibility Principle (SRP) and Arch Linux safety—before moving to Phase 6.

---

## 2. Diagnostic Findings & Proposed Solutions

### 2.1 Bug Fix: AUR Update Check (`yay` Invalid Flag + Visibility)

#### Root Cause Confirmed
Running `LC_ALL=C yay -Qua --nocolor` directly on the machine revealed an immediate CLI bug:

```text
 -> invalid option 'nocolor'
```

- `checkupdates` accepts `--nocolor`, whereas `yay` (following `pacman`'s query syntax) accepts **`--color never`**.
- Because `UpdateCheckService` passed `--nocolor` to `yay -Qua`, every AUR update check exited with status `1` and degraded into a non-fatal warning—silently hiding **all** AUR updates (including `antigravity-ide`, which is classified as a foreign/AUR package by `pacman -Qqm`).
- **Secondary visibility gap:** `oma-apps` currently only checks for updates when the user explicitly clicks **Check Updates** (or presses `U`), and does not display whether updates have been checked yet or if a foreign package is absent from AUR (e.g., installed from a local `.pkg.tar.zst` or updated via an internal app auto-updater).

#### Proposed Solution
1. **Fix `UpdateCheckService` (`src/services/update_check_service.cpp`):**
   - Replace `{"-Qua", "--nocolor"}` with `{"-Qua", "--color", "never"}` for `yay`.
   - Defensively strip ANSI escape sequences in `parseUpdateLines()` so unexpected colored output from any pacman/AUR wrapper never breaks parsing.
   - Update unit tests in `tests/test_update_check.cpp` to assert the exact `--color never` arguments and ANSI-stripping behavior.
2. **Manual update checks preserved:**
   - Update checks remain strictly manual (triggered via the global **Check Updates** button / `U` or the per-item **Check Update** action), avoiding unexpected background network activity on launch.

---

### 2.2 Single-App / Single-Package Update Check

#### Problem
A user inspecting a specific app (e.g., `Antigravity IDE` or `Firefox`) or package often wants a quick, focused answer: *"Is THIS item up to date right now?"*

#### Proposed Architecture (SRP)
Extend `UpdateCheckService` with a focused single-target query method and a pure result value object in `src/domain/`:

```cpp
enum class SingleUpdateStatus {
    UpToDate,
    UpdateAvailable,
    NotInRepository,   // e.g., local .pkg.tar.zst not present in AUR/repos
    NotManaged,        // e.g., Omarchy Web App or unmanaged Local Launcher
    CheckFailed,
};

struct SingleUpdateResult {
    QString packageName = {};
    SingleUpdateStatus status = SingleUpdateStatus::CheckFailed;
    QString currentVersion = {};
    QString targetVersion = {};
    domain::UpdateSource source = domain::UpdateSource::Official;
    QString message = {};
};
```

**Query Strategy by Package Source:**
- **AUR / Foreign Package (`PackageRepoKind::Aur`):**
  1. Query remote metadata for that single package via `yay -Si --aur --color never <pkg>` (fast single-package AUR RPC lookup, avoids fetching all other AUR packages).
  2. If not found in AUR -> return `SingleUpdateStatus::NotInRepository` (clear message: *"Installed locally / not indexed in AUR"*).
  3. Compare installed version vs. remote version using Arch's own `vercmp <installed> <remote>` (`< 0` -> `UpdateAvailable`, `>= 0` -> `UpToDate`).
- **Official Repository Package (`PackageRepoKind::Official`):**
  - Run `checkupdates --nocolor` (which safely syncs only a temporary copy in `/tmp/checkup-db-$UID`, never touching `/var/lib/pacman/sync`) and match `<pkg>`.
  - As a side benefit, opportunistically merge all discovered official updates into `AppController`'s cached updates so the rest of the UI stays fresh too!
- **Omarchy Web App / Local Launcher:**
  - Return `SingleUpdateStatus::NotManaged` immediately with zero process spawns.

**UI Integration (`ItemDetailPane.qml`):**
- Add a secondary **Check Update** button beside **Uninstall** (visible whenever the selected item has an `owningPackage`).
- Show an explicit inline status chip/line directly below the header while/after checking:
  - Checking: spinner + `"Checking for updates…"`
  - Up to date: green pill `"Up to date"`
  - Update found: accent pill `"Update available: 2.9.0-1 -> 2.10.0-1"` (updating both `selectedApp`/`selectedPackage` and the list badge live)
  - Not in repo / failed: muted/warning line explaining why.

> **Arch Safety & Direct AUR Updates:** *Checking* any single package is 100% read-only. For *applying* updates:
> - **AUR packages** with a detected update expose a direct **"Update Package"** button in `ItemDetailPane` running `yay -S --aur --noconfirm --cleanafter <pkg>` (with `GOROOT`/`GOBIN` unset and interactive terminal fallback on conflict/build failure).
> - **Official repository packages** continue to update via **"Update All"** (`pacman -Syu`) to avoid unsupported Arch partial upgrades.

**Headless CLI Parity (`src/cli/`):**
- Add `oma-apps check <name> [--json]` resolving `<name>` against installed apps (display name or ID) and packages, returning the `SingleUpdateResult` JSON schema (`package`, `status`, `current_version`, `target_version`, `source`, `message`) with standard exit codes (`0` = check completed, `1` = not found / operational failure, `2` = invalid args).

---

### 2.3 Launching Applications ("Open" Button)

#### Problem
Users browsing their installed applications in `oma-apps` may want to launch an app right from the detail pane (to verify what an unfamiliar app is before uninstalling it, or simply as a convenient launcher).

#### Proposed Architecture (SRP)
Keep process launching strictly separated from `AppController` and QML behind a new infrastructure port:

| Component | Single Responsibility |
| :--- | :--- |
| `src/infra/i_app_launcher.h` | Pure virtual interface: `launchDesktopFile(const QString &desktopFilePath, QString *errorOut = nullptr) -> bool`. |
| `src/infra/desktop_app_launcher.{h,cpp}` | Launches a `.desktop` file detached via `uwsm-app -- gio launch <path>` (matching Omarchy's UWSM systemd scoping so launched apps survive closing `oma-apps`), falling back to `gio launch <path>`. |
| `AppController::openSelectedApp()` | Thin action delegating `selectedApp.desktopFilePath` to `IAppLauncher`, surfacing any launch error in the banner or a brief `"Launched <App Name>"` feedback state. |

**Why `gio launch <desktopFilePath>` over manual `Exec=` parsing:**
- Correctly strips freedesktop field codes (`%u`, `%U`, `%f`, `%F`, `%i`, `%c`, `%k`).
- Handles `Terminal=true` apps, `Path=` working directories, and nested Omarchy web app `.desktop` files uniformly.
- Wrapping with `uwsm-app --` when available matches Omarchy's Hyprland session architecture cleanly.

**UI & Keyboard Integration:**
- Add an **Open** button in `ItemDetailPane.qml` on the **Applications** tab only (never on the Packages tab).
- Keyboard shortcut: `Return` (or `O`) on the Applications tab launches the selected application (disabled while typing or in modals).

---

### 2.4 Unambiguous Uninstall Feedback

#### Root Cause of Current UX Ambiguity
1. `OperationLogDialog` currently emphasizes a large raw terminal output box (`pacman -Rns` stdout) and only swaps a plain text title (`"Uninstalled aether"`), making success visually indistinguishable at a glance from running or failed states.
2. When uninstalling from the **Applications** tab, the confirmation and progress dialogs display the **package name** (`aether` or `btop`) instead of clearly pairing the **display name** with its owning package (`"Aether (package: aether)"`).
3. After closing `OperationLogDialog`, there is no persistent confirmation banner in the main window confirming removal and freed space.

#### Proposed Solution
1. **Rich Status Header Card inside `OperationLogDialog.qml`:**
   - Replace the plain heading with a color-coded status banner at the top of the dialog:
     - **Running:** spinner + `"Uninstalling Aether (package: aether)…"`
     - **Succeeded (Green):** checkmark + bold `"Successfully uninstalled Aether"` + concise human summary: `"Removed 2 packages and freed 20.2 MiB."`
     - **Cancelled (Amber):** `"Uninstall cancelled — no changes were made."`
     - **Failed (Red):** `"Uninstall failed — Aether is still installed."` + error summary + **Open in Terminal** button when `requiresTerminalFallback` is true.
   - Keep the raw `pacman` log always visible below the status card so users can inspect full command output at any time while seeing the clear human verdict at a glance.
2. **Post-Uninstall Verification & Main Window Confirmation Banner:**
   - On `OperationStatus::Succeeded`, `AppController` records the target name, removed package count, and reclaimed bytes, triggers `refreshCatalog()`, and sets a new reactive `successMessage` property (rendered as a green dismissible banner at the top of `Main.qml`, e.g., `"Aether was uninstalled (20.2 MiB freed)."`).
   - Once the refreshed catalog loads, the uninstalled item disappears from the list immediately and selection cleanly advances to the next item.
3. **Display Name + Package Name Clarity (`ConfirmRemovalDialog.qml`):**
   - Carry `displayName` alongside `targetName` (package name) in `RemovalPlan` so uninstalling an app from the Applications tab clearly reads: `"Uninstall Aether?"` with subtitle `"Package: aether"`.

---

## 3. Impact on Architecture & Verification

- **Strict SRP Maintained:**
  - `IAppLauncher` / `DesktopAppLauncher` live in `oma_infra` (zero GUI dependency).
  - `SingleUpdateResult` lives in `oma_domain`.
  - Single-item update check logic lives in `UpdateCheckService` (`oma_services`).
  - `AppController` (`oma_models`) remains a thin async coordinator.
  - `Main.qml`, `ItemDetailPane.qml`, `ConfirmRemovalDialog.qml`, and `OperationLogDialog.qml` remain pure layout + translated bindings.
- **Testing Additions:**
  - `tests/fakes/fake_app_launcher.h`
  - Unit tests in `tests/test_update_check.cpp` for `yay -Qua --color never`, ANSI stripping, and `checkSinglePackageUpdate()` (Official, AUR up-to-date, AUR outdated, AUR not found, WebApp not managed).
  - Unit tests in `tests/test_controller.cpp` for `checkSelectedUpdate()`, `openSelectedApp()`, and post-uninstall `successMessage` + list removal.
  - Updated `tests/test_ui.cpp` & `src/i18n/{en,da,ar}.json` + `omarchy agent look app` verification.

---

## 4. Confirmed Decisions

| Topic | Final Decision |
| :--- | :--- |
| **Startup Update Check** | Manual only (no background network check on launch) |
| **Single-Package Update Execution** | Offer a direct **Update Package** button for single AUR packages (`yay -S --aur --noconfirm --cleanafter <pkg>`); keep official repo upgrades on **Update All** (`pacman -Syu`) |
| **Uninstall Log Visibility** | Keep the raw `pacman` output log always visible below the color-coded status card |
| **CLI Parity** | Add `oma-apps check <name> [--json]` to the headless CLI |
