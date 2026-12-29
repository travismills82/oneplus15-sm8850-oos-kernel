# OnePlus 15 SM8850 kernel

Authorized Android/Linux kernel development for the OnePlus 15
(`infiniti` / Canoe / Qualcomm SM8850), Android 16, and firmware-specific
OxygenOS/ColorOS 16 and 17 releases.

Kernel releases are firmware-specific. Never cross-flash a boot image merely
because it targets the same phone family; each OxygenOS build has its own
kernel, module, FBE/user0, and boot-container contract.

## Current source

The ARM64 GKI source no longer includes KernelSU or SUSFS. The release notes
below describe previously built images. Their device test results apply only
to those images.

## Previous release: Linux 6.12.117 (boot.img only)

This release includes the Linux stable .116 to .117 interval: 1,525 individual imports,
ten already-present equivalents and one coherent infrared prerequisite, with
seven separate ColorOS KABI preservation commits. Upstream authorship and
commit order remain reviewable; no squash, CRC forcing or security-check bypass.

The exact tested `6.12.117-android16-6-o-g9218fe3f104b-4k` boot image passed
full read-back, Android/PIN/user0 FBE, F2FS inlinecrypt, stock dm-verity and the
1,070-module stock compatibility oracle on **CPH2747_17.0.0.102(EX01)**.
All 691 actually loaded module build IDs match stock. The owner reports
radios, camera/video, calls, fingerprint and USB sharing working. KernelSU/SUSFS,
Droidspaces prerequisites and built-in CAKE/FQ/FQ-CoDel remain operational;
production network policy is unchanged. Stock GPU/GEAS, DLKM and KernelSU
init_boot are untouched.

This is a **scoped normal release**, not full stable or GKI qualification.
Enforced GKI remains **FAIL: 45 unchanged prior + eight reviewed new difference
owners**. Known HFI/HBP/eBPF warnings, QCOM suspend/timekeeping and UFS telemetry
limitations remain disclosed. OTG storage, separate audio recording, TWRP
decrypt, repeated boots, unplugged idle/deep suspend and extended power/stability
are not qualified by these results. One phone's test does not prove universal
firmware or regional compatibility.

Only the exact tested `boot.img`, checksums, manifest and instructions are
published. No DLKM, vbmeta, init_boot or unqualified recovery ZIP is supplied;
old .115 ZIPs contain different kernels. The previous .116 CAKE release remains
available as a firmware-matched rollback. No image was rebuilt for publication.

[Download Linux 6.12.117](https://github.com/travismills82/oneplus15-sm8850-oos-kernel/releases/tag/coloros17.0.0.102-linux-6.12.117) ·
[Installation, rollback and limitations](docs/releases/coloros17.0.0.102-linux-6.12.117/README.md) ·
[Integration/ABI record](docs/validation/firmware-17.0.0.102/coloros1700102-linux-6.12.117-integration-20261111.md) ·
[Physical canary and owner results](docs/validation/firmware-17.0.0.102/coloros1700102-linux-6.12.117-physical-canary-20261111.md).

## Repository layout

| Path | Purpose |
|---|---|
| `kernel_platform/common/` | ACK/GKI kernel and ABI/KMI definitions |
| `kernel_platform/soc-repo/` | Canoe build targets, configuration, and module policy |
| `kernel_platform/qcom/` | Qualcomm integration and device-tree inputs |
| `kernel_platform/oplus/` | Oplus build/configuration integration |
| `vendor/` | Qualcomm, OnePlus/Oplus, NXP, and ST source inputs |
| `tools/` | Repository validation and release tooling |
| `docs/` | Qualification, compatibility, and release evidence |

No generated output, private key, device backup, or proprietary firmware
payload belongs in source control.

## GitHub Actions

Open **Actions**, select a workflow and choose **Run workflow** on the desired
branch. Both workflows use the commits under `kernel_platform/prebuilts/` in
`oneplus_15.xml` and share a cache keyed by the manifest and download script.
A cache miss fetches the pinned commits directly from AOSP and CodeLinaro.

- **Download OnePlus 15 prebuilts** warms the cache and publishes
  `oneplus15-prebuilts` for three days (about 6.5 GB compressed, 19 GiB
  extracted). After unzipping the artifact, run
  `sha256sum -c SHA256SUMS` and extract the `.tar.zst` at the repository root
  with `tar --zstd -xf oneplus15-prebuilts.tar.zst` to preserve symlinks and modes.
- **Build OnePlus 15 kernel** runs independently. It builds the selected
  branch's `//common:kernel_aarch64` with Kleaf's default DDK headers.
  This GKI build does not require the external Oplus device tree or
  produce vendor modules. The workflow publishes `Image`,
  `Image.gz`, `Image.lz4`, `System.map`, `Module.symvers`, `kernel.config` and `SHA256SUMS`
  for 14 days. These are raw build outputs. Creating a flashable `boot.img`
  requires a matching firmware container and separate device validation.

### LXC and vendor modules

Choose the cgroup layout in **Build OnePlus 15 kernel** before starting a run.
The workflow extracts `kernel.config` from the built `Image` and checks the
selected controller and core filesystem options.

| `stock_cgroup_layout` | Artifact label | Use |
| --- | --- | --- |
| Unchecked (default) | `lxc` | Full ARM64 defconfig with the cgroup v1 devices controller. Requires matching vendor modules. |
| Checked | `stock-cgroup` | Original controller layout for stock OnePlus modules. Keeps cgroup v2 device filtering via BPF. |

**Use the checked option with stock vendor modules.** Adding the devices
controller changes kernel structure layouts and symbol versions. Stock
drivers can fail to load during boot. Neither build replaces vendor modules.

Both variants include checkpoint/restore, file handles, socket diagnostics,
the xtables CHECKSUM target, NTFS3, CIFS/SMB client, ksmbd, NFS and NFSD.
The filesystem options include ACLs, NTFS3 LZX/XPRESS, SMB compression,
Kerberos, FS-Cache, NFSv4.2 and pNFS. Prefer SMB3 and NFSv4 for new shares.
Legacy CIFS and NFSv2 support is compiled in. Running a server still requires
userspace setup with ksmbd-tools or nfs-utils.

On Linux 6.12, verify `NF_NAT`, `IP_NF_NAT` and `IP6_NF_NAT` in
`kernel.config`. Older `lxc-checkconfig` versions may still look for the
retired `NF_NAT_IPV4` and `NF_NAT_IPV6` names. A named systemd v1 hierarchy
is a runtime mount. The `newuidmap` and `newgidmap` helpers come from the host
userspace (the `uidmap` package on Debian and Ubuntu).
