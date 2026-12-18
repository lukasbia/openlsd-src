/*
 * IOWifi7090USBDriver.c
 *
 * USB enumeration frontend for the XUL I/O Bus wireless-driver core.
 * Exact USB VID/PID and revision matching is delegated to chipset backends.
 *
 * Copyright (c) OpenLSD contributors.
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include "opt_wlan.h"

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/errno.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/malloc.h>
#include <sys/mbuf.h>
#include <sys/mutex.h>
#include <sys/queue.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#include <sys/module.h>

#include <dev/usb/usb.h>
#include <dev/usb/usbdi.h>

#include <net/if.h>
#include <net/if_var.h>
#include <net/ethernet.h>
#include <net/if_media.h>
#include <net80211/ieee80211_var.h>

#include <dev/rtwn/if_rtwnreg.h>
#include <dev/rtwn/if_rtwnvar.h>
#include <dev/rtwn/usb/rtwn_usb_var.h>
#include <dev/rtwn/usb/rtwn_usb_iowifi.h>

#include "IOWifi7090Driver.h"

struct IOWifi7090USBSoftc {
	struct rtwn_usb_softc rtwn;	/* Must remain first for RTWN USB helpers. */
	struct IOWifi7090Instance *instance;
};

/*
 * Match known Realtek/OEM vendors at the PnP layer. probe() below rejects
 * non-wireless devices and asks registered backends for exact VID/PID matches.
 */
static const STRUCT_USB_HOST_ID iowifi7090_usb_devs[] = {
	/* Realtek and OEM vendor IDs; chipset probe performs VID/PID matching. */
	{ USB_VENDOR(0x0bda) },
	{ USB_VENDOR(0x07b8) },
	{ USB_VENDOR(0x0b05) },
	{ USB_VENDOR(0x13d3) },
	{ USB_VENDOR(0x050d) },
	{ USB_VENDOR(0x04f2) },
	{ USB_VENDOR(0x07aa) },
	{ USB_VENDOR(0x2001) },
	{ USB_VENDOR(0x7392) },
	{ USB_VENDOR(0x4855) },
	{ USB_VENDOR(0x06f8) },
	{ USB_VENDOR(0x0e66) },
	{ USB_VENDOR(0x103c) },
	{ USB_VENDOR(0x0846) },
	{ USB_VENDOR(0x9846) },
	{ USB_VENDOR(0x0eb0) },
	{ USB_VENDOR(0x2019) },
	{ USB_VENDOR(0x0df6) },
	{ USB_VENDOR(0x2357) },
	{ USB_VENDOR(0x20f4) },
	{ USB_VENDOR(0x0586) },
	{ USB_VENDOR(0x056e) },
	{ USB_VENDOR(0x2c4e) },
	{ USB_VENDOR(0x13b1) },
	{ USB_VENDOR(0x04bb) },
	{ USB_VENDOR(0x0411) },
	{ USB_VENDOR(0x0409) },
	{ USB_VENDOR(0x1740) },
	{ USB_VENDOR(0x2604) }
};

static void
iowifi7090_usb_get_device(device_t dev, struct usb_attach_arg *uaa,
    struct IOWifi7090Device *device)
{
	bzero(device, sizeof(*device));
	device->transport = IOWIFI7090_TRANSPORT_USB;
	device->vendor_id = uaa->info.idVendor;
	device->device_id = uaa->info.idProduct;
	device->revision = uaa->info.bcdDevice;
	device->class_code = uaa->info.bInterfaceClass;
	device->subclass = uaa->info.bInterfaceSubClass;
	device->interface_index = uaa->info.bIfaceIndex;
	device->configuration_index = uaa->info.bConfigIndex;
	device->bus_device = dev;
}

static int
iowifi7090_usb_probe(device_t dev)
{
	struct usb_attach_arg *uaa;
	struct IOWifi7090Device device;

	uaa = device_get_ivars(dev);
	if (uaa == NULL || uaa->usb_mode != USB_MODE_HOST)
		return (ENXIO);

	iowifi7090_usb_get_device(dev, uaa, &device);
	if (IOWifi7090Probe(&device) != 0)
		return (ENXIO);

	device_set_desc(dev, "I/O Bus USB wireless network controller");
	return (BUS_PROBE_DEFAULT);
}

static int
iowifi7090_usb_attach(device_t dev)
{
	struct IOWifi7090USBSoftc *sc;
	struct usb_attach_arg *uaa;
	struct IOWifi7090Device device;
	int error;

	sc = device_get_softc(dev);
	sc->instance = NULL;
	uaa = device_get_ivars(dev);
	if (uaa == NULL)
		return (ENXIO);

	iowifi7090_usb_get_device(dev, uaa, &device);
	error = IOWifi7090Attach(&device, &sc->instance);
	if (error != 0) {
		device_printf(dev, "no matching I/O Bus USB chipset backend: %d\n",
		    error);
		return (error);
	}
	return (0);
}

static int
iowifi7090_usb_detach(device_t dev)
{
	struct IOWifi7090USBSoftc *sc;
	int error;

	sc = device_get_softc(dev);
	error = IOWifi7090Detach(sc->instance);
	if (error != 0)
		return (error);
	sc->instance = NULL;
	return (0);
}

static int
iowifi7090_usb_suspend(device_t dev)
{
	struct IOWifi7090USBSoftc *sc = device_get_softc(dev);

	return (IOWifi7090Suspend(sc->instance));
}

static int
iowifi7090_usb_resume(device_t dev)
{
	struct IOWifi7090USBSoftc *sc = device_get_softc(dev);

	return (IOWifi7090Resume(sc->instance));
}

static device_method_t iowifi7090_usb_methods[] = {
	DEVMETHOD(device_probe, iowifi7090_usb_probe),
	DEVMETHOD(device_attach, iowifi7090_usb_attach),
	DEVMETHOD(device_detach, iowifi7090_usb_detach),
	DEVMETHOD(device_suspend, iowifi7090_usb_suspend),
	DEVMETHOD(device_resume, iowifi7090_usb_resume),
	DEVMETHOD_END
};

static driver_t iowifi7090_usb_driver = {
	"iowifi7090_usb",
	iowifi7090_usb_methods,
	sizeof(struct IOWifi7090USBSoftc)
};

DRIVER_MODULE(iowifi7090_usb, uhub, iowifi7090_usb_driver, 0, 0);
MODULE_DEPEND(iowifi7090_usb, usb, 1, 1, 1);
MODULE_DEPEND(iowifi7090_usb, wlan, 1, 1, 1);
MODULE_VERSION(iowifi7090_usb, 1);
USB_PNP_HOST_INFO(iowifi7090_usb_devs);
