/*
 * QEMU PCIe LZ4 accelerator device.
 *
 * Copyright (c) 2026 PCIe LZ4 Project
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "qemu/module.h"
#include "hw/pci/pci.h"
#include "hw/pci/pci_device.h"
#include "hw/pci/pci_ids.h"
#include "hw/pci/pcie.h"
#include "qom/object.h"

#define TYPE_PCIE_LZ4 "pcie-lz4"

#define PCIE_LZ4_VENDOR_ID       0x1af4
#define PCIE_LZ4_DEVICE_ID       0x10f0
#define PCIE_LZ4_REVISION        0x01
#define PCIE_LZ4_BAR0_SIZE       4096

typedef struct PCIeLZ4State {
    PCIDevice parent_obj;
    MemoryRegion bar0;
    uint32_t device_state;
} PCIeLZ4State;

DECLARE_INSTANCE_CHECKER(PCIeLZ4State, PCIE_LZ4,
                         TYPE_PCIE_LZ4)

static uint64_t pcie_lz4_mmio_read(void *opaque, hwaddr addr,
                                   unsigned size)
{
    (void)opaque;
    (void)addr;
    (void)size;

    return 0;
}

static void pcie_lz4_mmio_write(void *opaque, hwaddr addr,
                                uint64_t value, unsigned size)
{
    (void)opaque;
    (void)addr;
    (void)value;
    (void)size;
}

static const MemoryRegionOps pcie_lz4_mmio_ops = {
    .read = pcie_lz4_mmio_read,
    .write = pcie_lz4_mmio_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .impl = {
        .min_access_size = 4,
        .max_access_size = 4,
    },
};

static void pcie_lz4_realize(PCIDevice *pci_dev, Error **errp)
{
    PCIeLZ4State *s = PCIE_LZ4(pci_dev);

    (void)errp;

    s->device_state = 0;

    memory_region_init_io(&s->bar0, OBJECT(s), &pcie_lz4_mmio_ops, s,
                          "pcie-lz4-bar0", PCIE_LZ4_BAR0_SIZE);

    pci_register_bar(pci_dev, 0, PCI_BASE_ADDRESS_SPACE_MEMORY, &s->bar0);

    if (pci_bus_is_express(pci_get_bus(pci_dev))) {
        assert(pcie_endpoint_cap_init(pci_dev, 0xa0) > 0);
    }
}

static void pcie_lz4_exit(PCIDevice *pci_dev)
{
    if (pci_bus_is_express(pci_get_bus(pci_dev))) {
        pcie_cap_exit(pci_dev);
    }
}

static void pcie_lz4_class_init(ObjectClass *klass, void *data)
{
    PCIDeviceClass *pc = PCI_DEVICE_CLASS(klass);
    DeviceClass *dc = DEVICE_CLASS(klass);

    (void)data;

    pc->realize = pcie_lz4_realize;
    pc->exit = pcie_lz4_exit;
    pc->vendor_id = PCIE_LZ4_VENDOR_ID;
    pc->device_id = PCIE_LZ4_DEVICE_ID;
    pc->revision = PCIE_LZ4_REVISION;
    pc->class_id = PCI_CLASS_SYSTEM_OTHER;

    set_bit(DEVICE_CATEGORY_MISC, dc->categories);
}

static const TypeInfo pcie_lz4_info = {
    .name = TYPE_PCIE_LZ4,
    .parent = TYPE_PCI_DEVICE,
    .instance_size = sizeof(PCIeLZ4State),
    .class_init = pcie_lz4_class_init,
    .interfaces = (InterfaceInfo[]) {
        { INTERFACE_PCIE_DEVICE },
        { }
    },
};

static void pcie_lz4_register_types(void)
{
    type_register_static(&pcie_lz4_info);
}

type_init(pcie_lz4_register_types);
