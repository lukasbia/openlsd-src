.PATH: ${SRCTOP}/microx/service

PROG=	microx_supervisord
SRCS=	microx_supervisord.c microx_service.c
CFLAGS+=	-I${SRCTOP}/microx/service
BINDIR=	/usr/sbin
FILES=	services.conf.example
FILESDIR=	/etc/microx
FILESMODE=	0644

MAN=

.include <bsd.prog.mk>
