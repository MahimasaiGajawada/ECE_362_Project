/*
 * spi_bus.h  -  Share SPI0 between the LCD (core 1) and the SD card (core 0)
 *
 * The LCD (GPIO 2/3) and the SD card (GPIO 16/18/19) are both wired to SPI0.
 * Each device has its own CS pin, so they can share the bus as long as only
 * one of them talks at a time. Take the bus before using SPI0 and give it back
 * after. The SD card goes first when both want it, so music doesn't skip.
 */
#ifndef SPI_BUS_H
#define SPI_BUS_H

#include <stdint.h>
#include "hardware/spi.h"

#define SPI_BUS spi0

typedef enum {
    SPI_DEV_NONE = 0,
    SPI_DEV_LCD,
    SPI_DEV_SD,
} spi_dev_t;

/* Set up SPI0 once, on core 0, before core 1 starts. */
void spi_bus_init(void);

/* Take/give the bus. Taking it also restores that device's speed and 8-bit mode. */
void spi_bus_acquire(spi_dev_t dev);
void spi_bus_release(spi_dev_t dev);

/* Change a device's SPI speed. Applied now if that device holds the bus,
 * otherwise the next time it takes the bus. */
void spi_bus_set_baud(spi_dev_t dev, uint32_t hz);

#endif /* SPI_BUS_H */
