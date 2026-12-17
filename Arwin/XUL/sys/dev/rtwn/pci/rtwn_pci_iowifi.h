/*
 * rtwn_pci_iowifi.h
 *
 * Internal RTWN PCI transport entry points for the I/O Bus Wi-Fi frontend.
 *
 * Copyright (c) OpenLSD contributors.
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef _DEV_RTWN_PCI_RTWN_PCI_IOWIFI_H_
#define _DEV_RTWN_PCI_RTWN_PCI_IOWIFI_H_

#include <sys/bus.h>

int rtwn_pci_iowifi_probe(device_t);
int rtwn_pci_iowifi_attach(device_t);
int rtwn_pci_iowifi_detach(device_t);
int rtwn_pci_iowifi_suspend(device_t);
int rtwn_pci_iowifi_resume(device_t);

#endif
