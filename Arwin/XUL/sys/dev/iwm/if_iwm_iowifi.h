/*
 * if_iwm_iowifi.h
 *
 * Internal entry points used by the I/O Bus Intel PCIe backend.
 * The legacy standalone iwm PCI driver is not registered.
 *
 * Intel's BSD/GPL dual-license notices remain in if_iwm.c.
 */

#ifndef _DEV_IWM_IF_IWM_IOWIFI_H_
#define _DEV_IWM_IF_IWM_IOWIFI_H_

#include <sys/bus.h>

int iwm_iowifi_probe(device_t);
int iwm_iowifi_attach(device_t);
int iwm_iowifi_detach(device_t);

#endif

int iwm_iowifi_suspend(device_t);
int iwm_iowifi_resume(device_t);
