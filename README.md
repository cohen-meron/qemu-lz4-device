# QEMU PCIe LZ4 Device

QEMU-emulated PCIe device implementing an asynchronous LZ4 accelerator with DMA queues and MSI-X interrupts.

## Development Environment

The device is developed against upstream QEMU v9.2.0.

Required tools and libraries:

- GCC
- Git
- Meson
- Ninja
- pkg-config
- GLib development files
- Pixman development files
- Python 3

## QEMU Setup

Clone upstream QEMU:

    git clone --depth 1 --branch v9.2.0 https://github.com/qemu/qemu.git

Configure an x86_64 system-emulation build:

    cd qemu
    mkdir -p build
    cd build
    ../configure --target-list=x86_64-softmmu --enable-debug --disable-werror

Build:

    ninja -j2

Verify:

    ./qemu-system-x86_64 --version

## QTest

QEMU's QTest framework is used for device-level testing.

Run an existing PCI device test as a baseline:

    cd ~/projects/qemu/qemu/build
    QTEST_QEMU_BINARY=$PWD/qemu-system-x86_64 ./tests/qtest/pvpanic-pci-test

Custom LZ4 device tests will be added as part of device implementation.

## Project Structure

- `external/pcie-lz4-specs/` – Shared hardware interface definitions.
- Device implementation and QTest sources will reside in this repository.
