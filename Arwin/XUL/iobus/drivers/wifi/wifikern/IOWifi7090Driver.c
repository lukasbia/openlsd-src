/*
 * IOWifi7090Driver.c
 *
 * XUL I/O Bus shared wireless-driver core.
 *
 * This file owns vendor-family recognition, backend registration, and the
 * common backend lifecycle. It does not contain vendor register programming.
 * Intel, Realtek, Broadcom, Atheros, and MediaTek chipset backends must be separate implementations
 * and must perform exact device/revision matching before touching hardware.
 *
 * Copyright (c) OpenLSD contributors.
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/param.h>
#include <sys/types.h>
#include <sys/errno.h>
#include <sys/kernel.h>
#include <sys/malloc.h>
#include <sys/mutex.h>
#include <sys/systm.h>

#include "IOWifi7090Driver.h"

#define IOWIFI7090_MAX_BACKENDS 32
#define IOWIFI7090_PCI_CLASS_NETWORK 0x02
#define IOWIFI7090_PCI_SUBCLASS_OTHER 0x80

MALLOC_DEFINE(M_IOWIFI7090, "iowifi7090", "I/O Bus wireless driver core");

struct IOWifi7090BackendSlot {
	const struct IOWifi7090Backend *backend;
	unsigned int references;
};

struct IOWifi7090Instance {
	struct mtx lock;
	struct IOWifi7090Device device;
	const struct IOWifi7090Backend *backend;
	struct IOWifi7090BackendSlot *slot;
	void *backend_context;
	bool started;
	bool suspended;
};

static struct mtx iowifi7090_lock;
MTX_SYSINIT(iowifi7090_lock, &iowifi7090_lock, "iowifi7090 registry",
    MTX_DEF);
static struct IOWifi7090BackendSlot iowifi7090_backends[
    IOWIFI7090_MAX_BACKENDS];

/*
 * IDs here identify a vendor family on a given transport, not a supported
 * chipset. A registered backend must whitelist exact device and revision
 * combinations in its probe callback.
 *
 * USB and SDIO use their bus-assigned vendor identifiers, which can differ
 * from the PCI vendor ID for the same manufacturer.
 */
struct IOWifi7090VendorID {
	enum IOWifi7090Vendor vendor;
	enum IOWifi7090Transport transport;
	uint16_t vendor_id;
};

static const struct IOWifi7090VendorID iowifi7090_vendor_ids[] = {
	{ IOWIFI7090_VENDOR_INTEL, IOWIFI7090_TRANSPORT_PCI, 0x8086 },

	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_PCI, 0x10ec },
	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_USB, 0x0bda },
	/* OEM USB IDs used by the supported RTWN device table. */
	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_USB, 0x07b8 },
	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_USB, 0x0b05 },
	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_USB, 0x13d3 },
	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_USB, 0x050d },
	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_USB, 0x04f2 },
	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_USB, 0x07aa },
	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_USB, 0x2001 },
	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_USB, 0x7392 },
	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_USB, 0x4855 },
	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_USB, 0x06f8 },
	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_USB, 0x0e66 },
	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_USB, 0x103c },
	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_USB, 0x0846 },
	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_USB, 0x9846 },
	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_USB, 0x0eb0 },
	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_USB, 0x2019 },
	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_USB, 0x0df6 },
	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_USB, 0x2357 },
	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_USB, 0x20f4 },
	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_USB, 0x0586 },
	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_USB, 0x056e },
	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_USB, 0x2c4e },
	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_USB, 0x13b1 },
	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_USB, 0x04bb },
	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_USB, 0x0411 },
	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_USB, 0x0409 },
	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_USB, 0x1740 },
	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_USB, 0x2604 },
	{ IOWIFI7090_VENDOR_REALTEK, IOWIFI7090_TRANSPORT_SDIO, 0x024c },

	{ IOWIFI7090_VENDOR_QUALCOMM_ATHEROS, IOWIFI7090_TRANSPORT_PCI, 0x168c },
	/* OEM PCI IDs used by the Atheros HAL probe table. */
	{ IOWIFI7090_VENDOR_QUALCOMM_ATHEROS, IOWIFI7090_TRANSPORT_PCI, 0x144d },
	{ IOWIFI7090_VENDOR_QUALCOMM_ATHEROS, IOWIFI7090_TRANSPORT_PCI, 0x1a3b },
	{ IOWIFI7090_VENDOR_QUALCOMM_ATHEROS, IOWIFI7090_TRANSPORT_PCI, 0x105b },
	{ IOWIFI7090_VENDOR_QUALCOMM_ATHEROS, IOWIFI7090_TRANSPORT_PCI, 0x1969 },
	{ IOWIFI7090_VENDOR_QUALCOMM_ATHEROS, IOWIFI7090_TRANSPORT_PCI, 0x1043 },
	{ IOWIFI7090_VENDOR_QUALCOMM_ATHEROS, IOWIFI7090_TRANSPORT_PCI, 0x1028 },
	{ IOWIFI7090_VENDOR_QUALCOMM_ATHEROS, IOWIFI7090_TRANSPORT_PCI, 0x1a32 },
	{ IOWIFI7090_VENDOR_QUALCOMM_ATHEROS, IOWIFI7090_TRANSPORT_PCI, 0x17aa },
	{ IOWIFI7090_VENDOR_QUALCOMM_ATHEROS, IOWIFI7090_TRANSPORT_PCI, 0x103c },
	{ IOWIFI7090_VENDOR_QUALCOMM_ATHEROS, IOWIFI7090_TRANSPORT_PCI, 0x17cb },
	{ IOWIFI7090_VENDOR_QUALCOMM_ATHEROS, IOWIFI7090_TRANSPORT_USB, 0x0cf3 },
	{ IOWIFI7090_VENDOR_QUALCOMM_ATHEROS, IOWIFI7090_TRANSPORT_SDIO, 0x0271 },

	{ IOWIFI7090_VENDOR_BROADCOM, IOWIFI7090_TRANSPORT_PCI, 0x14e4 },
	{ IOWIFI7090_VENDOR_BROADCOM, IOWIFI7090_TRANSPORT_USB, 0x0a5c },
	{ IOWIFI7090_VENDOR_BROADCOM, IOWIFI7090_TRANSPORT_SDIO, 0x02d0 },

	{ IOWIFI7090_VENDOR_MEDIATEK, IOWIFI7090_TRANSPORT_PCI, 0x14c3 },
	{ IOWIFI7090_VENDOR_MEDIATEK, IOWIFI7090_TRANSPORT_USB, 0x0e8d },
	{ IOWIFI7090_VENDOR_MEDIATEK, IOWIFI7090_TRANSPORT_SDIO, 0x037a },

	{ IOWIFI7090_VENDOR_MEDIATEK, IOWIFI7090_TRANSPORT_PCI, 0x1814 },
	{ IOWIFI7090_VENDOR_MEDIATEK, IOWIFI7090_TRANSPORT_USB, 0x148f }
};

static enum IOWifi7090Vendor
iowifi7090_match_vendor(uint16_t vendor_id,
    enum IOWifi7090Transport transport)
{
	u_int i;

	for (i = 0; i < nitems(iowifi7090_vendor_ids); i++) {
		const struct IOWifi7090VendorID *entry =
		    &iowifi7090_vendor_ids[i];

		if (entry->transport == transport &&
		    entry->vendor_id == vendor_id)
			return (entry->vendor);
	}
	return (IOWIFI7090_VENDOR_UNKNOWN);
}

static struct IOWifi7090BackendSlot *
iowifi7090_backend_acquire(enum IOWifi7090Vendor vendor, u_int *cursor)
{
	struct IOWifi7090BackendSlot *slot;
	u_int i;

	/*
	 * Several chipset backends may share a vendor. Keep a reference while
	 * probe() runs so concurrent module unload cannot invalidate its ops.
	 */
	mtx_lock(&iowifi7090_lock);
	for (i = *cursor; i < nitems(iowifi7090_backends); i++) {
		slot = &iowifi7090_backends[i];
		if (slot->backend == NULL || slot->backend->vendor != vendor)
			continue;
		slot->references++;
		*cursor = i + 1;
		mtx_unlock(&iowifi7090_lock);
		return (slot);
	}
	*cursor = nitems(iowifi7090_backends);
	mtx_unlock(&iowifi7090_lock);
	return (NULL);
}

static void
iowifi7090_backend_release(struct IOWifi7090BackendSlot *slot)
{
	mtx_lock(&iowifi7090_lock);
	KASSERT(slot->references != 0, ("I/O Wi-Fi backend reference underflow"));
	slot->references--;
	mtx_unlock(&iowifi7090_lock);
}

enum IOWifi7090Vendor
IOWifi7090MatchPCI(uint16_t vendor_id, uint16_t device_id,
    uint8_t class_code, uint8_t subclass)
{
	(void)device_id;

	if (class_code != IOWIFI7090_PCI_CLASS_NETWORK ||
	    subclass != IOWIFI7090_PCI_SUBCLASS_OTHER)
		return (IOWIFI7090_VENDOR_UNKNOWN);
	return (iowifi7090_match_vendor(vendor_id,
	    IOWIFI7090_TRANSPORT_PCI));
}

enum IOWifi7090Vendor
IOWifi7090MatchPeripheral(uint16_t vendor_id, uint16_t product_id,
    enum IOWifi7090Transport transport)
{
	(void)product_id;
	if (transport != IOWIFI7090_TRANSPORT_USB &&
	    transport != IOWIFI7090_TRANSPORT_SDIO)
		return (IOWIFI7090_VENDOR_UNKNOWN);
	return (iowifi7090_match_vendor(vendor_id, transport));
}

const struct IOWifi7090Device *
IOWifi7090GetDevice(const struct IOWifi7090Instance *instance)
{
	return (instance == NULL ? NULL : &instance->device);
}

int
IOWifi7090BackendRegister(const struct IOWifi7090Backend *backend)
{
	u_int i;
	int error;

	if (backend == NULL || backend->name == NULL ||
	    backend->name[0] == '\0' || backend->probe == NULL ||
	    backend->attach == NULL || backend->detach == NULL ||
	    backend->vendor < IOWIFI7090_VENDOR_INTEL ||
	    backend->vendor >= IOWIFI7090_VENDOR_UNKNOWN ||
	    ((backend->start == NULL) != (backend->stop == NULL)) ||
	    ((backend->suspend == NULL) != (backend->resume == NULL)))
		return (EINVAL);

	error = ENOSPC;
	mtx_lock(&iowifi7090_lock);
	for (i = 0; i < nitems(iowifi7090_backends); i++) {
		if (iowifi7090_backends[i].backend == backend) {
			error = EEXIST;
			goto out;
		}
		if (iowifi7090_backends[i].backend == NULL) {
			iowifi7090_backends[i].backend = backend;
			iowifi7090_backends[i].references = 0;
			error = 0;
			goto out;
		}
	}
out:
	mtx_unlock(&iowifi7090_lock);
	return (error);
}

int
IOWifi7090BackendUnregister(const struct IOWifi7090Backend *backend)
{
	u_int i;
	int error;

	if (backend == NULL)
		return (EINVAL);

	error = ENOENT;
	mtx_lock(&iowifi7090_lock);
	for (i = 0; i < nitems(iowifi7090_backends); i++) {
		struct IOWifi7090BackendSlot *slot = &iowifi7090_backends[i];

		if (slot->backend != backend)
			continue;
		if (slot->references != 0) {
			error = EBUSY;
			break;
		}
		slot->backend = NULL;
		error = 0;
		break;
	}
	mtx_unlock(&iowifi7090_lock);
	return (error);
}

int
IOWifi7090Probe(const struct IOWifi7090Device *device)
{
	struct IOWifi7090BackendSlot *slot;
	enum IOWifi7090Vendor vendor;
	u_int cursor;

	if (device == NULL)
		return (EINVAL);

	if (device->transport == IOWIFI7090_TRANSPORT_PCI)
		vendor = IOWifi7090MatchPCI(device->vendor_id, device->device_id,
		    device->class_code, device->subclass);
	else
		vendor = IOWifi7090MatchPeripheral(device->vendor_id,
		    device->device_id, device->transport);
	if (vendor == IOWIFI7090_VENDOR_UNKNOWN)
		return (ENXIO);

	cursor = 0;
	while ((slot = iowifi7090_backend_acquire(vendor, &cursor)) != NULL) {
		int error;

		error = slot->backend->probe(device);
		iowifi7090_backend_release(slot);
		if (error == 0)
			return (0);
	}
	return (ENXIO);
}

int
IOWifi7090Attach(const struct IOWifi7090Device *device,
    struct IOWifi7090Instance **result)
{
	struct IOWifi7090Instance *instance;
	struct IOWifi7090BackendSlot *slot;
	enum IOWifi7090Vendor vendor;
	u_int cursor;
	int error;

	if (device == NULL || result == NULL)
		return (EINVAL);
	*result = NULL;

	if (device->transport == IOWIFI7090_TRANSPORT_PCI)
		vendor = IOWifi7090MatchPCI(device->vendor_id, device->device_id,
		    device->class_code, device->subclass);
	else
		vendor = IOWifi7090MatchPeripheral(device->vendor_id,
		    device->device_id, device->transport);
	if (vendor == IOWIFI7090_VENDOR_UNKNOWN)
		return (ENXIO);

	/*
	 * Probe every registered chipset backend for this vendor. A vendor may
	 * ship many unrelated WLAN families, so vendor ID alone is insufficient.
	 */
	cursor = 0;
	while ((slot = iowifi7090_backend_acquire(vendor, &cursor)) != NULL) {
		if (slot->backend->probe(device) != 0) {
			iowifi7090_backend_release(slot);
			continue;
		}

		instance = malloc(sizeof(*instance), M_IOWIFI7090,
		    M_WAITOK | M_ZERO);
		mtx_init(&instance->lock, "iowifi7090 instance", NULL, MTX_DEF);
		instance->device = *device;
		instance->backend = slot->backend;
		instance->slot = slot;

		error = instance->backend->attach(instance,
		    &instance->backend_context);
		if (error != 0) {
			mtx_destroy(&instance->lock);
			iowifi7090_backend_release(slot);
			free(instance, M_IOWIFI7090);
			return (error);
		}

		*result = instance;
		return (0);
	}
	return (ENXIO);
}

/*
 * Lifecycle and data-path entry points take the per-instance mutex before
 * inspecting state or calling a backend.  MTX_DEF is intentional: chipset
 * callbacks may sleep while stopping queues, draining tasks, or touching
 * firmware/USB control paths.
 *
 * The bus frontend must still prevent new API entrants once detach begins and
 * must keep the instance pointer alive until in-flight callers have returned.
 * The mutex serializes operations; it is not a substitute for frontend
 * object-lifetime management.
 */
int
IOWifi7090Detach(struct IOWifi7090Instance *instance)
{
	int error;

	if (instance == NULL)
		return (0);

	mtx_lock(&instance->lock);
	/*
	 * A bus detach may arrive while the device is suspended. Stop() is
	 * rejected in that state, so restore the backend before teardown.
	 */
	if (instance->suspended) {
		if (instance->backend->resume == NULL) {
			error = EOPNOTSUPP;
			goto out;
		}
		error = instance->backend->resume(instance,
		    instance->backend_context);
		if (error != 0)
			goto out;
		instance->suspended = false;
	}

	if (instance->started) {
		if (instance->backend->stop == NULL) {
			error = EOPNOTSUPP;
			goto out;
		}
		error = instance->backend->stop(instance,
		    instance->backend_context);
		if (error != 0)
			goto out;
		instance->started = false;
	}

	error = instance->backend->detach(instance, instance->backend_context);
	if (error != 0)
		goto out;

	/*
	 * No backend callback may run after this point. The frontend remains
	 * responsible for excluding new callers and waiting for existing callers
	 * before releasing its device softc.
	 */
	iowifi7090_backend_release(instance->slot);
	mtx_unlock(&instance->lock);
	mtx_destroy(&instance->lock);
	free(instance, M_IOWIFI7090);
	return (0);

out:
	mtx_unlock(&instance->lock);
	return (error);
}

int
IOWifi7090Start(struct IOWifi7090Instance *instance)
{
	int error;

	if (instance == NULL)
		return (EINVAL);
	mtx_lock(&instance->lock);
	if (instance->started) {
		error = EALREADY;
		goto out;
	}
	if (instance->suspended) {
		error = EBUSY;
		goto out;
	}
	if (instance->backend->start == NULL) {
		error = EOPNOTSUPP;
		goto out;
	}
	error = instance->backend->start(instance, instance->backend_context);
	if (error == 0)
		instance->started = true;
out:
	mtx_unlock(&instance->lock);
	return (error);
}

int
IOWifi7090Stop(struct IOWifi7090Instance *instance)
{
	int error;

	if (instance == NULL)
		return (EINVAL);
	mtx_lock(&instance->lock);
	if (!instance->started) {
		error = 0;
		goto out;
	}
	if (instance->suspended) {
		error = EBUSY;
		goto out;
	}
	if (instance->backend->stop == NULL) {
		error = EOPNOTSUPP;
		goto out;
	}
	error = instance->backend->stop(instance, instance->backend_context);
	if (error == 0)
		instance->started = false;
out:
	mtx_unlock(&instance->lock);
	return (error);
}

int
IOWifi7090Suspend(struct IOWifi7090Instance *instance)
{
	int error;

	if (instance == NULL)
		return (EINVAL);
	mtx_lock(&instance->lock);
	if (instance->suspended) {
		error = EALREADY;
		goto out;
	}
	if (instance->backend->suspend == NULL) {
		error = EOPNOTSUPP;
		goto out;
	}

	error = instance->backend->suspend(instance, instance->backend_context);
	if (error == 0)
		instance->suspended = true;
out:
	mtx_unlock(&instance->lock);
	return (error);
}

int
IOWifi7090Resume(struct IOWifi7090Instance *instance)
{
	int error;

	if (instance == NULL)
		return (EINVAL);
	mtx_lock(&instance->lock);
	if (!instance->suspended) {
		error = EALREADY;
		goto out;
	}
	if (instance->backend->resume == NULL) {
		error = EOPNOTSUPP;
		goto out;
	}

	error = instance->backend->resume(instance, instance->backend_context);
	if (error == 0)
		instance->suspended = false;
out:
	mtx_unlock(&instance->lock);
	return (error);
}

int
IOWifi7090Transmit(struct IOWifi7090Instance *instance, const void *frame,
    size_t length)
{
	int error;

	if (instance == NULL || frame == NULL || length == 0)
		return (EINVAL);
	mtx_lock(&instance->lock);
	if (!instance->started || instance->suspended)
		error = ENETDOWN;
	else if (instance->backend->transmit == NULL)
		error = EOPNOTSUPP;
	else
		error = instance->backend->transmit(instance,
		    instance->backend_context, frame, length);
	mtx_unlock(&instance->lock);
	return (error);
}

int
IOWifi7090SetChannel(struct IOWifi7090Instance *instance, uint16_t channel)
{
	int error;

	if (instance == NULL || channel == 0)
		return (EINVAL);
	mtx_lock(&instance->lock);
	if (instance->suspended)
		error = EBUSY;
	else if (instance->backend->set_channel == NULL)
		error = EOPNOTSUPP;
	else
		error = instance->backend->set_channel(instance,
		    instance->backend_context, channel);
	mtx_unlock(&instance->lock);
	return (error);
}

