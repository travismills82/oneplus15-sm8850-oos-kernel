# OnePlus 15 Android 16 patch selection

The reference is WildKernels' [OP15-6.12.23 profile][profile] for canoe
(SM8850), its [build action][action] and the [patch collection][patches].
The links pin the revisions reviewed. The port keeps this tree's Android 16
6.12.119 base, Kleaf build, manifest toolchains, release string, signing
configuration and KMI checks. The changes live in `kernel_platform/common`.
No external patch checkout runs during the build.

[profile]: https://github.com/WildKernels/OnePlus_KernelSU_SUSFS/blob/89e90d1cd43cc5c6e7f4314e17d6c61c0f4b06b8/configs/a16/OP15-6.12.23.json
[action]: https://github.com/WildKernels/OnePlus_KernelSU_SUSFS/blob/89e90d1cd43cc5c6e7f4314e17d6c61c0f4b06b8/.github/actions/build-kernel/action.yml#L1483-L2281
[patches]: https://github.com/WildKernels/kernel_patches/tree/9200df190a872d735d2c8ea41c691926bb094539

## Optimization pass

The action selects 24 common patches plus five version-specific patches.
Names below omit the `.patch` extension. Some upstream changes touch the
same function and are combined in the port.

| Area | Upstream files in `common/` | Result on 6.12.119 |
| --- | --- | --- |
| Memory and math | `optimized_mem_operations`, `file_struct_8bytes_align`, `mem_opt_prefetch`, `optimise_memcmp`, `clear_page_16bytes_align`, `int_sqrt` | Word-sized generic copies and fills, file alignment, ARM64 prefetch, comparison and page alignment. The port bounds unaligned reads, handles overlap and keeps the highest possible square-root bit. |
| CPU placement | `adjust_cpu_scan_order`, `disable_cache_hot_buddy`, `fair_6.12_d40d3f77` | Changes idle CPU scanning and balancing, sets migration cost to zero and reduces the PELT half-life to 16 ms. The table generator matches the checked-in table. |
| CPU frequency | `add_limitation_scaling_min_freq`, `re_write_limitation_scaling_min_freq`, `use_unlikely_wrap_cpufreq`, `cpufreq_force_schedutil_6.12`, `schedutil_6.12_f1b2fa48` | Per-policy `scaling_min_freq_limit` replaces the three-slot CPU mask search, eliminating the empty-slot branch. Governor writes select schedutil unless performance or powersave is requested. Schedutil permits faster increases and rate-limits decreases with a 2 ms default. |
| Suspend and wakeups | `minimise_wakeup_time`, `add_timeout_wakelocks_globally`, `reduce_freeze_timeout`, `avoid_extra_s2idle_wake_attempts`, `reduce_pci_pme_wakeups` | Bounds near-alarm wake time, limits untimed userspace wakelocks to 500 ms, fixes the freezer timeout at 1 s, coalesces s2idle wakeups and polls PCI PME every 4 s. |
| Storage | `reduce_cache_pressure`, `reduce_gc_thread_sleep_time`, `f2fs_reduce_congestion`, `f2fs_enlarge_min_fsync_blocks`, `increase_ext4_default_commit_age` | VFS cache pressure 50, F2FS urgent GC sleep 50 ms, congestion wait 6 ms, minimum fsync block threshold 20 and JBD2 default commit interval 30 s. |
| Other | `increase_sk_mem_packets`, `silence_irq_cpu_logspam`, `silence_system_logspam`, `rcu_unbound_6.12`, `kernfs_stackbuf_6.12` | Increases socket memory defaults, reduces IRQ and healthd/logd/dashd messages, uses an unbound RCU workqueue and a stack buffer for short kernfs writes. |

## Feature pass

- The tree already has ADIOS. Select it by default for eligible multiqueue
  devices, preserving the driver's explicit no-scheduler flag.
- Enable the NTSYNC driver and UAPI from `common/ntsync` for NT synchronization
  primitives. Keep Android in charge of device access. The downstream worker
  that rewrites the SELinux label and inode permissions is omitted.
- Apply `unicode_bypass_fix_6.1+` for empty decompositions and enable tmpfs
  ACLs and extended attributes.
- Keep the existing Droidspaces SysV IPC layout, Rust Binder exports, user
  and PID namespaces, devtmpfs and POSIX message queues. The high anonymous
  device-number allocator is available. Both filesystems already exist here,
  so the action leaves their numbers unchanged. Limit the missing-task
  fallback to direct calls from `oplus_bsp_midas`.
- Keep BBR available with the existing TCP default. Enable PIE, FQ-PIE,
  IP sets (maximum 65534), xt_set, recent, TTL, IPv6 hop limit, IPv6 NAT,
  masquerading and MACVLAN alongside existing FQ, FQ-CoDel and CAKE.
- Apply `oneplus/0001-misc-oplus-sdp-900ma` with independent property storage
  per charger node. The USB gadget state notifier and `usbadb_gate` publish
  connection changes through `/dev/usbadb_gate`. The KernelSU-dependent
  userspace reader is excluded, so these events do not start or stop ADB.
- Keep Rust, Rust Binder as a module, O2 and no LTO. The profile sets
  `FRAME_WARN=0`. This kernel has no `OPTIMIZE_INLINING` Kconfig switch.

## Module policy and exclusions

The 33 entries in `CONFIG_DEBLOAT_VENDOR_MODULES` come from the profile
after removing `kernelsu` and adding `oplus_network_tuning` and
`oplus_networks_tuning` for BBR. No entry includes a `.ko` suffix.
The loader matches complete names. It reads bootconfig first and falls back
to the kernel command line. A normal or reboot mode, or an unambiguous
`androidboot.force_normal_boot=1`, activates the list. An explicit special
mode such as recovery takes precedence. The separate kernel
`module_blacklist=` parameter remains effective in every mode.

The reference also installs a module overlay hook. Its [payload directory][modules]
only contains two SM8750 Android 15 kernel 6.6 builds of qcom-scm. No suffix
matches this profile. The port leaves the original loader and signature checks
in place without installing an empty replacement hook or embedding any blobs.

[modules]: https://github.com/WildKernels/kernel_patches/tree/9200df190a872d735d2c8ea41c691926bb094539/oneplus/module_overlay/modules

Excluded by request are KernelSU and its hooks, SUSFS, Baseband Guard and
fake_config. The kernel reports its actual configuration through
`/proc/config.gz`. Profile conditions also skip HMBird, PLC bypass charging,
BBRv3, forced TCP_NODELAY, older ptrace fixes and MediaTek-specific patches.

## Validation and device risks

Run these checks from the repository root after generating the Kleaf config.

```sh
python3 -B tools/testing/test_gki_feature_removal.py
OP15_CONFIG=kernel_platform/bazel-bin/common/kernel_aarch64_config/out_dir/.config \
  python3 -B tools/testing/test_oneplus15_wild.py
```

Before daily use, test normal boot and recovery, storage, suspend/resume,
networking, charging and USB on the target firmware. The blocklist includes
OPLUS security and debug modules. It can reduce protections or break vendor
dependencies. Shorter suspend timeouts can interrupt background work. A
longer journal interval can increase data loss after sudden power loss.
900 mA exceeds the USB 2.0 SDP limit of 500 mA. Use a suitable port and cable
or pass `oplus_sdp_900ma=0` at boot. Check `/proc/sdp900ma` for the live values.

## Credits

The linked patch files carry the individual authors and provenance, including
WildKernels and fatalcoder524, Sultan Alsawaf, Elizabeth Figura, Arm,
Arjan van de Ven, Colin Ian King, FlyFrog, Hao Jia, Hong-Mei Li,
Jebaitedneko, Jesse Chan, Panchajanya1999, Park Ju Hyung, Wilco Dijkstra,
atndko, xNombre and ztc1997.
