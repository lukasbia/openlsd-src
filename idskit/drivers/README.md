# IDS Drivers

This directory is reserved for XUL/IDS hardware-specific drivers.

Add device-support implementations here, for example:

- Wi-Fi adapters and wireless chipsets
- Ethernet network adapters
- Bluetooth controllers
- Graphics and display adapters
- Audio devices
- Storage controllers and devices
- Keyboards, mice, touchpads, and other input devices
- Other vendor- or chipset-specific peripherals

Organize drivers by device class and, where useful, by vendor or chipset.
Each driver should register with the IDS kernel device/service model.

The previously imported ACPI, PCI, and USB source trees have been moved to
`Kernel/Support/`. That directory holds existing FreeBSD-derived platform,
bus, and controller support; it is separate from the destination for new
XUL/IDS device drivers.

No Wi-Fi driver is added by this reorganization. Add actual chipset-specific
Wi-Fi source code here when it is available.
