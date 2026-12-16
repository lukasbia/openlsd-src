# IDS Kit

IDS Kit is OpenLSD's own driver and low-level support kit. It replaces the FreeBSD Newbus subsystem in the XUL import.

The kit will contain these components, implemented by OpenLSD:

- `Drivers/` — device drivers and driver-facing interfaces.
- `libkern/` — kernel support routines and low-level runtime facilities.
- `pexpert/` — platform and hardware-environment support.
- `libsa/` — standalone support library used by early-boot and loader code.

These components are reserved for original OpenLSD implementations. FreeBSD Newbus code is not part of IDS Kit. Component source files will be added as they are implemented.
