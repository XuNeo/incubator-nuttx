/****************************************************************************
 * include/nuttx/analog/ad7175.h
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Licensed to the Apache Software Foundation (ASF) under one or more
 * contributor license agreements.  See the NOTICE file distributed with
 * this work for additional information regarding copyright ownership.  The
 * ASF licenses this file to you under the Apache License, Version 2.0 (the
 * "License"); you may not use this file except in compliance with the
 * License.  You may obtain a copy of the License at
 *
 *   http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS, WITHOUT
 * WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.  See the
 * License for the specific language governing permissions and limitations
 * under the License.
 *
 ****************************************************************************/

#ifndef __INCLUDE_NUTTX_ANALOG_AD7175_H
#define __INCLUDE_NUTTX_ANALOG_AD7175_H

/****************************************************************************
 * Included Files
 ****************************************************************************/

#include <nuttx/config.h>
#include <nuttx/irq.h>
#include <nuttx/spi/spi.h>
#include <nuttx/analog/ioctl.h>

#if defined(CONFIG_SPI) && defined(CONFIG_ADC_AD7175)

/****************************************************************************
 * Pre-processor Definitions
 ****************************************************************************/

/* IOCTL Commands ***********************************************************/

/* CMD: ANIOC_AD7175_CALIBRATION    Arg: struct ad7175_cal_s *
 * CMD: ANIOC_AD7175_CHAN_CONFIG    Arg: struct ad7175_chancfg_s *
 * CMD: ANIOC_AD7175_GET_CONFIG     Arg: struct ad7175_chancfg_s *
 * CMD: ANIOC_AD7175_START          Arg: 0: single shot, 1: continuous
 * CMD: ANIOC_AD7175_STOP           Arg: NULL
 * CMD: ANIOC_AD7175_CONFIG         Arg: ad7175_adcmode_t *
 */

#define ANIOC_AD7175_CALIBRATION    _ANIOC(AN_AD7175_FIRST + 0)
#define ANIOC_AD7175_CHAN_CONFIG    _ANIOC(AN_AD7175_FIRST + 1)
#define ANIOC_AD7175_GET_CONFIG     _ANIOC(AN_AD7175_FIRST + 2)
#define ANIOC_AD7175_START          _ANIOC(AN_AD7175_FIRST + 3)
#define ANIOC_AD7175_STOP           _ANIOC(AN_AD7175_FIRST + 4)
#define ANIOC_AD7175_CONFIG         _ANIOC(AN_AD7175_FIRST + 5)

/* AD7175 setup configuration options */

#define AD7175_SETUP_BIPOLAR      (1 << 12)
#define AD7175_SETUP_UNIPOLAR     (0)

#define AD7175_SETUP_REFBUF_EN    (3 << 10)
#define AD7175_SETUP_REFBUF_DIS   (0)

#define AD7175_SETUP_AINBUF_EN    (3 << 8)
#define AD7175_SETUP_AINBUF_DIS   (0)

#define AD7175_SETUP_BURNOUT_EN   (1 << 7)
#define AD7175_SETUP_BURNOUT_DIS  (0)

#define AD7175_SETUP_REF_EXTERNAL (0 << 4)
#define AD7175_SETUP_REF_INTERNAL (2 << 4)
#define AD7175_SETUP_REF_POWER    (3 << 4)

/* AD7175 filter configuration options */

#define AD7175_FILTER_NOTCH_EN    (1 << 11) /* 50Hz/60Hz notch filter */
#define AD7175_FILTER_NOTCH_DIS   (0)

#define AD7175_FILTER_NOTCH_27SPS (2 << 8)
#define AD7175_FILTER_NOTCH_25SPS (3 << 8)
#define AD7175_FILTER_NOTCH_20SPS (5 << 8)
#define AD7175_FILTER_NOTCH_17SPS (6 << 8)
#define AD7175_FILTER_NOTCH_MASK  (7 << 8)

#define AD7175_FILTER_ORDER_SINC5 (0 << 5)  /* SINC5 + SINC1 */
#define AD7175_FILTER_ORDER_SINC3 (3 << 5)  /* SINC3 */
#define AD7175_FILTER_ORDER_MASK  (0x3 << 5)

/* BIT[4:0] ODR value for SINC5+SINC1 filter */

#define AD7175_FILTER_ODR_250K    (0 << 0)
#define AD7175_FILTER_ODR_125K    (1 << 0)
#define AD7175_FILTER_ODR_62K5    (2 << 0)
#define AD7175_FILTER_ODR_50K     (3 << 0)
#define AD7175_FILTER_ODR_31p25K  (4 << 0)
#define AD7175_FILTER_ODR_25K     (5 << 0)
#define AD7175_FILTER_ODR_15K625  (6 << 0)
#define AD7175_FILTER_ODR_10K     (7 << 0)
#define AD7175_FILTER_ODR_5K      (8 << 0)
#define AD7175_FILTER_ODR_2K5     (9 << 0)
#define AD7175_FILTER_ODR_1K      (10 << 0)
#define AD7175_FILTER_ODR_500     (11 << 0)
#define AD7175_FILTER_ODR_397     (12 << 0)
#define AD7175_FILTER_ODR_200     (13 << 0)
#define AD7175_FILTER_ODR_100     (14 << 0)
#define AD7175_FILTER_ODR_60      (15 << 0)
#define AD7175_FILTER_ODR_50      (16 << 0)
#define AD7175_FILTER_ODR_20      (17 << 0)
#define AD7175_FILTER_ODR_17      (18 << 0)
#define AD7175_FILTER_ODR_10      (19 << 0)
#define AD7175_FILTER_ODR_5       (20 << 0)
#define AD7175_FILTER_ODR_MASK    (0x1f)
#define AD7175_FILTER_ODR_COUNT   (21)      /* available ODR option count */

/****************************************************************************
 * Public Types
 ****************************************************************************/

/* A reference to a structure of this type must be passed to the
 * initialization method. It provides some board-specific
 * hooks used by driver to manage the GPIO lines  (IRQ and CE).
 *
 * Memory for this structure is provided by the caller.  It is not copied
 * by the driver and is presumed to persist while the driver is active.
 */

struct ad7175_board_s
{
  /* IRQ/GPIO access callbacks.  These operations all hidden behind
   * callbacks to isolate the AD7175 driver from differences in GPIO
   * interrupt handling by varying boards and MCUs.
   *
   * Note the DOUT/RDY pin is also used as SPI MISO signal. GPIO should be
   * configured to IRQ mode and generates IRQ on DOUT/RDY falling edge. When
   * IRQ is disabled, switch the GPIO back to the SPI MISO input.
   *
   * DOUT/RDY pin will only output ready signal when CS is pulled low, so SPI
   * may be hold by ad7175 the whole time when ADC converting.
   * Select CONFIG_AD7175_POLLING to disable IRQ support.
   *
   * irqattach  - Attach the driver interrupt handler to the GPIO interrupt
   */

  int  (*irqattach)(xcpt_t isr, FAR void *arg);
};

/**
 * AD7175 has four analog channel, each channel can select positive and
 * negative input from any of AIN0~AIN4.
 *
 * Each channel can have specific setup configuration, ADC mode, clock and
 * filter configuration.
 *
 */

typedef enum ad7175_chan_e
{
  AD7175_CHAN0 = 0,
  AD7175_CHAN1,
  AD7175_CHAN2,
  AD7175_CHAN3,
  AD7175_CHAN4,
  AD7175_CHAN5,
  AD7175_CHAN6,
  AD7175_CHAN7,

  AD7175_CHAN_COUNT,
} ad7175_chan_t;

typedef enum ad7175_intput_e
{
  AD7175_INPUT_AIN0 = 0,
  AD7175_INPUT_AIN1,
  AD7175_INPUT_AIN2,
  AD7175_INPUT_AIN3,
  AD7175_INPUT_AIN4,
  AD7175_INPUT_AIN5,
  AD7175_INPUT_AIN6,
  AD7175_INPUT_AIN7,
  AD7175_INPUT_AIN8,
  AD7175_INPUT_AIN9,
  AD7175_INPUT_AIN10,
  AD7175_INPUT_AIN11,
  AD7175_INPUT_AIN12,
  AD7175_INPUT_AIN13,
  AD7175_INPUT_AIN14,
  AD7175_INPUT_AIN15,
  AD7175_INPUT_AIN16,
  AD7175_INPUT_TEMP_POS = 0x11,
  AD7175_INPUT_TEMP_NEG,
  AD7175_INPUT_PWR_POS, /* To use it, input buffer must be enabled. */
  AD7175_INPUT_PWR_NEG,
  AD7175_INPUT_REF_POS,
  AD7175_INPUT_REF_NEG
} ad7175_input_t;

typedef struct ad7175_chancfg_s
{
  bool enable;      /* enable this channel or disable. */

  enum ad7175_chan_e chan;
  enum ad7175_intput_e input_p;
  enum ad7175_intput_e input_n;

  uint16_t setup;   /* setup register, choose from macro AD7175_SETUP_ */
  uint16_t filter;

  uint32_t offset;  /* 24bit offset calibration */
  uint32_t gain;    /* 24bit gain calibration */
} ad7175_chancfg_t;

typedef enum ad7175_cal_type_e
{
  AD7175_CAL_TYPE_INT_OFFSET = 0,     /* internal offset calibration */
  AD7175_CAL_TYPE_SYS_OFFSET = 2,     /* system offset calibration */
  AD7175_CAL_TYPE_SYS_GAIN   = 3,     /* system gain calibration */
} ad7175_cal_type_t;

/* AD7175 calibration parameter for IOCTL command ANIOC_AD7175_CALIBRATION */

typedef struct ad7175_cal_s
{
  enum ad7175_cal_type_e type;      /* calibration type */
  uint32_t result;                  /* calibration result */
} ad7175_cal_t;

typedef enum ad7175_clock_e
{
  AD7175_CLOCK_INT = 0,
  AD7175_CLOCK_INT_OUTEN, /* Use internal clock and output it. */
  AD7175_CLOCK_EXT,
  AD7175_CLOCK_XTAL,
} ad7175_clock_t;

typedef enum ad7175_delay_e
{
  AD7175_DELAY_DISABLE = 0,
  AD7175_DELAY_4US,     /* 4us */
  AD7175_DELAY_16US,
  AD7175_DELAY_40US,
  AD7175_DELAY_100US,
  AD7175_DELAY_200US,
  AD7175_DELAY_500US,   /* 500us */
  AD7175_DELAY_1MS,     /* 1ms */
} ad7175_delay_t;

typedef struct ad7175_config_s
{
  /* ADC mode */

  bool ref_en;
  bool hide_delay;
  bool single_cycle;
  ad7175_delay_t delay;
  ad7175_clock_t clock_sel;

  /**
   * Early callback function when ADC conversion done.
   * This is useful when external MUX is used, and should be switched
   * as soon as possible because ADC is going to convert next channel after
   * @delay time if multiple channel enabled.
   */

  CODE void (*early_cb)(ad7175_chan_t chan);
} ad7175_config_t;

/****************************************************************************
 * Public Functions Definitions
 ****************************************************************************/

/****************************************************************************
 * Register the AD7175 ADC device.
 *
 * Input Parameters:
 *   devpath - The full path to the driver to register. E.g., "/dev/adc0"
 *   spi - SPI Device structure
 *   cfg Board specific configuration info
 *   devno - SPI device number where ad7175 is attached to
 *
 * Returned Value:
 *   Pointer to newly allocated nrf24l01 device structure or NULL on error
 *   (errno is set accordingly in this case).
 *
 * Possible errors:
 *  - ENOMEM: Out of kernel memory to allocate the device
 *  - ERROR: AD7175 chip ID read error
 *
 ****************************************************************************/

int ad7175_register(FAR const char *devpath, FAR struct spi_dev_s *spi,
                    FAR struct ad7175_board_s *cfg, unsigned int devno);

#endif /* defined(CONFIG_SPI) && defined(CONFIG_ADC_AD7175) */
#endif /* __INCLUDE_NUTTX_ANALOG_AD7175_H */
