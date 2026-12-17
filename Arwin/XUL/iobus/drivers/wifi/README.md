# I/O Bus Wi-Fi Drivers

This directory contains the XUL I/O Bus Wi-Fi core, bus frontends, and
chipset-specific backends.

## Driver architecture

- `IOWifi7090Driver.c` and `.h` provide vendor-family recognition, the
  synchronized backend registry, device descriptors, and common lifecycle
  dispatch.
- `IOWifi7090PCIDriver.c` and `IOWifi7090USBDriver.c` enumerate supported
  devices and delegate exact chipset matching and hardware operations.
- Chipset backends adapt existing device engines to the I/O Bus lifecycle.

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
frontends, chipset engines, and IWM/RTWN firmware. Cross-build CI is configured
for both architectures. A queued CI run is not a successful build, and source
integration is not proof of hardware operation. Driver initialization,
firmware loading, scanning, association, transmit/receive, suspend/resume, and
detach still require runtime validation on supported devices.


## Source layout

- `IOWifi7090Driver.c` and `IOWifi7090Driver.h` are the shared Wi-Fi core and remain directly in `wifi/`.
- `IOWifi7090PCIDriver.c` and `IOWifi7090USBDriver.c` are shared bus frontends and remain directly in `wifi/`.
- `brand/` contains vendor/chipset-specific adapters (currently Intel, Realtek, and Atheros). New Broadcom and MediaTek adapters belong there when implemented.
