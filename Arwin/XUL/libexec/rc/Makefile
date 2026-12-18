.include <src.opts.mk>

CONFGROUPS=	CONFETC CONFETCEXEC CONFETCDEFAULTS
CONFETCDIR=	/etc
CONFETC=	network.subr rc rc.initdiskless rc.subr rc.shutdown rc.bsdextended
CONFETCPACKAGE=	rc

.if ${MK_IPFW} != "no"
CONFETC+=	rc.firewall
.endif
CONFETCMODE=	644
CONFETCEXEC=	netstart pccard_ether rc.resume rc.suspend
CONFETCEXECDIR=	/etc
CONFETCEXECMODE=	755
CONFETCEXECPACKAGE=	rc
CONFETCDEFAULTSDIR=	/etc/defaults
CONFETCDEFAULTS=	rc.conf
CONFETCDEFAULTSPACKAGE=	rc

FILESGROUPS=	LIBEXEC_SCRIPTS
LIBEXEC_SCRIPTS=	debug.sh hooks.sh safe_eval.sh
LIBEXEC_SCRIPTSDIR=	/libexec
LIBEXEC_SCRIPTSMODE=	755
LIBEXEC_SCRIPTSPACKAGE=	rc

# OpenLSD interface startup service. Source files remain grouped under launchp/.
FILESGROUPS+=	LAUNCHP LAUNCHP_RC LAUNCHP_CONF
LAUNCHP=	../../launchp/launchp
LAUNCHPDIR=	/usr/local/sbin
LAUNCHPMODE=	555
LAUNCHPPACKAGE=	launchp
LAUNCHP_RC=	../../launchp/rc.d/launchp
LAUNCHP_RCDIR=	/etc/rc.d
LAUNCHP_RCMODE=	555
LAUNCHP_RCPACKAGE=	launchp
LAUNCHP_CONF=	../../launchp/launchp.conf.sample
LAUNCHP_CONFDIR=	/usr/local/etc
LAUNCHP_CONFMODE=	644
LAUNCHP_CONFPACKAGE=	launchp

SUBDIR+=	rc.d

HAS_TESTS=
SUBDIR.${MK_TESTS}+=	tests

.include <bsd.prog.mk>
