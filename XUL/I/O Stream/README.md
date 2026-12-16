# I/O Stream

I/O Stream is OpenLSD's unified home for device I/O and low-level platform support. It replaces the FreeBSD Newbus subsystem in the XUL import.

All Newbus-related and OpenLSD-owned driver support belongs under this single directory:

- `Drivers/` — device drivers and driver-facing interfaces.
- `libkern/` — kernel support routines and low-level runtime facilities.
- `pexpert/` — platform and hardware-environment support.
- `libsa/` — standalone support library used by early-boot and loader code.

Keep these components together under `XUL/I/O Stream/`; do not spread them across separate top-level paths. FreeBSD Newbus code is not imported. These components are reserved for original OpenLSD implementations.
