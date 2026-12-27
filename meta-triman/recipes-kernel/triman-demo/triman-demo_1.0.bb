SUMMARY = "Kernel module for the demo device in the signed device tree"
LICENSE = "GPL-2.0-only"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/GPL-2.0-only;md5=801f80980d171dd6425610833a22dbe6"

# In a folder of its own: "make clean" deletes every module file below S. With S = WORKDIR that includes
# the packages that BitBake has made, and its next build aborts.
SRC_URI = "file://Makefile;subdir=src file://triman-demo.c;subdir=src file://triman-demo.h;subdir=src"
S = "${WORKDIR}/src"

inherit module

COMPATIBLE_MACHINE = "qemuarm64-secureboot"

# For the programs that use the driver
do_install:append() {
    install -D -m 0644 triman-demo.h ${D}${includedir}/triman-demo.h
}

# The module's package gets its name only during the build. Without this line BitBake looks for it in the
# kernel recipe, which claims every name that starts with "kernel-module-".
RPROVIDES:${PN} += "kernel-module-triman-demo"
