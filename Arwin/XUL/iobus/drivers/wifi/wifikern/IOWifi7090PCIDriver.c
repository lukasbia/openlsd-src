/*
 * IOWifi7090PCIDriver.c
 *
 * PCI enumeration frontend for the XUL I/O Bus wireless-driver core.
 * Chipset backends own device-specific resources and network-interface setup.
 *
 * Copyright (c) OpenLSD contributors.
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include "opt_wlan.h"
#include "opt_iwm.h"
#include "opt_ath.h"

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/errno.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/module.h>

#include <dev/pci/pcivar.h>

#include <sys/callout.h>
#include <sys/conf.h>
#include <sys/endian.h>
#include <sys/firmware.h>
#include <sys/malloc.h>
#include <sys/mbuf.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/queue.h>
#include <sys/rman.h>
#include <sys/socket.h>
#include <sys/sockio.h>
#include <sys/sysctl.h>
#include <sys/taskqueue.h>
#include <machine/bus.h>
#include <machine/endian.h>
#include <machine/resource.h>
#include <dev/pci/pcireg.h>
#include <net/bpf.h>
#include <net/if.h>
#include <net/if_var.h>
#include <net/if_arp.h>
#include <net/if_dl.h>
#include <net/if_media.h>
#include <net/if_types.h>
#include <netinet/in.h>
#include <netinet/in_systm.h>
#include <netinet/if_ether.h>
#include <netinet/ip.h>
#include <net80211/ieee80211_var.h>
#include <net80211/ieee80211_regdomain.h>
#include <net80211/ieee80211_ratectl.h>
#include <net80211/ieee80211_radiotap.h>
#include <dev/iwm/if_iwmreg.h>
#include <dev/rtwn/if_rtwnreg.h>

#include <dev/ath/if_athvar.h>
#include <dev/ath/if_ath_pci_var.h>
#include <dev/iwm/if_iwmvar.h>
#include <dev/rtwn/if_rtwnvar.h>
#include <dev/rtwn/pci/rtwn_pci_var.h>

#include "IOWifi7090Driver.h"
#include <dev/rtwn/pci/rtwn_pci_iowifi.h>
#include <dev/iwm/if_iwm_iowifi.h>

struct IOWifi7090PCISoftc {
	union {
		struct rtwn_pci_softc rtwn;
		struct iwm_softc iwm;
		struct ath_pci_softc ath;
	} chipset; /* Must remain first; chipset backends share device softc. */
	struct IOWifi7090Instance *instance;
};

static void
iowifi7090_pci_get_device(device_t dev, struct IOWifi7090Device *device)
{
	bzero(device, sizeof(*device));
	device->transport = IOWIFI7090_TRANSPORT_PCI;
	device->vendor_id = pci_get_vendor(dev);
	device->device_id = pci_get_device(dev);
	device->subvendor_id = pci_get_subvendor(dev);
	device->subdevice_id = pci_get_subdevice(dev);
	device->revision = pci_get_revid(dev);
	device->class_code = pci_get_class(dev);
	device->subclass = pci_get_subclass(dev);
	device->bus_device = dev;
}

static int
iowifi7090_pci_probe(device_t dev)
{
	struct IOWifi7090Device device;

	iowifi7090_pci_get_device(dev, &device);
	if (IOWifi7090Probe(&device) != 0)
		return (ENXIO);

	device_set_desc(dev, "I/O Bus wireless network controller");
	return (BUS_PROBE_DEFAULT);
}

static int
iowifi7090_pci_attach(device_t dev)
{
	struct IOWifi7090PCISoftc *sc;
	struct IOWifi7090Device device;
	int error;

	sc = device_get_softc(dev);
	sc->instance = NULL;
	iowifi7090_pci_get_device(dev, &device);
	error = IOWifi7090Attach(&device, &sc->instance);
	if (error != 0) {
		device_printf(dev, "no matching I/O Bus chipset backend: %d\n",
		    error);
		return (error);
	}
	return (0);
}

static int
iowifi7090_pci_detach(device_t dev)
{
	struct IOWifi7090PCISoftc *sc;
	int error;

	sc = device_get_softc(dev);
	error = IOWifi7090Detach(sc->instance);
	if (error != 0)
		return (error);
	sc->instance = NULL;
	return (0);
}

static int
iowifi7090_pci_suspend(device_t dev)
{
	struct IOWifi7090PCISoftc *sc = device_get_softc(dev);

	return (IOWifi7090Suspend(sc->instance));
}

static int
iowifi7090_pci_resume(device_t dev)
{
	struct IOWifi7090PCISoftc *sc = device_get_softc(dev);

	return (IOWifi7090Resume(sc->instance));
}

static device_method_t iowifi7090_pci_methods[] = {
	DEVMETHOD(device_probe, iowifi7090_pci_probe),
	DEVMETHOD(device_attach, iowifi7090_pci_attach),
	DEVMETHOD(device_detach, iowifi7090_pci_detach),
	DEVMETHOD(device_suspend, iowifi7090_pci_suspend),
	DEVMETHOD(device_resume, iowifi7090_pci_resume),
	DEVMETHOD_END
};

static driver_t iowifi7090_pci_driver = {
	"iowifi7090_pci",
	iowifi7090_pci_methods,
	sizeof(struct IOWifi7090PCISoftc)
};

DRIVER_MODULE(iowifi7090_pci, pci, iowifi7090_pci_driver, 0, 0);
MODULE_VERSION(iowifi7090_pci, 1);
MODULE_DEPEND(iowifi7090_pci, pci, 1, 1, 1);
