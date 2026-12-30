#include "qemu/osdep.h"
#include "libqtest.h"
#include "libqos/pci.h"
#include "libqos/pci-pc.h"
#include "hw/pci/pci_regs.h"
#include "pcie_lz4/registers.h"

#define PCIE_LZ4_VENDOR_ID 0x1af4
#define PCIE_LZ4_DEVICE_ID 0x10f0

typedef struct PCIeLZ4Test {
    QTestState *qts;
    QPCIBus *pcibus;
    QPCIDevice *dev;
    QPCIBar bar;
} PCIeLZ4Test;

static void pcie_lz4_test_init(PCIeLZ4Test *test, uint64_t *bar_size)
{
    test->qts = qtest_init("-machine q35 -device pcie-lz4,addr=04.0");
    test->pcibus = qpci_new_pc(test->qts, NULL);
    test->dev = qpci_device_find(test->pcibus, QPCI_DEVFN(4, 0));

    g_assert_nonnull(test->dev);

    qpci_device_enable(test->dev);
    test->bar = qpci_iomap(test->dev, 0, bar_size);
}

static void pcie_lz4_test_cleanup(PCIeLZ4Test *test)
{
    qpci_iounmap(test->dev, test->bar);
    g_free(test->dev);
    qpci_free_pc(test->pcibus);
    qtest_quit(test->qts);
}

static void test_pcie_lz4_reset(void)
{
    PCIeLZ4Test test;
    QPCIDevice *dev;
    QPCIBar bar;
    uint64_t bar_size;
    uint32_t value;

    pcie_lz4_test_init(&test, &bar_size);
    dev = test.dev;
    bar = test.bar;

    g_assert_cmphex(qpci_config_readw(dev, PCI_VENDOR_ID), ==,
                    PCIE_LZ4_VENDOR_ID);
    g_assert_cmphex(qpci_config_readw(dev, PCI_DEVICE_ID), ==,
                    PCIE_LZ4_DEVICE_ID);

    g_assert_cmpuint(bar_size, ==, 4096);

#define CHECK_REG(reg, expected) do { \
        qpci_memread(dev, bar, (reg), &value, sizeof(value)); \
        g_assert_cmphex(value, ==, (expected)); \
    } while (0)

    CHECK_REG(LZ4_REG_DEVICE_CONTROL, LZ4_RESET_DEVICE_CONTROL);
    CHECK_REG(LZ4_REG_DEVICE_STATUS, LZ4_RESET_DEVICE_STATUS);
    CHECK_REG(LZ4_REG_DEVICE_VERSION, LZ4_RESET_DEVICE_VERSION);
    CHECK_REG(LZ4_REG_SQ_BASE_LO, LZ4_RESET_QUEUE_BASE);
    CHECK_REG(LZ4_REG_SQ_BASE_HI, LZ4_RESET_QUEUE_BASE);
    CHECK_REG(LZ4_REG_SQ_SIZE, LZ4_RESET_QUEUE_SIZE);
    CHECK_REG(LZ4_REG_SQ_CONSUMER, LZ4_RESET_QUEUE_COUNTER);
    CHECK_REG(LZ4_REG_CQ_BASE_LO, LZ4_RESET_QUEUE_BASE);
    CHECK_REG(LZ4_REG_CQ_BASE_HI, LZ4_RESET_QUEUE_BASE);
    CHECK_REG(LZ4_REG_CQ_SIZE, LZ4_RESET_QUEUE_SIZE);
    CHECK_REG(LZ4_REG_CQ_PRODUCER, LZ4_RESET_QUEUE_COUNTER);
    CHECK_REG(LZ4_REG_INT_ENABLE, LZ4_RESET_INT_ENABLE);
    CHECK_REG(LZ4_REG_INT_STATUS, LZ4_RESET_INT_STATUS);
    CHECK_REG(LZ4_REG_COALESCE_THRESHOLD, LZ4_RESET_COALESCE_THRESHOLD);
    CHECK_REG(LZ4_REG_COALESCE_TIMEOUT_US, LZ4_RESET_COALESCE_TIMEOUT_US);
    CHECK_REG(LZ4_REG_ERROR_STATUS, LZ4_RESET_ERROR_STATUS);
    CHECK_REG(LZ4_REG_ERROR_COUNT, LZ4_RESET_ERROR_COUNT);
    CHECK_REG(LZ4_REG_LAST_ERROR_CODE, LZ4_RESET_LAST_ERROR_CODE);

#undef CHECK_REG

    pcie_lz4_test_cleanup(&test);
}

static void test_pcie_lz4_read_only_register(void)
{
    PCIeLZ4Test test;
    QPCIDevice *dev;
    QPCIBar bar;
    uint32_t value;

    pcie_lz4_test_init(&test, NULL);
    dev = test.dev;
    bar = test.bar;

    value = 0xdeadbeef;
    qpci_memwrite(dev, bar, LZ4_REG_DEVICE_VERSION,
                  &value, sizeof(value));

    qpci_memread(dev, bar, LZ4_REG_DEVICE_VERSION,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_RESET_DEVICE_VERSION);

    qpci_memread(dev, bar, LZ4_REG_ERROR_STATUS,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_ERROR_INVALID_MMIO_ACCESS);

    qpci_memread(dev, bar, LZ4_REG_ERROR_COUNT,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, 1);

    qpci_memread(dev, bar, LZ4_REG_LAST_ERROR_CODE,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_ERROR_CODE_INVALID_MMIO_ACCESS);

    pcie_lz4_test_cleanup(&test);
}

static void test_pcie_lz4_error_clear(void)
{
    PCIeLZ4Test test;
    QPCIDevice *dev;
    QPCIBar bar;
    uint32_t value = 0xdeadbeef;

    pcie_lz4_test_init(&test, NULL);
    dev = test.dev;
    bar = test.bar;

    /* Generate an invalid-MMIO-access error. */
    qpci_memwrite(dev, bar, LZ4_REG_DEVICE_VERSION,
                  &value, sizeof(value));

    /* Clearing an unrelated bit must not clear the error. */
    value = LZ4_ERROR_INVALID_QUEUE_CONFIG;
    qpci_memwrite(dev, bar, LZ4_REG_ERROR_CLEAR,
                  &value, sizeof(value));

    qpci_memread(dev, bar, LZ4_REG_ERROR_STATUS,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_ERROR_INVALID_MMIO_ACCESS);

    /* Clear the actual error bit. */
    value = LZ4_ERROR_INVALID_MMIO_ACCESS;
    qpci_memwrite(dev, bar, LZ4_REG_ERROR_CLEAR,
                  &value, sizeof(value));

    qpci_memread(dev, bar, LZ4_REG_ERROR_STATUS,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, 0);

    /* Clearing status does not reset the diagnostic counter. */
    qpci_memread(dev, bar, LZ4_REG_ERROR_COUNT,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, 1);

    pcie_lz4_test_cleanup(&test);
}

static void test_pcie_lz4_invalid_queue_config(void)
{
    PCIeLZ4Test test;
    QPCIDevice *dev;
    QPCIBar bar;
    uint32_t value;

    pcie_lz4_test_init(&test, NULL);
    dev = test.dev;
    bar = test.bar;

    /* Attempt to enable with unconfigured queue bases. */
    value = LZ4_DEVICE_CONTROL_ENABLE;
    qpci_memwrite(dev, bar, LZ4_REG_DEVICE_CONTROL,
                  &value, sizeof(value));

    /* Enable must be rejected; control and state remain RESET. */
    qpci_memread(dev, bar, LZ4_REG_DEVICE_CONTROL,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_RESET_DEVICE_CONTROL);

    qpci_memread(dev, bar, LZ4_REG_DEVICE_STATUS,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_DEVICE_RESET);

    qpci_memread(dev, bar, LZ4_REG_ERROR_STATUS,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_ERROR_INVALID_QUEUE_CONFIG);

    qpci_memread(dev, bar, LZ4_REG_ERROR_COUNT,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, 1);

    qpci_memread(dev, bar, LZ4_REG_LAST_ERROR_CODE,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_ERROR_CODE_INVALID_QUEUE_CONFIG);

    pcie_lz4_test_cleanup(&test);
}

static void test_pcie_lz4_queue_config_while_enabled(void)
{
    PCIeLZ4Test test;
    QPCIDevice *dev;
    QPCIBar bar;
    uint32_t value;

    pcie_lz4_test_init(&test, NULL);
    dev = test.dev;
    bar = test.bar;

    /* Configure valid, aligned queue bases. */
    value = 0x1000;
    qpci_memwrite(dev, bar, LZ4_REG_SQ_BASE_LO,
                  &value, sizeof(value));
    value = 0x2000;
    qpci_memwrite(dev, bar, LZ4_REG_CQ_BASE_LO,
                  &value, sizeof(value));

    /* Enable the device. */
    value = LZ4_DEVICE_CONTROL_ENABLE;
    qpci_memwrite(dev, bar, LZ4_REG_DEVICE_CONTROL,
                  &value, sizeof(value));

    qpci_memread(dev, bar, LZ4_REG_DEVICE_STATUS,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_DEVICE_READY);

    /* Attempt to change the SQ base while enabled. */
    value = 0x3000;
    qpci_memwrite(dev, bar, LZ4_REG_SQ_BASE_LO,
                  &value, sizeof(value));

    /* The original base must remain unchanged. */
    qpci_memread(dev, bar, LZ4_REG_SQ_BASE_LO,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, 0x1000);

    qpci_memread(dev, bar, LZ4_REG_ERROR_STATUS,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_ERROR_INVALID_QUEUE_CONFIG);

    qpci_memread(dev, bar, LZ4_REG_ERROR_COUNT,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, 1);

    /* Rejected configuration must not disable the device. */
    qpci_memread(dev, bar, LZ4_REG_DEVICE_CONTROL,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_DEVICE_CONTROL_ENABLE);

    qpci_memread(dev, bar, LZ4_REG_DEVICE_STATUS,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_DEVICE_READY);

    pcie_lz4_test_cleanup(&test);
}

static void test_pcie_lz4_reset_after_error(void)
{
    PCIeLZ4Test test;
    QPCIDevice *dev;
    QPCIBar bar;
    uint32_t value;

    pcie_lz4_test_init(&test, NULL);
    dev = test.dev;
    bar = test.bar;

    /* Generate an error. */
    value = 0xdeadbeef;
    qpci_memwrite(dev, bar, LZ4_REG_DEVICE_VERSION,
                  &value, sizeof(value));

    /* Change writable register values. */
    value = 3;
    qpci_memwrite(dev, bar, LZ4_REG_INT_ENABLE,
                  &value, sizeof(value));
    value = 16;
    qpci_memwrite(dev, bar, LZ4_REG_COALESCE_THRESHOLD,
                  &value, sizeof(value));

    /* Request a device register reset. */
    value = LZ4_RESET_REQUEST;
    qpci_memwrite(dev, bar, LZ4_REG_RESET,
                  &value, sizeof(value));

    /* Error diagnostics must be cleared. */
    qpci_memread(dev, bar, LZ4_REG_ERROR_STATUS,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_RESET_ERROR_STATUS);

    qpci_memread(dev, bar, LZ4_REG_ERROR_COUNT,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_RESET_ERROR_COUNT);

    qpci_memread(dev, bar, LZ4_REG_LAST_ERROR_CODE,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_RESET_LAST_ERROR_CODE);

    /* Modified registers must return to their defaults. */
    qpci_memread(dev, bar, LZ4_REG_INT_ENABLE,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_RESET_INT_ENABLE);

    qpci_memread(dev, bar, LZ4_REG_COALESCE_THRESHOLD,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_RESET_COALESCE_THRESHOLD);

    qpci_memread(dev, bar, LZ4_REG_DEVICE_STATUS,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_RESET_DEVICE_STATUS);

    pcie_lz4_test_cleanup(&test);
}

static void test_pcie_lz4_read_write_only_register(void)
{
    PCIeLZ4Test test;
    QPCIDevice *dev;
    QPCIBar bar;
    uint32_t value;

    pcie_lz4_test_init(&test, NULL);
    dev = test.dev;
    bar = test.bar;

    qpci_memread(dev, bar, LZ4_REG_RESET,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, 0);

    qpci_memread(dev, bar, LZ4_REG_ERROR_STATUS,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_ERROR_INVALID_MMIO_ACCESS);

    qpci_memread(dev, bar, LZ4_REG_ERROR_COUNT,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, 1);

    qpci_memread(dev, bar, LZ4_REG_LAST_ERROR_CODE,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_ERROR_CODE_INVALID_MMIO_ACCESS);

    pcie_lz4_test_cleanup(&test);
}

static void test_pcie_lz4_unknown_register(void)
{
    PCIeLZ4Test test;
    QPCIDevice *dev;
    QPCIBar bar;
    uint32_t value;

    pcie_lz4_test_init(&test, NULL);
    dev = test.dev;
    bar = test.bar;

    qpci_memread(dev, bar, 0x100, &value, sizeof(value));
    g_assert_cmphex(value, ==, 0);

    qpci_memread(dev, bar, LZ4_REG_ERROR_STATUS,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_ERROR_INVALID_MMIO_ACCESS);

    qpci_memread(dev, bar, LZ4_REG_ERROR_COUNT,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, 1);

    pcie_lz4_test_cleanup(&test);
}

static void test_pcie_lz4_invalid_sq_doorbell(void)
{
    PCIeLZ4Test test;
    QPCIDevice *dev;
    QPCIBar bar;
    uint32_t value;

    pcie_lz4_test_init(&test, NULL);
    dev = test.dev;
    bar = test.bar;

    qpci_memwrite(dev, bar, LZ4_REG_SQ_DOORBELL,
                  &(uint32_t){257}, sizeof(uint32_t));

    qpci_memread(dev, bar, LZ4_REG_ERROR_STATUS,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_ERROR_INVALID_DOORBELL);

    qpci_memread(dev, bar, LZ4_REG_ERROR_COUNT,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, 1);

    qpci_memread(dev, bar, LZ4_REG_LAST_ERROR_CODE,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_ERROR_CODE_INVALID_DOORBELL);

    qpci_memread(dev, bar, LZ4_REG_SQ_CONSUMER,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, 0);

    pcie_lz4_test_cleanup(&test);
}

static void test_pcie_lz4_sq_doorbell_capacity(void)
{
    PCIeLZ4Test test;
    QPCIDevice *dev;
    QPCIBar bar;
    uint32_t value;

    pcie_lz4_test_init(&test, NULL);
    dev = test.dev;
    bar = test.bar;

    /* Exactly the queue capacity must be accepted. */
    qpci_memwrite(dev, bar, LZ4_REG_SQ_DOORBELL,
                  &(uint32_t){256}, sizeof(uint32_t));

    qpci_memread(dev, bar, LZ4_REG_ERROR_COUNT,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, 0);

    /* One additional entry must be rejected. */
    qpci_memwrite(dev, bar, LZ4_REG_SQ_DOORBELL,
                  &(uint32_t){257}, sizeof(uint32_t));

    qpci_memread(dev, bar, LZ4_REG_ERROR_STATUS,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_ERROR_INVALID_DOORBELL);

    qpci_memread(dev, bar, LZ4_REG_ERROR_COUNT,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, 1);

    pcie_lz4_test_cleanup(&test);
}

static void test_pcie_lz4_invalid_cq_doorbell(void)
{
    PCIeLZ4Test test;
    QPCIDevice *dev;
    QPCIBar bar;
    uint32_t value;

    pcie_lz4_test_init(&test, NULL);
    dev = test.dev;
    bar = test.bar;

    qpci_memwrite(dev, bar, LZ4_REG_CQ_DOORBELL,
                  &(uint32_t){1}, sizeof(uint32_t));

    qpci_memread(dev, bar, LZ4_REG_ERROR_STATUS,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_ERROR_INVALID_DOORBELL);

    qpci_memread(dev, bar, LZ4_REG_ERROR_COUNT,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, 1);

    qpci_memread(dev, bar, LZ4_REG_LAST_ERROR_CODE,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_ERROR_CODE_INVALID_DOORBELL);

    qpci_memread(dev, bar, LZ4_REG_CQ_PRODUCER,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, 0);

    pcie_lz4_test_cleanup(&test);
}

static void test_pcie_lz4_valid_queue_config(void)
{
    PCIeLZ4Test test;
    QPCIDevice *dev;
    QPCIBar bar;
    uint32_t value;

    pcie_lz4_test_init(&test, NULL);
    dev = test.dev;
    bar = test.bar;

    qpci_memwrite(dev, bar, LZ4_REG_SQ_BASE_LO,
                  &(uint32_t){0x1000}, sizeof(uint32_t));
    qpci_memwrite(dev, bar, LZ4_REG_CQ_BASE_LO,
                  &(uint32_t){0x2000}, sizeof(uint32_t));

    qpci_memwrite(dev, bar, LZ4_REG_DEVICE_CONTROL,
                  &(uint32_t){LZ4_DEVICE_CONTROL_ENABLE},
                  sizeof(uint32_t));

    qpci_memread(dev, bar, LZ4_REG_DEVICE_CONTROL,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_DEVICE_CONTROL_ENABLE);

    qpci_memread(dev, bar, LZ4_REG_DEVICE_STATUS,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_DEVICE_READY);

    qpci_memwrite(dev, bar, LZ4_REG_DEVICE_CONTROL,
                  &(uint32_t){0}, sizeof(uint32_t));

    qpci_memread(dev, bar, LZ4_REG_DEVICE_STATUS,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_DEVICE_RESET);

    pcie_lz4_test_cleanup(&test);
}

static void test_pcie_lz4_invalid_queue_size(void)
{
    PCIeLZ4Test test;
    QPCIDevice *dev;
    QPCIBar bar;
    uint32_t value;

    pcie_lz4_test_init(&test, NULL);
    dev = test.dev;
    bar = test.bar;

    qpci_memwrite(dev, bar, LZ4_REG_SQ_SIZE,
                  &(uint32_t){128}, sizeof(uint32_t));

    qpci_memread(dev, bar, LZ4_REG_SQ_SIZE,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_RESET_QUEUE_SIZE);

    qpci_memread(dev, bar, LZ4_REG_ERROR_STATUS,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_ERROR_INVALID_QUEUE_CONFIG);

    qpci_memread(dev, bar, LZ4_REG_ERROR_COUNT,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, 1);

    pcie_lz4_test_cleanup(&test);
}

static void test_pcie_lz4_invalid_device_control(void)
{
    PCIeLZ4Test test;
    QPCIDevice *dev;
    QPCIBar bar;
    uint32_t value;

    pcie_lz4_test_init(&test, NULL);
    dev = test.dev;
    bar = test.bar;

    qpci_memwrite(dev, bar, LZ4_REG_DEVICE_CONTROL,
                  &(uint32_t){2}, sizeof(uint32_t));

    qpci_memread(dev, bar, LZ4_REG_DEVICE_CONTROL,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, 0);

    qpci_memread(dev, bar, LZ4_REG_ERROR_STATUS,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_ERROR_INVALID_MMIO_ACCESS);

    pcie_lz4_test_cleanup(&test);
}

static void test_pcie_lz4_interrupt_enable(void)
{
    PCIeLZ4Test test;
    QPCIDevice *dev;
    QPCIBar bar;
    uint32_t value;

    pcie_lz4_test_init(&test, NULL);
    dev = test.dev;
    bar = test.bar;

    qpci_memwrite(dev, bar, LZ4_REG_INT_ENABLE,
                  &(uint32_t){LZ4_INT_VALID_MASK}, sizeof(uint32_t));

    qpci_memread(dev, bar, LZ4_REG_INT_ENABLE,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_INT_VALID_MASK);

    qpci_memwrite(dev, bar, LZ4_REG_INT_ENABLE,
                  &(uint32_t){4}, sizeof(uint32_t));

    qpci_memread(dev, bar, LZ4_REG_INT_ENABLE,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_INT_VALID_MASK);

    qpci_memread(dev, bar, LZ4_REG_ERROR_STATUS,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_ERROR_INVALID_MMIO_ACCESS);

    pcie_lz4_test_cleanup(&test);
}

static void test_pcie_lz4_coalescing_registers(void)
{
    PCIeLZ4Test test;
    QPCIDevice *dev;
    QPCIBar bar;
    uint32_t value;

    pcie_lz4_test_init(&test, NULL);
    dev = test.dev;
    bar = test.bar;

    qpci_memwrite(dev, bar, LZ4_REG_COALESCE_THRESHOLD,
                  &(uint32_t){16}, sizeof(uint32_t));
    qpci_memwrite(dev, bar, LZ4_REG_COALESCE_TIMEOUT_US,
                  &(uint32_t){100}, sizeof(uint32_t));

    qpci_memread(dev, bar, LZ4_REG_COALESCE_THRESHOLD,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, 16);

    qpci_memread(dev, bar, LZ4_REG_COALESCE_TIMEOUT_US,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, 100);

    pcie_lz4_test_cleanup(&test);
}

static void test_pcie_lz4_invalid_reset_request(void)
{
    PCIeLZ4Test test;
    QPCIDevice *dev;
    QPCIBar bar;
    uint32_t value;

    pcie_lz4_test_init(&test, NULL);
    dev = test.dev;
    bar = test.bar;

    qpci_memwrite(dev, bar, LZ4_REG_INT_ENABLE,
                  &(uint32_t){1}, sizeof(uint32_t));

    qpci_memwrite(dev, bar, LZ4_REG_RESET,
                  &(uint32_t){2}, sizeof(uint32_t));

    qpci_memread(dev, bar, LZ4_REG_INT_ENABLE,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, 1);

    qpci_memread(dev, bar, LZ4_REG_ERROR_STATUS,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, LZ4_ERROR_INVALID_MMIO_ACCESS);

    pcie_lz4_test_cleanup(&test);
}

static void test_pcie_lz4_queue_base_addresses(void)
{
    PCIeLZ4Test test;
    QPCIDevice *dev;
    QPCIBar bar;
    uint32_t value;

    pcie_lz4_test_init(&test, NULL);
    dev = test.dev;
    bar = test.bar;

    /* Configure SQ base: 0x1234567812345000 */
    qpci_memwrite(dev, bar, LZ4_REG_SQ_BASE_LO,
                  &(uint32_t){0x12345000}, sizeof(uint32_t));
    qpci_memwrite(dev, bar, LZ4_REG_SQ_BASE_HI,
                  &(uint32_t){0x12345678}, sizeof(uint32_t));

    qpci_memread(dev, bar, LZ4_REG_SQ_BASE_LO,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, 0x12345000);

    qpci_memread(dev, bar, LZ4_REG_SQ_BASE_HI,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, 0x12345678);

    /* Configure CQ base: 0xABCDEF0123456000 */
    qpci_memwrite(dev, bar, LZ4_REG_CQ_BASE_LO,
                  &(uint32_t){0x23456000}, sizeof(uint32_t));
    qpci_memwrite(dev, bar, LZ4_REG_CQ_BASE_HI,
                  &(uint32_t){0xABCDEF01}, sizeof(uint32_t));

    qpci_memread(dev, bar, LZ4_REG_CQ_BASE_LO,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, 0x23456000);

    qpci_memread(dev, bar, LZ4_REG_CQ_BASE_HI,
                 &value, sizeof(value));
    g_assert_cmphex(value, ==, 0xABCDEF01);

    pcie_lz4_test_cleanup(&test);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);

    qtest_add_func("/pcie-lz4/reset",
                   test_pcie_lz4_reset);
    qtest_add_func("/pcie-lz4/read-only-register",
                   test_pcie_lz4_read_only_register);
    qtest_add_func("/pcie-lz4/error-clear",
                   test_pcie_lz4_error_clear);
    qtest_add_func("/pcie-lz4/invalid-queue-config",
                   test_pcie_lz4_invalid_queue_config);
    qtest_add_func("/pcie-lz4/queue-config-while-enabled",
                   test_pcie_lz4_queue_config_while_enabled);
    qtest_add_func("/pcie-lz4/reset-after-error",
                   test_pcie_lz4_reset_after_error);
    qtest_add_func("/pcie-lz4/read-write-only-register",
                   test_pcie_lz4_read_write_only_register);
    qtest_add_func("/pcie-lz4/unknown-register",
                   test_pcie_lz4_unknown_register);
    qtest_add_func("/pcie-lz4/invalid-sq-doorbell",
                   test_pcie_lz4_invalid_sq_doorbell);
    qtest_add_func("/pcie-lz4/sq-doorbell-capacity",
                   test_pcie_lz4_sq_doorbell_capacity);
    qtest_add_func("/pcie-lz4/invalid-cq-doorbell",
                   test_pcie_lz4_invalid_cq_doorbell);
    qtest_add_func("/pcie-lz4/valid-queue-config",
                   test_pcie_lz4_valid_queue_config);
    qtest_add_func("/pcie-lz4/invalid-queue-size",
                   test_pcie_lz4_invalid_queue_size);
    qtest_add_func("/pcie-lz4/invalid-device-control",
                   test_pcie_lz4_invalid_device_control);
    qtest_add_func("/pcie-lz4/interrupt-enable",
                   test_pcie_lz4_interrupt_enable);
    qtest_add_func("/pcie-lz4/coalescing-registers",
                   test_pcie_lz4_coalescing_registers);
    qtest_add_func("/pcie-lz4/invalid-reset-request",
                   test_pcie_lz4_invalid_reset_request);
    qtest_add_func("/pcie-lz4/queue-base-addresses",
                   test_pcie_lz4_queue_base_addresses);

    return g_test_run();
}
