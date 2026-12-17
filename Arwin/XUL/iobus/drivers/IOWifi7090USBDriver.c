/*
 * IOWifi7090USBDriver.c
 *
 * USB enumeration frontend for the XUL I/O Bus wireless-driver core.
 * Exact USB VID/PID and revision matching is delegated to chipset backends.
 *
 * Copyright (c) OpenLSD contributors.
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/param.h>
#include <sys/bus.h>
#include <sys/errno.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/systm.h>

#include <dev/usb/usb.h>
#include <dev/usb/usbdi.h>

#include "IOWifi7090Driver.h"

struct IOWifi7090USBSoftc {
	struct IOWifi7090Instance *instance;
};

/*
 * Match all host-mode USB interfaces at the PnP layer. probe() below rejects
 * non-wireless devices and asks registered backends for exact VID/PID matches.
 */
static const STRUCT_USB_HOST_ID iowifi7090_usb_devs[] = {
	{ USB_IFACE_CLASS(0xff) }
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

	sc = device_get_softc(dev);
	IOWifi7090Detach(sc->instance);
	sc->instance = NULL;
	return (0);
}

static device_method_t iowifi7090_usb_methods[] = {
	DEVMETHOD(device_probe, iowifi7090_usb_probe),
	DEVMETHOD(device_attach, iowifi7090_usb_attach),
	DEVMETHOD(device_detach, iowifi7090_usb_detach),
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
