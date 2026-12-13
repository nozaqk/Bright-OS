# Bright OS

> **Born in Africa. Build for the One.**

**Bright OS Alpha 0.1 — Master Product, System Architecture, Interface and Implementation Specification**

This README is the complete, text-only product specification and development handoff for Bright OS. It defines the product vision, independent operating-system architecture, hardware targets, desktop experience, applications, data and storage model, Bright AI, engineering software, security, installation, updates, testing and roadmap.

**Repository content policy:** this repository must not contain logo files, image files, wallpapers, screenshots, SVG artwork or other image assets. Bright OS identity and interface requirements are documented in words and design tokens in this README. Do not add image assets unless the project owner explicitly changes this rule.

**Project status:** specification and planning. Implementation status must be reported honestly; a written requirement or design description is not proof that a feature exists.

---

## Read this first — instructions for every future contributor and AI agent

This README is the authoritative starting point for Bright OS. It is deliberately self-contained so a developer, another AI model, or an automated coding agent can understand the product without access to earlier conversations.

**The current task is documentation and planning only. No operating-system implementation is being started by this document.** This README is the authoritative project specification. Do not claim that a kernel, bootloader, desktop, installer, package manager, driver, application, bootable ISO exists until it has actually been implemented and tested.

Before writing implementation code:

1. Read this entire README.
2. Inspect the repository and report its actual state.
3. Preserve the independent-from-scratch requirement. Do not silently turn Bright OS into a Linux distribution.
4. Separate confirmed product requirements from engineering proposals and unresolved decisions.
5. Propose a small, testable milestone. Do not attempt to build the entire OS in one task.
6. Make changes on a feature branch, add tests and evidence, and open a pull request. Do not force-push to or directly rewrite `main`.
7. Never claim a test passed unless it was run and its result is available.
8. Ask for human review for architectural changes, security-sensitive changes, destructive storage operations, and release decisions.
9. Keep this README updated whenever an approved decision changes. Do not let implementation silently contradict it.
10. Do not add a dependency on another AI service. AI coding agents are optional development tools, not part of the operating system's required runtime.

### Requirement labels

- **REQUIRED** — a firm product constraint.
- **PLANNED** — the intended direction, subject to engineering validation.
- **OPEN DECISION** — must be researched and documented before the affected subsystem is committed.
- **NOT IMPLEMENTED** — specification only; no working feature is implied.

---

## 1. Product vision

Bright OS is an independent desktop operating system designed and built as its own platform. It is not a customized Linux distribution and is not a rebranded version of an existing desktop OS.

The project has three central goals:

1. **An independent operating system:** build the operating-system foundation and user experience as Bright technologies, including boot, kernel, hardware abstraction, drivers, core libraries, services, storage, networking, applications, desktop, installer, updates and security.
2. **A capable environment for developers and engineers:** provide a native development environment and a carefully curated catalogue of established engineering tools, with optional AI-assisted workflows.
3. **A lightweight system for older computers:** design the core to operate on supported x86-64 hardware with as little as 2 GB RAM and 20 GB storage, while allowing users to install more demanding applications only when they need them.

The guiding performance principle is:

> **A lightweight core. Powerful tools when requested. Resources used only when needed.**

Bright OS should be understandable, consistent, secure, maintainable, extensible and usable offline for its essential local functions.

### 1.1 One product, one core

The initial product is **Bright OS Alpha 0.1**. Do not create separate Home, Developer or Lite editions. Do not create separate kernels or incompatible product variants.

The initial release is one operating system with a common core and configurable features. Optional software and services can be installed or enabled by the user. Hardware-aware configuration may adjust resource limits, visual effects and service startup, but must not create different editions or silently install large applications.

### 1.2 Product identity

| Item | Specification |
|---|---|
| Product | Bright OS |
| Initial milestone | Alpha 0.1 |
| Architecture target | x86-64 |
| Initial firmware target | UEFI |
| Minimum design target | 2 GB RAM, 20 GB storage |
| Brand | NOZAQK |
| Tagline | Born in Africa. Build for the One. |
| Primary blue | `#3b82f6` |
| Dark base | `#0f172a` |
| Product model | One OS, one core, optional capabilities |
| Internet | Not required for core local operation |
| Telemetry | No mandatory telemetry |

---

## 2. Non-negotiable independence

Bright OS must not be based on, derived from, or require an existing Linux distribution or Linux kernel.

The following are **not acceptable as the foundation**:

- Debian, Ubuntu, Fedora, Arch Linux, Gentoo, Alpine, Tiny Core or another Linux distribution.
- The Linux kernel, including a lightly modified, stripped-down or renamed Linux kernel.
- An existing distribution's root filesystem, init system, service manager, package manager, system libraries or system services as the OS foundation.
- A distribution installer or distribution image builder that makes the resulting product dependent on that distribution.
- A Linux desktop stack treated as the native Bright OS platform.
- A Linux compatibility environment that is secretly required for the machine to boot or for the Bright desktop to operate.

The following may be considered as **development tools or optional compatibility/integration components**, only after review and without making them the OS foundation:

- Cross-compilers, assemblers, linkers, debuggers, emulators and build tools running on a developer's host computer.
- QEMU and GDB for development and testing.
- Open-source applications ported or packaged for Bright OS, if their licences and dependencies permit it.
- Compatibility layers in a future milestone, provided the native OS remains independently bootable and usable without them.

A tool used on the development host does not automatically become part of the target operating system. Document this distinction.

### 2.1 What "independent" means

Bright OS must own and define its own platform contracts: boot hand-off, kernel interfaces, system calls, driver interfaces, process model, memory model, IPC, service lifecycle, filesystem interfaces, package format, application lifecycle, desktop/windowing interfaces, permissions, update format and recovery process.

Reusing an algorithm, published standard, protocol, file format, hardware specification or appropriately licensed third-party application does not by itself make Bright OS dependent on another OS. The key question is whether Bright OS can boot and provide its core platform using its own implementation and interfaces.

---

## 3. Hardware targets and resource policy

### 3.1 Initial target

- CPU architecture: x86-64.
- Firmware: UEFI first.
- Memory: design and test for a 2 GB minimum configuration.
- Storage: design and test for a 20 GB minimum installation target.
- Graphics: begin with a safe basic display path; expand GPU acceleration by documented hardware support.
- Input: keyboard and mouse initially; touch support can be evaluated later.
- Networking: define wired and wireless driver support as hardware becomes available.

These are **design targets, not a claim of universal hardware compatibility**. A successful QEMU boot does not prove that every laptop, GPU, Wi-Fi adapter, touchpad, sound card or storage controller works.

Legacy BIOS, ARM, 32-bit x86 and other architectures are outside the initial Alpha 0.1 target unless separately approved.

### 3.2 Resource behaviour

The operating system should:

- Keep the boot and idle service set small.
- Avoid starting optional applications and heavyweight background services at boot.
- Load drivers and subsystems when needed where technically safe.
- Use bounded caches and reclaim memory under pressure.
- Avoid unnecessary animations and expensive visual effects on constrained hardware.
- Allow effects and optional features to be disabled.
- Keep the desktop responsive under low-memory conditions.
- Make startup, memory and CPU usage measurable.
- Explain which services are essential, optional or user-enabled.
- Avoid silently downloading large models, application bundles or updates.

The 2 GB target must be validated through actual measurements. Do not solve performance problems by merely changing the advertised minimum.

---

## 4. High-level architecture

The intended platform is layered. Interfaces between layers must be documented and versioned.

| Layer | Bright OS component | Responsibility |
|---|---|---|
| Firmware | UEFI | Hardware initialization and boot entry |
| Boot | Bright Boot | Locate, verify and load the Bright OS kernel |
| Kernel | Bright Kernel | CPU, memory, interrupts, scheduling, isolation and core primitives |
| Hardware interface | Bright HAL | Stable abstractions over platform-specific hardware |
| Drivers | Bright Drivers | Controlled access to hardware devices |
| Core runtime | Bright Core Libraries | Fundamental data, memory, I/O and runtime interfaces |
| System interface | Bright System API | System calls and documented user-space contracts |
| Process and IPC | Bright Process & IPC | Process lifecycle and communication |
| Services | Bright Service Manager | Start, stop, supervise and isolate services |
| Storage | Bright Storage | Block devices, partitions, filesystem and volume management |
| Network | Bright Network | Network interfaces, protocols, routing and name resolution |
| User space | Bright Runtime | Native program loading and execution |
| Applications | Bright Apps | User-facing and developer-facing software |
| Desktop | Bright Desktop | Shell, compositor/windowing, panels, launcher and settings |
| Distribution | Bright Package Manager / Bright Store | Install, update, verify and remove software |
| Lifecycle | Bright Update & Recovery | Signed updates, rollback and recovery |

### 4.1 Proposed implementation technologies

These are engineering proposals, not proof of implementation or final decisions:

- Rust is the preferred primary language for memory-safe kernel and system components where feasible.
- Assembly is expected for architecture-specific boot and low-level CPU entry code.
- C may be used where hardware, compiler, ABI or third-party integration requirements justify it, with explicit safety boundaries.
- A reproducible cross-compilation toolchain is required.
- QEMU is the first virtual hardware test target.
- GDB and serial output are expected debugging tools.
- UEFI is the first boot path.

Before committing to a language, ABI, kernel design or graphics architecture, document toolchain maturity, boot constraints, safety implications, licensing and maintenance costs.

### 4.2 Kernel design

**PLANNED:** an original monolithic kernel with modular subsystem boundaries. This is a design direction, not a completed kernel.

The kernel design must specify:

- CPU initialization and architecture abstraction.
- Interrupt and exception handling.
- Physical and virtual memory management.
- Kernel heap and allocation policy.
- Threads, processes and scheduling.
- Privilege levels and isolation.
- System-call ABI.
- Inter-process communication primitives.
- Timers and clock sources.
- Device and driver framework.
- Kernel logging and diagnostics.
- Security boundaries and capability/permission model.
- Panic handling and crash diagnostics.

Kernel subsystems must have explicit ownership, interfaces, invariants and tests. A driver or application must not be allowed to corrupt arbitrary kernel memory through an undocumented interface.

### 4.3 Bright Boot

Bright Boot is the Bright OS boot component. It must:

1. Start from supported UEFI firmware.
2. Identify the boot device and Bright OS boot configuration.
3. Validate the kernel image and its metadata.
4. Apply the defined integrity policy.
5. Load the kernel and required boot-time data.
6. Pass a documented boot information structure to the kernel.
7. Transfer control and report useful errors when boot cannot continue.

Secure Boot integration, key enrollment, recovery boot and signed boot policy must be designed explicitly. Do not claim Secure Boot support until tested on real firmware.

### 4.4 Hardware abstraction and drivers

Bright HAL provides stable interfaces between the kernel and hardware-specific implementations.

The driver framework should define:

- Device discovery and identification.
- Driver matching and loading.
- Device ownership and access control.
- Interrupt and DMA safety rules.
- Driver lifecycle and failure recovery.
- Resource allocation and cleanup.
- Diagnostics and compatibility reporting.

Driver priorities should be based on target hardware and test evidence. Initial candidates include storage controllers, basic display, keyboard, mouse, USB, timers, PCI/PCIe, wired networking and common virtual devices. Wi-Fi, audio, GPU acceleration, Bluetooth, touchpads and power management require hardware-specific research and staged support.

Never advertise a driver as supported merely because a device was detected.

---

## 5. Core operating-system services

### 5.1 Process and thread management

Define a process model with:

- Unique process identity.
- Address-space isolation.
- Thread lifecycle.
- Scheduling and priority policy.
- Resource accounting.
- Process creation and termination.
- Exit status and diagnostic reporting.
- Permissions and access to system resources.

Applications should not run with kernel privileges by default.

### 5.2 Memory management

Specify:

- Physical page allocation.
- Virtual address spaces.
- Kernel and user memory separation.
- Page permissions.
- Memory mapping.
- Shared memory rules.
- Allocation failure behaviour.
- Memory pressure handling.
- Optional swap/page-file policy, if supported.

Memory limits and accounting should be visible to system tools. The 2 GB target requires stress tests, not just a successful boot.

### 5.3 IPC and event system

Bright OS needs documented local communication mechanisms for applications and services. Evaluate message passing, event queues, shared memory and request/response interfaces.

IPC must define:

- Endpoint identity and discovery.
- Authentication and authorization.
- Message format and versioning.
- Timeouts and cancellation.
- Resource limits and back-pressure.
- Failure and service restart behaviour.
- Audit logging that avoids collecting sensitive payloads.

### 5.4 Bright Service Manager

The service manager owns service lifecycle and dependency ordering.

It must support:

- Essential boot services.
- Optional system services.
- User-session services.
- Start, stop, restart and status.
- Dependency and readiness checks.
- Restart limits to prevent crash loops.
- Resource limits.
- Permission boundaries.
- Structured logs and diagnostics.
- Explicit enable/disable controls for optional services.

Only essential services should start by default. Optional services must not be started merely because a package is installed.

### 5.5 System logging and diagnostics

Define structured logs with timestamps, severity, component, event identifier and relevant diagnostic context. Avoid logging passwords, API keys, private documents, packet payloads or other sensitive content.

Users should be able to inspect system health, recent failures, hardware status, running services and resource usage through native tools.

---

## 6. Storage and data model

Bright OS must define its own storage architecture and supported filesystem implementation. The choice of filesystem, on-disk layout, journaling or copy-on-write strategy, encryption and recovery design is an **OPEN DECISION** that requires a technical comparison before implementation.

### 6.1 Storage layers

Keep these concepts distinct:

1. Physical device — SSD, HDD, USB storage or virtual disk.
2. Block device — a sector-addressable device abstraction.
3. Partition table — supported partition metadata.
4. Volume — a logical storage unit.
5. Filesystem — directories, files, metadata and allocation.
6. Mount/namespace — how a volume appears to a process or user.
7. Application data — user and application-owned content.
8. System data — configuration, logs, package metadata and OS state.

### 6.2 Filesystem requirements

The filesystem design must document:

- File and directory naming rules.
- Permissions and ownership.
- Metadata and timestamps.
- Atomic operations.
- Crash consistency.
- Journal or recovery strategy.
- Disk-full behaviour.
- Case sensitivity policy.
- Symbolic links or equivalent, if supported.
- Large-file and large-volume limits.
- Integrity checking.
- Encryption integration.
- Backup and restore interfaces.
- Safe removal and unmount behaviour.

Do not invent a filesystem format casually. A filesystem requires design review, crash testing, corruption testing and recovery tests.

### 6.3 User and application data

The system must distinguish OS-managed files, user files, application binaries, application settings, caches, temporary files and secrets.

Every application should receive a documented data location and permission model. Uninstalling an application should not silently erase user-created documents. Offer a clear choice for optional application data removal and explain what will be deleted.

### 6.4 Settings persistence and transactional changes

Settings must be stored in a versioned, validated configuration format owned by Bright OS. A settings change should follow a predictable process:

1. The UI reads the current setting and its permitted values.
2. The user changes a control.
3. The UI validates the proposed value and displays errors clearly.
4. The user activates Apply/Save, or the setting is saved immediately only when that behaviour is explicit and safe.
5. The settings service checks authorization and validates again.
6. The change is written atomically, preserving the previous valid state until the new state is committed.
7. The service applies the change or reports that a restart is required.
8. The UI shows success, pending-restart or failure status.
9. On failure, the previous valid setting remains available and the user receives a useful explanation.

Do not treat a visual control's temporary state as the persisted system value. Define the source of truth for every setting.

---

## 7. Networking

Bright Network provides native networking independent of a Linux network stack.

The architecture must cover:

- Network-device abstraction.
- Wired and wireless interfaces.
- Link state and connection lifecycle.
- IP addressing.
- Routing.
- DNS/name resolution.
- DHCP or other address configuration.
- TCP, UDP and other selected protocols.
- TLS and certificate validation.
- Firewall and traffic policy.
- Network diagnostics.
- Permission-aware network access for applications.

The initial protocol and driver scope must be realistic and explicitly documented. Do not claim internet compatibility until tested against real networks.

Core local OS use must not require cloud access. Internet connectivity is needed only for functions that explicitly depend on remote services, such as cloud AI, online repositories or remote updates.

---

## 8. Bright Desktop — complete user interface specification

Bright Desktop is the native graphical environment of Bright OS. It must be designed as a Bright platform component, not as a Linux desktop environment running underneath the product.

The final choice of windowing, compositor, graphics API, rendering engine and UI toolkit is an **OPEN DECISION**. Qt 6/QML may be evaluated as a UI toolkit, but only if it can run on Bright OS through a documented native platform backend and does not introduce a Linux/Wayland/KWin runtime dependency.

### 8.1 Design language

- Primary brand blue: `#3b82f6`.
- Dark base: `#0f172a`.
- Provide consistent dark and light themes.
- Use readable typography, clear hierarchy and consistent spacing.
- Use a consistent icon family and window decoration.
- Prefer responsive, simple layouts.
- Support keyboard navigation and accessible focus states.
- Avoid unnecessary animations and visual effects.
- Respect display scaling and different screen sizes.
- Keep the same identity across all native applications.

### 8.2 Desktop shell structure

The desktop shell should provide:

1. **Desktop surface** — wallpaper, desktop context actions and optional shortcuts.
2. **Panel** — application menu/launcher, running-app indicators, status area, clock and system actions.
3. **Dock or task switcher** — pinned and running applications, with a clear way to switch or close them.
4. **Application launcher** — searchable list of installed applications, categories and recently used items.
5. **Window management** — move, resize, minimize, maximize, restore, tile and close.
6. **Notifications** — permission-aware notifications with history and controls.
7. **System status area** — network, sound, battery/power, storage and other supported device states.
8. **System search** — search applications and permitted local content without uploading it.
9. **Session controls** — lock, log out, restart and shut down.
10. **Accessibility controls** — scaling, contrast, keyboard navigation and other supported options.

The shell must remain usable without internet access.

### 8.3 Window behaviour

All native windows must follow common rules:

- Consistent title bar and controls.
- Clear active/inactive state.
- Predictable focus and keyboard shortcuts.
- Correct stacking and z-order.
- Safe handling of unresponsive applications.
- Minimize, maximize, restore and close behaviour.
- Multi-window support where applicable.
- Display-change and scaling behaviour.
- Session restore policy that respects privacy and application safety.

A window close action should not silently discard unsaved work. Applications must be able to request confirmation before data loss.

### 8.4 Common UI controls and their behaviour

| Control | Expected behaviour |
|---|---|
| Button | Has a clear action, disabled/loading states, keyboard activation and visible success/error feedback. |
| Text field | Has a label, input type, validation rules, focus state and accessible error message. |
| Password field | Masks content, offers explicit visibility toggle where appropriate and never logs the value. |
| Search field | Shows query, loading, empty and result states; searches only authorized sources. |
| Checkbox | Represents an independent true/false preference; state and label are accessible. |
| Radio group | Allows one selection from a defined group and communicates the selected value. |
| Dropdown/select | Shows available choices, current value and validation; does not silently change settings. |
| Slider | Displays units and meaningful bounds; supports keyboard adjustment and a precise value. |
| Toggle | Represents an enabled/disabled state; saving and application behaviour are clearly communicated. |
| Date/time control | Validates permitted ranges, locale and timezone. |
| Progress indicator | Shows indeterminate or measurable progress and does not falsely claim completion. |
| Dialog | Has a clear title, explanation, primary action and safe cancel/close behaviour. |
| Toast/notification | Briefly reports an event; important errors remain available in history. |
| Table/list | Supports empty, loading, error, selected and accessible row states. |
| File picker | Displays permitted locations and enforces file access permissions. |

Every control must have a defined state model. Avoid decorative controls that look interactive but do nothing.

### 8.5 Forms and validation

All forms must define:

- Form purpose and title.
- Field labels and descriptions.
- Required versus optional fields.
- Input types and permitted values.
- Validation rules and when validation occurs.
- Inline error messages linked to the relevant field.
- Form-level errors for failures not tied to one field.
- Submit/loading state to prevent accidental duplicate submission.
- Cancel behaviour and unsaved-change handling.
- Success confirmation and next step.
- Accessibility and keyboard navigation.

Validation must happen in the UI for immediate feedback and again in the receiving system service. UI validation is not a security boundary.

**Typical form lifecycle:**

1. Open the form and load current data or defaults.
2. User enters or selects values.
3. Validate each field and the overall form.
4. Keep invalid values visible and explain how to fix them.
5. On submit, disable duplicate submission and show progress.
6. Send a typed request to the authorized service.
7. The service authenticates the caller, checks permissions and validates the request independently.
8. The service performs the operation transactionally where possible.
9. Return a structured success or error result.
10. Update the UI from the returned authoritative state.

### 8.6 Button and action lifecycle

Every button must map to a documented command or navigation action.

For actions that change data or system state:

- Check permissions.
- Confirm destructive or irreversible actions.
- Show progress when work takes time.
- Prevent accidental repeated requests.
- Provide cancellation when safe.
- Return a structured result.
- Update the UI from the system's authoritative response.
- Record an appropriate diagnostic event without recording secrets.

A button must never display "Done" before the operation has actually succeeded.

### 8.7 System Settings application

Bright Settings is the central place for system configuration. It should use consistent categories such as:

- Appearance and display.
- Personalization and wallpaper.
- Sound and audio devices.
- Network and connectivity.
- Bluetooth and peripherals, when supported.
- Keyboard, mouse and input.
- Power and battery.
- Storage and disks.
- Users and accounts.
- Privacy and permissions.
- Security.
- Applications and default apps.
- Notifications.
- Accessibility.
- Date, time and language.
- Updates and recovery.
- System information.

Only show a setting as available when the underlying service supports it. Clearly label unsupported or future features; do not provide fake switches.

### 8.8 Native applications

Initial core application candidates:

- Bright Files — browse files, folders, volumes and storage.
- Bright Terminal — command-line access to documented Bright system tools.
- Bright Settings — system configuration.
- Bright Monitor — CPU, memory, storage, processes and service activity.
- Bright Store — discover, install, update and remove software.
- Bright Update — operating-system and application update status.
- Bright Control Centre — quick system controls and status.
- Bright Launcher — installed application search and launch.
- Bright Security Centre — security state, permissions and system protection.

These are product requirements/candidates, not existing applications. Prioritize a small functional set for Alpha 0.1 rather than building many empty interfaces.

---

## 9. Application lifecycle and Bright Store

Bright Store is the native catalogue and installation interface. Applications must not be preinstalled merely because they appear in the catalogue.

### 9.1 Catalogue behaviour

- Catalogue entries can be visible even when the software is not installed.
- Clearly distinguish Available, Downloading, Installing, Installed, Update available, Removing and Failed.
- Show application name, publisher, description, version, licence, size, source/provenance, permissions and supported Bright OS version.
- Show dependencies and required storage before installation.
- Allow users to inspect permissions before approving them.
- Do not run an application just because it was installed.
- Do not start optional background services without explicit need and authorization.
- Provide uninstall and update controls.
- Preserve user documents unless the user explicitly chooses to remove them.

### 9.2 Install lifecycle

1. User selects an application in Bright Store.
2. Store displays metadata, publisher, version, download size, dependencies, permissions and licence.
3. User chooses Install.
4. Package Manager checks repository metadata, compatibility, signatures and dependency constraints.
5. The user is asked to approve permissions or privileged operations where required.
6. Package data is downloaded or read from local media.
7. Integrity and authenticity are verified before installation.
8. Dependencies are resolved.
9. Files are staged and installed transactionally.
10. Application registration and menu entries are updated.
11. Required services are enabled only if the user-approved application design requires them.
12. The application is marked Installed and can be launched by the user.

If any stage fails, restore the previous valid state where possible and report the exact stage and reason.

### 9.3 Removal lifecycle

1. Show the application and its installed version.
2. Identify dependencies and other applications that would be affected.
3. Explain what will be removed.
4. Preserve user-created files by default.
5. Ask separately before deleting optional application data.
6. Remove package files and registrations safely.
7. Disable only services owned by the package and no longer required.
8. Update the catalogue state and report the result.

### 9.4 Package manager

Bright Package Manager is a Bright-native system component. Its package format, repository metadata, dependency model, transaction model, signature policy and rollback design are OPEN DECISIONS requiring technical design.

It must support:

- Signed package metadata.
- Publisher and source identity.
- Version and dependency resolution.
- Conflict detection.
- Architecture and OS-version compatibility.
- File ownership and uninstall tracking.
- Transactional install and update.
- Integrity verification.
- Permission declarations.
- Repository configuration.
- Offline/local package installation.
- Audit and failure logs.
- Rollback/recovery where feasible.

Do not silently copy APT, RPM, Pacman or another distribution package manager and call it Bright Package Manager. Third-party package concepts may be studied, but Bright must define and own its package contract.

---

## 10. Engineering and developer platform

Bright OS is intended to support serious development and engineering work, while remaining lightweight when those tools are not installed or running.

### 10.1 Development environment

Potential developer tools include Git, GCC/Clang toolchains, Python, Java/OpenJDK, CMake, GDB, build utilities and container tooling such as Podman, subject to native porting feasibility and licence/dependency review.

The native OS should not depend on a full development toolchain being installed. Developers install tools when needed.

### 10.2 Initial engineering application catalogue

The following six established applications are explicitly in the initial engineering catalogue. They are **available for optional installation, not preinstalled by default**.

| Application | Engineering purpose |
|---|---|
| KiCad | Electronic schematics, PCB design, layout and manufacturing outputs. |
| FreeCAD | Parametric mechanical CAD, 3D modelling and enclosure design. |
| QElectroTech | Electrical schematics, wiring and control diagrams. |
| GNU Octave | Engineering mathematics, numerical computation and modelling. |
| Arduino CLI | Embedded firmware build, upload and board/package workflows. |
| ngspice | Electronic circuit simulation and analysis. |

The list is a catalogue target. It does not mean each application already runs on Bright OS. Current status: every entry is `planned` in `catalog/engineering.txt`, which `make catalogue` validates. Porting, runtime dependencies, GUI integration, licensing, hardware access and validation must be completed before an app is labelled compatible.

### 10.3 Upstream software maintenance pipeline

Bright OS should reuse established engineering applications rather than attempting to recreate every mature engineering tool.

For each upstream application:

1. Track official upstream releases and security advisories.
2. Retrieve sources or approved release artifacts from the legitimate publisher.
3. Verify provenance, checksums and signatures where provided.
4. Review source, dependencies, licences and security issues.
5. Build or adapt the software for Bright OS.
6. Package it using Bright's package format.
7. Test installation, launch, normal operation, file handling and removal.
8. Test integration with Bright OS APIs and permissions.
9. Sign the Bright package.
10. Publish it to the Bright repository.
11. Show update information in Bright Store.
12. Allow the user to install and update it.

Never automatically trust and install an arbitrary upstream release. An upstream release is a candidate for review, not permission to bypass Bright's verification and testing.

### 10.4 Engineering project workflow

Bright OS should support user-owned, editable project files and workflows. A future integrated engineering workspace may coordinate multiple applications, but should not hide or replace their native project files.

Example solar power controller workflow:

1. User enters requirements, constraints, voltage/current ranges, environment and intended use.
2. AI or the user creates a project brief.
3. Research components and datasheets; record sources and assumptions.
4. Design the circuit architecture.
5. Create an editable KiCad schematic.
6. Select and validate footprints.
7. Propose PCB placement and routing.
8. Simulate relevant circuits in ngspice.
9. Run electrical-rule and PCB design checks.
10. Generate a bill of materials and manufacturing outputs.
11. Prepare firmware using the selected embedded toolchain.
12. Test firmware and document hardware/software interfaces.
13. Generate project documentation and a validation report.
14. Obtain human engineering review before manufacturing or connecting hardware.

AI-generated circuit designs and simulation results are not guarantees of safety or correctness. High-voltage, mains-connected, battery, thermal and other safety-critical designs require qualified engineering review and appropriate physical testing.

---


### 10.5 Engineering software integration principles

The six initial catalogue applications are existing upstream projects, not software Bright OS intends to recreate. Bright OS owns the integration, packaging, verification and update experience, not the upstream application's entire development roadmap.

- KiCad, FreeCAD, QElectroTech, GNU Octave, Arduino CLI and ngspice must be evaluated individually for native compatibility.
- Track upstream stable releases and security advisories.
- Build or adapt approved versions for Bright OS; never assume a Linux binary can run natively on Bright OS.
- Validate licences, dependencies, file formats, device access, project portability and security boundaries.
- Bright Store must show the verified Bright OS package version separately from the upstream version.
- Bright AI may assist with project workflows and propose fixes, but it cannot silently alter upstream source, approve its own patches or publish packages.
- A new catalogue entry can be added through the same review and validation pipeline without changing the core OS architecture.

## 11. Bright AI platform

Bright AI is one integrated user-facing AI experience with two main operating modes: **Local AI** and **Cloud AI**. The user can also work manually without AI.

AI is an optional capability. Bright OS must boot, run its core desktop and manage local files without an AI model, cloud account or internet connection.

### 11.1 AI interaction modes

- **Manual mode:** the user operates applications directly.
- **AI-assisted mode:** the user works directly while AI offers suggestions, explanations and permitted actions.
- **AI-led workflow:** the user describes a task and AI prepares a plan and proposed operations for review.
- The user must be able to inspect, edit, accept or reject proposed changes.

AI must not silently take irreversible actions, overwrite user work or change system configuration without the appropriate permission and confirmation.

### 11.2 Local AI

- Runs inference on the user's computer using a supported local runtime.
- Can work offline after the model is installed.
- Uses only models compatible with the device's resources and licence.
- Accesses local files only when the user grants permission.
- Starts on demand rather than consuming resources continuously when not needed.
- Provides clear model name, size, resource requirements and local status.
- Supports cancellation and resource limits.

Do not promise that a large model can run on a 2 GB computer. Small devices may support only small or quantized models, or may not support local inference at all. The rest of Bright OS must remain usable.

### 11.3 Cloud AI

Initial provider candidates:

- OpenAI API.
- Anthropic Claude API.
- Google Gemini API.
- Mistral API.
- Other compatible providers after review.

The user should be able to select a provider/model, enter an API key, test the connection, select a default and remove the key.

Cloud AI requires internet connectivity and may incur provider charges. Bright OS must clearly identify that a request is being sent to a cloud provider.

### 11.4 AI key and data security

- API keys are secrets and must be stored using the OS secret-protection mechanism.
- Never display or log full keys after entry.
- Never expose keys to unrelated applications.
- Never upload files or project data without explicit user authorization.
- Provide clear per-request or per-project sharing controls.
- Provide a local-only mode.
- Cloud fallback from local AI requires explicit user consent.
- Provide a way to remove stored credentials and revoke provider access.

### 11.5 AI application integration

AI integrations should use documented, permission-controlled interfaces such as:

- Native application APIs.
- Documented project file formats.
- Controlled command-line tools.
- Explicit user-approved file access.
- Sandboxed task execution.
- Typed request/response interfaces.

Do not rely on fragile screen scraping or uncontrolled keystroke injection as the primary integration architecture.

### 11.6 AI engineering workflow

For engineering tasks, AI may help interpret requirements, create project plans, draft editable files, explain simulations, identify possible issues, propose corrections and generate documentation.

AI must distinguish:

- A change to the user's engineering project.
- A change to an installed third-party application.
- A change to Bright OS itself.

These are different operations with different permissions and review requirements.

AI may propose an application hotfix or project correction, but must not silently publish software. A Bright OS or upstream application patch must pass provenance review, tests, security checks, human approval and signing before release.


### 11.7 Offline model selection — approved product decision

**REQUIRED: Bright AI supports both automatic model recommendations and manual model selection.** The user may accept the hardware-based recommendation or choose another supported model themselves. Automatic selection must never remove the user's ability to make a different choice.

#### Model strategy

- **Primary model family:** Qwen is the first model family to evaluate and support for the initial offline experience.
- **Alternative families:** Llama, Gemma, DeepSeek and other models may be added after compatibility, licence, provenance, security and performance review.
- **Model format:** GGUF is the preferred initial distribution format for compatible local models. GGUF is a model file format, not a model family.
- **Initial runtime candidate:** `llama.cpp` for running compatible GGUF models locally. It is a runtime, not the AI model itself.
- Keep the model-provider and inference-runtime interfaces modular so Bright AI is not permanently locked to Qwen, GGUF or one runtime.

The following Qwen sizes are **candidate tiers for benchmarking, not fixed hardware guarantees or a promise that every model variant is available in the required format**:

| Candidate tier | Intended use | Initial hardware guidance |
|---|---|---|
| Qwen 0.8B class | Basic assistant tasks and constrained systems | Evaluate on 4 GB systems; optional and quality-limited |
| Qwen 2B class | Everyday offline assistant | Initial candidate for 8 GB systems |
| Qwen 4B class | Stronger general assistance and coding | Initial candidate for 16 GB systems |
| Qwen 9B class | More demanding reasoning and coding | Evaluate on 32 GB systems and suitable GPU/CPU configurations |

These are starting points only. Actual usable memory includes runtime overhead, context/KV cache, operating-system use and other applications. Model selection must be based on measured performance, memory use, licence terms and quality tests for the exact model revision and quantization. Do not hard-code the table as a compatibility guarantee.

#### Automatic recommendation

When the user opens Bright AI Model Manager or requests a model recommendation, Bright AI should:

1. Detect available system memory, CPU architecture and instruction support, available GPU/accelerator capabilities, and current system resource pressure.
2. Estimate model memory requirements, including runtime overhead and the selected context length.
3. Exclude models that do not meet the minimum tested compatibility and resource-safety criteria.
4. Recommend the strongest model that leaves a configurable memory and performance reserve for Bright OS and the user's other applications.
5. Explain the recommendation, estimated download size, expected memory use, known limitations and whether acceleration is available.
6. Let the user accept, inspect alternatives or choose a different model.
7. Re-evaluate recommendations when hardware, model versions or resource conditions change; do not silently switch a user's active model during a task.

If no supported model fits safely, explain that local AI is unavailable on the current configuration. Do not compromise core OS responsiveness to force a model to run.

#### Manual model selection

The Model Manager must let users:

- Browse supported model families and model sizes.
- Inspect model version/revision, publisher, licence, quantization, file size, estimated runtime memory, context limits and tested hardware.
- Download, pause, resume, verify, install, activate, deactivate, update and remove models.
- Choose a default model and switch models without losing unrelated conversations or user files.
- Import a compatible local model file, subject to the same validation and security checks.
- See clear warnings when selecting a model outside the recommended resource profile.

Only verified model sources and approved model revisions may be presented as trusted recommendations. Model downloads must not execute code. Model metadata and configuration must be treated as untrusted input and validated.

#### Resource and power controls

Bright AI must provide resource-aware behaviour:

- Load the local model on demand rather than at OS boot.
- Unload it after an adjustable idle period or when memory pressure requires it, while preserving conversation state safely.
- Provide user-selectable Balanced, Performance and Power Saver behaviour, with conservative defaults.
- Bound CPU threads, memory use and context length according to device capability.
- Allow the user to cancel generation and stop model loading.
- Avoid continuous background inference and unnecessary polling.
- Show when local inference is using CPU, GPU or another supported accelerator.
- Never claim that quantization guarantees low power use; measure energy and performance on representative hardware.

#### Offline-first guarantees

- Once a model is downloaded and verified, local inference must work without internet access.
- Local mode must not silently fall back to Cloud AI. Any cloud handoff requires explicit user consent for that request or a clearly configured policy.
- No prompts, conversations, files or model activity are uploaded in Local/Offline mode.
- Model downloads and updates are user-controlled; do not download multi-gigabyte models during OS installation or without consent.
- Core Bright OS functionality remains available when no model is installed.

#### Acceptance tests before release

Benchmark each supported model/runtime combination on representative low-, medium- and high-resource hardware. Record model revision, quantization, runtime version, context length, peak RAM/VRAM, CPU/GPU utilization, generation speed, startup latency, idle resource use, power behaviour, task quality, and failure behaviour. Include memory-pressure tests and verify that the desktop remains responsive. A model may be advertised as recommended for a hardware tier only after these tests pass.


---


### 11.8 Bright AI memory, learning and task assistance

**REQUIRED PRODUCT DIRECTION: Bright AI should become a useful personal assistant that can remember user-approved information, understand ongoing work, and help organize tasks over time.** This is an assistant memory and workflow capability; it does not mean silently training or modifying the underlying model.

#### Personal context and memory
- With the user's permission, Bright AI may retain useful preferences, project context, decisions, recurring workflows and other information the user explicitly asks it to remember.
- Memory must be transparent, user-controlled and separate from model weights. The model must not silently fine-tune itself on private conversations.
- Provide a Memory area where users can review what Bright AI has retained, correct it, disable memory, or request deletion.
- Support project-scoped context so information for one project is not accidentally applied to another.
- Prefer local storage for personal memory in Offline/Local mode. Protect stored memory with the platform's approved encryption and access-control mechanisms.
- Do not store passwords, authentication secrets, private keys or other credentials as assistant memories.
- Do not infer or retain sensitive personal information without explicit user direction and a lawful, clearly explained purpose.
- When memory is unavailable or disabled, Bright AI must say so accurately and must not pretend to remember.

#### Tasks, reminders and ongoing work
- Let users create, review, update, complete and remove tasks through natural language and a dedicated task interface.
- Support due dates, priorities, task status, notes, project association and recurring schedules where the system's scheduling service supports them.
- Remember user-approved task context and carry forward relevant unfinished work between sessions.
- Distinguish a task suggestion from an actual scheduled reminder or completed action. Confirm scheduling or external actions only after the relevant system service reports success.
- Ask for confirmation before destructive actions, external communications, purchases, publishing, or other consequential operations.
- Show task history and clear status such as planned, scheduled, in progress, completed, failed or awaiting user input.
- Work offline for locally stored tasks and reminders; explain which features require connectivity or an enabled external integration.

#### Learning from the user's workflow
- Bright AI may identify recurring patterns and suggest useful shortcuts, project organization or reminders, but must ask before saving a new lasting preference or creating an ongoing automation.
- Keep a clear distinction between conversation context, saved personal memory, project knowledge and task records.
- Allow users to choose which projects or information sources Bright AI can access.
- Do not use private user data for model training or send it to a cloud provider without explicit, informed consent.
- Cloud AI and Local AI must obey the same user permissions. Local/Offline mode must not transmit memory, tasks or prompts to a network service.

#### Acceptance tests
- Verify that approved memories persist across restarts and remain scoped to the correct user/project.
- Verify that disabled memory is not read or written.
- Verify that users can inspect, correct and remove stored memories and associated task data.
- Verify that reminders trigger at the configured time and timezone, and that failures are reported honestly.
- Verify that task changes require the right permission and that consequential actions require confirmation.
- Verify that Local/Offline mode makes no network requests containing prompts, memories, tasks or files.
- Verify that Bright AI never claims to have remembered, scheduled, completed or deleted something unless the underlying operation succeeded.


### 11.9 AI availability and complete manual operation

**REQUIRED: Bright OS must remain fully usable when Bright AI is turned off or is not installed.** AI is an optional assistance layer, never a dependency for operating the computer.

Bright OS must provide a clearly accessible **AI Control** setting with these modes:

1. **AI Enabled:** Bright AI features are available according to the user's configured local/cloud permissions.
2. **Manual Mode:** Disable AI assistance and AI-triggered actions. The user performs system, application, file, settings, update and task operations manually. Ordinary non-AI operating-system services continue running.
3. **AI Fully Disabled:** Stop Bright AI services, local inference runtimes, model loading, background AI jobs and AI application integrations. Prevent AI from starting automatically until the user explicitly re-enables it.

#### Manual operation requirements

When either manual or fully disabled mode is selected:
- The desktop, launcher, window manager, file manager, Settings, terminal/CLI and accessibility features remain fully functional.
- Users can install, update and remove applications through Bright Store and the package manager without AI.
- OS updates, security controls, firewall/network settings, user accounts, permissions, backups and recovery remain available without AI.
- Users can configure devices, networking, display, sound, power, storage and peripherals manually.
- Engineering and developer tools must remain usable without AI assistance.
- Users can create and manage tasks and reminders manually through ordinary system applications.
- No essential workflow may require asking Bright AI to complete it.

#### Service and privacy behaviour

- AI must not be required for boot, login, installation, shutdown, security enforcement, updates or recovery.
- Turning AI off must stop AI-specific background processing and release model memory/resources safely.
- Do not uninstall downloaded models or erase AI conversations, preferences or memories merely because AI is disabled; preserve user data unless the user separately chooses to delete it.
- Re-enabling AI must be an explicit user action. Do not automatically restart AI after an update, reboot or settings migration if the user had disabled it.
- Clearly distinguish disabling AI from disabling networking or other non-AI system services.
- The setting must be available locally and must not depend on a cloud account or internet connection.
- If an application has optional AI features, its non-AI functions must continue working and its interface must explain which AI-only features are unavailable.

#### Acceptance tests

- Boot, log in, install and use Bright OS with AI never installed.
- Repeat core desktop, file, settings, networking, package, update, security and recovery workflows with AI Fully Disabled.
- Verify no AI model is loaded and no AI background process or inference job remains active after disable completes.
- Verify disabling AI does not delete user data or interrupt unrelated system services.
- Verify AI remains disabled across reboot and system updates until the user explicitly enables it.
- Verify every essential manual workflow has a documented non-AI path.

## 12. Security and privacy platform

Security must be built into the platform, not added as a decorative application.

### 12.1 Core security requirements

- Kernel/user privilege separation.
- Process isolation.
- Permission-controlled IPC.
- Least-privilege services.
- Signed boot and package/update verification where supported.
- Secure secret storage.
- Application permission model.
- Network policy and firewall architecture.
- Safe defaults.
- Auditable privileged operations.
- Secure recovery and rollback.
- No mandatory telemetry.
- No secret or private-file collection by default.

### 12.2 Bright security applications

Planned native interfaces and tools:

- Bright Security Centre.
- Bright Network Manager.
- Bright Web Inspector.
- Bright Forensics.
- Bright Reverse Studio.
- Bright Privacy Centre.
- Bright System Auditor.
- Bright Developer Studio.

These are product concepts; do not present them as existing tools. Their functions should be implemented in stages and use the same native Bright permission model.

### 12.3 Third-party security tools

Potential integration candidates include Nmap, Wireshark, tcpdump, Kismet, Aircrack-ng, OWASP ZAP, Burp Suite Community, SQLmap, John the Ripper, Hashcat, Autopsy/Sleuth Kit, Volatility, YARA, Ghidra, Radare2, GDB, GnuPG, OpenSSL, Tor and Lynis.

Every integration requires compatibility, licence, provenance, dependency and security review. Tools must not be included by default merely because they appear on this list.

### 12.4 Authorized use and forensic integrity

- Intrusive network scans require explicit target scope and user confirmation.
- Do not provide one-click arbitrary attacks against external targets.
- Preserve forensic originals.
- Hash evidence and record acquisition details.
- Maintain chain-of-custody information.
- Separate analysis copies from original evidence.
- Do not collect packet captures or credentials as telemetry.
- Privileged helpers must be narrow, auditable and isolated.
- GUI applications should not run as administrator/root by default.

---

## 13. Installer, first boot and hardware configuration

Bright Installer is a native Bright OS installation and recovery experience. It must not depend on a Linux distribution installer.

### 13.1 Installer flow

The installer should guide the user through:

1. Welcome and language.
2. Keyboard layout.
3. Hardware and compatibility check.
4. Storage-device selection.
5. Partition and installation plan.
6. Clear explanation of destructive disk operations.
7. User account creation.
8. Password and security configuration.
9. Timezone and regional settings.
10. Installation summary.
11. Explicit confirmation before disk changes.
12. Progress and installation logs.
13. Bootloader configuration.
14. First-boot setup.
15. Completion and restart.

The installer must never format or erase a disk without an explicit, informed confirmation. It must clearly identify the target disk and expected data loss.

### 13.2 Hardware detection

The installer should detect and report:

- CPU architecture and capabilities.
- Available RAM.
- Storage devices and free space.
- Display adapter and display modes.
- Network adapters.
- Input devices.
- Audio devices when supported.
- Firmware and boot mode.

It should choose only drivers and configurations that are verified as compatible. Unknown hardware must be reported honestly.

### 13.3 Adaptive configuration

Based on measured hardware capability, Bright OS may:

- Choose conservative or accelerated graphics modes.
- Disable expensive effects on constrained systems.
- Set sensible memory/cache limits.
- Avoid starting optional services.
- Select appropriate power behaviour.
- Warn about unsupported devices.

It must not create separate editions, install large engineering applications automatically or silently disable important security features to improve benchmark numbers.

### 13.4 Recovery

Define a recovery environment and process for:

- Failed updates.
- Damaged system configuration.
- Boot failure.
- Package transaction failure.
- Filesystem integrity problems.
- Password/account recovery policy.
- System repair and reinstall.

Recovery must protect user data where possible and explain any operation that may modify or erase it.

---


### 11.10 Bright AI model lifecycle and user control

Bright AI must keep model files, runtime processes, conversations, approved memory, project context and task records as separate data types.

- Model files are downloaded only after user approval, verified before activation, and removable independently of conversations and task records.
- The active model, runtime version, quantization, context limit and resource mode must be visible to the user.
- Model updates must not silently replace a user's selected model or change its behaviour without notice.
- Bright AI must never claim that it is learning by changing model weights when it is only updating approved memory or project context.
- Local AI must be able to run with networking disabled after all required model files are installed.
- AI integrations with system services must use permission-scoped, typed operations; an AI suggestion is not an executed system action.
- Manual Mode disables AI assistance while preserving non-AI services. AI Fully Disabled additionally stops AI-specific processes and prevents automatic restart until the user opts in again.

## 14. Updates, repositories and releases

Bright Update manages OS and installed software updates. Bright OS must have a verifiable software supply chain.

### 14.1 Update requirements

- Signed metadata and packages.
- Versioned release channels.
- Compatibility checks.
- Integrity and provenance validation.
- Clear change information.
- User-visible download/install progress.
- Safe failure handling.
- Rollback or recovery strategy.
- No forced reboot without appropriate user consent, except a separately documented critical policy.
- Offline update support where practical.

### 14.2 OS update lifecycle

1. Discover signed repository metadata.
2. Verify metadata and trust chain.
3. Display available version, size and change summary.
4. Check hardware, disk space and compatibility.
5. Download update packages.
6. Verify integrity and signatures.
7. Stage changes.
8. Apply transactionally or through a documented atomic deployment strategy.
9. Verify the updated system.
10. Mark the update successful or return to the last known-good state.
11. Report whether a restart is required.

The exact update architecture is an OPEN DECISION. Do not choose an unsafe in-place update strategy without analysing power loss, corruption and rollback.

### 14.3 GitHub development workflow

GitHub is the project's source-control and collaboration platform. GitHub Actions is approved for automated build, verification and publishing workflows.

Expected pipeline:

- Format and static analysis.
- Unit and integration tests.
- Cross-compilation.
- Kernel and bootloader image creation.
- Artifact inspection and reproducibility checks.
- QEMU boot smoke tests.
- ISO/image assembly when the milestone supports it.
- Checksums and release metadata.
- Signed release artifacts when signing infrastructure is ready.
- Versioned GitHub Releases after explicit release approval.

GitHub Actions is a build and test service, not part of the Bright OS runtime. Do not store signing private keys in the repository. Use protected secrets and least-privilege permissions.

---

## Interface and interaction specification

This section defines the intended Bright OS interface in text so that implementation teams have a consistent product contract. These descriptions are requirements for future implementation, not evidence that the operating system or its graphical applications already exist.

### 1. Boot Screen

The boot experience presents the **Bright OS** product name prominently using text-based branding. Use the deep-navy background with layered electric-blue flowing wave artwork and a restrained loading indicator.

- Show the product identity clearly and keep the composition centered.
- Display a concise startup status such as “Starting Bright OS…”.
- Use smooth, restrained motion; respect reduced-motion and low-resource settings.
- Keep boot diagnostics and failure/recovery paths available without exposing technical noise during a normal start.
- Do not require network access, an account or Bright AI to boot.

### 2. Welcome & Installation

The installer welcome window is a centered dark panel. It introduces Bright OS and lets the user select the installation language, with a clear content area and Back/Next navigation.

- Provide language selection and localized installer strings.
- Keep the logo, title, short product description and window styling consistent with the reference.
- Make navigation keyboard-accessible and show validation errors beside the relevant control.
- Later installation stages must clearly identify the target disk and any destructive partitioning operation before changes are made.
- The reference shows English, Deutsch, Español, Français, العربية and 中文 as examples; the final supported language list remains an implementation decision.

### 3. Installation Progress

Use a focused installation-progress window with a large download/install symbol, progress bar, numeric percentage and a readable list of installation stages.

- Show real progress from the installer; never animate a fabricated percentage.
- Identify completed, active and pending stages using both icons and text.
- Include useful failure details and a safe retry/recovery path.
- Do not power off or restart automatically without clear user consent.
- Preserve logs needed for troubleshooting while avoiding secrets and personal file contents.

### 4. First-Time Setup

The first-run setup screen uses a dark rounded panel, short welcome text, a vertical list of setup tasks with icons and a prominent Continue action.

The supplied reference shows:
- Connect to Wi-Fi.
- Choose appearance.
- Select edition.
- Create your account.

**Product decision to resolve:** the current product specification defines one Bright OS product and explicitly excludes separate Home, Developer and Lite editions. The “Select edition” row appears in the approved visual reference, but must not silently reintroduce those editions. Keep the row as a visible design item until the project owner decides whether it should be renamed to a setup profile or removed. No edition-specific kernel or incompatible product variant may be created without an explicit product decision.

Setup should:
- Allow offline setup where the selected features permit it.
- Explain which steps are optional and which are required.
- Offer dark/light/automatic appearance choices.
- Create a local user account securely.
- Make network and privacy choices explicit.

### 5. Login Screen

The login screen centers the **Bright OS** product name on a dark, uncluttered background. Show the selected account avatar/name, a password field and clearly separated Power, Accessibility and User Options controls.

- Support secure password entry and visible password-reveal control.
- Keep accessibility available before login.
- Provide user switching and account recovery according to the approved identity design.
- Power actions must be explicit and distinguish shutdown, restart and sleep where supported.
- Never expose password contents in logs, notifications or AI context.

### 6. Desktop Dashboard

The desktop is the primary daily workspace. The desktop uses a calm, low-distraction background, a small vertical set of desktop shortcuts on the left, a centered bottom dock and a compact system panel/status area.

- Preserve the calm, uncluttered wallpaper-led composition.
- Desktop shortcuts shown in the reference include Home, Trash, Software Centre and Settings.
- The bottom dock uses recognizable application icons, a launcher entry and clear running/pinned indicators.
- The system panel shows date/time and system/status controls without dominating the desktop.
- Support keyboard navigation, focus indication, window management, multiple displays and smaller resolutions.
- Wallpaper, dock placement, icon scale and panel visibility should be configurable.
- Do not require the AI assistant or internet connectivity for desktop operation.

### 7. Application Menu

The application menu opens as a dark, rounded panel with a search field, category list, application grid and power/session actions.

The reference categories include Favorites, Accessories, Development, Education, Graphics, Internet, Multimedia, Office, System and Utilities. The visible application examples include Files, Firefox, Terminal, Settings, Software Centre and System Monitor.

- Search should filter installed applications quickly and support keyboard-first navigation.
- Categories and favorites must be data-driven from installed application metadata.
- Show only applications that are actually installed and available.
- Provide Lock, Restart and Shut Down actions with clear confirmation where appropriate.
- Do not show placeholder applications as installed software.

### 8. System Applications — Settings

Bright OS applications use a standard window with a title bar, window controls, left navigation where appropriate and a focused content area. The Appearance page includes Dark, Light and Auto theme choices, background options, accent-colour options and an Animations toggle.

- Reuse the same window frame, title bar, iconography, spacing and controls across native applications.
- Settings categories shown in the reference include Appearance, Network, Bluetooth, Sound, Power and About.
- Appearance controls must include dark/light/automatic theme selection and configurable wallpaper.
- Accent colours should preserve accessible contrast and keep Bright blue as the default brand accent.
- Reduced-motion and animation controls must affect actual system behaviour.
- A setting must clearly distinguish unsaved changes, saved state, errors and restart-required state.
- Validate and authorize settings changes before atomically persisting them.

### 9. Quick Settings & System Menu

The reference separates quick hardware controls from the user/session menu. The quick-settings surface contains Wi-Fi, Bluetooth and sound controls, brightness and volume sliders, Night Light and a Settings shortcut. The adjacent user menu shows the account identity and session/system actions.

- Show truthful connection and device states; do not imply that a disconnected device is active.
- Provide permission-aware Wi-Fi and Bluetooth controls.
- Brightness and volume sliders must reflect real device capabilities and current values.
- Night Light must expose its enabled state and scheduling/configuration where supported.
- The user menu includes Settings, Lock, Switch User, Log Out and Shut Down.
- Keep destructive or session-ending actions visually distinct and require confirmation when appropriate.
- The clock and status indicators must remain consistent with the desktop panel.

### Shared interface rules

Every screen and native application must follow the same design language:

| Element | Bright OS direction |
|---|---|
| Primary background | Deep navy `#0f172a` and darker layered surfaces |
| Primary accent | Electric blue `#3b82f6`, with brighter blue highlights for active states |
| Product identity | Bright OS name and tagline, presented as text |
| Background treatment | Deep-navy surfaces and restrained electric-blue accents; no bundled artwork or wallpaper images |
| Windows | Dark rounded panels, subtle borders, consistent title bars and clear window controls |
| Navigation | Clear left-side categories where appropriate; centered dock for frequent applications |
| Icons | Consistent modern icon family with readable silhouettes |
| Typography | Clear hierarchy, strong contrast and readable sizing |
| Interaction | Visible hover, focus, active, disabled, loading, success and error states |
| Accessibility | Keyboard support, visible focus, scalable UI, screen-reader semantics and reduced motion |

### Repository design assets

The repository must remain free of image assets. Do not add dashboard mock-ups, screenshots, SVG concepts, wallpapers, logo files or other image files. Interface behaviour, layout, colours, typography, spacing and interaction rules must be documented in text and implemented in native Bright OS components. The same design system applies to File Manager, Bright Store, Bright AI, Engineering Workspace, System Monitor, notifications, window management, recovery and all future native applications.

## 15. Branding and visual identity

### 15.1 Text-only brand specification

No logo or image asset is stored in this repository. The product identity is represented by the Bright OS name, the tagline **Born in Africa. Build for the One.**, and the documented colour and interface rules. Keep this repository free of image files, including SVG logos, raster logos, screenshots, wallpapers and promotional artwork.

### 15.2 Brand mark requirements (text-only specification)

If a Bright OS mark is designed in a future, separately approved branding task, its design should be a clean, distinctive, geometric symbol paired with the words **Bright OS**. This is a written requirement only; do not add a logo file or image to this repository. It should communicate clarity, forward movement, engineering, confidence and a bright future. The mark must remain recognizable at small sizes and work in monochrome as well as colour.

Use the brand blue `#3b82f6` as the primary accent and dark base `#0f172a` for dark-surface use. Provide suitable light-surface, dark-surface, monochrome and small-icon variants. Keep shapes simple and scalable.

Do not invent a different brand name or use a third-party logo. Until the owner explicitly changes the repository's text-only asset policy, use the Bright OS product name and text-based branding only; do not create or commit logo artwork.

### 15.3 Brand consistency

All Bright OS screens and applications must share:

- Logo and wordmark.
- Colour tokens.
- Typography.
- Icon style.
- Spacing and layout rules.
- Window decoration.
- Button and form behaviour.
- Status and notification language.
- Accessibility standards.

The visual system must not become inconsistent across native applications.

---

## 16. Command-line and developer experience

Bright OS should provide a documented native command-line interface for system inspection, file operations, process/service management, networking, package management, diagnostics and development.

The CLI must:

- Use consistent command naming and output.
- Provide built-in help and examples.
- Return meaningful exit status.
- Support machine-readable output where appropriate.
- Enforce the same permissions as graphical tools.
- Avoid requiring administrator privileges for ordinary user operations.
- Provide safe confirmation for destructive operations.

The shell, command parser, scripting language and compatibility policy are OPEN DECISIONS. Do not assume Bash or another Linux user-space shell is available.

---

## 17. Compatibility and third-party software

Native Bright OS applications and interfaces take priority.

Future compatibility layers may be investigated for selected application ecosystems, but they must remain optional. Bright OS must not rely on Wine, Proton, a Linux compatibility layer or another operating system's runtime to boot or provide its core desktop.

For every port or compatibility component, document:

- Supported application versions.
- Required APIs and runtime.
- Licensing.
- Security isolation.
- Performance limitations.
- File and device access.
- Known incompatibilities.
- Test evidence.

Do not promise that all Windows applications, games, anti-cheat systems or hardware drivers will work.

---

## 18. Accessibility, localization and usability

The system should be designed for a broad range of users and hardware.

Requirements:

- Keyboard navigation across the desktop and forms.
- Visible focus indicators.
- Screen-reader integration architecture.
- Scalable text and UI.
- High-contrast options.
- Reduced-motion preference.
- Clear error messages.
- Consistent terminology.
- Localization-ready UI strings.
- Locale-aware date, time and number formatting.
- Sensible defaults without preventing user choice.

Accessibility must be considered in core UI contracts, not postponed until after every application is built.

---

## 19. Testing and quality standards

A feature is not complete because it compiles or because a UI screenshot looks correct.

### 19.1 Test levels

1. Unit tests for isolated components.
2. Interface/contract tests between subsystems.
3. Integration tests for service interactions.
4. Fault-injection tests for failure handling.
5. Security tests for privilege boundaries and malformed input.
6. Storage crash and recovery tests.
7. Package transaction tests.
8. QEMU boot and device tests.
9. Performance and memory tests.
10. Physical hardware tests.
11. Installer and upgrade tests.
12. User workflow tests.

### 19.2 Evidence required for completion

Every implementation task should report:

- What changed.
- Which requirements it addresses.
- Files and components changed.
- Build command and result.
- Tests run and exact results.
- QEMU or hardware environment.
- Known limitations.
- Security implications.
- Follow-up work.

Use the labels **specified**, **implemented**, **built**, **tested in QEMU**, **tested on physical hardware** and **released** accurately. These states are not interchangeable.

### 19.3 Definition of done

A milestone is done only when:

- Its interfaces and behaviour are documented.
- Implementation is committed on a feature branch.
- Relevant automated tests pass.
- Failure cases are tested.
- Security and permission boundaries are reviewed.
- The build is reproducible enough for the milestone.
- The result has been reviewed.
- README and related specifications match the implementation.
- No unsupported compatibility or performance claims are made.

---

## 20. Development environment and repository rules

### 20.1 Development and test environment

Use a reproducible cross-compilation environment. QEMU is the first target for boot and kernel iteration. Use serial output and GDB for early debugging. Physical hardware testing is required as hardware support expands.

Host build tools are development dependencies; they must not be confused with target OS dependencies.

### 20.2 Repository workflow

- Keep `main` protected where repository settings permit.
- Work in small feature branches.
- Keep commits focused and descriptive.
- Open pull requests with a clear summary and test evidence.
- Run CI before merge.
- Do not merge a failing build.
- Do not commit generated build output or secrets.
- Record architectural decisions.
- Update this README when approved requirements change.
- Never delete repository history or force-push shared branches as a routine cleanup operation.

### 20.3 Suggested future repository organization

This is a proposed organization only. It is not present yet and should be introduced incrementally after the architecture is approved.

- `boot/` — Bright Boot.
- `kernel/` — kernel architecture and subsystems.
- `hal/` — hardware abstraction.
- `drivers/` — hardware drivers.
- `core/` — core libraries and runtime.
- `system/` — system API, process, IPC and services.
- `storage/` — block devices, filesystem and volumes.
- `network/` — network stack and tools.
- `userspace/` — runtime and command-line tools.
- `desktop/` — native desktop shell and windowing.
- `apps/` — native applications.
- `store/` — package manager, repository and Store.
- `ai/` — Bright AI platform and integrations.
- `installer/` — installation and recovery.
- `security/` — security services and interfaces.
- `branding/` — text-only brand tokens and configuration; no images.
- `docs/` — architecture decisions, interface contracts and developer guides.
- `tests/` — test suites and test assets.
- `.github/workflows/` — CI and release workflows.

Do not create all these directories as empty placeholders. Add a directory when a real milestone needs it.

---

## 21. Roadmap — build in verifiable stages

The roadmap is ordered by dependency. Later stages must not be treated as complete simply because an earlier stage has a demo.

| Stage | Milestone | Main outcome |
|---|---|---|
| 0 | Architecture and specification | Approved platform contracts, threat model, toolchain decision and test plan. |
| 1 | Bright Boot | UEFI application loads and validates a test kernel image. |
| 2 | Kernel foundation | Original kernel entry, CPU setup, serial diagnostics and controlled halt/panic. |
| 3 | Memory management | Physical and virtual memory foundations with tests. |
| 4 | Interrupts, timers and scheduling | Interrupt handling and first scheduled execution contexts. |
| 5 | Processes and system interface | User/kernel boundary, process model and initial system-call contract. |
| 6 | IPC and service manager | Controlled local communication and supervised services. |
| 7 | HAL and drivers | Device discovery and initial virtual/physical device drivers. |
| 8 | Storage and filesystem | Block-device interfaces, filesystem prototype and recovery tests. |
| 9 | Networking | Initial network-device and protocol support. |
| 10 | User-space runtime and CLI | Native executable loading and useful system tools. |
| 11 | Package manager and repository | Verified package format, installation transactions and catalogue metadata. |
| 12 | Bright Desktop | Native graphics/windowing foundation, shell and basic session. |
| 13 | Native core apps | Files, Settings, Monitor, Terminal and essential desktop utilities. |
| 14 | AI platform | Local/cloud provider abstraction, permissions and application integration. |
| 15 | Engineering and developer catalogue | Port and validate selected tools, initially the six listed above. |
| 16 | Security platform | Security policy, permissions, audit, update trust and security interfaces. |
| 17 | Installer and recovery | Install to supported storage, first boot, update and recovery. |
| 18 | Alpha 0.1 integration | End-to-end tests, documented hardware support and bootable release image. |

### 21.1 First technical milestone

The first meaningful implementation milestone should be deliberately small:

**Bright OS 0.0.1 — UEFI kernel bring-up proof**

Acceptance criteria:

- Bright Boot is built as a UEFI application.
- It loads the original Bright kernel image.
- The kernel receives a documented boot information structure.
- The kernel writes a Bright OS identity and version to serial output.
- It reports detected CPU information and usable memory information to the extent supported.
- It handles a controlled halt or panic.
- It boots in a documented QEMU configuration.
- Automated tests validate the build artifacts and boot log.

This milestone is not a desktop, installer or usable OS release. It is a verified first boot foundation.

### 21.2 Alpha 0.1 release criteria

Alpha 0.1 should not be announced as a usable desktop OS until the release has, at minimum:

- A reproducible bootable image.
- Original Bright Boot and Bright Kernel.
- Documented supported hardware and firmware.
- Working process and memory foundations.
- A functional storage/filesystem path.
- A working native user-space runtime.
- A basic usable Bright Desktop.
- Essential native system tools.
- A safe installation or clearly labelled live/test environment.
- Verified update/recovery strategy appropriate to the release.
- Automated tests and QEMU boot evidence.
- Physical hardware test evidence for every advertised device.
- Known limitations and installation warnings.

If the project has not reached these criteria, call it a development image or technical preview, not a complete Alpha 0.1 desktop release.

---

## 22. Open engineering decisions

The following must be researched and decided with written Architecture Decision Records (ADRs) before implementation depends on them:

1. Exact Rust toolchain, target, linker and cross-compilation strategy.
2. UEFI boot protocol and kernel image format.
3. Kernel ABI and system-call design.
4. Monolithic kernel module boundary and driver isolation model.
5. Physical/virtual memory layout and allocator strategy.
6. Scheduler and process model.
7. IPC mechanism and message schema.
8. Service manager architecture.
9. Filesystem format and on-disk layout.
10. Encryption and key-management strategy.
11. Network stack implementation and initial protocol scope.
12. Executable format, dynamic linking and runtime ABI.
13. Graphics API, compositor/window manager and display driver model.
14. UI toolkit and native platform backend.
15. Package format, dependency solver and repository metadata.
16. Atomic update, rollback and recovery strategy.
17. User identity, authentication and authorization model.
18. Secure Boot and signing-key lifecycle.
19. Application sandbox and permission model.
20. Local AI runtime and supported model constraints.

An ADR should state the problem, options considered, decision, reasons, consequences, security implications, migration cost and validation plan. Do not silently turn a proposal in this README into a final technical decision.

---

## 23. Explicit exclusions and guardrails

Until separately approved, do not:

- Reintroduce Linux or a Linux distribution as the base.
- Create Home, Developer and Lite editions.
- Preinstall all engineering tools or large applications.
- Require an internet connection, cloud account or AI provider for core OS operation.
- Require a third-party AI coding agent to build or run Bright OS.
- Upload user files to cloud AI automatically.
- Store API keys in plaintext or log them.
- Run every installed application or service at startup.
- Claim support for hardware that has not been tested.
- Claim an application is ported just because its upstream source exists.
- Claim a system feature is implemented based on a mock-up.
- Use unverified upstream release files in the package repository.
- Automatically publish unreviewed AI-generated patches.
- Perform destructive disk operations without explicit confirmation.
- Run ordinary GUI applications with unrestricted administrator privileges.
- Treat successful compilation as proof of a working OS.
- Treat QEMU success as proof of physical hardware compatibility.
- Commit private signing keys, API keys or credentials.

---

## 24. Glossary

| Term | Meaning |
|---|---|
| Bright Boot | Bright OS UEFI boot component. |
| Bright Kernel | Original Bright OS kernel. |
| Bright HAL | Hardware abstraction layer. |
| Bright Driver | Driver built for Bright OS device interfaces. |
| Bright Core Libraries | Fundamental runtime and system libraries. |
| Bright System API | Documented interfaces exposed to user-space programs. |
| Bright Service Manager | Service lifecycle and supervision component. |
| Bright Desktop | Native graphical desktop environment. |
| Bright Store | Application catalogue and installation UI. |
| Bright Package Manager | Native package verification and transaction engine. |
| Bright Update | OS and application update interface/service. |
| Bright AI | Integrated local and cloud AI experience. |
| Bright Installer | Native installation and recovery environment. |
| ADR | Architecture Decision Record. |
| QEMU | Virtual machine/emulator used for development testing. |
| Alpha 0.1 | Initial Bright OS product milestone, subject to release criteria. |

---

## 25. Current project status

**Status: specification, plus milestones 0.0.1 (UEFI kernel bring-up), 0.0.2 (physical memory, ADR 0002), 0.0.3 (kernel page tables and W^X, ADR 0003), 0.0.4 (LAPIC timer, IRQ dispatch and round-robin threads, ADR 0004) 0.0.5 (ring-3 processes and the int 0x80 system interface, ADR 0005) 0.0.6 (IPC endpoints with capability handles and a supervised service manager, ADR 0006) 0.0.7 (PCI discovery, a driver model and a virtio entropy driver, ADR 0007) 0.0.8 (block devices, a virtio block driver and a crash-safe filesystem prototype, ADR 0008) and 0.0.9 (a virtio network driver and ARP resolution, ADR 0009) 0.0.10 (native BRX1 executables loaded from the volume, filesystem system calls, and the `echo`, `ls` and `cat` tools, ADR 0010) 0.0.11 (a SHA-256 verified package format, a catalogue, installs and removals as single filesystem transactions, ADR 0011) 0.0.12 (a GOP framebuffer in boot information layout 3, a pure window stack, and a scripted desktop session, ADR 0012) and 0.0.13 (an 8x16 text font, four core applications: Files, Settings, Monitor and Terminal, with settings stored on the volume, ADR 0013). 0.0.14 (the AI platform: a provider table, permission routing that denies by default, and an audit file; the only answering provider is a labelled test responder, and no model or cloud transport exists yet, ADR 0014), 0.0.15 (the engineering application catalogue: a manifest for the six applications, all `planned`, and a validator that refuses any compatibility claim without a test record, ADR 0015), and 0.0.16 (a default-deny security policy enforced in the terminal, the Files window and package installs, update rules that refuse rollback, and an audit trail of decisions; no package signing yet, ADR 0016), and 0.0.17 (an installer and recovery record on the volume: fresh install, first boot, trial boots of a simulated staged release, and rollback after three failed trials; no real-disk installer or update source yet, ADR 0017). 0.0.18 (a polled PS/2 keyboard and an interactive shell over the emulated keyboard: `help`, `echo`, `ls`, `cat`, `get`, `set`, `mem`, `uptime`, `ask`, `audit`, `run` and `exit`, running as a default-deny subject of the security policy, ADR 0018), and 0.0.19 (a SATA disk through AHCI with polled sector reads and writes and a cache flush, a GUID Partition Table reader with CRC checks, and a write gate that allows writes only inside a partition named `BRIGHT-TEST`, ADR 0019), and 0.0.20 (a disk installer that erases the SATA disk only after the user types the exact confirmation phrase, then writes a GUID Partition Table with an EFI System and a Bright volume partition and verifies it by reading it back; the partitions are not formatted and the disk is not bootable yet, ADR 0020), and 0.0.21 (disk selection: up to four SATA disks, `disks` and `install N` to describe one, a phrase that names the disk number, and a refusal to erase a FAT boot medium; the boot disk is refused by its SATA port, ADR 0022). and 0.0.22 (the loader records the SATA port the image was booted from in boot information layout 4, read from the EFI device path; the installer refuses to erase that disk, and refuses every erase if the boot device cannot be identified, ADR 0022). ADRs 0002 to 0022 are pending review. Tested in QEMU only, not on physical hardware. Honest limits: the AI answer comes from a labelled test responder, not a model; the update in ADR 0017 is a simulated release number checked against a real package digest, with no update source; the catalogue applications are planned entries, not ported software; there is no pointer input, no USB keyboard support, no interrupt-driven input, and the installer only lays out partitions: the disk is not formatted or bootable yet.**

| Item | Current status |
|---|---|
| Repository | Milestone 0.0.1 adds `boot/`, `kernel/`, `common/`, `tests/qemu/`, `docs/`, and a `Makefile`. Image assets remain excluded. |
| Root README | This document is the complete current Bright OS product and engineering specification. |
| Bright Boot 0.0.2 | Built (`make`) and tested in QEMU+OVMF on x86-64 with the boot-information contract v2 and a normalized physical memory map. Kernel integrity validation and Secure Boot are not implemented. Not tested on physical hardware. |
| Bright Kernel 0.0.3 | Built and tested in QEMU at 256 MiB and 2 GiB: serial identity, boot-info v2 validation, CPU vendor and brand, normalized memory map, frame allocator with self-test (ADR 0002), kernel-owned page tables with W^X and a page-fault test (ADR 0003). Both ADRs pending review. No higher-half kernel, heap, scheduler, drivers or user mode yet. Not tested on physical hardware. |
| Bright Kernel 0.0.4 | Built and tested in QEMU at 256 MiB and 2 GiB: kernel-owned GDT, 256-entry IDT, LAPIC timer calibrated against the PIT with the legacy PIC masked, 1 kHz tick, sleep and round-robin scheduling of kernel threads with per-thread stacks and guard pages (ADR 0004), and a guard-page write fault as the final test. Kernel-mode only, no IST stacks, so a real stack overflow would not be recovered. ADR 0004 pending review. Not tested on physical hardware. |
| Bright Kernel 0.0.5 | Built and tested in QEMU at 256 MiB and 2 GiB: ring-3 segments and TSS, a DPL-3 `int 0x80` gate with the v1 system calls `SYS_WRITE` and `SYS_EXIT` (`docs/interfaces/syscall-v1.md`), user pages with a user bit (ADR 0005), a process that writes and exits, and a process that is killed when it writes to kernel memory while the kernel keeps running. One shared address space; per-process page tables deferred. ADR 0005 pending review. Not tested on physical hardware. |
| Bright Kernel 0.0.6 | Built and tested in QEMU at 256 MiB and 2 GiB: IPC endpoints with per-process capability handles, blocking receive and direct delivery, bounded queues (`SYS_SEND`, `SYS_RECV`), and a kernel service manager that starts a logger and client over IPC and restarts a failing service to its limit (ADR 0006). Built-in services are assembly programs embedded at build time. One shared address space still; per-process page tables and memory reclamation deferred. ADR 0006 pending review. Not tested on physical hardware. |
| Bright Kernel 0.0.7 | Built and tested in QEMU at 256 MiB and 2 GiB with `-device virtio-rng-pci`: PCI enumeration of bus 0 (mechanism 1), a compiled-in driver table matched by vendor and device, and a legacy virtio entropy driver that uses DMA memory from the frame allocator, polls its used ring, and passes a two-read self-test (ADR 0007). No interrupts, no ECAM, no buses beyond 0, no IOMMU, no driver isolation. Not tested on physical hardware. |
| Bright Kernel 0.0.8 | Built and tested in QEMU at 256 MiB and 2 GiB with a 4 MiB `virtio-blk` disk (legacy transport, MSI-X off): a polled virtio block driver with capacity read from device config, a sector-validated block layer, and BFS, a prototype filesystem with two CRC-32 superblock slots and copy-on-write commits. The self-test checks that uncommitted data stays invisible after remount, that a corrupted newest superblock falls back to the previous generation, and that a multi-sector file round-trips. No flush (no `VIRTIO_BLK_F_FLUSH`), no journal, one flat directory, contiguous files, 15 files max. Not safe for real disks until flush is implemented. ADR 0008 pending review. Not tested on physical hardware. |
| Bright Kernel 0.0.9 | Built and tested in QEMU at 256 MiB and 2 GiB with `-netdev user` and a legacy `virtio-net` device: MAC read from device config, polled receive and transmit queues, and a static guest address (10.0.2.15). The kernel resolves the QEMU gateway (10.0.2.2) over ARP and prints its MAC. Ethernet and ARP only: no IP, ICMP, UDP or TCP, no interrupts, no DHCP, unauthenticated ARP cache. ADR 0009 pending review. Not tested on physical hardware. |
| Bright Kernel 0.0.10 | Built and tested in QEMU at 256 MiB and 2 GiB. The kernel installs `echo`, `ls` and `cat` as BRX1 executables on the volume and runs them from disk as ring-3 processes with an argument string (ADR 0010). New system calls list the volume and read files by range (`SYS_FS_LIST`, `SYS_FS_READ`). The boot test runs a fixed set of commands; there is no interactive shell, because the kernel has no keyboard or serial input yet. Not a shell, not a package manager, no permissions or path hierarchy. Not tested on physical hardware. ADR 0010 pending review. |
| Bright Kernel 0.0.11 | Built and tested in QEMU at 256 MiB and 2 GiB. A host tool (`bpk`) builds BPK1 packages and the catalogue from the same pure modules the kernel uses. The kernel publishes its repository to the volume, rejects a tampered package (catalogue digest and payload digest), installs `hello` as one filesystem transaction, runs it, and removes it. Files installed by a package are recorded in a registry; a new file may not replace another owner's file. Integrity is SHA-256; the repository is local (embedded at build time), and the catalogue and packages are not signed, so authenticity is not established. Not a network repository and not a dependency resolver. ADR 0011 pending review. Not tested on physical hardware. |
| Bright Kernel 0.0.12 | Built and tested in QEMU at 256 MiB and 2 GiB. Boot information layout 3 carries the GOP framebuffer (base, size, mode, pitch, 32-bit format). The kernel maps it uncached and outside RAM only, then runs a scripted desktop session: a background, a taskbar and two windows with title strips, a focus change through a pure z-ordered window stack, hit testing, and pixel readbacks. No text rendering, no keyboard or pointer input, no applications. ADR 0012 pending review. Not tested on physical hardware. |
| Bright Kernel 0.0.13 | Built and tested in QEMU at 256 MiB and 2 GiB. An 8x16 font generated from DejaVu Sans Mono draws text in windows. Four core applications read kernel state: Files (volume listing), Settings (a settings file on the volume, written with defaults on first boot), Monitor (memory, threads, uptime, filesystem) and Terminal (a fixed script of commands, including a `set` that rewrites the settings file). Serial log lines are kept whole across threads. No keyboard or pointer input, so the terminal cannot take typed commands yet. ADR 0013 pending review. Not tested on physical hardware. |
| Bright Kernel 0.0.14 | Built and tested in QEMU at 256 MiB and 2 GiB. An AI platform layer: a provider table (a labelled test responder, an unavailable local model and an unavailable cloud API), routing that grants nothing without a permission and never sends a local request to a cloud provider, and an audit file of decisions. The Terminal's `ask` is answered by the test responder; `cloud ask` is denied for lack of the cloud permission. No model runtime, no cloud transport. ADR 0014 pending review. Not tested on physical hardware. |
| Bright Kernel 0.0.15 | Built and tested in QEMU at 256 MiB and 2 GiB; the kernel is unchanged apart from the version. Adds the engineering catalogue (`catalog/engineering.txt`) and a validator with 26 tests (`make catalogue`). All six applications are `planned`: no upstream source has been retrieved or verified, and no application runs on Bright OS. ADR 0015 pending review. |
| Bright Kernel 0.0.16 | Built and tested in QEMU at 256 MiB and 2 GiB. A default-deny security policy for applications (terminal, files, settings, monitor, installer). Enforced for settings writes, AI requests, reads, and package install and remove. Package updates must be newer than the installed version, and unsigned packages need an explicit grant; no signature verifier exists yet. Decisions are written to an audit file and echoed to serial. ADR 0016 pending review. Not tested on physical hardware. |
| Bright Kernel 0.0.17 | Built and tested in QEMU at 256 MiB and 2 GiB. A system record on the volume: fresh install, first boot, and a staged release with trial boots and rollback after three failed trials. The staged release is simulated; its payload (hello.bpk) is checked against its catalogue digest. Rollback covers only the volume's release record; the kernel on the boot partition is not updated. No real-disk installer. ADR 0017 pending review. Not tested on physical hardware. |
| Bright Kernel 0.0.18 | Built and tested in QEMU at 256 MiB and 2 GiB. A polled PS/2 keyboard driver and an interactive shell typed through the emulated keyboard, with the shell running as a default-deny subject of the security policy. Keyboard input is polled, not interrupt-driven; only the PS/2 port is supported; the AI answer is the labelled test responder. ADR 0018 pending review. Not tested on physical hardware. |
| Bright Kernel 0.0.19 | Built and tested in QEMU at 256 MiB and 2 GiB. A SATA disk through an AHCI controller (polled, one disk, one sector per command, cache flush after writes), identified by IDENTIFY DEVICE. A GUID Partition Table reader with header and entry CRC checks. A write gate that permits writes only inside a partition named BRIGHT-TEST; the self-test confirms that a write to the partition table is refused. No installer, no partition creation, no interrupt-driven I/O. ADR 0019 pending review. Not tested on physical hardware. |
| Bright Kernel 0.0.20 | Built and tested in QEMU at 256 MiB and 2 GiB. A disk installer: `install` shows the disk and the exact phrase to type, and writes nothing until it matches. It then writes a protective MBR, a primary and backup GUID Partition Table (CRC-checked), an EFI System partition and a Bright volume partition, reads them back, and an independent host parser checks the image. The partitions are not formatted; the disk is not bootable. Installs are audited and need the installer grant. ADR 0020 pending review. Not tested on physical hardware. |
| Bright Kernel 0.0.21 | Built and tested in QEMU at 256 MiB and 2 GiB with three SATA disks (one with a partition table and a test partition, one blank, one FAT boot medium). Disks are numbered; `disks` lists them, `install N` describes one, and erasing requires the phrase for that disk number. FAT boot media are refused. The boot disk of a real GPT machine is not identified exactly. ADR 0021 pending review. Not tested on physical hardware. |
| Bright Kernel 0.0.22 | Built and tested in QEMU at 256 MiB and 2 GiB. The boot medium is a GUID Partition Table disk with an EFI System partition, as on a real machine. The loader reports the SATA port it booted from (boot information layout 4); the installer lists that disk as the boot disk and refuses to erase it, and refuses all erases if the boot device cannot be read. Only bus 0 is scanned; a boot device behind a PCI bridge is not identified. ADR 0022 pending review. Not tested on physical hardware. |
| Toolchain | Milestone 0.0.1 uses C with gnu-efi and gcc, an exception to the Rust preference recorded in `docs/adr/0001-toolchain-for-milestone-0.0.1.md` and awaiting review. |
| HAL and drivers | Not implemented. |
| System libraries and services | Not implemented. |
| Filesystem and networking | Not implemented. |
| Package manager and Bright Store | Not implemented. |
| Bright Desktop | Not implemented. |
| Native applications | Not implemented. |
| Bright AI | Not implemented. |
| Engineering application ports | Not implemented. |
| Security platform | Not implemented. |
| Installer and recovery | Not implemented. |
| Logo/image assets | None; image assets are intentionally excluded from the repository. |
| Bootable ISO | Not built from this clean baseline. |
| Hardware compatibility | Not yet established from this clean baseline. |

The repository's historical Git commits may still exist, but they are not the specification for the current independent Bright OS direction. This README is the current product brief. If historical material is consulted, reject any conflict with the requirements in this document unless the project owner explicitly changes the direction.

---

## 26. Final direction

Build Bright OS as a genuinely independent operating system, one verified subsystem at a time.

The result should be lightweight at its core, capable when users install additional tools, secure by design, useful offline, extensible for developers and engineers, and visually consistent under the Bright identity.

**One operating system. One coherent platform. Built from the ground up.**

> **Bright OS — Born in Africa. Build for the One.**
