/* Dropbear for the Kindle 1: server, key generator and scp in one program. */
#define DROPBEAR_REEXEC 0
#define DROPBEAR_SMALL_CODE 0
#define DROPBEAR_SVR_DROP_PRIVS 0	/* there is only root */
#define DROPBEAR_SVR_LOCALSTREAMFWD 0
#define DROPBEAR_SVR_REMOTESTREAMFWD 0
#define DROPBEAR_SVR_AGENTFWD 0
#define DROPBEAR_ECDSA 0
#define DROPBEAR_ECDH 0
#define DROPBEAR_SK_KEYS 0
#define DROPBEAR_DH_GROUP14_SHA256 0
#define DROPBEAR_SNTRUP761 0
#define DROPBEAR_MLKEM768 1		/* keeps new OpenSSH clients from warning */
#define DROPBEAR_SFTPSERVER 0
#define DO_MOTD 0
#define DROPBEAR_PIDFILE "/var/run/dropbear.pid"
#define DEFAULT_ROOT_PATH "/bin:/usr/bin:/sbin:/usr/sbin:/tmp/usbnet"
#define DEFAULT_PATH DEFAULT_ROOT_PATH
