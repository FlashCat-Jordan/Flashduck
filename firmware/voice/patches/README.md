# Component patches

ESP-IDF downloads the pinned managed components into `managed_components/`
(that directory is generated and git-ignored). A few firmware-level fixes live
in `patches/` instead of a fork of the upstream component:

| Patch | Target | What it fixes |
|---|---|---|
| `01-esp-wifi-connect-prescan.patch` | `78/esp-wifi-connect` 3.3.1 (`wifi_configuration_ap.*`) | Probe the Wi-Fi list **once before the config SoftAP starts** and remove the 10 s APSTA scan loop. Scanning while phones are associated pulled the radio off the AP channel, which made the captive portal page load slowly/time out and stopped iPhone from offering the login sheet. Also hardens the portal HTTP server and logs request timings. |
| `02-portal-gzip.patch` | `78/esp-wifi-connect` 3.3.1 | Generate a gzip copy of the 78 KB config page (17.6 KB) and serve it to clients that send `Accept-Encoding: gzip`, plus a shorter beacon DTIM so power-saving phones pull the page quickly. The generated `include/portal_html_gz.h` is part of the patch. |
| `03-scan-tune-channel.patch` | `78/esp-wifi-connect` 3.3.1 | Shorten the pre-AP scan dwell to 60-120 ms per channel (the SoftAP appears ~1 s sooner), pick the quietest of channels 1/6/11 from the scan results, raise the portal HTTP task priority and demote the per-query DNS log to DEBUG. |

## How the patches are applied

`scripts/build.py` resolves dependencies (CMake configure), then runs
`scripts/patch_components.py` before compiling — on a clean checkout this is
automatic:

```bash
cd firmware/voice
python3 scripts/build.py flashduck --name flashduck --language zh-CN \
  --wake-word wn9_xiaoyaxiaoya_tts2
```

For a bare `idf.py` workflow, apply them after dependencies are downloaded:

```bash
idf.py reconfigure          # downloads managed_components/
python3 scripts/patch_components.py
idf.py build
```

The script is idempotent: it skips patches that are already applied and fails
loudly if a patch no longer matches the resolved component. Use
`python3 scripts/patch_components.py --check` to only verify.

## Why the version is pinned

`main/idf_component.yml` pins `78/esp-wifi-connect: ==3.3.1` because these
patches match that exact release. Bumping the component requires re-basing the
patches (the upstream scan/httpd code is what they change).

`03-portal-gzip.patch` embeds the compressed page generated from
`78/esp-wifi-connect` 3.3.1 `assets/wifi_configuration.html`
(`gzip -9 -n`). If the page changes upstream, regenerate that header.

## Upstream context

The 10 s APSTA scan loop exists unchanged in 3.3.2, 3.3.3 and 4.0.0. An
upstream attempt to replace it with a pre-scan (PR #26) was closed unmerged,
so this repository carries the fix locally.
