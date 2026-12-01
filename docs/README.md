# Documentation

Published **v1.6.5-experimental**: [loading and first-run tile](development/LOADING.md), [Issue #12 regression audit](development/ISSUE12_REGRESSION_AUDIT_2026-12-01.md), [mechanism audit and fixes](development/MECHANISM_AUDIT_2026-11-27.md), [raw-HID contract and safety policy](development/RAW_HID_REPORT.md). The previous 1.0.0 receipt remains historical.

The [v1.6.5-experimental prerelease](https://github.com/MNeroba/SteamController-PS5/releases/tag/dev/v1.6.5-experimental) fixes the identified first-run source regression. FW 13.60 hardware behavior remains unverified.


Start with the [project overview](../README.md) and [current status](../project-memory/CURRENT_STATUS.md). Current published prerelease: [v1.6.5-experimental](https://github.com/MNeroba/SteamController-PS5/releases/tag/dev/v1.6.5-experimental). [Loading](development/LOADING.md), [build](BUILDING.md), [tile](development/SETTINGS_TILE.md) and [VDA/storage checklist](development/VDA_PENDING.md) describe the current version. Dated reviews and archived specifications retain the versions and results they actually reviewed.

| Area | Read |
| --- | --- |
| Development | [Fresh build and host checks](BUILDING.md) · [DEV prerelease](development/DEV_RELEASE.md) · [Changelog](../CHANGELOG.md) · [Loading/configuration](development/LOADING.md) · [PS5 settings tile](development/SETTINGS_TILE.md) · [File audit](development/REPOSITORY_AUDIT.md) · [Contribution rules](../CONTRIBUTING.md) · [Public-repository preparation](development/PUBLIC_READINESS.md) |
| Architecture | [Core/runtime contracts](ARCHITECTURE.md) · [Foundation selection](BASE_SELECTION_ADR.md) · [Mapping UI](WEBUI_REMAP.md) |
| Evidence | [Feature status](../STEAM_CONTROLLER_2026.md) · [Test plan](TEST_PLAN.md) · [Hardware matrix](../project-memory/HARDWARE_MATRIX.md) · [Memory index](../project-memory/README.md) |
| Research | [BLE, identity and platform plan — 28 November](research/BLE_IDENTITY_PLATFORM_2026-11-28.md) · [Runtime/SDK comparison — 3 November](development/UPSTREAM_RUNTIME_COMPARISON.md) · [Sources and evidence](SOURCES_AND_EVIDENCE.md) · [BLE feasibility](BLE_FEASIBILITY.md) · [BLE decision](BLE_DECISION.md) |
| Security | [Reporting policy](../SECURITY.md) · [Runtime safety review](development/PUBLIC_RUNTIME_REVIEW.md) · [Library VDA contract/tester checklist](development/VDA_PENDING.md) · [LAN/enrollment/recovery](development/LOADING.md) |
| Legal | [GPL text](../LICENSE) · [Provenance/pinned sources](PROVENANCE.md) · [Controller artwork notice](../payload/web/controllers/NOTICE.md) · [Icon license](../payload/web/icons/LICENSE.txt) |
| Archive | [Original full execution specification](archive/CODEX_TASK-1.1.md) · [Historical build notes](archive/BUILDING-history.md) · [Upstream documents](archive/upstream/README.md) |

Active engineering documents keep stable paths to preserve evidence links. Source files remain in their current directories; there is no cosmetic ABI/module relocation.
