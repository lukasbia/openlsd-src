/*
 * IOWifi7090Driver.c
 *
 * XUL I/O Bus shared Wi-Fi device matching core.
 *
 * This file defines the common transport/vendor identification layer for
 * Wi-Fi drivers. Intel, Realtek, Qualcomm/Atheros, Broadcom, MediaTek,
 * Ralink, Marvell, and Cypress/Infineon devices can be routed to dedicated
 * chipset backends without duplicating the common device-discovery code.
 *
 * IMPORTANT:
 * Vendor identification is not equivalent to hardware support. Each chipset
 * backend must still implement its register protocol, firmware loading,
 * DMA, interrupts, power management, transmit/receive queues, and 802.11
 * integration before that chipset is operational.
 */

#include <sys/types.h>

#define IOWIFI7090_PCI_CLASS_NETWORK       0x02
#define IOWIFI7090_PCI_SUBCLASS_OTHER      0x80
#define IOWIFI7090_ANY_DEVICE              0xffffu

enum IOWifi7090Vendor {
	IOWIFI7090_VENDOR_INTEL = 0,
	IOWIFI7090_VENDOR_REALTEK,
	IOWIFI7090_VENDOR_QUALCOMM_ATHEROS,
	IOWIFI7090_VENDOR_BROADCOM,
	IOWIFI7090_VENDOR_MEDIATEK,
	IOWIFI7090_VENDOR_RALINK,
	IOWIFI7090_VENDOR_MARVELL,
	IOWIFI7090_VENDOR_CYPRESS,
	IOWIFI7090_VENDOR_UNKNOWN
};

enum IOWifi7090Transport {
	IOWIFI7090_TRANSPORT_PCIE = 1u << 0,
	IOWIFI7090_TRANSPORT_USB  = 1u << 1,
	IOWIFI7090_TRANSPORT_SDIO = 1u << 2
};

struct IOWifi7090DeviceMatch {
	uint16_t vendor_id;
	uint16_t device_id;
	uint8_t transports;
	enum IOWifi7090Vendor vendor;
	const char *vendor_name;
	const char *backend_family;
};

/*
 * Vendor IDs are PCI vendor IDs and are also used as the vendor component
 * of USB VID:PID and SDIO identity matching where applicable.
 *
 * A wildcard device ID only identifies the vendor family. A production
 * backend must provide an exact device/revision match before attaching.
 */
static const struct IOWifi7090DeviceMatch iowifi7090_matches[] = {
	{ 0x8086, IOWIFI7090_ANY_DEVICE,
	    IOWIFI7090_TRANSPORT_PCIE, IOWIFI7090_VENDOR_INTEL,
	    "Intel", "intel" },
	{ 0x10ec, IOWIFI7090_ANY_DEVICE,
	    IOWIFI7090_TRANSPORT_PCIE | IOWIFI7090_TRANSPORT_USB,
	    IOWIFI7090_VENDOR_REALTEK, "Realtek", "realtek" },
	{ 0x168c, IOWIFI7090_ANY_DEVICE,
	    IOWIFI7090_TRANSPORT_PCIE, IOWIFI7090_VENDOR_QUALCOMM_ATHEROS,
	    "Qualcomm Atheros", "ath" },
	{ 0x17cb, IOWIFI7090_ANY_DEVICE,
	    IOWIFI7090_TRANSPORT_PCIE, IOWIFI7090_VENDOR_QUALCOMM_ATHEROS,
	    "Qualcomm", "ath" },
	{ 0x14e4, IOWIFI7090_ANY_DEVICE,
	    IOWIFI7090_TRANSPORT_PCIE | IOWIFI7090_TRANSPORT_USB,
	    IOWIFI7090_VENDOR_BROADCOM, "Broadcom", "broadcom" },
	{ 0x14c3, IOWIFI7090_ANY_DEVICE,
	    IOWIFI7090_TRANSPORT_PCIE | IOWIFI7090_TRANSPORT_USB |
	    IOWIFI7090_TRANSPORT_SDIO,
	    IOWIFI7090_VENDOR_MEDIATEK, "MediaTek", "mediatek" },
	{ 0x1814, IOWIFI7090_ANY_DEVICE,
	    IOWIFI7090_TRANSPORT_PCIE | IOWIFI7090_TRANSPORT_USB,
	    IOWIFI7090_VENDOR_RALINK, "Ralink", "ralink" },
	{ 0x11ab, IOWIFI7090_ANY_DEVICE,
	    IOWIFI7090_TRANSPORT_PCIE, IOWIFI7090_VENDOR_MARVELL,
	    "Marvell", "marvell" },
	{ 0x02d0, IOWIFI7090_ANY_DEVICE,
	    IOWIFI7090_TRANSPORT_PCIE | IOWIFI7090_TRANSPORT_SDIO,
	    IOWIFI7090_VENDOR_CYPRESS, "Cypress / Infineon", "brcmfmac" }
};

#define IOWIFI7090_MATCH_COUNT \
	(sizeof(iowifi7090_matches) / sizeof(iowifi7090_matches[0]))

/*
 * Match a PCI/PCIe function. The caller must supply the PCI class tuple;
 * Ethernet-class functions are deliberately rejected so this shared Wi-Fi
 * layer does not claim ordinary wired network controllers.
 *
 * The returned entry identifies a vendor backend family only. The backend
 * must perform an exact device/revision check before allocating resources.
 */
const struct IOWifi7090DeviceMatch *
IOWifi7090MatchPCI(uint16_t vendor_id, uint16_t device_id,
    uint8_t class_code, uint8_t subclass)
{
	size_t i;

	if (class_code != IOWIFI7090_PCI_CLASS_NETWORK ||
	    subclass != IOWIFI7090_PCI_SUBCLASS_OTHER)
		return (NULL);

	for (i = 0; i < IOWIFI7090_MATCH_COUNT; i++) {
		const struct IOWifi7090DeviceMatch *match =
		    &iowifi7090_matches[i];

		if ((match->transports & IOWIFI7090_TRANSPORT_PCIE) == 0)
			continue;
		if (match->vendor_id != vendor_id)
			continue;
		if (match->device_id != IOWIFI7090_ANY_DEVICE &&
		    match->device_id != device_id)
			continue;
		return (match);
	}

	return (NULL);
}

/*
 * Match USB or SDIO Wi-Fi functions by their bus-provided vendor/product
 * identity. Bus frontends must additionally validate interface class,
 * subclass, function number, and any required device-specific descriptors.
 */
const struct IOWifi7090DeviceMatch *
IOWifi7090MatchPeripheral(uint16_t vendor_id, uint16_t product_id,
    enum IOWifi7090Transport transport)
{
	size_t i;

	if (transport != IOWIFI7090_TRANSPORT_USB &&
	    transport != IOWIFI7090_TRANSPORT_SDIO)
		return (NULL);

	for (i = 0; i < IOWIFI7090_MATCH_COUNT; i++) {
		const struct IOWifi7090DeviceMatch *match =
		    &iowifi7090_matches[i];

		if ((match->transports & transport) == 0)
			continue;
		if (match->vendor_id != vendor_id)
			continue;
		if (match->device_id != IOWIFI7090_ANY_DEVICE &&
		    match->device_id != product_id)
			continue;
		return (match);
	}

	return (NULL);
}

/*
 * Chipset backends are intentionally separate from this common matcher.
 * Add exact PCI/USB/SDIO IDs and backend operations there; do not treat a
 * vendor-family match as proof that firmware or the hardware protocol is
 * supported.
 */
