SUMMARY = "Waits for interrupts from the triman-demo driver"
LICENSE = "MIT"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/MIT;md5=0835ade698e0bcf8506ecda2f7b4f302"

SRC_URI = "file://demo-wait.cpp file://demo-wait-test.cpp file://run-ptest"
S = "${WORKDIR}"

inherit ptest

# For triman-demo.h
DEPENDS = "triman-demo"
# googletest comes from meta-oe and is only needed when ptest is enabled
DEPENDS += "${@bb.utils.contains('PTEST_ENABLED', '1', 'googletest', '', d)}"
COMPATIBLE_MACHINE = "qemuarm64-secureboot"
PACKAGE_ARCH = "${MACHINE_ARCH}"

do_compile() {
    ${CXX} ${CXXFLAGS} ${LDFLAGS} -std=c++17 -Wall -Wextra ${S}/demo-wait.cpp -o ${B}/demo-wait
}

do_install() {
    install -D -m 0755 ${B}/demo-wait ${D}${bindir}/demo-wait
}

do_compile_ptest() {
    ${CXX} ${CXXFLAGS} ${LDFLAGS} -std=c++17 ${S}/demo-wait-test.cpp -o ${B}/demo-wait-test -lgtest_main -lgtest -pthread
}

do_install_ptest() {
    install -m 0755 ${B}/demo-wait-test ${D}${PTEST_PATH}/demo-wait-test
}
