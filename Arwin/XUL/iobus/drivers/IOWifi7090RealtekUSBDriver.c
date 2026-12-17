/*
 * IOWifi7090RealtekUSBDriver.c
 *
 * Realtek RTL8188/RTL8192/RTL8723/RTL8812/RTL8821 USB backend.
 *
 * The BSD-licensed RTWN chipset engine is retained under its original
 * notices. I/O Bus owns USB enumeration and backend lifecycle; the legacy
 * standalone rtwn_usb bus module is not registered.
 *
 * Copyright (c) OpenLSD contributors.
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/param.h>
#include <sys/bus.h>
#include <sys/errno.h>
#include <sys/kernel.h>
#include <sys/module.h>

#include "IOWifi7090Driver.h"
#include <dev/rtwn/usb/rtwn_usb_iowifi.h>

static int
iowifi7090_realtek_usb_probe(const struct IOWifi7090Device *device)
{
	device_t dev;

	if (device == NULL ||
	    device->transport != IOWIFI7090_TRANSPORT_USB ||
	    device->vendor_id != 0x0bda || device->bus_device == NULL)
		return (ENXIO);

	dev = (device_t)device->bus_device;
	return (rtwn_usb_iowifi_probe(dev));
}

static int
iowifi7090_realtek_usb_attach(struct IOWifi7090Instance *instance,
    void **context)
{
	const struct IOWifi7090Device *device;
	device_t dev;
	int error;

	if (instance == NULL || context == NULL)
		return (EINVAL);
	*context = NULL;

	device = IOWifi7090GetDevice(instance);
	if (device == NULL || device->bus_device == NULL)
		return (EINVAL);
	dev = (device_t)device->bus_device;

	error = rtwn_usb_iowifi_attach(dev);
	if (error == 0)
		*context = dev;
	return (error);
}

static void
iowifi7090_realtek_usb_detach(struct IOWifi7090Instance *instance,
    void *context)
{
	(void)instance;
	if (context != NULL)
		(void)rtwn_usb_iowifi_detach((device_t)context);
}

static int
iowifi7090_realtek_usb_suspend(struct IOWifi7090Instance *instance,
    void *context)
{
	(void)instance;
	return (context == NULL ? EINVAL :
	    rtwn_usb_iowifi_suspend((device_t)context));
}

static int
iowifi7090_realtek_usb_resume(struct IOWifi7090Instance *instance,
    void *context)
{
	(void)instance;
	return (context == NULL ? EINVAL :
	    rtwn_usb_iowifi_resume((device_t)context));
}

static const struct IOWifi7090Backend iowifi7090_realtek_usb_backend = {
	.name = "Realtek RTWN USB",
	.vendor = IOWIFI7090_VENDOR_REALTEK,
	.probe = iowifi7090_realtek_usb_probe,
	.attach = iowifi7090_realtek_usb_attach,
	.detach = iowifi7090_realtek_usb_detach,
	.suspend = iowifi7090_realtek_usb_suspend,
	.resume = iowifi7090_realtek_usb_resume,
	.start = NULL,
	.stop = NULL,
	.transmit = NULL,
	.set_channel = NULL
};

static int
iowifi7090_realtek_usb_modevent(module_t module, int event, void *arg)
{
	(void)module;
	(void)arg;

	switch (event) {
	case MOD_LOAD:
		return (IOWifi7090BackendRegister(
		    &iowifi7090_realtek_usb_backend));
	case MOD_UNLOAD:
		return (IOWifi7090BackendUnregister(
		    &iowifi7090_realtek_usb_backend));
	default:
		return (EOPNOTSUPP);
	}
}

static moduledata_t iowifi7090_realtek_usb_mod = {
	"iowifi7090_realtek_usb",
	iowifi7090_realtek_usb_modevent,
	NULL
};

DECLARE_MODULE(iowifi7090_realtek_usb, iowifi7090_realtek_usb_mod,
    SI_SUB_DRIVERS, SI_ORDER_MIDDLE);
MODULE_VERSION(iowifi7090_realtek_usb, 1);
