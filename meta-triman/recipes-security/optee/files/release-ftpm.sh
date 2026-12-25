#!/bin/sh
# Disconnect the TPM that runs inside OP-TEE, while tee-supplicant can still answer it.
# At shutdown the kernel sends this TPM a last request. The TPM saves its state through tee-supplicant,
# and with tee-supplicant gone the kernel waits forever: no power-off, and no reboot for an A/B rollback.
driver=/sys/bus/tee/drivers/optee-ftpm
for device in "$driver"/optee-ta-*; do
    [ -e "$device" ] || continue
    echo "release-ftpm: ${device##*/}"
    echo "${device##*/}" > "$driver/unbind"
done
