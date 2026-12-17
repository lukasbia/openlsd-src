# I/O Bus Drivers

This directory contains XUL-native driver code.

## Wi-Fi driver core

- `IOWifi7090Driver.h` defines the bus-neutral device descriptor, chipset
  backend contract, registration API, and lifecycle/packet operations.
- `IOWifi7090Driver.c` implements vendor-family recognition, a synchronized
  backend registry, reference-safe unregister, and common attach/start/stop/
  transmit/channel/detach dispatch.

Recognized vendor families include Intel, Realtek, Qualcomm/Atheros,
Broadcom, MediaTek, Ralink, Marvell, and Cypress/Infineon. The common matcher
recognizes PCIe, USB, and SDIO identity namespaces where defined.

**Vendor recognition is not chipset support.** A vendor backend must whitelist
exact device IDs, subsystem IDs, and revisions in its `probe` callback, then
implement firmware loading, register access, DMA, interrupts, power
management, transmit/receive queues, and 802.11 integration. No Intel or
Realtek hardware backend is registered yet, so the core correctly returns
`ENXIO` rather than claiming that an unimplemented device is operational.

Do not add wildcard device attachment. Unknown chipsets must remain unbound.
The bus frontend owns enumeration and resource mapping; chipset backends own
hardware protocols. Keep those responsibilities separate.

## Current transport coverage

The shared API accepts PCIe, USB, and SDIO device descriptors. This is an
extension point for corresponding bus frontends, not proof that all three
frontends or any radio chipset are currently operational.

## Validation

CI is configured to compile this core for both AMD64 and ARM64 through the
`OPENLSD` kernel configurations; the first run for this integration is still
pending. Hardware validation requires real devices and firmware and is
intentionally separate from source/build validation.
