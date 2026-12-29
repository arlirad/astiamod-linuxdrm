#pragma once

#include <stdint.h>

/// Exercise the Venus wire protocol over the linuxdrm virtio-gpu path.
/// `capset_mask` is the device's advertised capset bitmask; the probe does
/// nothing unless capset 4 (Venus) is present.
int qemu_venus_probe(int fd, uint32_t capset_mask);
