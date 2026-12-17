# IDS Drivers

This directory is the home for hardware support modules used by XUL through
IDS. Add device-specific drivers here, including support for:

- Wi-Fi and other wireless network adapters
- Ethernet network controllers
- Bluetooth controllers
- Graphics and display devices
- Storage controllers and devices
- Audio devices
- Input devices such as keyboards, mice, and touchpads
- USB devices and other peripherals

Organize new drivers by subsystem or device family, then by vendor or chipset
when that makes the source easier to maintain. Keep each driver with its
headers, firmware-loading support, and build metadata.

The existing `acpica/`, `pci/`, and `usb/` trees are imported FreeBSD
platform and bus-support code. They are retained as supporting infrastructure;
they are not a complete set of XUL-specific Wi-Fi, Bluetooth, graphics, or
other device drivers. New XUL/IDS hardware drivers should be added alongside
these support components in this directory.

A driver should integrate with IDS's kernel device/service model rather than
creating a separate device registry.
