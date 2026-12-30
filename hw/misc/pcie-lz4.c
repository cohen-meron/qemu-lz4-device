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
#include "pcie_lz4/registers.h"

#define TYPE_PCIE_LZ4 "pcie-lz4"

#define PCIE_LZ4_VENDOR_ID       0x1af4
#define PCIE_LZ4_DEVICE_ID       0x10f0
#define PCIE_LZ4_REVISION        0x01
#define PCIE_LZ4_BAR0_SIZE       4096

typedef struct PCIeLZ4State {
    PCIDevice parent_obj;
    MemoryRegion bar0;

    uint32_t device_control;
    uint32_t device_state;

    uint64_t sq_base;
    uint32_t sq_size;
    uint32_t sq_producer;
    uint32_t sq_consumer;

    uint64_t cq_base;
    uint32_t cq_size;
    uint32_t cq_producer;
    uint32_t cq_consumer;

    uint32_t int_enable;
    uint32_t int_status;
    uint32_t coalesce_threshold;
    uint32_t coalesce_timeout_us;

    uint32_t error_status;
    uint32_t error_count;
    uint32_t last_error_code;
} PCIeLZ4State;

DECLARE_INSTANCE_CHECKER(PCIeLZ4State, PCIE_LZ4,
                         TYPE_PCIE_LZ4)

static void pcie_lz4_reset_registers(PCIeLZ4State *s)
{
    s->device_control = LZ4_RESET_DEVICE_CONTROL;
    s->device_state = LZ4_RESET_DEVICE_STATUS;

    s->sq_base = LZ4_RESET_QUEUE_BASE;
    s->sq_size = LZ4_RESET_QUEUE_SIZE;
    s->sq_producer = LZ4_RESET_QUEUE_COUNTER;
    s->sq_consumer = LZ4_RESET_QUEUE_COUNTER;

    s->cq_base = LZ4_RESET_QUEUE_BASE;
    s->cq_size = LZ4_RESET_QUEUE_SIZE;
    s->cq_producer = LZ4_RESET_QUEUE_COUNTER;
    s->cq_consumer = LZ4_RESET_QUEUE_COUNTER;

    s->int_enable = LZ4_RESET_INT_ENABLE;
    s->int_status = LZ4_RESET_INT_STATUS;
    s->coalesce_threshold = LZ4_RESET_COALESCE_THRESHOLD;
    s->coalesce_timeout_us = LZ4_RESET_COALESCE_TIMEOUT_US;

    s->error_status = LZ4_RESET_ERROR_STATUS;
    s->error_count = LZ4_RESET_ERROR_COUNT;
    s->last_error_code = LZ4_RESET_LAST_ERROR_CODE;
}

static void pcie_lz4_set_error(PCIeLZ4State *s,
                               uint32_t error_bit,
                               uint32_t error_code)
{
    s->error_status |= error_bit;
    s->error_count++;
    s->last_error_code = error_code;
}

static uint64_t pcie_lz4_mmio_read(void *opaque, hwaddr addr,
                                   unsigned size)
{
    PCIeLZ4State *s = opaque;

    (void)size;

    switch (addr) {
    case LZ4_REG_DEVICE_CONTROL:
        return s->device_control;
    case LZ4_REG_DEVICE_STATUS:
        return s->device_state;
    case LZ4_REG_DEVICE_VERSION:
        return LZ4_RESET_DEVICE_VERSION;

    case LZ4_REG_SQ_BASE_LO:
        return (uint32_t)s->sq_base;
    case LZ4_REG_SQ_BASE_HI:
        return (uint32_t)(s->sq_base >> 32);
    case LZ4_REG_SQ_SIZE:
        return s->sq_size;
    case LZ4_REG_SQ_CONSUMER:
        return s->sq_consumer;

    case LZ4_REG_CQ_BASE_LO:
        return (uint32_t)s->cq_base;
    case LZ4_REG_CQ_BASE_HI:
        return (uint32_t)(s->cq_base >> 32);
    case LZ4_REG_CQ_SIZE:
        return s->cq_size;
    case LZ4_REG_CQ_PRODUCER:
        return s->cq_producer;

    case LZ4_REG_INT_ENABLE:
        return s->int_enable;
    case LZ4_REG_INT_STATUS:
        return s->int_status;
    case LZ4_REG_COALESCE_THRESHOLD:
        return s->coalesce_threshold;
    case LZ4_REG_COALESCE_TIMEOUT_US:
        return s->coalesce_timeout_us;

    case LZ4_REG_ERROR_STATUS:
        return s->error_status;
    case LZ4_REG_ERROR_COUNT:
        return s->error_count;
    case LZ4_REG_LAST_ERROR_CODE:
        return s->last_error_code;

    default:
        pcie_lz4_set_error(s,
                           LZ4_ERROR_INVALID_MMIO_ACCESS,
                           LZ4_ERROR_CODE_INVALID_MMIO_ACCESS);
        return 0;
    }
}

static void pcie_lz4_mmio_write(void *opaque, hwaddr addr,
                                uint64_t value, unsigned size)
{
    PCIeLZ4State *s = opaque;
    uint32_t val = (uint32_t)value;

    (void)size;

    switch (addr) {
    case LZ4_REG_DEVICE_CONTROL:
        if (val & ~LZ4_DEVICE_CONTROL_VALID_MASK) {
            pcie_lz4_set_error(s,
                               LZ4_ERROR_INVALID_MMIO_ACCESS,
                               LZ4_ERROR_CODE_INVALID_MMIO_ACCESS);
            return;
        }

        if (val & LZ4_DEVICE_CONTROL_ENABLE) {
            if (s->sq_base == 0 || (s->sq_base & 0x3FULL) ||
                s->cq_base == 0 || (s->cq_base & 0x3FULL) ||
                s->sq_size != LZ4_RESET_QUEUE_SIZE ||
                s->cq_size != LZ4_RESET_QUEUE_SIZE) {
                pcie_lz4_set_error(s,
                                   LZ4_ERROR_INVALID_QUEUE_CONFIG,
                                   LZ4_ERROR_CODE_INVALID_QUEUE_CONFIG);
                return;
            }
            s->device_state = LZ4_DEVICE_READY;
        } else {
            s->device_state = LZ4_DEVICE_RESET;
        }

        s->device_control = val;
        break;

    case LZ4_REG_SQ_BASE_LO:
        if (s->device_control & LZ4_DEVICE_CONTROL_ENABLE) {
            pcie_lz4_set_error(s,
                               LZ4_ERROR_INVALID_QUEUE_CONFIG,
                               LZ4_ERROR_CODE_INVALID_QUEUE_CONFIG);
            return;
        }
        s->sq_base = (s->sq_base & 0xFFFFFFFF00000000ULL) | val;
        break;

    case LZ4_REG_SQ_BASE_HI:
        if (s->device_control & LZ4_DEVICE_CONTROL_ENABLE) {
            pcie_lz4_set_error(s,
                               LZ4_ERROR_INVALID_QUEUE_CONFIG,
                               LZ4_ERROR_CODE_INVALID_QUEUE_CONFIG);
            return;
        }
        s->sq_base = (s->sq_base & 0x00000000FFFFFFFFULL) |
                     ((uint64_t)val << 32);
        break;

    case LZ4_REG_CQ_BASE_LO:
        if (s->device_control & LZ4_DEVICE_CONTROL_ENABLE) {
            pcie_lz4_set_error(s,
                               LZ4_ERROR_INVALID_QUEUE_CONFIG,
                               LZ4_ERROR_CODE_INVALID_QUEUE_CONFIG);
            return;
        }
        s->cq_base = (s->cq_base & 0xFFFFFFFF00000000ULL) | val;
        break;

    case LZ4_REG_CQ_BASE_HI:
        if (s->device_control & LZ4_DEVICE_CONTROL_ENABLE) {
            pcie_lz4_set_error(s,
                               LZ4_ERROR_INVALID_QUEUE_CONFIG,
                               LZ4_ERROR_CODE_INVALID_QUEUE_CONFIG);
            return;
        }
        s->cq_base = (s->cq_base & 0x00000000FFFFFFFFULL) |
                     ((uint64_t)val << 32);
        break;

    case LZ4_REG_SQ_SIZE:
        if ((s->device_control & LZ4_DEVICE_CONTROL_ENABLE) ||
            val != LZ4_RESET_QUEUE_SIZE) {
            pcie_lz4_set_error(s,
                               LZ4_ERROR_INVALID_QUEUE_CONFIG,
                               LZ4_ERROR_CODE_INVALID_QUEUE_CONFIG);
            return;
        }
        s->sq_size = val;
        break;

    case LZ4_REG_CQ_SIZE:
        if ((s->device_control & LZ4_DEVICE_CONTROL_ENABLE) ||
            val != LZ4_RESET_QUEUE_SIZE) {
            pcie_lz4_set_error(s,
                               LZ4_ERROR_INVALID_QUEUE_CONFIG,
                               LZ4_ERROR_CODE_INVALID_QUEUE_CONFIG);
            return;
        }
        s->cq_size = val;
        break;

    case LZ4_REG_SQ_DOORBELL: {
        uint32_t outstanding = s->sq_producer - s->sq_consumer;
        uint32_t advance = val - s->sq_producer;

        if (outstanding > s->sq_size ||
            advance > s->sq_size - outstanding) {
            pcie_lz4_set_error(s,
                               LZ4_ERROR_INVALID_DOORBELL,
                               LZ4_ERROR_CODE_INVALID_DOORBELL);
            return;
        }
        s->sq_producer = val;
        break;
    }

    case LZ4_REG_CQ_DOORBELL:
        if ((uint32_t)(val - s->cq_consumer) >
            (uint32_t)(s->cq_producer - s->cq_consumer)) {
            pcie_lz4_set_error(s,
                               LZ4_ERROR_INVALID_DOORBELL,
                               LZ4_ERROR_CODE_INVALID_DOORBELL);
            return;
        }
        s->cq_consumer = val;
        break;

    case LZ4_REG_RESET:
        if (val & ~LZ4_RESET_REQUEST) {
            pcie_lz4_set_error(s,
                               LZ4_ERROR_INVALID_MMIO_ACCESS,
                               LZ4_ERROR_CODE_INVALID_MMIO_ACCESS);
            return;
        }
        if (val & LZ4_RESET_REQUEST) {
            pcie_lz4_reset_registers(s);
        }
        break;

    case LZ4_REG_ERROR_CLEAR:
        s->error_status &= ~(val & LZ4_ERROR_VALID_MASK);
        break;

    case LZ4_REG_INT_ENABLE:
        if (val & ~LZ4_INT_VALID_MASK) {
            pcie_lz4_set_error(s,
                               LZ4_ERROR_INVALID_MMIO_ACCESS,
                               LZ4_ERROR_CODE_INVALID_MMIO_ACCESS);
            return;
        }
        s->int_enable = val;
        break;

    case LZ4_REG_INT_STATUS:
        s->int_status &= ~val;
        break;

    case LZ4_REG_COALESCE_THRESHOLD:
        s->coalesce_threshold = val;
        break;

    case LZ4_REG_COALESCE_TIMEOUT_US:
        s->coalesce_timeout_us = val;
        break;

    default:
        pcie_lz4_set_error(s,
                           LZ4_ERROR_INVALID_MMIO_ACCESS,
                           LZ4_ERROR_CODE_INVALID_MMIO_ACCESS);
        break;
    }
}

static const MemoryRegionOps pcie_lz4_mmio_ops = {
    .read = pcie_lz4_mmio_read,
    .write = pcie_lz4_mmio_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid = {
        .min_access_size = 4,
        .max_access_size = 4,
        .unaligned = false,
    },
    .impl = {
        .min_access_size = 4,
        .max_access_size = 4,
        .unaligned = false,
    },
};

static void pcie_lz4_realize(PCIDevice *pci_dev, Error **errp)
{
    PCIeLZ4State *s = PCIE_LZ4(pci_dev);

    (void)errp;

    pcie_lz4_reset_registers(s);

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
