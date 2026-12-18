# I/O Bus Wi-Fi Drivers

This directory contains the XUL I/O Bus Wi-Fi core, bus frontends, and
chipset-specific backends.

## Driver architecture

- `IOWifi7090Driver.c` and `.h` provide vendor-family recognition, the
  synchronized backend registry, device descriptors, and attach/detach/
  suspend/resume dispatch. Suspend/resume transitions are tracked, packet
  operations are blocked while suspended, and detach resumes a suspended
  backend before stopping it. Backend detach errors are propagated as well;
  if resume, stop, or chipset detach fails, the instance and backend reference
  remain live so the bus frontend can retry.
- `IOWifi7090PCIDriver.c` and `IOWifi7090USBDriver.c` enumerate supported
  devices and delegate exact chipset matching and hardware operations.
- Chipset backends adapt existing device engines to the I/O Bus attach and
  power-management lifecycle. Packet transmission and channel control still
  run through the imported chipset engines and net80211; the generic I/O Bus
  start/stop/transmit/set-channel callbacks are not implemented by the
  current backends and return `EOPNOTSUPP`.

## Implemented chipset backends

| Vendor / family | Transport | Backend |
| --- | --- | --- |
| Intel IWM | PCI | `IOWifi7090IntelPCIDriver.c` |
| Realtek RTWN | PCI | `IOWifi7090RealtekPCIDriver.c` |
| Realtek RTWN | USB | `IOWifi7090RealtekUSBDriver.c` |
| Qualcomm Atheros (legacy ath/ath_hal) | PCI | `IOWifi7090AtherosPCIDriver.c` |

OpenLSD's supported Wi-Fi vendor scope is Intel, Realtek, Broadcom, Qualcomm
Atheros, and MediaTek. Legacy Ralink PCI/USB identifiers are classified under
the MediaTek family, not as a separate target. Marvell and Cypress are out of
scope.

Only Intel IWM, Realtek RTWN, and legacy Qualcomm Atheros currently have
registered hardware backends in this directory. Broadcom and MediaTek are
required targets but do not yet have operational chipset backends. Support is
limited to exact device IDs accepted by each imported chipset probe table;
vendor-family recognition alone does not mean a chipset is supported. There
is no SDIO Wi-Fi backend yet.

## PHY generation profiles

- `wifitype/IOWifi802.11beDriver.c` recognizes 802.11be (Wi-Fi 7) EHT
  capability across 2.4, 5, and 6 GHz.
- `IOWifi802.11ax6EDriver.c` recognizes 802.11ax only when operating in
  6 GHz (Wi-Fi 6E).
- `IOWifi802.11ax6Driver.c` recognizes 802.11ax in 2.4/5 GHz (Wi-Fi 6).
- `IOWifi802.11acDriver.c` recognizes 802.11ac and pre-HE legacy PHY
  capabilities for compatibility.

These are PHY capability classifiers, not chipset implementations. Hardware
support still depends on a registered chipset backend and its device table.
The net80211 station scan cache now parses beacon/probe-response IEs, classifies the advertised PHY and security, stores those values with each scan entry, and exports them through the scan-results ioctl. `ifconfig wlan0 list scan` displays the detected generation, band, security protocol, and an `[INSECURE]` marker for open/WEP/WPA networks. Matchers run in descending order: be, ax-6E, ax, then ac/legacy.

## Wireless security service

`wss/` parses the scan layer's normalized security advertisement and
recognizes WPA3, WPA2, legacy WPA, and WEP. WPA3 requires RSN, PMF capability,
PMF required, and SAE or the WPA3-Enterprise AKM. WPA2 requires RSN with PSK or 802.1X. Legacy WPA,
WEP, and open networks are marked insecure; WPA2 is the minimum acceptable
level. Unknown or malformed advertisements return `ENOTSUP` rather than
being mislabeled as secure.

## Firmware

Firmware is required by chipsets that execute device-side firmware. The
firmware images remain in the imported BSD firmware source locations and are
registered through the kernel firmware framework.

- **Intel IWM:** binary firmware images are in
  `sys/contrib/dev/iwm/`. The `device iwmfw` kernel option includes the
  supported IWM firmware set. The `sys/conf/files` rules create firmware
  stubs for IWM 3160, 3168, 7260, 7265, 7265D, 8000C, 8265, 9000, and 9260.
- **Realtek RTWN:** uuencoded firmware images are in
  `sys/contrib/dev/rtwn/`. The `rtwnfw` firmware modules are built from
  `sys/modules/rtwnfw/`, and `device rtwnfw` enables the firmware set in
  the kernel configuration.
- **Legacy Atheros:** the supported `ath/ath_hal` backend uses the legacy
  HAL implementation and its integrated chipset microcode; it does not use
  the IWM or RTWN firmware packages.

Firmware files retain their upstream licensing and attribution. Do not replace
firmware with empty placeholders or rename blobs without updating the matching
firmware registration and chipset request names.

## Architecture and validation

The AMD64 and ARM64 `OPENLSD` kernel configurations enable the supported
frontends, chipset engines, and IWM/RTWN firmware. The current Wi-Fi adapters
are kernel-resident I/O Bus adapters around imported chipset engines and
net80211; they are not yet MicroX-isolated user-space driver services.

The separate MicroX PCI descriptor path currently provides bounded BAR
register access only. User-space DMA buffer mapping, per-device IOMMU domain
isolation, interrupt delivery, firmware lifecycle, and surprise-removal-safe
teardown are not implemented. Do not move these chipset engines into MicroX
until those kernel interfaces exist and have been tested.

Cross-build CI is configured for both architectures. A queued CI run is not a
successful build, and source integration is not proof of hardware operation.
Driver initialization, firmware loading, scanning, association,
transmit/receive, suspend/resume, and detach still require runtime validation
on supported devices.


## Source layout

- `wifikern/` contains the shared Wi-Fi core (`IOWifi7090Driver.c/.h`) and PCI/USB bus frontends (`IOWifi7090PCIDriver.c`, `IOWifi7090USBDriver.c`).
- `wifibrand/` contains vendor/chipset-specific adapters (currently Intel, Realtek, and Atheros). New Broadcom and MediaTek adapters belong there when implemented.
