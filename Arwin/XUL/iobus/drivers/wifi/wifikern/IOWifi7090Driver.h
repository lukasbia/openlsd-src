/*
 * IOWifi7090Driver.h
 *
 * XUL I/O Bus wireless-driver core interface.
 *
 * Copyright (c) OpenLSD contributors.
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef _IOBUS_IOWIFI7090DRIVER_H_
#define _IOBUS_IOWIFI7090DRIVER_H_

#include <sys/types.h>

struct IOWifi7090Instance;

enum IOWifi7090Vendor {
	IOWIFI7090_VENDOR_INTEL = 0,
	IOWIFI7090_VENDOR_REALTEK,
	IOWIFI7090_VENDOR_QUALCOMM_ATHEROS,
	IOWIFI7090_VENDOR_BROADCOM,
	IOWIFI7090_VENDOR_MEDIATEK,
	/* Legacy Ralink PCI/USB IDs are part of the MediaTek family. */
	IOWIFI7090_VENDOR_RALINK = IOWIFI7090_VENDOR_MEDIATEK,
	IOWIFI7090_VENDOR_UNKNOWN = IOWIFI7090_VENDOR_MEDIATEK + 1
};

enum IOWifi7090Transport {
	IOWIFI7090_TRANSPORT_PCI = 1,
	IOWIFI7090_TRANSPORT_USB,
	IOWIFI7090_TRANSPORT_SDIO
};

/*
 * Bus frontends populate this descriptor after enumerating a function.
 * bus_device is an opaque pointer owned by the frontend and remains valid
 * until IOWifi7090Detach() has completed.
 */
struct IOWifi7090Device {
	enum IOWifi7090Transport transport;
	uint16_t vendor_id;
	uint16_t device_id;
	uint16_t subvendor_id;
	uint16_t subdevice_id;
	uint16_t revision;
	uint8_t class_code;
	uint8_t subclass;
	uint8_t interface_index;
	uint8_t configuration_index;
	void *bus_device;
};

/*
 * A chipset backend must perform exact device/revision matching in probe().
 * Vendor-family recognition alone never authorizes hardware attachment.
 * probe() must be side-effect-free, return zero only for an exact supported
 * device/revision/interface match, and reject every unsupported combination.
 *
 * Callbacks execute in the kernel. Backends must obey the bus frontend's
 * context rules and must not sleep from interrupt context. The frontend must
 * serialize API object lifetime: once detach begins, no new API call may
 * enter, and the instance must remain allocated until all existing callers
 * have returned. The core serializes backend callbacks and state transitions
 * with a sleepable per-instance mutex. attach() must release every partial
 * allocation itself when it returns an error. transmit() borrows the
 * frame buffer only for the duration of the callback; it must copy data before
 * queuing asynchronous DMA. detach() must return nonzero without freeing its
 * context when teardown is incomplete, allowing the frontend to retry.
 */
struct IOWifi7090Backend {
	const char *name;
	enum IOWifi7090Vendor vendor;
	int (*probe)(const struct IOWifi7090Device *);
	int (*attach)(struct IOWifi7090Instance *, void **);
	int (*detach)(struct IOWifi7090Instance *, void *);
	int (*start)(struct IOWifi7090Instance *, void *);
	int (*stop)(struct IOWifi7090Instance *, void *);
	int (*suspend)(struct IOWifi7090Instance *, void *);
	int (*resume)(struct IOWifi7090Instance *, void *);
	int (*transmit)(struct IOWifi7090Instance *, void *,
	    const void *, size_t);
	int (*set_channel)(struct IOWifi7090Instance *, void *, uint16_t);
};

/* Backend registration is normally performed during module load. */
int IOWifi7090BackendRegister(const struct IOWifi7090Backend *);
int IOWifi7090BackendUnregister(const struct IOWifi7090Backend *);
/* Returns zero only when a registered chipset backend accepts the device. */
int IOWifi7090Probe(const struct IOWifi7090Device *);

/* Bus-neutral vendor-family recognition. Exact matching belongs to probe(). */
enum IOWifi7090Vendor IOWifi7090MatchPCI(uint16_t, uint16_t, uint8_t,
    uint8_t);
enum IOWifi7090Vendor IOWifi7090MatchPeripheral(uint16_t, uint16_t,
    enum IOWifi7090Transport);
const struct IOWifi7090Device *
IOWifi7090GetDevice(const struct IOWifi7090Instance *);

/* Backend lifecycle and packet/control entry points. */
int IOWifi7090Attach(const struct IOWifi7090Device *,
    struct IOWifi7090Instance **);
/* Detach resumes a suspended backend, then stops it if started. On resume
 * or stop failure, the instance remains live so the frontend can retry. */
int IOWifi7090Detach(struct IOWifi7090Instance *);
int IOWifi7090Start(struct IOWifi7090Instance *);
int IOWifi7090Stop(struct IOWifi7090Instance *);
/* Suspend/resume are stateful; duplicate transitions return EALREADY. */
int IOWifi7090Suspend(struct IOWifi7090Instance *);
int IOWifi7090Resume(struct IOWifi7090Instance *);
int IOWifi7090Transmit(struct IOWifi7090Instance *, const void *, size_t);
int IOWifi7090SetChannel(struct IOWifi7090Instance *, uint16_t);

#endif /* _IOBUS_IOWIFI7090DRIVER_H_ */
