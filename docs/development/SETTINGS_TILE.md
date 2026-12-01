# Settings tile — one ELF, experimental

The controller payload embeds a 512×512 version of the owner-supplied image and all launcher metadata. No companion ELF or external runtime asset is required.

1. Load the development ELF with an independently confirmed compatible loader. On first startup, the background worker checks a post-success registration marker plus exact embedded assets and requests per-title registration when the tile is absent, stale or still unregistered. If the per-title API is unavailable, it leaves the title files alone.
2. Check **Media → Steam Controller Settings** on the console. A successful installer response is not proof of visibility or operation on your firmware.
3. Open the tile on the PS5; it opens `http://127.0.0.1:8090/` while the payload is running. There is no pairing code. Phones, PCs and other LAN devices cannot access this loopback listener.
4. If automatic registration failed, use an already available PS5 browser/launcher to open that URL and choose **Settings & help → Create tile on PS5**. If the per-title API is unavailable, the WebUI asks separately whether to use the global installer. Do not repeatedly reload while VDA registration or cleanup is unresolved.

The tile is persistent app metadata, not a boot service. After reboot, start the ELF normally. No PKG/FPKG or separate image upload is required. FW13.60, automatic registration and browser behavior remain **NOT_RUN** on physical hardware.

## Safety and errors

Automatic startup and the first manual request are both limited to `sceAppInstUtilAppInstallTitleDir`. If that API is missing, a second confirmation in the PS5 WebUI discloses that the global installer may register other applications staged in `/user/app`. The server requires the separate same-origin loopback POST body `INSTALL SCPS50001 ALLOW GLOBAL`. The phone session cannot call the tile endpoint. With consent, the adapter calls `AppInstallAll` only when TitleDir is unavailable and after staging and syncing the exact tile assets. A TitleDir error stays visible and does not trigger the fallback.

Symbols are resolved by NID first, then by name. The initialization and termination NIDs are `540lotO7oHE` and `kLLazhNh6d4`. The pinned 13.60 export inventory records TitleDir (`Wudg3Xe3heE`) as a historical 3.20 forwarder and lists InstallAll (`+scQA5stvjs`) as a 13.60 export with an unknown signature. Issue #11 reports that TitleDir did not resolve on one FW 13.20 console. The firmware range and scope of actual global registration effects remain unverified.

The parent `/user/app` must have the expected owner and may allow group write (`0770` in the report). World write is rejected. `SCPS50001`, `sce_sys` and their files keep strict ownership and write-permission checks. File permission failures are reported separately from directory-open errors.

First install reserves `SCPS50001` using `mkdirat`, which cannot replace an existing entry. The final directory must pass the owner-marker check before staging. Before registration the installer verifies that the title name still points to the staged directory. Files are created exclusively and existing files are reused only when the bytes match. A crash before the owner marker is complete can leave an unclaimed directory that retries leave untouched; the installer does not erase it to force recovery. Once the owner marker and exact assets exist, a crash or platform error during registration is retryable: the next attempt revalidates the files and registers again. Legacy `SCPS50001.partial` entries are left untouched. Owned assets are retained on platform failure for a safe retry.

The installer is an optional dynamic module. Missing capability or failed initialization leaves files untouched. A termination error is reported separately and future requests remain available. This path writes the title's own metadata, icon, lock and markers. It adds no credential changes, app database edits, Shell patches or radio action.

Remove the tile using its normal console **Options → Delete** action. Native uninstall ABI calls and recursive filesystem removal are intentionally absent from the implementation. If the console leaves owned assets, identical files may be reused; conflicting leftovers cause a safe refusal and require a separately reviewed manual repair. Do not delete other titles to resolve a collision.

## Evidence

API/schema references and image hashes: [PROVENANCE.md](../PROVENANCE.md). Software tests cover the filesystem transaction, mocked native control flow, real HTTP loopback/Host/origin/method/body gates and browser confirmation/retry presentation. They do not exercise the console installer ABI. [H-13](../TEST_PLAN.md#h-13--optional-settings-tile-on-measured-fw-1360) requires physical-console validation. Keep stock DualSense available and record exact errors rather than assuming upstream firmware claims apply.
