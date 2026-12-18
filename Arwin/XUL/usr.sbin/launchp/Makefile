.PATH: ${SRCTOP}/launchp ${SRCTOP}/launchp/bsd ${SRCTOP}/microx/service

PROG=launchp
SRCS=launchp.c launchp_bsd_exec.c microx_service.c
CFLAGS+=-I${SRCTOP}/launchp -I${SRCTOP}/launchp/bsd -I${SRCTOP}/microx/service
BINDIR=/usr/sbin
MAN=

.include <bsd.prog.mk>
