FILESEXTRAPATHS:prepend := "${THISDIR}/files:"
SRC_URI += "file://pmu.cfg"
SRC_URI:append:qemuarm64-secureboot = " file://mtd-flash.cfg"
