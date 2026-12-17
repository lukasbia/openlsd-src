/*
 * rtwn_usb_iowifi.h
 *
 * Internal RTWN USB transport entry points for the I/O Bus Wi-Fi frontend.
 * The legacy standalone rtwn_usb bus module is not registered.
 *
 * Copyright (c) OpenLSD contributors.
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef _DEV_RTWN_USB_RTWN_USB_IOWIFI_H_
#define _DEV_RTWN_USB_RTWN_USB_IOWIFI_H_

#include <sys/bus.h>

int rtwn_usb_iowifi_probe(device_t);
int rtwn_usb_iowifi_attach(device_t);
int rtwn_usb_iowifi_detach(device_t);
int rtwn_usb_iowifi_suspend(device_t);
int rtwn_usb_iowifi_resume(device_t);

#endif
