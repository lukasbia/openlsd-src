/*
 * IOWifi7090AtherosPCIDriver.c
 *
 * Qualcomm Atheros PCI/PCIe backend using the BSD-licensed ath/ath_hal
 * chipset engine. I/O Bus owns PCI enumeration and backend lifecycle; the
 * legacy standalone if_ath_pci bus module is not registered.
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
#include <dev/ath/if_ath_pci_iowifi.h>

static int
iowifi7090_atheros_pci_probe(const struct IOWifi7090Device *device)
{
	if (device == NULL ||
	    device->transport != IOWIFI7090_TRANSPORT_PCIE ||
	    device->bus_device == NULL)
		return (ENXIO);

	return (ath_pci_iowifi_probe((device_t)device->bus_device));
}

static int
iowifi7090_atheros_pci_attach(struct IOWifi7090Instance *instance,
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

	error = ath_pci_iowifi_attach(dev);
	if (error == 0)
		*context = dev;
	return (error);
}

static void
iowifi7090_atheros_pci_detach(struct IOWifi7090Instance *instance,
    void *context)
{
	(void)instance;
	if (context != NULL)
		(void)ath_pci_iowifi_detach((device_t)context);
}

static int
iowifi7090_atheros_pci_suspend(struct IOWifi7090Instance *instance,
    void *context)
{
	(void)instance;
	return (context == NULL ? EINVAL :
	    ath_pci_iowifi_suspend((device_t)context));
}

static int
iowifi7090_atheros_pci_resume(struct IOWifi7090Instance *instance,
    void *context)
{
	(void)instance;
	return (context == NULL ? EINVAL :
	    ath_pci_iowifi_resume((device_t)context));
}

static const struct IOWifi7090Backend iowifi7090_atheros_pci_backend = {
	.name = "Qualcomm Atheros PCIe",
	.vendor = IOWIFI7090_VENDOR_QUALCOMM_ATHEROS,
	.probe = iowifi7090_atheros_pci_probe,
	.attach = iowifi7090_atheros_pci_attach,
	.detach = iowifi7090_atheros_pci_detach,
	.suspend = iowifi7090_atheros_pci_suspend,
	.resume = iowifi7090_atheros_pci_resume,
	.start = NULL,
	.stop = NULL,
	.transmit = NULL,
	.set_channel = NULL
};

static int
iowifi7090_atheros_pci_modevent(module_t module, int event, void *arg)
{
	(void)module;
	(void)arg;

	switch (event) {
	case MOD_LOAD:
		return (IOWifi7090BackendRegister(
		    &iowifi7090_atheros_pci_backend));
	case MOD_UNLOAD:
		return (IOWifi7090BackendUnregister(
		    &iowifi7090_atheros_pci_backend));
	default:
		return (EOPNOTSUPP);
	}
}

static moduledata_t iowifi7090_atheros_pci_mod = {
	"iowifi7090_atheros_pci",
	iowifi7090_atheros_pci_modevent,
	NULL
};

DECLARE_MODULE(iowifi7090_atheros_pci, iowifi7090_atheros_pci_mod,
    SI_SUB_DRIVERS, SI_ORDER_FIRST);
MODULE_VERSION(iowifi7090_atheros_pci, 1);
