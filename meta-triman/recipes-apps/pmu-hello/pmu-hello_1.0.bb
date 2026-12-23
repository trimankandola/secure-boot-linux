SUMMARY = "Counts CPU instructions for a loop with perf_event_open"
LICENSE = "MIT"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/MIT;md5=0835ade698e0bcf8506ecda2f7b4f302"

SRC_URI = "file://pmu-hello.cpp \
           file://pmu_counter.hpp \
           file://pmu-hello-test.cpp \
           file://run-ptest \
"
S = "${WORKDIR}"

inherit ptest

# googletest comes from meta-oe and is only needed when ptest is enabled
DEPENDS += "${@bb.utils.contains('PTEST_ENABLED', '1', 'googletest', '', d)}"

do_compile() {
    ${CXX} ${CXXFLAGS} ${LDFLAGS} ${S}/pmu-hello.cpp -o ${B}/pmu-hello
}

do_compile_ptest() {
    ${CXX} ${CXXFLAGS} ${LDFLAGS} ${S}/pmu-hello-test.cpp -o ${B}/pmu-hello-test -lgtest_main -lgtest -pthread
}

do_install() {
    install -d ${D}${bindir}
    install -m 0755 ${B}/pmu-hello ${D}${bindir}/pmu-hello
}

do_install_ptest() {
    install -m 0755 ${B}/pmu-hello-test ${D}${PTEST_PATH}/pmu-hello-test
}
