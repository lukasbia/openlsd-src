# I/O Bus Drivers

This directory contains XUL's native hardware-driver implementations.

The shared Wi-Fi matching core is `IOWifi7090Driver.c`. It establishes
vendor-family routing for:

- Intel
- Realtek
- Qualcomm / Atheros
- Broadcom
- MediaTek
- Ralink
- Marvell
- Cypress / Infineon

The matching layer is deliberately transport-aware. Its design accommodates
PCI Express, USB, and SDIO devices, with bus frontends responsible for
validating each device's bus-specific descriptors.

**Matching is not the same as operational chipset support.** Each supported
chipset still needs a dedicated backend for exact device/revision matching,
firmware loading, register access, DMA, interrupts, power management, packet
queues, and 802.11 integration. Do not mark a chipset as supported until its
backend is implemented and tested.

Keep vendor-specific hardware logic in separate backend files as the driver
grows. The common layer should own discovery policy and shared interfaces,
not vendor-specific register sequences.
