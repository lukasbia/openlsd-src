/*
 * if_ath_pci_iowifi.h
 *
 * Internal Atheros PCI lifecycle entry points for the I/O Bus frontend.
 * The legacy standalone if_ath_pci bus module is not registered.
 *
 * Copyright (c) OpenLSD contributors.
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef _DEV_ATH_IF_ATH_PCI_IOWIFI_H_
#define _DEV_ATH_IF_ATH_PCI_IOWIFI_H_

#include <sys/bus.h>

int ath_pci_iowifi_probe(device_t);
int ath_pci_iowifi_attach(device_t);
int ath_pci_iowifi_detach(device_t);
int ath_pci_iowifi_suspend(device_t);
int ath_pci_iowifi_resume(device_t);

#endif
