SUMMARY = "Unlocks the encrypted folder /data/secure at boot"
LICENSE = "MIT"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/MIT;md5=0835ade698e0bcf8506ecda2f7b4f302"

SRC_URI = "file://data-unlock.sh file://data-unlock.service"
S = "${WORKDIR}"

inherit systemd
SYSTEMD_SERVICE:${PN} = "data-unlock.service"

do_configure[noexec] = "1"
do_compile[noexec] = "1"

do_install() {
    install -D -m 0755 data-unlock.sh ${D}${sbindir}/data-unlock
    install -D -m 0644 data-unlock.service ${D}${systemd_system_unitdir}/data-unlock.service
}

RDEPENDS:${PN} = "fscryptctl libubootenv-bin u-boot-env"
