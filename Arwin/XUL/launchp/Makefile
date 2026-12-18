# OpenLSD application launcher.
PROGS= launchp launchpctl
SRCS.launchp= launchp.c ../microx/service/microx_service.c
SRCS.launchpctl= launchpctl.c ../microx/service/microx_service.c
CFLAGS+= -I${.CURDIR}/../microx/service
BINDIR.launchp= /usr/sbin
BINDIR.launchpctl= /usr/bin
MAN=
.include <bsd.progs.mk>
