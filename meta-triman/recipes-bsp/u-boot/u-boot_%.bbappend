FILESEXTRAPATHS:prepend := "${THISDIR}/files:"
SRC_URI:append:qemuarm64-secureboot = " \
    file://flash.cfg \
    file://ab-env.cfg \
    file://ab-boot.cfg \
    file://ab-boot.env;subdir=git/board/emulation/qemu-arm \
    file://0001-cfi_flash-send-buffered-write-commands-to-the-chunk.patch \
"
