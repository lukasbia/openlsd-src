/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright 1997, Stefan Esser <se@freebsd.org>
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice unmodified, this list of conditions, and the following
 *    disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include <sys/cdefs.h>
#include "opt_bus.h"	/* XXX trim includes */

#include <sys/types.h>
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/malloc.h>
#include <sys/module.h>
#include <sys/linker.h>
#include <sys/fcntl.h>
#include <sys/conf.h>
#include <sys/kernel.h>
#include <sys/mman.h>
#include <sys/proc.h>
#include <sys/priv.h>
#include <sys/queue.h>
#include <sys/rwlock.h>
#include <sys/sglist.h>
#include <sys/sysctl.h>

#include <vm/vm.h>
#include <vm/pmap.h>
#include <vm/vm_extern.h>
#include <vm/vm_map.h>
#include <vm/vm_object.h>
#include <vm/vm_page.h>
#include <vm/vm_pager.h>

#include <sys/bus.h>
#include <machine/bus.h>
#include <sys/rman.h>
#include <machine/resource.h>

#include <sys/pciio.h>
#include <dev/pci/pcireg.h>
#include <dev/pci/pcivar.h>

#include "pcib_if.h"
#include "pci_if.h"

#ifdef COMPAT_FREEBSD32
struct pci_conf32 {
	struct pcisel	pc_sel;		/* domain+bus+slot+function */
	u_int8_t	pc_hdr;		/* PCI header type */
	u_int16_t	pc_subvendor;	/* card vendor ID */
	u_int16_t	pc_subdevice;	/* card device ID, assigned by
					   card vendor */
	u_int16_t	pc_vendor;	/* chip vendor ID */
	u_int16_t	pc_device;	/* chip device ID, assigned by
					   chip vendor */
	u_int8_t	pc_class;	/* chip PCI class */
	u_int8_t	pc_subclass;	/* chip PCI subclass */
	u_int8_t	pc_progif;	/* chip PCI programming interface */
	u_int8_t	pc_revid;	/* chip revision ID */
	char		pd_name[PCI_MAXNAMELEN + 1];  /* device name */
	u_int32_t	pd_unit;	/* device unit number */
	int		pd_numa_domain;	/* device NUMA domain */
	u_int32_t	pc_reported_len;/* length of PCI data reported */
	uint8_t		pc_secbus;	/* secondary bus number */
	uint8_t		pc_subbus;	/* subordinate bus number */
	char		pc_spare[62];	/* space for future fields */
};

struct pci_match_conf32 {
	struct pcisel		pc_sel;		/* domain+bus+slot+function */
	char			pd_name[PCI_MAXNAMELEN + 1];  /* device name */
	u_int32_t		pd_unit;	/* Unit number */
	u_int16_t		pc_vendor;	/* PCI Vendor ID */
	u_int16_t		pc_device;	/* PCI Device ID */
	u_int8_t		pc_class;	/* PCI class */
	u_int32_t		flags;		/* Matching expression */
};

struct pci_conf_io32 {
	u_int32_t		pat_buf_len;	/* pattern buffer length */
	u_int32_t		num_patterns;	/* number of patterns */
	u_int32_t		patterns;	/* struct pci_match_conf ptr */
	u_int32_t		match_buf_len;	/* match buffer length */
	u_int32_t		num_matches;	/* number of matches returned */
	u_int32_t		matches;	/* struct pci_conf ptr */
	u_int32_t		offset;		/* offset into device list */
	u_int32_t		generation;	/* device list generation */
	u_int32_t		status;		/* request status */
};

#define	PCIOCGETCONF32	_IOC_NEWTYPE(PCIOCGETCONF, struct pci_conf_io32)
#endif

#define PCI_USER_MAX_LEASES	32

/*
 * This is the user interface to PCI configuration space.
 */

static d_open_t 	pci_open;
static d_close_t	pci_close;
static d_ioctl_t	pci_ioctl;

struct cdevsw pcicdev = {
	.d_version =	D_VERSION,
	.d_flags =	0,
	.d_open =	pci_open,
	.d_close =	pci_close,
	.d_ioctl =	pci_ioctl,
	.d_name =	"pci",
};

extern int pci_user_lease_enable;

static int pci_user_quiesce_device(device_t dev);
static int pci_user_reset_device(device_t dev);

struct pci_user_file;

struct pci_user_bar_lease {
	TAILQ_ENTRY(pci_user_bar_lease) link;
	TAILQ_ENTRY(pci_user_bar_lease) active_link;
	uint64_t id;
	device_t dev;
	struct pci_user_file *owner;
	bool active;
	bool in_file;
	bool releasing;
	struct resource *resource;
	int type;
	int rid;
	uint32_t flags;
	uint64_t length;
};

TAILQ_HEAD(pci_user_bar_lease_head, pci_user_bar_lease);

/*
 * A lease whose reset or resource release fails must remain reachable.  The
 * device stays busy and its BAR remains reserved; retaining the lease record
 * also preserves the resource handle for diagnostics and future recovery.
 * Entries are protected by bus_topo_lock.
 */
static struct pci_user_bar_lease_head pci_user_quarantine =
    TAILQ_HEAD_INITIALIZER(pci_user_quarantine);
static struct pci_user_bar_lease_head pci_user_active_leases =
    TAILQ_HEAD_INITIALIZER(pci_user_active_leases);

/*
 * Report retained leases after a failed reset or resource rollback.  The
 * topology lock protects the quarantine list against lease setup and file
 * descriptor destruction.
 */
static int
sysctl_pci_user_quarantine_count(SYSCTL_HANDLER_ARGS)
{
	struct pci_user_bar_lease *lease;
	u_int count;
	int error;

	count = 0;
	bus_topo_lock();
	TAILQ_FOREACH(lease, &pci_user_quarantine, link)
		count++;
	bus_topo_unlock();

	error = SYSCTL_OUT(req, &count, sizeof(count));
	return (error);
}

SYSCTL_PROC(_hw_pci, OID_AUTO, user_lease_quarantine_count,
    CTLTYPE_UINT | CTLFLAG_RD | CTLFLAG_MPSAFE, NULL, 0,
    sysctl_pci_user_quarantine_count, "IU",
    "Number of PCI quarantine records retained after failed reset or rollback");

struct pci_user_file {
	TAILQ_ENTRY(pci_user_file) bound_link;
	struct pci_user_bar_lease_head leases;
	u_int lease_count;
	uid_t bound_uid;
	struct pcisel bound_sel;
	device_t bound_dev;
	uint32_t bound_bar_mask;
	bool policy_bound;
	bool bound_busy;
	bool bound_quiesced;
};

TAILQ_HEAD(pci_user_bound_file_head, pci_user_file);
static struct pci_user_bound_file_head pci_user_bound_files =
    TAILQ_HEAD_INITIALIZER(pci_user_bound_files);

static uint64_t pci_user_next_lease_id = 1;

static void pci_user_quarantine_lease(struct pci_user_bar_lease *lease);
static void pci_user_quarantine_device_leases(device_t dev);
static bool pci_user_device_has_other_active_lease(
    struct pci_user_bar_lease *current);

static int
pci_user_release_bar_lease(struct pci_user_bar_lease *lease)
{
	int error;

	/*
	 * Reset only when releasing the final BAR lease.  Resetting between
	 * BAR releases would invalidate registers still owned by another
	 * lease from this driver.
	 */
	if (!pci_user_device_has_other_active_lease(lease)) {
		error = pci_user_reset_device(lease->dev);
		if (error != 0)
			return (error);
	}
	error = bus_release_resource(lease->dev, lease->type, lease->rid,
	    lease->resource);
	if (error != 0)
		return (error);
	if (lease->active) {
		TAILQ_REMOVE(&pci_user_active_leases, lease, active_link);
		lease->active = false;
	}
	device_unbusy(lease->dev);
	free(lease, M_DEVBUF);
	return (0);
}

static void
pci_user_file_dtor(void *arg)
{
	struct pci_user_file *file = arg;
	struct pci_user_bar_lease *lease;

	bus_topo_lock();
	if (file->policy_bound) {
		TAILQ_REMOVE(&pci_user_bound_files, file, bound_link);
		file->policy_bound = false;
	}
	while ((lease = TAILQ_FIRST(&file->leases)) != NULL) {
		TAILQ_REMOVE(&file->leases, lease, link);
		file->lease_count--;
		lease->in_file = false;
		if (pci_user_release_bar_lease(lease) != 0) {
			device_printf(lease->dev,
			    "failed to release user PCI BAR lease; device quarantined\n");
			/*
			 * A failed reset makes every outstanding BAR lease for this
			 * function unsafe.  Quarantine them together and invalidate
			 * their per-open lease identifiers.
			 */
			if (lease->active)
				pci_user_quarantine_device_leases(lease->dev);
			else
				pci_user_quarantine_lease(lease);
		}
	}
	if (file->bound_busy) {
		device_unbusy(file->bound_dev);
		file->bound_busy = false;
	}
	bus_topo_unlock();
	free(file, M_DEVBUF);
}

static struct pci_user_bar_lease *
pci_user_find_bar_lease(struct pci_user_file *file, uint64_t id)
{
	struct pci_user_bar_lease *lease;

	TAILQ_FOREACH(lease, &file->leases, link) {
		if (lease->id == id)
			return (lease);
	}
	return (NULL);
}

/*
 * A failed reset or rollback leaves the device pinned in the global
 * quarantine.  Do not permit another open file to reset or lease that same
 * function while the earlier quarantine record is outstanding.
 */
static bool
pci_user_device_quarantined(device_t dev)
{
	struct pci_user_bar_lease *lease;

	TAILQ_FOREACH(lease, &pci_user_quarantine, link) {
		if (lease->dev == dev)
			return (true);
	}
	return (false);
}

static bool
pci_user_device_has_active_lease(device_t dev)
{
	struct pci_user_bar_lease *lease;

	TAILQ_FOREACH(lease, &pci_user_active_leases, active_link) {
		if (lease->dev == dev)
			return (true);
	}
	return (false);
}

static bool
pci_user_device_has_other_active_lease(struct pci_user_bar_lease *current)
{
	struct pci_user_bar_lease *lease;

	TAILQ_FOREACH(lease, &pci_user_active_leases, active_link) {
		if (lease != current && lease->dev == current->dev)
			return (true);
	}
	return (false);
}

static bool
pci_user_device_leased_by_other(struct pci_user_file *file, device_t dev)
{
	struct pci_user_bar_lease *lease;

	TAILQ_FOREACH(lease, &pci_user_active_leases, active_link) {
		if (lease->dev == dev && lease->owner != file)
			return (true);
	}
	return (false);
}

static void
pci_user_quarantine_lease(struct pci_user_bar_lease *lease)
{
	if (lease->in_file) {
		TAILQ_REMOVE(&lease->owner->leases, lease, link);
		lease->owner->lease_count--;
		lease->in_file = false;
	}
	if (lease->active) {
		TAILQ_REMOVE(&pci_user_active_leases, lease, active_link);
		lease->active = false;
	}
	lease->owner = NULL;
	TAILQ_INSERT_TAIL(&pci_user_quarantine, lease, link);
}

static void
pci_user_quarantine_device_leases(device_t dev)
{
	struct pci_user_bar_lease *lease, *next;

	TAILQ_FOREACH_SAFE(lease, &pci_user_active_leases, active_link, next) {
		if (lease->dev == dev)
			pci_user_quarantine_lease(lease);
	}
}

static bool
pci_user_same_sel(const struct pcisel *a, const struct pcisel *b)
{
	return (a->pc_domain == b->pc_domain && a->pc_bus == b->pc_bus &&
	    a->pc_dev == b->pc_dev && a->pc_func == b->pc_func);
}

static bool
pci_user_device_bound_by_other(struct pci_user_file *file,
    const struct pcisel *sel)
{
	struct pci_user_file *other;

	TAILQ_FOREACH(other, &pci_user_bound_files, bound_link) {
		if (other != file && other->policy_bound &&
		    pci_user_same_sel(&other->bound_sel, sel))
			return (true);
	}
	return (false);
}

/*
 * Raw privileged config writes must not bypass a live delegated reservation.
 * Called with bus_topo_lock held.
 */
static bool
pci_user_device_reserved(device_t dev)
{
	struct pci_user_file *file;

	if (pci_user_device_quarantined(dev) ||
	    pci_user_device_has_active_lease(dev))
		return (true);
	TAILQ_FOREACH(file, &pci_user_bound_files, bound_link) {
		if (file->policy_bound && file->bound_dev == dev)
			return (true);
	}
	return (false);
}

/*
 * Bind a privileged launcher descriptor to one device and service identity.
 * This ioctl is intentionally not delegated to the driver process.
 */
static int
pci_user_bind_file(struct pci_user_file *file, struct pci_user_bind *request)
{
	struct pci_user_file *other;
	struct pci_user_bar_lease *quarantine;
	struct pci_map *pm;
	device_t pcidev;
	uid_t target_uid;
	int bar, error;

	if (!pci_user_lease_enable)
		return (EPERM);
	if (file->policy_bound || file->lease_count != 0)
		return (EBUSY);
	if (request->pub_sel.pc_dev > 31 || request->pub_sel.pc_func > 7 ||
	    request->pub_uid == 0 || request->pub_bar_mask == 0 ||
	    (request->pub_bar_mask & ~0x3fU) != 0)
		return (EINVAL);
	target_uid = (uid_t)request->pub_uid;
	if ((uint32_t)target_uid != request->pub_uid)
		return (EINVAL);

	pcidev = pci_find_dbsf(request->pub_sel.pc_domain,
	    request->pub_sel.pc_bus, request->pub_sel.pc_dev,
	    request->pub_sel.pc_func);
	if (pcidev == NULL)
		return (ENODEV);
	if (device_is_attached(pcidev) ||
	    pci_user_device_quarantined(pcidev) ||
	    pci_user_device_has_active_lease(pcidev))
		return (EBUSY);
	if (!pcie_flr_supported(pcidev))
		return (ENOTSUP);
	for (bar = 0; bar < 6; bar++) {
		if ((request->pub_bar_mask & (1U << bar)) == 0)
			continue;
		pm = pci_find_bar(pcidev, PCIR_BAR(bar));
		if (pm == NULL ||
		    pm->pm_size >= sizeof(pci_addr_t) * NBBY)
			return (EINVAL);
	}

	TAILQ_FOREACH(other, &pci_user_bound_files, bound_link) {
		if (other->policy_bound &&
		    pci_user_same_sel(&other->bound_sel, &request->pub_sel))
			return (EBUSY);
	}

	/*
	 * Establish a quiescent function before handing the descriptor to an
	 * unprivileged service.  In particular, do not leave firmware-enabled
	 * bus mastering active during the interval before its first BAR lease.
	 */
	quarantine = malloc(sizeof(*quarantine), M_DEVBUF, M_WAITOK | M_ZERO);
	quarantine->dev = pcidev;
	device_busy(pcidev);
	error = pci_user_reset_device(pcidev);
	if (error != 0) {
		device_printf(pcidev,
		    "unable to quiesce device for user binding; device quarantined\n");
		pci_user_quarantine_lease(quarantine);
		return (error);
	}
	free(quarantine, M_DEVBUF);

	file->bound_uid = target_uid;
	file->bound_sel = request->pub_sel;
	file->bound_dev = pcidev;
	file->bound_bar_mask = request->pub_bar_mask;
	file->policy_bound = true;
	file->bound_busy = true;
	file->bound_quiesced = true;
	TAILQ_INSERT_TAIL(&pci_user_bound_files, file, bound_link);
	return (0);
}

static int
pci_user_quiesce_device(device_t dev)
{
	struct pci_devinfo *dinfo;
	uint16_t command, control, verify;

	dinfo = device_get_ivars(dev);
	command = pci_read_config(dev, PCIR_COMMAND, 2);
	if (command == 0xffff)
		return (ENODEV);
	command &= ~PCIM_CMD_BUSMASTEREN;
	command |= PCIM_CMD_INTxDIS;
	pci_write_config(dev, PCIR_COMMAND, command, 2);
	verify = pci_read_config(dev, PCIR_COMMAND, 2);
	if (verify == 0xffff ||
	    (verify & (PCIM_CMD_BUSMASTEREN | PCIM_CMD_INTxDIS)) !=
	    PCIM_CMD_INTxDIS)
		return (EIO);

	if (dinfo->cfg.msi.msi_location != 0) {
		control = pci_read_config(dev,
		    dinfo->cfg.msi.msi_location + PCIR_MSI_CTRL, 2);
		if (control == 0xffff)
			return (ENODEV);
		control &= ~PCIM_MSICTRL_MSI_ENABLE;
		pci_write_config(dev,
		    dinfo->cfg.msi.msi_location + PCIR_MSI_CTRL, control, 2);
		verify = pci_read_config(dev,
		    dinfo->cfg.msi.msi_location + PCIR_MSI_CTRL, 2);
		if (verify == 0xffff || (verify & PCIM_MSICTRL_MSI_ENABLE) != 0)
			return (EIO);
	}
	if (dinfo->cfg.msix.msix_location != 0) {
		control = pci_read_config(dev,
		    dinfo->cfg.msix.msix_location + PCIR_MSIX_CTRL, 2);
		if (control == 0xffff)
			return (ENODEV);
		control &= ~PCIM_MSIXCTRL_MSIX_ENABLE;
		control |= PCIM_MSIXCTRL_FUNCTION_MASK;
		pci_write_config(dev,
		    dinfo->cfg.msix.msix_location + PCIR_MSIX_CTRL, control, 2);
		verify = pci_read_config(dev,
		    dinfo->cfg.msix.msix_location + PCIR_MSIX_CTRL, 2);
		if (verify == 0xffff ||
		    (verify & (PCIM_MSIXCTRL_MSIX_ENABLE |
		    PCIM_MSIXCTRL_FUNCTION_MASK)) != PCIM_MSIXCTRL_FUNCTION_MASK)
			return (EIO);
	}
	if (dinfo->cfg.ht.ht_msimap != 0) {
		control = pci_read_config(dev,
		    dinfo->cfg.ht.ht_msimap + PCIR_HT_COMMAND, 2);
		if (control == 0xffff)
			return (ENODEV);
		control &= ~PCIM_HTCMD_MSI_ENABLE;
		pci_write_config(dev,
		    dinfo->cfg.ht.ht_msimap + PCIR_HT_COMMAND, control, 2);
		verify = pci_read_config(dev,
		    dinfo->cfg.ht.ht_msimap + PCIR_HT_COMMAND, 2);
		if (verify == 0xffff || (verify & PCIM_HTCMD_MSI_ENABLE) != 0)
			return (EIO);
	}
	return (0);
}

static int
pci_user_reset_device(device_t dev)
{
	struct pci_devinfo *dinfo;
	uint16_t status;
	int error;

	/*
	 * Verify that DMA and interrupt generation are disabled before reset.
	 * Read-back failures are fatal: never grant or return a BAR lease when
	 * the function's quiescent state cannot be established.
	 */
	error = pci_user_quiesce_device(dev);
	if (error != 0)
		return (error);
	if (!pcie_flr(dev, 1000, false)) {
		error = pci_user_quiesce_device(dev);
		if (error != 0)
			return (error);
		if (!pcie_flr(dev, 1000, true))
			return (EBUSY);
	}
	dinfo = device_get_ivars(dev);
	status = pci_read_config(dev,
	    dinfo->cfg.pcie.pcie_location + PCIER_DEVICE_STA, 2);
	if (status == 0xffff)
		return (ENODEV);
	if ((status & PCIEM_STA_TRANSACTION_PND) != 0) {
		error = pci_user_quiesce_device(dev);
		return (error != 0 ? error : EBUSY);
	}
	return (pci_user_quiesce_device(dev));
}

static int
pci_user_create_bar_lease(struct pci_user_file *file,
    struct pci_user_lease *request, struct thread *td)
{
	struct pci_user_bar_lease *lease;
	struct pci_map *pm;
	device_t pcidev;
	pci_addr_t bar_length;
	int bar, error;

	if (!pci_user_lease_enable)
		return (EPERM);
	if (file->lease_count >= PCI_USER_MAX_LEASES)
		return (ENOSPC);
	if (request->pul_bar >= 6 ||
	    (request->pul_flags & ~PCI_USER_LEASE_WRITE) != 0)
		return (EINVAL);
	error = securelevel_gt(td->td_ucred, 0);
	if (error != 0)
		return (error);
	if (file->policy_bound) {
		if (td->td_ucred->cr_uid != file->bound_uid ||
		    !pci_user_same_sel(&file->bound_sel, &request->pul_sel) ||
		    (file->bound_bar_mask & (1U << request->pul_bar)) == 0)
			return (EPERM);
	} else {
		error = priv_check(td, PRIV_DRIVER);
		if (error != 0)
			return (error);
	}

	pcidev = pci_find_dbsf(request->pul_sel.pc_domain,
	    request->pul_sel.pc_bus, request->pul_sel.pc_dev,
	    request->pul_sel.pc_func);
	if (pcidev == NULL)
		return (ENODEV);
	if (file->policy_bound && pcidev != file->bound_dev)
		return (ENODEV);
	if (device_is_attached(pcidev) ||
	    pci_user_device_quarantined(pcidev) ||
	    pci_user_device_bound_by_other(file, &request->pul_sel) ||
	    pci_user_device_leased_by_other(file, pcidev))
		return (EBUSY);
	if (!pcie_flr_supported(pcidev))
		return (ENOTSUP);

	bar = PCIR_BAR(request->pul_bar);
	pm = pci_find_bar(pcidev, bar);
	if (pm == NULL || pm->pm_size >= sizeof(pci_addr_t) * NBBY)
		return (EINVAL);
	bar_length = (pci_addr_t)1 << pm->pm_size;
	if (bar_length == 0)
		return (EINVAL);

	/*
	 * Allocate the lease record before pinning/resetting the device.  Every
	 * failure after device_busy() must either release the busy reference or
	 * leave a reachable quarantine record; never strand an untracked pin.
	 */
	lease = malloc(sizeof(*lease), M_DEVBUF, M_WAITOK | M_ZERO);
	lease->dev = pcidev;
	lease->owner = file;
	lease->type = PCI_BAR_MEM(pm->pm_value) ?
	    SYS_RES_MEMORY : SYS_RES_IOPORT;
	lease->rid = bar;
	lease->flags = request->pul_flags;

	/* Hold the NewBus device alive until this file releases the lease. */
	device_busy(pcidev);
	if (!pci_user_device_has_active_lease(pcidev) &&
	    !file->bound_quiesced) {
		error = pci_user_reset_device(pcidev);
		if (error != 0) {
			device_printf(pcidev,
			    "unable to reset device for user BAR lease; device quarantined\n");
			/*
			 * The device may still be bus mastering or have pending
			 * transactions.  Keep the busy reference and an inspectable record.
			 */
			pci_user_quarantine_device_leases(pcidev);
			pci_user_quarantine_lease(lease);
			return (error);
		}
	}
	lease->resource = bus_alloc_resource_any(pcidev, lease->type,
	    &lease->rid, RF_ACTIVE);
	if (lease->resource == NULL) {
		device_unbusy(pcidev);
		free(lease, M_DEVBUF);
		return (EBUSY);
	}
	lease->active = true;
	TAILQ_INSERT_TAIL(&pci_user_active_leases, lease, active_link);
	if (!pci_bar_enabled(pcidev, pm)) {
		error = pci_user_release_bar_lease(lease);
		if (error != 0) {
			device_printf(pcidev,
			    "failed to roll back disabled user BAR; device quarantined\n");
			pci_user_quarantine_device_leases(pcidev);
		}
		return (ENXIO);
	}
	lease->length = rman_get_size(lease->resource);
	if (lease->length == 0 || lease->length > bar_length) {
		error = pci_user_release_bar_lease(lease);
		if (error != 0) {
			device_printf(pcidev,
			    "failed to roll back invalid user BAR lease; device quarantined\n");
			/*
			 * The release helper deliberately leaves the resource and
			 * device busy reference intact on failure.  Preserve its record.
			 */
			pci_user_quarantine_device_leases(pcidev);
		}
		return (ENXIO);
	}

	lease->id = pci_user_next_lease_id++;
	if (lease->id == 0)
		lease->id = pci_user_next_lease_id++;
	while (pci_user_find_bar_lease(file, lease->id) != NULL) {
		lease->id = pci_user_next_lease_id++;
		if (lease->id == 0)
			lease->id = pci_user_next_lease_id++;
	}
	TAILQ_INSERT_TAIL(&file->leases, lease, link);
	file->lease_count++;
	lease->in_file = true;
	request->pul_id = lease->id;
	request->pul_length = lease->length;
	return (0);
}

static int
pci_user_access_bar(struct pci_user_file *file,
    struct pci_user_bar_io *request)
{
	struct pci_user_bar_lease *lease;
	uint64_t end;

	if (!pci_user_lease_enable)
		return (EPERM);
	lease = pci_user_find_bar_lease(file, request->pubi_lease_id);
	if (lease == NULL)
		return (ENOENT);
	/* A lease being returned must not permit further register access. */
	if (lease->releasing)
		return (EBUSY);
	if (request->pubi_op != PCIBARIO_READ &&
	    request->pubi_op != PCIBARIO_WRITE)
		return (EINVAL);
	if (request->pubi_width != 1 && request->pubi_width != 2 &&
	    request->pubi_width != 4 && request->pubi_width != 8)
		return (EINVAL);
	if ((request->pubi_offset & (request->pubi_width - 1)) != 0 ||
	    request->pubi_offset > UINT64_MAX - request->pubi_width)
		return (EINVAL);
	end = request->pubi_offset + request->pubi_width;
	if (end > lease->length)
		return (EINVAL);
	if (request->pubi_op == PCIBARIO_WRITE &&
	    (lease->flags & PCI_USER_LEASE_WRITE) == 0)
		return (EPERM);
	if (request->pubi_width == 8 && lease->type == SYS_RES_IOPORT)
		return (EINVAL);

	switch (request->pubi_width) {
	case 1:
		if (request->pubi_op == PCIBARIO_READ)
			request->pubi_value = bus_read_1(lease->resource,
			    request->pubi_offset);
		else
			bus_write_1(lease->resource, request->pubi_offset,
			    request->pubi_value);
		break;
	case 2:
		if (request->pubi_op == PCIBARIO_READ)
			request->pubi_value = bus_read_2(lease->resource,
			    request->pubi_offset);
		else
			bus_write_2(lease->resource, request->pubi_offset,
			    request->pubi_value);
		break;
	case 4:
		if (request->pubi_op == PCIBARIO_READ)
			request->pubi_value = bus_read_4(lease->resource,
			    request->pubi_offset);
		else
			bus_write_4(lease->resource, request->pubi_offset,
			    request->pubi_value);
		break;
	case 8:
		if (request->pubi_op == PCIBARIO_READ)
			request->pubi_value = bus_read_8(lease->resource,
			    request->pubi_offset);
		else
			bus_write_8(lease->resource, request->pubi_offset,
			    request->pubi_value);
		break;
	}
	return (0);
}

static int
pci_open(struct cdev *dev, int oflags, int devtype, struct thread *td)
{
	struct pci_user_file *file;
	int error;

	/*
	 * Writable opens are permitted for the constrained per-open lease ABI.
	 * Mutating legacy PCI configuration ioctls retain their securelevel and
	 * PRIV_DRIVER checks in pci_ioctl().
	 */
	(void)oflags;
	(void)devtype;
	(void)td;
	file = malloc(sizeof(*file), M_DEVBUF, M_WAITOK | M_ZERO);
	TAILQ_INIT(&file->leases);
	error = devfs_set_cdevpriv(file, pci_user_file_dtor);
	if (error != 0)
		free(file, M_DEVBUF);
	return (error);
}

static int
pci_close(struct cdev *dev, int flag, int devtype, struct thread *td)
{
	return 0;
}

/*
 * Match a single pci_conf structure against an array of pci_match_conf
 * structures.  The first argument, 'matches', is an array of num_matches
 * pci_match_conf structures.  match_buf is a pointer to the pci_conf
 * structure that will be compared to every entry in the matches array.
 * This function returns 1 on failure, 0 on success.
 */
static int
pci_conf_match_native(struct pci_match_conf *matches, int num_matches,
	       struct pci_conf *match_buf)
{
	int i;

	if ((matches == NULL) || (match_buf == NULL) || (num_matches <= 0))
		return(1);

	for (i = 0; i < num_matches; i++) {
		/*
		 * I'm not sure why someone would do this...but...
		 */
		if (matches[i].flags == PCI_GETCONF_NO_MATCH)
			continue;

		/*
		 * Look at each of the match flags.  If it's set, do the
		 * comparison.  If the comparison fails, we don't have a
		 * match, go on to the next item if there is one.
		 */
		if (((matches[i].flags & PCI_GETCONF_MATCH_DOMAIN) != 0)
		 && (match_buf->pc_sel.pc_domain !=
		 matches[i].pc_sel.pc_domain))
			continue;

		if (((matches[i].flags & PCI_GETCONF_MATCH_BUS) != 0)
		 && (match_buf->pc_sel.pc_bus != matches[i].pc_sel.pc_bus))
			continue;

		if (((matches[i].flags & PCI_GETCONF_MATCH_DEV) != 0)
		 && (match_buf->pc_sel.pc_dev != matches[i].pc_sel.pc_dev))
			continue;

		if (((matches[i].flags & PCI_GETCONF_MATCH_FUNC) != 0)
		 && (match_buf->pc_sel.pc_func != matches[i].pc_sel.pc_func))
			continue;

		if (((matches[i].flags & PCI_GETCONF_MATCH_VENDOR) != 0) 
		 && (match_buf->pc_vendor != matches[i].pc_vendor))
			continue;

		if (((matches[i].flags & PCI_GETCONF_MATCH_DEVICE) != 0)
		 && (match_buf->pc_device != matches[i].pc_device))
			continue;

		if (((matches[i].flags & PCI_GETCONF_MATCH_CLASS) != 0)
		 && (match_buf->pc_class != matches[i].pc_class))
			continue;

		if (((matches[i].flags & PCI_GETCONF_MATCH_UNIT) != 0)
		 && (match_buf->pd_unit != matches[i].pd_unit))
			continue;

		if (((matches[i].flags & PCI_GETCONF_MATCH_NAME) != 0)
		 && (strncmp(matches[i].pd_name, match_buf->pd_name,
			     sizeof(match_buf->pd_name)) != 0))
			continue;

		return(0);
	}

	return(1);
}

#ifdef COMPAT_FREEBSD32
static int
pci_conf_match32(struct pci_match_conf32 *matches, int num_matches,
	       struct pci_conf *match_buf)
{
	int i;

	if ((matches == NULL) || (match_buf == NULL) || (num_matches <= 0))
		return(1);

	for (i = 0; i < num_matches; i++) {
		/*
		 * I'm not sure why someone would do this...but...
		 */
		if (matches[i].flags == PCI_GETCONF_NO_MATCH)
			continue;

		/*
		 * Look at each of the match flags.  If it's set, do the
		 * comparison.  If the comparison fails, we don't have a
		 * match, go on to the next item if there is one.
		 */
		if (((matches[i].flags & PCI_GETCONF_MATCH_DOMAIN) != 0)
		 && (match_buf->pc_sel.pc_domain !=
		 matches[i].pc_sel.pc_domain))
			continue;

		if (((matches[i].flags & PCI_GETCONF_MATCH_BUS) != 0)
		 && (match_buf->pc_sel.pc_bus != matches[i].pc_sel.pc_bus))
			continue;

		if (((matches[i].flags & PCI_GETCONF_MATCH_DEV) != 0)
		 && (match_buf->pc_sel.pc_dev != matches[i].pc_sel.pc_dev))
			continue;

		if (((matches[i].flags & PCI_GETCONF_MATCH_FUNC) != 0)
		 && (match_buf->pc_sel.pc_func != matches[i].pc_sel.pc_func))
			continue;

		if (((matches[i].flags & PCI_GETCONF_MATCH_VENDOR) != 0)
		 && (match_buf->pc_vendor != matches[i].pc_vendor))
			continue;

		if (((matches[i].flags & PCI_GETCONF_MATCH_DEVICE) != 0)
		 && (match_buf->pc_device != matches[i].pc_device))
			continue;

		if (((matches[i].flags & PCI_GETCONF_MATCH_CLASS) != 0)
		 && (match_buf->pc_class != matches[i].pc_class))
			continue;

		if (((matches[i].flags & PCI_GETCONF_MATCH_UNIT) != 0)
		 && (match_buf->pd_unit != matches[i].pd_unit))
			continue;

		if (((matches[i].flags & PCI_GETCONF_MATCH_NAME) != 0)
		 && (strncmp(matches[i].pd_name, match_buf->pd_name,
			     sizeof(match_buf->pd_name)) != 0))
			continue;

		return(0);
	}

	return(1);
}
#endif	/* COMPAT_FREEBSD32 */

#if defined(COMPAT_FREEBSD4) || defined(COMPAT_FREEBSD5) || \
    defined(COMPAT_FREEBSD6)
#define PRE7_COMPAT

typedef enum {
	PCI_GETCONF_NO_MATCH_FREEBSD6	= 0x00,
	PCI_GETCONF_MATCH_BUS_FREEBSD6	= 0x01,
	PCI_GETCONF_MATCH_DEV_FREEBSD6	= 0x02,
	PCI_GETCONF_MATCH_FUNC_FREEBSD6	= 0x04,
	PCI_GETCONF_MATCH_NAME_FREEBSD6	= 0x08,
	PCI_GETCONF_MATCH_UNIT_FREEBSD6	= 0x10,
	PCI_GETCONF_MATCH_VENDOR_FREEBSD6 = 0x20,
	PCI_GETCONF_MATCH_DEVICE_FREEBSD6 = 0x40,
	PCI_GETCONF_MATCH_CLASS_FREEBSD6 = 0x80
} pci_getconf_flags_freebsd6;

struct pcisel_freebsd6 {
	u_int8_t	pc_bus;		/* bus number */
	u_int8_t	pc_dev;		/* device on this bus */
	u_int8_t	pc_func;	/* function on this device */
};

struct pci_conf_freebsd6 {
	struct pcisel_freebsd6 pc_sel;	/* bus+slot+function */
	u_int8_t	pc_hdr;		/* PCI header type */
	u_int16_t	pc_subvendor;	/* card vendor ID */
	u_int16_t	pc_subdevice;	/* card device ID, assigned by
					   card vendor */
	u_int16_t	pc_vendor;	/* chip vendor ID */
	u_int16_t	pc_device;	/* chip device ID, assigned by
					   chip vendor */
	u_int8_t	pc_class;	/* chip PCI class */
	u_int8_t	pc_subclass;	/* chip PCI subclass */
	u_int8_t	pc_progif;	/* chip PCI programming interface */
	u_int8_t	pc_revid;	/* chip revision ID */
	char		pd_name[PCI_MAXNAMELEN + 1];  /* device name */
	u_long		pd_unit;	/* device unit number */
};

struct pci_match_conf_freebsd6 {
	struct pcisel_freebsd6	pc_sel;		/* bus+slot+function */
	char			pd_name[PCI_MAXNAMELEN + 1];  /* device name */
	u_long			pd_unit;	/* Unit number */
	u_int16_t		pc_vendor;	/* PCI Vendor ID */
	u_int16_t		pc_device;	/* PCI Device ID */
	u_int8_t		pc_class;	/* PCI class */
	pci_getconf_flags_freebsd6 flags;	/* Matching expression */
};

struct pci_io_freebsd6 {
	struct pcisel_freebsd6 pi_sel;	/* device to operate on */
	int		pi_reg;		/* configuration register to examine */
	int		pi_width;	/* width (in bytes) of read or write */
	u_int32_t	pi_data;	/* data to write or result of read */
};

#ifdef COMPAT_FREEBSD32
struct pci_conf_freebsd6_32 {
	struct pcisel_freebsd6 pc_sel;	/* bus+slot+function */
	uint8_t		pc_hdr;		/* PCI header type */
	uint16_t	pc_subvendor;	/* card vendor ID */
	uint16_t	pc_subdevice;	/* card device ID, assigned by
					   card vendor */
	uint16_t	pc_vendor;	/* chip vendor ID */
	uint16_t	pc_device;	/* chip device ID, assigned by
					   chip vendor */
	uint8_t		pc_class;	/* chip PCI class */
	uint8_t		pc_subclass;	/* chip PCI subclass */
	uint8_t		pc_progif;	/* chip PCI programming interface */
	uint8_t		pc_revid;	/* chip revision ID */
	char		pd_name[PCI_MAXNAMELEN + 1]; /* device name */
	uint32_t	pd_unit;	/* device unit number (u_long) */
};

struct pci_match_conf_freebsd6_32 {
	struct pcisel_freebsd6 pc_sel;	/* bus+slot+function */
	char		pd_name[PCI_MAXNAMELEN + 1]; /* device name */
	uint32_t	pd_unit;	/* Unit number (u_long) */
	uint16_t	pc_vendor;	/* PCI Vendor ID */
	uint16_t	pc_device;	/* PCI Device ID */
	uint8_t		pc_class;	/* PCI class */
	pci_getconf_flags_freebsd6 flags; /* Matching expression */
};

#define	PCIOCGETCONF_FREEBSD6_32	_IOWR('p', 1, struct pci_conf_io32)
#endif	/* COMPAT_FREEBSD32 */

#define	PCIOCGETCONF_FREEBSD6	_IOWR('p', 1, struct pci_conf_io)
#define	PCIOCREAD_FREEBSD6	_IOWR('p', 2, struct pci_io_freebsd6)
#define	PCIOCWRITE_FREEBSD6	_IOWR('p', 3, struct pci_io_freebsd6)

static int
pci_conf_match_freebsd6(struct pci_match_conf_freebsd6 *matches, int num_matches,
    struct pci_conf *match_buf)
{
	int i;

	if ((matches == NULL) || (match_buf == NULL) || (num_matches <= 0))
		return(1);

	for (i = 0; i < num_matches; i++) {
		if (match_buf->pc_sel.pc_domain != 0)
			continue;

		/*
		 * I'm not sure why someone would do this...but...
		 */
		if (matches[i].flags == PCI_GETCONF_NO_MATCH_FREEBSD6)
			continue;

		/*
		 * Look at each of the match flags.  If it's set, do the
		 * comparison.  If the comparison fails, we don't have a
		 * match, go on to the next item if there is one.
		 */
		if (((matches[i].flags & PCI_GETCONF_MATCH_BUS_FREEBSD6) != 0)
		 && (match_buf->pc_sel.pc_bus != matches[i].pc_sel.pc_bus))
			continue;

		if (((matches[i].flags & PCI_GETCONF_MATCH_DEV_FREEBSD6) != 0)
		 && (match_buf->pc_sel.pc_dev != matches[i].pc_sel.pc_dev))
			continue;

		if (((matches[i].flags & PCI_GETCONF_MATCH_FUNC_FREEBSD6) != 0)
		 && (match_buf->pc_sel.pc_func != matches[i].pc_sel.pc_func))
			continue;

		if (((matches[i].flags & PCI_GETCONF_MATCH_VENDOR_FREEBSD6) != 0)
		 && (match_buf->pc_vendor != matches[i].pc_vendor))
			continue;

		if (((matches[i].flags & PCI_GETCONF_MATCH_DEVICE_FREEBSD6) != 0)
		 && (match_buf->pc_device != matches[i].pc_device))
			continue;

		if (((matches[i].flags & PCI_GETCONF_MATCH_CLASS_FREEBSD6) != 0)
		 && (match_buf->pc_class != matches[i].pc_class))
			continue;

		if (((matches[i].flags & PCI_GETCONF_MATCH_UNIT_FREEBSD6) != 0)
		 && (match_buf->pd_unit != matches[i].pd_unit))
			continue;

		if (((matches[i].flags & PCI_GETCONF_MATCH_NAME_FREEBSD6) != 0)
		 && (strncmp(matches[i].pd_name, match_buf->pd_name,
			     sizeof(match_buf->pd_name)) != 0))
			continue;

		return(0);
	}

	return(1);
}

#ifdef COMPAT_FREEBSD32
static int
pci_conf_match_freebsd6_32(struct pci_match_conf_freebsd6_32 *matches, int num_matches,
    struct pci_conf *match_buf)
{
	int i;

	if ((matches == NULL) || (match_buf == NULL) || (num_matches <= 0))
		return(1);

	for (i = 0; i < num_matches; i++) {
		if (match_buf->pc_sel.pc_domain != 0)
			continue;

		/*
		 * I'm not sure why someone would do this...but...
		 */
		if (matches[i].flags == PCI_GETCONF_NO_MATCH_FREEBSD6)
			continue;

		/*
		 * Look at each of the match flags.  If it's set, do the
		 * comparison.  If the comparison fails, we don't have a
		 * match, go on to the next item if there is one.
		 */
		if (((matches[i].flags & PCI_GETCONF_MATCH_BUS_FREEBSD6) != 0) &&
		    (match_buf->pc_sel.pc_bus != matches[i].pc_sel.pc_bus))
			continue;

		if (((matches[i].flags & PCI_GETCONF_MATCH_DEV_FREEBSD6) != 0) &&
		    (match_buf->pc_sel.pc_dev != matches[i].pc_sel.pc_dev))
			continue;

		if (((matches[i].flags & PCI_GETCONF_MATCH_FUNC_FREEBSD6) != 0) &&
		    (match_buf->pc_sel.pc_func != matches[i].pc_sel.pc_func))
			continue;

		if (((matches[i].flags & PCI_GETCONF_MATCH_VENDOR_FREEBSD6) != 0) &&
		    (match_buf->pc_vendor != matches[i].pc_vendor))
			continue;

		if (((matches[i].flags & PCI_GETCONF_MATCH_DEVICE_FREEBSD6) != 0) &&
		    (match_buf->pc_device != matches[i].pc_device))
			continue;

		if (((matches[i].flags & PCI_GETCONF_MATCH_CLASS_FREEBSD6) != 0) &&
		    (match_buf->pc_class != matches[i].pc_class))
			continue;

		if (((matches[i].flags & PCI_GETCONF_MATCH_UNIT_FREEBSD6) != 0) &&
		    ((u_int32_t)match_buf->pd_unit != matches[i].pd_unit))
			continue;

		if (((matches[i].flags & PCI_GETCONF_MATCH_NAME_FREEBSD6) != 0) &&
		    (strncmp(matches[i].pd_name, match_buf->pd_name,
		    sizeof(match_buf->pd_name)) != 0))
			continue;

		return (0);
	}

	return (1);
}
#endif	/* COMPAT_FREEBSD32 */
#endif	/* !PRE7_COMPAT */

#ifdef COMPAT_FREEBSD14
struct pci_conf_freebsd14 {
	struct pcisel	pc_sel;		/* domain+bus+slot+function */
	u_int8_t	pc_hdr;		/* PCI header type */
	u_int16_t	pc_subvendor;	/* card vendor ID */
	u_int16_t	pc_subdevice;	/* card device ID, assigned by
					   card vendor */
	u_int16_t	pc_vendor;	/* chip vendor ID */
	u_int16_t	pc_device;	/* chip device ID, assigned by
					   chip vendor */
	u_int8_t	pc_class;	/* chip PCI class */
	u_int8_t	pc_subclass;	/* chip PCI subclass */
	u_int8_t	pc_progif;	/* chip PCI programming interface */
	u_int8_t	pc_revid;	/* chip revision ID */
	char		pd_name[PCI_MAXNAMELEN + 1];  /* device name */
	u_long		pd_unit;	/* device unit number */
};
#define	PCIOCGETCONF_FREEBSD14		_IOWR('p', 5, struct pci_conf_io)

#ifdef COMPAT_FREEBSD32
struct pci_conf_freebsd14_32 {
	struct pcisel	pc_sel;		/* domain+bus+slot+function */
	u_int8_t	pc_hdr;		/* PCI header type */
	u_int16_t	pc_subvendor;	/* card vendor ID */
	u_int16_t	pc_subdevice;	/* card device ID, assigned by
					   card vendor */
	u_int16_t	pc_vendor;	/* chip vendor ID */
	u_int16_t	pc_device;	/* chip device ID, assigned by
					   chip vendor */
	u_int8_t	pc_class;	/* chip PCI class */
	u_int8_t	pc_subclass;	/* chip PCI subclass */
	u_int8_t	pc_progif;	/* chip PCI programming interface */
	u_int8_t	pc_revid;	/* chip revision ID */
	char		pd_name[PCI_MAXNAMELEN + 1];  /* device name */
	u_int32_t	pd_unit;	/* device unit number */
};
#define	PCIOCGETCONF_FREEBSD14_32	\
    _IOC_NEWTYPE(PCIOCGETCONF_FREEBSD14, struct pci_conf_io32)
#endif /* COMPAT_FREEBSD32 */
#endif /* COMPAT_FREEBSD14 */

union pci_conf_union {
	struct pci_conf			pc;
#ifdef COMPAT_FREEBSD32
	struct pci_conf32		pc32;
#endif
#ifdef COMPAT_FREEBSD14
	struct pci_conf_freebsd14	pc14;
#ifdef COMPAT_FREEBSD32
	struct pci_conf_freebsd14_32	pc14_32;
#endif
#endif
#ifdef PRE7_COMPAT
	struct pci_conf_freebsd6	pco;
#ifdef COMPAT_FREEBSD32
	struct pci_conf_freebsd6_32	pco32;
#endif
#endif
};

static int
pci_conf_match(u_long cmd, struct pci_match_conf *matches, int num_matches,
    struct pci_conf *match_buf)
{

	switch (cmd) {
	case PCIOCGETCONF:
#ifdef COMPAT_FREEBSD14
	case PCIOCGETCONF_FREEBSD14:
#endif
		return (pci_conf_match_native(
		    (struct pci_match_conf *)matches, num_matches, match_buf));
#ifdef COMPAT_FREEBSD32
	case PCIOCGETCONF32:
#ifdef COMPAT_FREEBSD14
	case PCIOCGETCONF_FREEBSD14_32:
#endif
		return (pci_conf_match32((struct pci_match_conf32 *)matches,
		    num_matches, match_buf));
#endif
#ifdef PRE7_COMPAT
	case PCIOCGETCONF_FREEBSD6:
		return (pci_conf_match_freebsd6(
		    (struct pci_match_conf_freebsd6 *)matches, num_matches,
		    match_buf));
#ifdef COMPAT_FREEBSD32
	case PCIOCGETCONF_FREEBSD6_32:
		return (pci_conf_match_freebsd6_32(
		    (struct pci_match_conf_freebsd6_32 *)matches, num_matches,
		    match_buf));
#endif
#endif
	default:
		/* programmer error */
		return (0);
	}
}

/*
 * Like PVE_NEXT but takes an explicit length since 'pve' is a user
 * pointer that cannot be dereferenced.
 */
#define	PVE_NEXT_LEN(pve, datalen)					\
	((struct pci_vpd_element *)((char *)(pve) +			\
	    sizeof(struct pci_vpd_element) + (datalen)))

static int
pci_list_vpd(device_t dev, struct pci_list_vpd_io *lvio)
{
	struct pci_vpd_element vpd_element, *vpd_user;
	struct pcicfg_vpd *vpd;
	size_t len, datalen;
	int error, i;

	vpd = pci_fetch_vpd_list(dev);
	if (vpd->vpd_reg == 0 || vpd->vpd_ident == NULL)
		return (ENXIO);

	/*
	 * Calculate the amount of space needed in the data buffer.  An
	 * identifier element is always present followed by the read-only
	 * and read-write keywords.
	 */
	len = sizeof(struct pci_vpd_element) + strlen(vpd->vpd_ident);
	for (i = 0; i < vpd->vpd_rocnt; i++)
		len += sizeof(struct pci_vpd_element) + vpd->vpd_ros[i].len;
	for (i = 0; i < vpd->vpd_wcnt; i++)
		len += sizeof(struct pci_vpd_element) + vpd->vpd_w[i].len;

	if (lvio->plvi_len == 0) {
		lvio->plvi_len = len;
		return (0);
	}
	if (lvio->plvi_len < len) {
		lvio->plvi_len = len;
		return (ENOMEM);
	}

	/*
	 * Copyout the identifier string followed by each keyword and
	 * value.
	 */
	datalen = strlen(vpd->vpd_ident);
	KASSERT(datalen <= 255, ("invalid VPD ident length"));
	vpd_user = lvio->plvi_data;
	vpd_element.pve_keyword[0] = '\0';
	vpd_element.pve_keyword[1] = '\0';
	vpd_element.pve_flags = PVE_FLAG_IDENT;
	vpd_element.pve_datalen = datalen;
	error = copyout(&vpd_element, vpd_user, sizeof(vpd_element));
	if (error)
		return (error);
	error = copyout(vpd->vpd_ident, vpd_user->pve_data, datalen);
	if (error)
		return (error);
	vpd_user = PVE_NEXT_LEN(vpd_user, vpd_element.pve_datalen);
	vpd_element.pve_flags = 0;
	for (i = 0; i < vpd->vpd_rocnt; i++) {
		vpd_element.pve_keyword[0] = vpd->vpd_ros[i].keyword[0];
		vpd_element.pve_keyword[1] = vpd->vpd_ros[i].keyword[1];
		vpd_element.pve_datalen = vpd->vpd_ros[i].len;
		error = copyout(&vpd_element, vpd_user, sizeof(vpd_element));
		if (error)
			return (error);
		error = copyout(vpd->vpd_ros[i].value, vpd_user->pve_data,
		    vpd->vpd_ros[i].len);
		if (error)
			return (error);
		vpd_user = PVE_NEXT_LEN(vpd_user, vpd_element.pve_datalen);
	}
	vpd_element.pve_flags = PVE_FLAG_RW;
	for (i = 0; i < vpd->vpd_wcnt; i++) {
		vpd_element.pve_keyword[0] = vpd->vpd_w[i].keyword[0];
		vpd_element.pve_keyword[1] = vpd->vpd_w[i].keyword[1];
		vpd_element.pve_datalen = vpd->vpd_w[i].len;
		error = copyout(&vpd_element, vpd_user, sizeof(vpd_element));
		if (error)
			return (error);
		error = copyout(vpd->vpd_w[i].value, vpd_user->pve_data,
		    vpd->vpd_w[i].len);
		if (error)
			return (error);
		vpd_user = PVE_NEXT_LEN(vpd_user, vpd_element.pve_datalen);
	}
	KASSERT((char *)vpd_user - (char *)lvio->plvi_data == len,
	    ("length mismatch"));
	lvio->plvi_len = len;
	return (0);
}

static size_t
pci_match_conf_size(u_long cmd)
{

	switch (cmd) {
	case PCIOCGETCONF:
#ifdef COMPAT_FREEBSD14
	case PCIOCGETCONF_FREEBSD14:
#endif
		return (sizeof(struct pci_match_conf));
#ifdef COMPAT_FREEBSD32
	case PCIOCGETCONF32:
#ifdef COMPAT_FREEBSD14
	case PCIOCGETCONF_FREEBSD14_32:
#endif
		return (sizeof(struct pci_match_conf32));
#endif
#ifdef PRE7_COMPAT
	case PCIOCGETCONF_FREEBSD6:
		return (sizeof(struct pci_match_conf_freebsd6));
#ifdef COMPAT_FREEBSD32
	case PCIOCGETCONF_FREEBSD6_32:
		return (sizeof(struct pci_match_conf_freebsd6_32));
#endif
#endif
	default:
		/* programmer error */
		return (0);
	}
}

static size_t
pci_conf_size(u_long cmd)
{

	switch (cmd) {
	case PCIOCGETCONF:
		return (sizeof(struct pci_conf));
#ifdef COMPAT_FREEBSD32
	case PCIOCGETCONF32:
		return (sizeof(struct pci_conf32));
#endif
#ifdef COMPAT_FREEBSD14
	case PCIOCGETCONF_FREEBSD14:
		return (sizeof(struct pci_conf_freebsd14));
#ifdef COMPAT_FREEBSD32
	case PCIOCGETCONF_FREEBSD14_32:
		return (sizeof(struct pci_conf_freebsd14_32));
#endif
#endif
#ifdef PRE7_COMPAT
	case PCIOCGETCONF_FREEBSD6:
		return (sizeof(struct pci_conf_freebsd6));
#ifdef COMPAT_FREEBSD32
	case PCIOCGETCONF_FREEBSD6_32:
		return (sizeof(struct pci_conf_freebsd6_32));
#endif
#endif
	default:
		/* programmer error */
		return (0);
	}
}

static void
pci_conf_io_init(struct pci_conf_io *cio, caddr_t data, u_long cmd)
{
#ifdef COMPAT_FREEBSD32
	struct pci_conf_io32 *cio32;
#endif

	switch (cmd) {
	case PCIOCGETCONF:
#ifdef COMPAT_FREEBSD14
	case PCIOCGETCONF_FREEBSD14:
#endif
#ifdef PRE7_COMPAT
	case PCIOCGETCONF_FREEBSD6:
#endif
		*cio = *(struct pci_conf_io *)data;
		return;

#ifdef COMPAT_FREEBSD32
	case PCIOCGETCONF32:
#ifdef COMPAT_FREEBSD14
	case PCIOCGETCONF_FREEBSD14_32:
#endif
#ifdef PRE7_COMPAT
	case PCIOCGETCONF_FREEBSD6_32:
#endif
		cio32 = (struct pci_conf_io32 *)data;
		cio->pat_buf_len = cio32->pat_buf_len;
		cio->num_patterns = cio32->num_patterns;
		cio->patterns = (void *)(uintptr_t)cio32->patterns;
		cio->match_buf_len = cio32->match_buf_len;
		cio->num_matches = cio32->num_matches;
		cio->matches = (void *)(uintptr_t)cio32->matches;
		cio->offset = cio32->offset;
		cio->generation = cio32->generation;
		cio->status = cio32->status;
		return;
#endif

	default:
		/* programmer error */
		return;
	}
}

static void
pci_conf_io_update_data(const struct pci_conf_io *cio, caddr_t data,
    u_long cmd)
{
	struct pci_conf_io *d_cio;
#ifdef COMPAT_FREEBSD32
	struct pci_conf_io32 *cio32;
#endif

	switch (cmd) {
	case PCIOCGETCONF:
#ifdef COMPAT_FREEBSD14
	case PCIOCGETCONF_FREEBSD14:
#endif
#ifdef PRE7_COMPAT
	case PCIOCGETCONF_FREEBSD6:
#endif
		d_cio = (struct pci_conf_io *)data;
		d_cio->status = cio->status;
		d_cio->generation = cio->generation;
		d_cio->offset = cio->offset;
		d_cio->num_matches = cio->num_matches;
		return;

#ifdef COMPAT_FREEBSD32
	case PCIOCGETCONF32:
#ifdef COMPAT_FREEBSD14
	case PCIOCGETCONF_FREEBSD14_32:
#endif
#ifdef PRE7_COMPAT
	case PCIOCGETCONF_FREEBSD6_32:
#endif
		cio32 = (struct pci_conf_io32 *)data;

		cio32->status = cio->status;
		cio32->generation = cio->generation;
		cio32->offset = cio->offset;
		cio32->num_matches = cio->num_matches;
		return;
#endif

	default:
		/* programmer error */
		return;
	}
}

static void
pci_conf_for_copyout(const struct pci_conf *pcp, union pci_conf_union *pcup,
    u_long cmd)
{

	memset(pcup, 0, sizeof(*pcup));

	switch (cmd) {
	case PCIOCGETCONF:
		pcup->pc = *pcp;
		return;

#ifdef COMPAT_FREEBSD14
	case PCIOCGETCONF_FREEBSD14:
		memcpy(&pcup->pc14, pcp, sizeof(pcup->pc14));
		return;
#endif

#ifdef COMPAT_FREEBSD32
	case PCIOCGETCONF32:
#ifdef COMPAT_FREEBSD14
	case PCIOCGETCONF_FREEBSD14_32:
#endif
		pcup->pc32.pc_sel = pcp->pc_sel;
		pcup->pc32.pc_hdr = pcp->pc_hdr;
		pcup->pc32.pc_subvendor = pcp->pc_subvendor;
		pcup->pc32.pc_subdevice = pcp->pc_subdevice;
		pcup->pc32.pc_vendor = pcp->pc_vendor;
		pcup->pc32.pc_device = pcp->pc_device;
		pcup->pc32.pc_class = pcp->pc_class;
		pcup->pc32.pc_subclass = pcp->pc_subclass;
		pcup->pc32.pc_progif = pcp->pc_progif;
		pcup->pc32.pc_revid = pcp->pc_revid;
		strlcpy(pcup->pc32.pd_name, pcp->pd_name,
		    sizeof(pcup->pc32.pd_name));
		pcup->pc32.pd_unit = (uint32_t)pcp->pd_unit;
		if (cmd == PCIOCGETCONF32) {
			pcup->pc32.pd_numa_domain = pcp->pd_numa_domain;
			pcup->pc32.pc_secbus = pcp->pc_secbus;
			pcup->pc32.pc_subbus = pcp->pc_subbus;
			pcup->pc32.pc_reported_len =
			    (uint32_t)offsetof(struct pci_conf32, pc_spare);
		}
		return;
#endif /* COMPAT_FREEBSD32 */

#ifdef PRE7_COMPAT
#ifdef COMPAT_FREEBSD32
	case PCIOCGETCONF_FREEBSD6_32:
		pcup->pco32.pc_sel.pc_bus = pcp->pc_sel.pc_bus;
		pcup->pco32.pc_sel.pc_dev = pcp->pc_sel.pc_dev;
		pcup->pco32.pc_sel.pc_func = pcp->pc_sel.pc_func;
		pcup->pco32.pc_hdr = pcp->pc_hdr;
		pcup->pco32.pc_subvendor = pcp->pc_subvendor;
		pcup->pco32.pc_subdevice = pcp->pc_subdevice;
		pcup->pco32.pc_vendor = pcp->pc_vendor;
		pcup->pco32.pc_device = pcp->pc_device;
		pcup->pco32.pc_class = pcp->pc_class;
		pcup->pco32.pc_subclass = pcp->pc_subclass;
		pcup->pco32.pc_progif = pcp->pc_progif;
		pcup->pco32.pc_revid = pcp->pc_revid;
		strlcpy(pcup->pco32.pd_name, pcp->pd_name,
		    sizeof(pcup->pco32.pd_name));
		pcup->pco32.pd_unit = (uint32_t)pcp->pd_unit;
		return;

#endif /* COMPAT_FREEBSD32 */
	case PCIOCGETCONF_FREEBSD6:
		pcup->pco.pc_sel.pc_bus = pcp->pc_sel.pc_bus;
		pcup->pco.pc_sel.pc_dev = pcp->pc_sel.pc_dev;
		pcup->pco.pc_sel.pc_func = pcp->pc_sel.pc_func;
		pcup->pco.pc_hdr = pcp->pc_hdr;
		pcup->pco.pc_subvendor = pcp->pc_subvendor;
		pcup->pco.pc_subdevice = pcp->pc_subdevice;
		pcup->pco.pc_vendor = pcp->pc_vendor;
		pcup->pco.pc_device = pcp->pc_device;
		pcup->pco.pc_class = pcp->pc_class;
		pcup->pco.pc_subclass = pcp->pc_subclass;
		pcup->pco.pc_progif = pcp->pc_progif;
		pcup->pco.pc_revid = pcp->pc_revid;
		strlcpy(pcup->pco.pd_name, pcp->pd_name,
		    sizeof(pcup->pco.pd_name));
		pcup->pco.pd_unit = pcp->pd_unit;
		return;
#endif /* PRE7_COMPAT */

	default:
		/* programmer error */
		return;
	}
}

static int
pci_ioctl(struct cdev *dev, u_long cmd, caddr_t data, int flag, struct thread *td)
{
	device_t pcidev;
	const char *name;
	struct devlist *devlist_head;
	struct pci_conf_io *cio = NULL;
	struct pci_devinfo *dinfo;
	struct pci_io *io;
	struct pci_bar_io *bio;
	struct pci_list_vpd_io *lvio;
	struct pci_match_conf *pattern_buf;
	struct pci_map *pm;
	struct pci_user_file *user_file;
	struct pci_user_lease *user_lease;
	struct pci_user_unlease *user_unlease;
	struct pci_user_bar_io *user_bar_io;
	struct pci_user_bind *user_bind;
	struct pci_user_bar_lease *held_lease;
	size_t confsz, iolen;
	int domain, error, ionum, i, num_patterns;
	union pci_conf_union pcu;
#ifdef PRE7_COMPAT
	struct pci_io iodata;
	struct pci_io_freebsd6 *io_freebsd6;

	io_freebsd6 = NULL;
#endif
	user_file = NULL;

	/*
	 * Interpret read-only opened /dev/pci as a promise that no
	 * operation of the file descriptor could modify system state,
	 * including side-effects due to reading devices registers.
	 */
	if ((flag & FWRITE) == 0) {
		switch (cmd) {
		case PCIOCGETCONF:
#ifdef COMPAT_FREEBSD32
		case PCIOCGETCONF32:
#endif
#ifdef COMPAT_FREEBSD14
		case PCIOCGETCONF_FREEBSD14:
#ifdef COMPAT_FREEBSD32
		case PCIOCGETCONF_FREEBSD14_32:
#endif
#endif
#ifdef PRE7_COMPAT
		case PCIOCGETCONF_FREEBSD6:
#ifdef COMPAT_FREEBSD32
		case PCIOCGETCONF_FREEBSD6_32:
#endif
#endif
		case PCIOCGETBAR:
		case PCIOCLISTVPD:
			break;
		default:
			return (EPERM);
		}
	}

	/*
	 * A writable /dev/pci descriptor may be delegated to a driver service
	 * for leased BAR access, but raw PCI configuration writes remain a
	 * low-level driver privilege.
	 */
	if (cmd == PCIOCWRITE
#ifdef PRE7_COMPAT
	    || cmd == PCIOCWRITE_FREEBSD6
#endif
	    ) {
		error = securelevel_gt(td->td_ucred, 0);
		if (error != 0)
			return (error);
		error = priv_check(td, PRIV_DRIVER);
		if (error != 0)
			return (error);
	}

	if (cmd == PCIOCUSERBIND) {
		error = securelevel_gt(td->td_ucred, 0);
		if (error != 0)
			return (error);
		error = priv_check(td, PRIV_DRIVER);
		if (error != 0)
			return (error);
	}

	/*
	 * Use bus topology lock to ensure that the pci list of devies doesn't
	 * change while we're traversing the list, in some cases multiple times.
	 */
	if (cmd == PCIOCGETCONF
#ifdef COMPAT_FREEBSD32
	    || cmd == PCIOCGETCONF32
#endif
#ifdef COMPAT_FREEBSD14
	    || cmd == PCIOCGETCONF_FREEBSD14
#ifdef COMPAT_FREEBSD32
	    || cmd == PCIOCGETCONF_FREEBSD14_32
#endif
#endif
#ifdef PRE7_COMPAT
	    || cmd == PCIOCGETCONF_FREEBSD6
#ifdef COMPAT_FREEBSD32
	    || cmd == PCIOCGETCONF_FREEBSD6_32
#endif
	    || cmd == PCIOCREAD_FREEBSD6
#endif
	    || cmd == PCIOCREAD || cmd == PCIOCUSERBIND ||
	    cmd == PCIOCUSERLEASE || cmd == PCIOCUSERUNLEASE ||
	    cmd == PCIOCUSERBARIO) {
		error = devfs_get_cdevpriv((void **)&user_file);
		if (error != 0)
			return (error);
	}

	bus_topo_lock();

	if (user_file != NULL && user_file->policy_bound &&
	    td->td_ucred->cr_uid != user_file->bound_uid) {
		bus_topo_unlock();
		return (EPERM);
	}

	switch (cmd) {
	case PCIOCGETCONF:
#ifdef COMPAT_FREEBSD32
	case PCIOCGETCONF32:
#endif
#ifdef COMPAT_FREEBSD14
	case PCIOCGETCONF_FREEBSD14:
#ifdef COMPAT_FREEBSD32
	case PCIOCGETCONF_FREEBSD14_32:
#endif
#endif
#ifdef PRE7_COMPAT
	case PCIOCGETCONF_FREEBSD6:
#ifdef COMPAT_FREEBSD32
	case PCIOCGETCONF_FREEBSD6_32:
#endif
#endif
		cio = malloc(sizeof(struct pci_conf_io), M_TEMP,
		    M_WAITOK | M_ZERO);
		pci_conf_io_init(cio, data, cmd);
		pattern_buf = NULL;
		num_patterns = 0;
		dinfo = NULL;

		cio->num_matches = 0;

		/*
		 * If the user specified an offset into the device list,
		 * but the list has changed since they last called this
		 * ioctl, tell them that the list has changed.  They will
		 * have to get the list from the beginning.
		 */
		if ((cio->offset != 0)
		 && (cio->generation != pci_generation)){
			cio->status = PCI_GETCONF_LIST_CHANGED;
			error = 0;
			goto getconfexit;
		}

		/*
		 * Check to see whether the user has asked for an offset
		 * past the end of our list.
		 */
		if (cio->offset >= pci_numdevs) {
			cio->status = PCI_GETCONF_LAST_DEVICE;
			error = 0;
			goto getconfexit;
		}

		/* get the head of the device queue */
		devlist_head = &pci_devq;

		/*
		 * Determine how much room we have for pci_conf structures.
		 * Round the user's buffer size down to the nearest
		 * multiple of sizeof(struct pci_conf) in case the user
		 * didn't specify a multiple of that size.
		 */
		confsz = pci_conf_size(cmd);
		iolen = min(cio->match_buf_len - (cio->match_buf_len % confsz),
		    pci_numdevs * confsz);

		/*
		 * Since we know that iolen is a multiple of the size of
		 * the pciconf union, it's okay to do this.
		 */
		ionum = iolen / confsz;

		/*
		 * If this test is true, the user wants the pci_conf
		 * structures returned to match the supplied entries.
		 */
		if ((cio->num_patterns > 0) && (cio->num_patterns < pci_numdevs)
		 && (cio->pat_buf_len > 0)) {
			/*
			 * pat_buf_len needs to be:
			 * num_patterns * sizeof(struct pci_match_conf)
			 * While it is certainly possible the user just
			 * allocated a large buffer, but set the number of
			 * matches correctly, it is far more likely that
			 * their kernel doesn't match the userland utility
			 * they're using.  It's also possible that the user
			 * forgot to initialize some variables.  Yes, this
			 * may be overly picky, but I hazard to guess that
			 * it's far more likely to just catch folks that
			 * updated their kernel but not their userland.
			 */
			if (cio->num_patterns * pci_match_conf_size(cmd) !=
			    cio->pat_buf_len) {
				/* The user made a mistake, return an error. */
				cio->status = PCI_GETCONF_ERROR;
				error = EINVAL;
				goto getconfexit;
			}

			/*
			 * Allocate a buffer to hold the patterns.
			 */
			pattern_buf = malloc(cio->pat_buf_len, M_TEMP,
			    M_WAITOK);
			error = copyin(cio->patterns, pattern_buf,
			    cio->pat_buf_len);
			if (error != 0) {
				error = EINVAL;
				goto getconfexit;
			}
			num_patterns = cio->num_patterns;
		} else if ((cio->num_patterns > 0)
			|| (cio->pat_buf_len > 0)) {
			/*
			 * The user made a mistake, spit out an error.
			 */
			cio->status = PCI_GETCONF_ERROR;
			error = EINVAL;
			goto getconfexit;
		}

		/*
		 * Go through the list of devices and copy out the devices
		 * that match the user's criteria.
		 */
		for (cio->num_matches = 0, i = 0,
				 dinfo = STAILQ_FIRST(devlist_head);
		     dinfo != NULL;
		     dinfo = STAILQ_NEXT(dinfo, pci_links), i++) {
			if (i < cio->offset)
				continue;
			if (user_file != NULL && user_file->policy_bound &&
			    (dinfo->cfg.dev != user_file->bound_dev ||
			    !pci_user_same_sel(&user_file->bound_sel,
			    &dinfo->conf.pc_sel)))
				continue;

			/* Populate pd_name and pd_unit */
			name = NULL;
			if (dinfo->cfg.dev)
				name = device_get_name(dinfo->cfg.dev);
			if (name) {
				strncpy(dinfo->conf.pd_name, name,
					sizeof(dinfo->conf.pd_name));
				dinfo->conf.pd_name[PCI_MAXNAMELEN] = 0;
				dinfo->conf.pd_unit =
					device_get_unit(dinfo->cfg.dev);
			} else {
				dinfo->conf.pd_name[0] = '\0';
				dinfo->conf.pd_unit = 0;
			}

			if (dinfo->cfg.dev != NULL &&
			    bus_get_domain(dinfo->cfg.dev, &domain) == 0)
				dinfo->conf.pd_numa_domain = domain;
			else
				dinfo->conf.pd_numa_domain = 0;

			if (dinfo->cfg.dev != NULL) {
				/*
				 * Re-read the values in case a driver
				 * changed them after the device was
				 * initially scanned.
				 */
				switch (dinfo->conf.pc_hdr) {
				case PCIM_HDRTYPE_BRIDGE:
					dinfo->conf.pc_secbus =
					    pci_read_config(dinfo->cfg.dev,
						PCIR_SECBUS_1, 1);
					dinfo->conf.pc_subbus =
					    pci_read_config(dinfo->cfg.dev,
						PCIR_SUBBUS_1, 1);
					break;
				case PCIM_HDRTYPE_CARDBUS:
					dinfo->conf.pc_secbus =
					    pci_read_config(dinfo->cfg.dev,
						PCIR_SECBUS_2, 1);
					dinfo->conf.pc_subbus =
					    pci_read_config(dinfo->cfg.dev,
						PCIR_SUBBUS_2, 1);
					break;
				}
			}

			/*
			 * A policy-bound descriptor may enumerate only its assigned
			 * function.  Keep the ordinary pattern matching semantics,
			 * but do not disclose other devices through PCIOCGETCONF.
			 */
			if ((!user_file->policy_bound ||
			    pci_user_same_sel(&user_file->bound_sel,
			    &dinfo->conf.pc_sel)) &&
			    (pattern_buf == NULL ||
			    pci_conf_match(cmd, pattern_buf, num_patterns,
			    &dinfo->conf) == 0)) {
				/*
				 * If we've filled up the user's buffer,
				 * break out at this point.  Since we've
				 * got a match here, we'll pick right back
				 * up at the matching entry.  We can also
				 * tell the user that there are more matches
				 * left.
				 */
				if (cio->num_matches >= ionum) {
					error = 0;
					break;
				}

				dinfo->conf.pc_reported_len =
				    offsetof(struct pci_conf, pc_spare);

				pci_conf_for_copyout(&dinfo->conf, &pcu, cmd);
				error = copyout(&pcu,
				    (caddr_t)cio->matches +
				    confsz * cio->num_matches, confsz);
				if (error)
					break;
				cio->num_matches++;
			}
		}

		/*
		 * Set the pointer into the list, so if the user is getting
		 * n records at a time, where n < pci_numdevs,
		 */
		cio->offset = i;

		/*
		 * Set the generation, the user will need this if they make
		 * another ioctl call with offset != 0.
		 */
		cio->generation = pci_generation;

		/*
		 * If this is the last device, inform the user so he won't
		 * bother asking for more devices.  If dinfo isn't NULL, we
		 * know that there are more matches in the list because of
		 * the way the traversal is done.
		 */
		if (dinfo == NULL)
			cio->status = PCI_GETCONF_LAST_DEVICE;
		else
			cio->status = PCI_GETCONF_MORE_DEVS;

getconfexit:
		pci_conf_io_update_data(cio, data, cmd);
		free(cio, M_TEMP);
		free(pattern_buf, M_TEMP);

		break;

#ifdef PRE7_COMPAT
	case PCIOCREAD_FREEBSD6:
	case PCIOCWRITE_FREEBSD6:
		io_freebsd6 = (struct pci_io_freebsd6 *)data;
		iodata.pi_sel.pc_domain = 0;
		iodata.pi_sel.pc_bus = io_freebsd6->pi_sel.pc_bus;
		iodata.pi_sel.pc_dev = io_freebsd6->pi_sel.pc_dev;
		iodata.pi_sel.pc_func = io_freebsd6->pi_sel.pc_func;
		iodata.pi_reg = io_freebsd6->pi_reg;
		iodata.pi_width = io_freebsd6->pi_width;
		iodata.pi_data = io_freebsd6->pi_data;
		data = (caddr_t)&iodata;
		/* FALLTHROUGH */
#endif
	case PCIOCREAD:
	case PCIOCWRITE:
		io = (struct pci_io *)data;
		if ((cmd == PCIOCREAD
#ifdef PRE7_COMPAT
		    || cmd == PCIOCREAD_FREEBSD6
#endif
		    ) && user_file->policy_bound &&
		    !pci_user_same_sel(&user_file->bound_sel, &io->pi_sel)) {
			error = EPERM;
			break;
		}
		switch(io->pi_width) {
		case 4:
		case 2:
		case 1:
			/* Make sure register is not negative and aligned. */
			if (io->pi_reg < 0 ||
			    io->pi_reg & (io->pi_width - 1)) {
				error = EINVAL;
				break;
			}
			/*
			 * Assume that the user-level bus number is
			 * in fact the physical PCI bus number.
			 * Look up the grandparent, i.e. the bridge device,
			 * so that we can issue configuration space cycles.
			 */
			pcidev = pci_find_dbsf(io->pi_sel.pc_domain,
			    io->pi_sel.pc_bus, io->pi_sel.pc_dev,
			    io->pi_sel.pc_func);
			if (pcidev != NULL && (cmd == PCIOCREAD
#ifdef PRE7_COMPAT
			    || cmd == PCIOCREAD_FREEBSD6
#endif
			    ) && user_file->policy_bound &&
			    pcidev != user_file->bound_dev) {
				error = ENODEV;
				break;
			}
			if (pcidev) {
#ifdef PRE7_COMPAT
				if ((cmd == PCIOCWRITE ||
				    cmd == PCIOCWRITE_FREEBSD6) &&
				    pci_user_device_reserved(pcidev)) {
#else
				if (cmd == PCIOCWRITE &&
				    pci_user_device_reserved(pcidev)) {
#endif
					error = EBUSY;
					break;
				}
#ifdef PRE7_COMPAT
				if (cmd == PCIOCWRITE || cmd == PCIOCWRITE_FREEBSD6)
#else
				if (cmd == PCIOCWRITE)
#endif
					pci_write_config(pcidev,
							  io->pi_reg,
							  io->pi_data,
							  io->pi_width);
#ifdef PRE7_COMPAT
				else if (cmd == PCIOCREAD_FREEBSD6)
					io_freebsd6->pi_data =
						pci_read_config(pcidev,
							  io->pi_reg,
							  io->pi_width);
#endif
				else
					io->pi_data =
						pci_read_config(pcidev,
							  io->pi_reg,
							  io->pi_width);
				error = 0;
			} else {
#ifdef COMPAT_FREEBSD4
				if (cmd == PCIOCREAD_FREEBSD6) {
					io_freebsd6->pi_data = -1;
					error = 0;
				} else
#endif
					error = ENODEV;
			}
			break;
		default:
			error = EINVAL;
			break;
		}
		break;

	case PCIOCGETBAR:
		bio = (struct pci_bar_io *)data;

		/*
		 * Assume that the user-level bus number is
		 * in fact the physical PCI bus number.
		 */
		pcidev = pci_find_dbsf(bio->pbi_sel.pc_domain,
		    bio->pbi_sel.pc_bus, bio->pbi_sel.pc_dev,
		    bio->pbi_sel.pc_func);
		if (pcidev == NULL) {
			error = ENODEV;
			break;
		}
		pm = pci_find_bar(pcidev, bio->pbi_reg);
		if (pm == NULL) {
			error = EINVAL;
			break;
		}
		bio->pbi_base = pm->pm_value;
		bio->pbi_length = (pci_addr_t)1 << pm->pm_size;
		bio->pbi_enabled = pci_bar_enabled(pcidev, pm);
		error = 0;
		break;
	case PCIOCATTACHED:
		error = 0;
		io = (struct pci_io *)data;
		pcidev = pci_find_dbsf(io->pi_sel.pc_domain, io->pi_sel.pc_bus,
				       io->pi_sel.pc_dev, io->pi_sel.pc_func);
		if (pcidev != NULL)
			io->pi_data = device_is_attached(pcidev);
		else
			error = ENODEV;
		break;
	case PCIOCLISTVPD:
		lvio = (struct pci_list_vpd_io *)data;

		/*
		 * Assume that the user-level bus number is
		 * in fact the physical PCI bus number.
		 */
		pcidev = pci_find_dbsf(lvio->plvi_sel.pc_domain,
		    lvio->plvi_sel.pc_bus, lvio->plvi_sel.pc_dev,
		    lvio->plvi_sel.pc_func);
		if (pcidev == NULL) {
			error = ENODEV;
			break;
		}
		error = pci_list_vpd(pcidev, lvio);
		break;

	case PCIOCUSERBIND:
		user_bind = (struct pci_user_bind *)data;
		if ((flag & FWRITE) == 0) {
			error = EPERM;
			break;
		}
		error = pci_user_bind_file(user_file, user_bind);
		break;

	case PCIOCUSERLEASE:
		user_lease = (struct pci_user_lease *)data;
		if ((flag & FWRITE) == 0) {
			error = EPERM;
			break;
		}
		error = pci_user_create_bar_lease(user_file, user_lease, td);
		break;

	case PCIOCUSERUNLEASE:
		user_unlease = (struct pci_user_unlease *)data;
		held_lease = pci_user_find_bar_lease(user_file,
		    user_unlease->puu_lease_id);
		if (held_lease == NULL) {
			error = ENOENT;
			break;
		}
		/*
		 * Revoke register access before attempting reset/resource release.
		 * Keep a failed release attached to this open file so the owner can
		 * retry the ioctl.  If the descriptor closes first, the cdevpriv
		 * destructor makes one final attempt and quarantines on failure.
		 */
		TAILQ_REMOVE(&user_file->leases, held_lease, link);
		user_file->lease_count--;
		held_lease->in_file = false;
		held_lease->releasing = true;
		error = pci_user_release_bar_lease(held_lease);
		if (error != 0) {
			held_lease->in_file = true;
			TAILQ_INSERT_TAIL(&user_file->leases, held_lease, link);
			user_file->lease_count++;
			device_printf(held_lease->dev,
			    "PCI BAR lease release failed; access revoked, retry unlease\\n");
		}
		break;

	case PCIOCUSERBARIO:
		user_bar_io = (struct pci_user_bar_io *)data;
		error = pci_user_access_bar(user_file, user_bar_io);
		break;

	case PCIOCBARMMAP:
		/* User-process BAR mappings bypass lease lifetime and revocation. */
		error = ENOTSUP;
		break;

	case PCIOCBARIO:
		/* BAR access must be scoped to an explicit per-open lease. */
		error = ENOTSUP;
		break;

	default:
		error = ENOTTY;
		break;
	}

	bus_topo_unlock();

	return (error);
}
