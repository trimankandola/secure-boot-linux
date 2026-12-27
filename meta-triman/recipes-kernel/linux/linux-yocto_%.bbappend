FILESEXTRAPATHS:prepend := "${THISDIR}/files:"
SRC_URI += "file://pmu.cfg"
SRC_URI:append:qemuarm64-secureboot = " file://mtd-flash.cfg file://gpio-pl061.cfg"
# Check every block that is read from the root filesystem
KERNEL_FEATURES:append:qemuarm64-secureboot = " features/device-mapper/dm-verity.scc"
