# Bright OS Security & Engineering Platform

**Status:** Architecture baseline  
**Target:** Bright OS Alpha → subsequent releases  
**Base:** Debian GNU/Linux (Trixie direction), systemd, Qt 6/QML, Bright Desktop  
**Principle:** Parrot-class capability coverage with an original Bright OS experience.

## 1. Product direction

Bright OS will provide a broad security-research, privacy, digital-forensics, software-development and engineering environment. It will combine:

1. Original Bright applications for discovery, orchestration, configuration, reporting and education.
2. Established upstream professional tools integrated through Debian packages, Flatpak where appropriate, and separately maintained upstream packages only when necessary.
3. A consistent Bright interface, design system, launcher taxonomy, package metadata and permission model.

Bright OS must not copy Parrot OS branding, artwork, source code or proprietary assets. Compatibility means comparable capability coverage, not copying another distribution.

## 2. Capability catalogue

The catalogue is a coverage target, not a promise that every named tool is available in every Debian release. Before a tool is added to an install set, verify its current package name, architecture, upstream status, licence, maintenance state, dependencies and suitability for Debian Trixie.

| Domain | Capabilities | Candidate upstream tools |
|---|---|---|
| Network discovery and diagnostics | Host discovery, port/service inventory, routing and DNS diagnostics | Nmap, Netcat, traceroute, mtr, dnsutils |
| Packet analysis | Capture, inspect, filter and explain network traffic | Wireshark, tshark, tcpdump |
| Wireless assessment | Discover wireless networks and inspect supported wireless interfaces | Kismet, Aircrack-ng |
| Web and API security | Proxy-based inspection, passive/active checks, API testing | OWASP ZAP, Burp Suite Community (upstream distribution) |
| Vulnerability assessment | Identify known exposures and produce reviewable findings | OpenVAS/Greenbone components where packaging and resource costs permit; Nuclei only after provenance and template policy review |
| Password and hash auditing | Audit password strength and supported hashes in authorised test datasets | John the Ripper, Hashcat |
| Digital forensics | Disk/file-system examination, evidence indexing and case workflows | The Sleuth Kit, Autopsy |
| Memory and incident response | Memory artefact analysis, triage and incident collection | Volatility 3, YARA |
| Reverse engineering | Static analysis, disassembly and binary inspection | Ghidra, Radare2/rizin |
| Debugging | Source and native binary debugging | GDB, strace, ltrace |
| Cryptography | Encryption, key and certificate inspection, secure hashing | GnuPG, OpenSSL, age |
| Privacy | Privacy-preserving browsing and network access | Tor Browser (distribution and update policy to be verified), torsocks |
| System hardening | Firewall, access control, audit and security posture review | firewalld, AppArmor, auditd, Lynis |
| Containers and isolation | Reproducible test environments and isolated workloads | Podman, Distrobox, bubblewrap |
| Software development | Editors, compilers, interpreters, version control and build systems | Git, GCC, Clang, Python, OpenJDK, CMake |
| Embedded and electronics | Firmware development, board tools and circuit design | Arduino CLI, PlatformIO (upstream packaging review), KiCad |
| Cloud and infrastructure | Container, infrastructure and API tooling | Podman, kubectl (optional), Terraform/OpenTofu (package provenance review) |

### Catalogue rules

- Keep a machine-readable catalogue with stable Bright tool IDs, display names, category, package source, package names, architectures, edition defaults, optional dependencies, licence, upstream URL, privilege requirements and validation status.
- Mark each entry as one of: `verified`, `candidate`, `unavailable`, or `blocked`. Never show a candidate as installed or available.
- Prefer Debian-signed packages and official repositories. Use Flatpak primarily for desktop applications, not privileged low-level tools.
- Do not add unverified third-party repositories or silently download executable installers.
- Avoid abandoned, duplicate, unnecessarily heavyweight or unmaintained tools.
- Keep optional and large tools out of Lite's base image; make them discoverable through Bright Store.

## 3. Original Bright applications

| Bright application | Responsibility |
|---|---|
| Bright Security Centre | Security workspace, category browser, tool status, authorised assessment projects and reports |
| Bright Network Manager | Network interfaces, routes, DNS, diagnostics and safe network inventory |
| Bright Web Inspector | Guided web/API inspection workspace integrating supported upstream scanners and proxies |
| Bright Forensics | Case creation, evidence inventory, hashes, chain-of-custody notes and analysis launch |
| Bright Reverse Studio | Binary project workspace, metadata, strings, disassembly/debugger launch and notes |
| Bright Privacy Centre | Firewall status, privacy controls, Tor status, sandbox profiles and privacy guidance |
| Bright System Auditor | Hardening checks, update status, service exposure and remediation guidance |
| Bright Developer Studio | Git, compilers, language runtimes, build tools and embedded-development integrations |
| Bright Store | Search, install, update and remove verified tools and tool groups |

These applications are orchestration and usability layers. They must not pretend to replace mature upstream tools where a native tool is the better interface.

## 4. Integration architecture

- **Catalogue:** version-controlled metadata describing tools and groups.
- **Package adapter:** an unprivileged Bright service that resolves catalogue IDs to approved package operations.
- **Privilege boundary:** package installation and privileged system actions go through PolicyKit and narrowly scoped helpers. Never run the graphical shell or tool UI as root.
- **Execution:** launch tools as the logged-in user by default. Elevation must be explicit, narrow, visible and time-limited where possible.
- **Results:** save reports and project metadata in user-owned locations with clear export formats.
- **Audit trail:** record package changes and privileged actions without collecting unnecessary personal data.
- **Health checks:** distinguish installed, missing, unsupported, outdated and failed states.
- **Offline behaviour:** catalogue browsing and already-installed tools must remain usable without a cloud account. Package installation may require configured repositories or locally available packages.

## 5. Edition policy

| Edition | Default experience | Optional capability |
|---|---|---|
| Home | Privacy basics, firewall controls, network diagnostics, developer essentials | Specialist security groups through Bright Store |
| Developer | Broad development, network analysis, web testing and selected reverse-engineering tools | Forensics, wireless and larger assessment suites |
| Lite | Lightweight system tools and minimal security essentials | On-demand specialist tools; no heavyweight suite by default |

All editions share the Bright brand, application design language, settings identity and catalogue. Edition profiles control defaults; they do not fork the application implementations.

## 6. Safe-use and trust requirements

- Clearly state that testing must be limited to systems and networks the user owns or is explicitly authorised to assess.
- Provide safe local labs, sample files and intentionally vulnerable training targets as opt-in learning material.
- Do not provide one-click actions that target public IP ranges, third-party accounts or arbitrary external systems.
- Make target scope visible before a scan or test begins; require confirmation for intrusive tests.
- Do not store credentials, packet captures or forensic evidence in telemetry.
- Preserve forensic originals: work on verified copies, calculate hashes and record acquisition details.
- Make destructive actions, evidence changes, password resets and data removal require explicit confirmation.
- Keep tool licences, notices and upstream attribution available from each tool's details page.

## 7. Performance and image policy

- Do not install every tool in the base ISO. Use curated package groups and on-demand installation.
- Keep Lite's memory, disk and startup budgets separate from Developer's.
- Resolve dependencies before installation and show estimated download/disk impact.
- Test package availability and image size on the actual Debian release and architecture.
- Keep the base OS bootable and usable if optional security tools fail to install.
- Run automated checks for catalogue schema, package-name validity, duplicate packages, missing licences and edition-policy violations.

## 8. Delivery sequence

1. Establish and review this architecture and catalogue.
2. Implement the machine-readable catalogue and validation tests.
3. Implement the safe package adapter and package-group manifests.
4. Build the Bright Security Centre shell and tool detail pages.
5. Integrate one domain at a time, beginning with network discovery and packet analysis.
6. Add forensics, reverse engineering, privacy and development integrations.
7. Integrate with Bright Store, Launcher, Settings and edition profiles.
8. Build images, test installation and upgrades, validate tool launch and privilege boundaries, and measure Lite resource use.

## 9. Acceptance criteria

- Every catalogue entry has verified provenance, licence, package mapping and architecture support before being installable.
- A user can discover, install, update, launch and remove a supported tool through Bright interfaces.
- Package operations require appropriate authorization and never elevate the desktop shell.
- Failed or unavailable packages are reported honestly and do not break the base system.
- Tool groups can be installed independently and removed without removing unrelated user data.
- Home, Developer and Lite share one catalogue and codebase while respecting their resource profiles.
- Tests cover catalogue validation, package planning, privilege denial, install failure, offline states and UI status.
- ISO tests confirm the selected edition defaults and verify that optional tools are not accidentally pulled into Lite.
