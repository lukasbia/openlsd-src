# Imported Platform Support

This directory contains imported FreeBSD platform and bus-support code used
by XUL, including:

- `acpica/` — ACPI subsystem support
- `pci/` — PCI bus and controller support
- `usb/` — USB host-controller and device infrastructure

These components are retained as supporting infrastructure. They are not
the destination for new XUL device drivers. Native device drivers belong in
the sibling `drivers/` directory at the I/O Bus root.

Keep imported source provenance and applicable upstream notices intact.
