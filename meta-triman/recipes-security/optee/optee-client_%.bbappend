FILESEXTRAPATHS:prepend := "${THISDIR}/files:"
SRC_URI += "file://release-ftpm.sh file://release-ftpm.conf"

# meta-arm installs only the template. Start it for the device that OP-TEE's driver creates.
SYSTEMD_SERVICE:${PN} = "tee-supplicant@teepriv0.service"

do_install:append() {
    install -D -m 0755 ${WORKDIR}/release-ftpm.sh ${D}${libexecdir}/release-ftpm
    install -D -m 0644 ${WORKDIR}/release-ftpm.conf ${D}${systemd_system_unitdir}/tee-supplicant@.service.d/release-ftpm.conf
}
# Yocto packages only the instance named above, not the template it comes from
FILES:${PN} += "${systemd_system_unitdir}/tee-supplicant@.service ${systemd_system_unitdir}/tee-supplicant@.service.d"
