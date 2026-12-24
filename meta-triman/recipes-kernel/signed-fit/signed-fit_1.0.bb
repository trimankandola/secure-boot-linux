SUMMARY = "Linux kernel in a signed FIT, installed as /boot/fitImage in each A/B slot"
LICENSE = "MIT"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/MIT;md5=0835ade698e0bcf8506ecda2f7b4f302"

SRC_URI = "file://fit.its"
S = "${WORKDIR}"

DEPENDS = "u-boot-tools-native dtc-native"
COMPATIBLE_MACHINE = "qemuarm64-secureboot"
PACKAGE_ARCH = "${MACHINE_ARCH}"

# Folder with dev.key and dev.crt. Set it in local.conf; keys are never kept in this layer.
FIT_SIGN_KEYDIR ?= ""

do_configure[noexec] = "1"

do_compile() {
    if [ ! -f "${FIT_SIGN_KEYDIR}/dev.key" ]; then
        bbfatal "No signing key: set FIT_SIGN_KEYDIR in local.conf to the folder with dev.key and dev.crt"
    fi
    cp ${DEPLOY_DIR_IMAGE}/Image ${B}/Image
    uboot-mkimage -f fit.its -k "${FIT_SIGN_KEYDIR}" fitImage
}
do_compile[depends] += "virtual/kernel:do_deploy"
# Sign again when the certificate changes
do_compile[file-checksums] += "${@'${FIT_SIGN_KEYDIR}/dev.crt:True' if d.getVar('FIT_SIGN_KEYDIR') else ''}"

do_install() {
    install -D -m 0644 fitImage ${D}/boot/fitImage
}

FILES:${PN} = "/boot/fitImage"
