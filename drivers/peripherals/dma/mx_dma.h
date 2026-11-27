/*
 * mx_dma.h — DMA channel driver for PIC32MX795F512L.
 *
 * Memory-to-memory and peripheral-transfer channel control. Size semantics
 * are the classic trap: source and destination sizes are BYTES, the cell
 * size is the quantum moved per event — mis-matching them corrupts memory
 * in ways that surface weeks later. init validates the relationships.
 *
 * Addresses passed to the silicon must be PHYSICAL — PIC32 virtual
 * addresses in kseg0/kseg1 differ from the DMA bus view by the 0x80000000
 * or 0xA0000000 base. The translation macro is part of this contract.
 */
#ifndef MX_DMA_H
#define MX_DMA_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    MX_DMA_CH0 = 0, MX_DMA_CH1, MX_DMA_CH2, MX_DMA_CH3, MX_DMA_CHANNEL_COUNT
} mx_dma_channel_t;

typedef enum {
    MX_DMA_STATUS_OK = 0,
    MX_DMA_STATUS_INVALID_CHANNEL,
    MX_DMA_STATUS_NOT_PRESENT,
    MX_DMA_STATUS_INVALID_PARAM
} mx_dma_status_t;

/* kseg0/kseg1 virtual → physical: strip the top bits. */
#define MX_DMA_PHYS_ADDR(v)  ((uint32_t)(v) & 0x1FFFFFFFUL)

typedef struct {
    const void *source;       /* virtual addresses — driver translates */
    void       *destination;
    uint16_t    source_size;      /* bytes at source */
    uint16_t    destination_size; /* bytes at destination */
    uint16_t    cell_size;        /* bytes moved per trigger event */
} mx_dma_config_t;

/* Global engine enable — must precede any channel work. */
void mx_dma_engine_enable(void);

mx_dma_status_t mx_dma_init(mx_dma_channel_t channel, const mx_dma_config_t *config);
mx_dma_status_t mx_dma_enable(mx_dma_channel_t channel);

/* Force one transfer event in software — memory-to-memory operation. */
mx_dma_status_t mx_dma_force(mx_dma_channel_t channel);

/* Progress: cells transferred so far this operation (DCHxCPTR). */
uint32_t mx_dma_progress(mx_dma_channel_t channel);

#endif /* MX_DMA_H */
