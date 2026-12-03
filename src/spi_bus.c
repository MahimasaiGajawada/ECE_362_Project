/*
 * spi_bus.c  -  Share SPI0 between the LCD and the SD card. See spi_bus.h.
 */
#include "spi_bus.h"

#include "pico/stdlib.h"
#include "pico/mutex.h"

auto_init_mutex(s_bus_mutex);

static volatile spi_dev_t s_owner = SPI_DEV_NONE;   /* who holds the bus now */
static spi_dev_t s_configured = SPI_DEV_NONE;       /* whose settings SPI0 has */
static volatile bool s_sd_waiting = false;          /* SD card wants the bus */
static uint32_t s_baud[3] = { 0, 24000000, 400000 };

static void apply_settings(spi_dev_t dev)
{
    spi_set_baudrate(SPI_BUS, s_baud[dev]);
    spi_set_format(SPI_BUS, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
    s_configured = dev;
}

void spi_bus_init(void)
{
    spi_init(SPI_BUS, 400000);
    spi_set_format(SPI_BUS, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
}

void spi_bus_acquire(spi_dev_t dev)
{
    if (dev == SPI_DEV_SD) {
        s_sd_waiting = true;
    } else {
        /* Let the SD card go first so the audio FIFO doesn't run dry. */
        while (s_sd_waiting) tight_loop_contents();
    }
    mutex_enter_blocking(&s_bus_mutex);
    if (dev == SPI_DEV_SD) s_sd_waiting = false;

    s_owner = dev;
    if (s_configured != dev) apply_settings(dev);
}

void spi_bus_release(spi_dev_t dev)
{
    if (s_owner != dev) return;          /* not holding it: nothing to do */
    while (spi_is_busy(SPI_BUS)) tight_loop_contents();
    s_owner = SPI_DEV_NONE;
    mutex_exit(&s_bus_mutex);
}

void spi_bus_set_baud(spi_dev_t dev, uint32_t hz)
{
    s_baud[dev] = hz;
    if (s_owner == dev) apply_settings(dev);
    else if (s_configured == dev) s_configured = SPI_DEV_NONE;   /* reapply next time */
}
