/*******************************************************************************
* Copyright (C) 2019 Microchip Technology Inc. and its subsidiaries.
*
* Subject to your compliance with these terms, you may use Microchip software
* and any derivatives exclusively with Microchip products. It is your
* responsibility to comply with third party license terms applicable to your
* use of third party software (including open source software) that may
* accompany Microchip software.
*
* THIS SOFTWARE IS SUPPLIED BY MICROCHIP "AS IS". NO WARRANTIES, WHETHER
* EXPRESS, IMPLIED OR STATUTORY, APPLY TO THIS SOFTWARE, INCLUDING ANY IMPLIED
* WARRANTIES OF NON-INFRINGEMENT, MERCHANTABILITY, AND FITNESS FOR A
* PARTICULAR PURPOSE.
*
* IN NO EVENT WILL MICROCHIP BE LIABLE FOR ANY INDIRECT, SPECIAL, PUNITIVE,
* INCIDENTAL OR CONSEQUENTIAL LOSS, DAMAGE, COST OR EXPENSE OF ANY KIND
* WHATSOEVER RELATED TO THE SOFTWARE, HOWEVER CAUSED, EVEN IF MICROCHIP HAS
* BEEN ADVISED OF THE POSSIBILITY OR THE DAMAGES ARE FORESEEABLE. TO THE
* FULLEST EXTENT ALLOWED BY LAW, MICROCHIP'S TOTAL LIABILITY ON ALL CLAIMS IN
* ANY WAY RELATED TO THIS SOFTWARE WILL NOT EXCEED THE AMOUNT OF FEES, IF ANY,
* THAT YOU HAVE PAID DIRECTLY TO MICROCHIP FOR THIS SOFTWARE.
*******************************************************************************/

#ifndef OSAL_DEFINITIONS_H
#define OSAL_DEFINITIONS_H

/* This project runs bare-metal (no RTOS scheduler). The FreeRTOS OSAL blocks
 * inside xQueueSemaphoreTake/xQueueGenericSend when a mutex or semaphore is
 * contended, which deadlocks the whole CPU (observed: SYS_TIME timer mutex
 * contended between the main loop's USB_HOST_MSD_Transfer and the TMR2 tick
 * ISR -> vTaskMissedYield spin inside the ISR). The BASIC OSAL implements the
 * same API with non-blocking semaphores/mutexes, which is the supported
 * Harmony configuration for bare-metal builds. */
#include "osal/osal_impl_basic.h"
#endif// OSAL_DEFINITIONS_H
