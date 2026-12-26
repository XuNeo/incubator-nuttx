/****************************************************************************
 * drivers/analog/ad7175.c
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

/****************************************************************************
 * Included Files
 ****************************************************************************/

#include <nuttx/config.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <debug.h>
#include <errno.h>
#include <endian.h>

#include <nuttx/arch.h>
#include <nuttx/clock.h>
#include <nuttx/wdog.h>
#include <nuttx/wqueue.h>
#include <nuttx/kmalloc.h>
#include <nuttx/semaphore.h>

#include <nuttx/spi/spi.h>

#include <nuttx/analog/adc.h>
#include <nuttx/analog/ioctl.h>
#include <nuttx/analog/ad7175.h>

#ifdef CONFIG_ADC_AD7175

/****************************************************************************
 * Pre-processor Definitions
 ****************************************************************************/

/* AD717X Register Map */
#define REG_COMM                        0x00
#define REG_STATUS                      0x00
#define REG_ADCMODE                     0x01
#define REG_IFMODE                      0x02
#define REG_CHECK                       0x03
#define REG_DATA                        0x04
#define REG_GPIOCON                     0x06
#define REG_ID                          0x07
#define REG_CHMAP0                      0x10
#define REG_CHMAP1                      0x11
#define REG_CHMAP2                      0x12
#define REG_CHMAP3                      0x13
#define REG_CHMAP4                      0x14
#define REG_CHMAP5                      0x15
#define REG_CHMAP6                      0x16
#define REG_CHMAP7                      0x17
#define REG_SETUPCON0                   0x20
#define REG_SETUPCON1                   0x21
#define REG_SETUPCON2                   0x22
#define REG_SETUPCON3                   0x23
#define REG_SETUPCON4                   0x24
#define REG_SETUPCON5                   0x25
#define REG_SETUPCON6                   0x26
#define REG_SETUPCON7                   0x27
#define REG_FILTCON0                    0x28
#define REG_FILTCON1                    0x29
#define REG_FILTCON2                    0x2A
#define REG_FILTCON3                    0x2B
#define REG_FILTCON4                    0x2C
#define REG_FILTCON5                    0x2D
#define REG_FILTCON6                    0x2E
#define REG_FILTCON7                    0x2F
#define REG_OFFSET0                     0x30
#define REG_OFFSET1                     0x31
#define REG_OFFSET2                     0x32
#define REG_OFFSET3                     0x33
#define REG_OFFSET4                     0x34
#define REG_OFFSET5                     0x35
#define REG_OFFSET6                     0x36
#define REG_OFFSET7                     0x37
#define REG_GAIN0                       0x38
#define REG_GAIN1                       0x39
#define REG_GAIN2                       0x3A
#define REG_GAIN3                       0x3B
#define REG_GAIN4                       0x3C
#define REG_GAIN5                       0x3D
#define REG_GAIN6                       0x3E
#define REG_GAIN7                       0x3F

/* Communication Register bits */
#define REG_COMM_BIT_WR                 (0 << 6)
#define REG_COMM_BIT_RD                 (1 << 6)
#define REG_COMM_BIT_RA(x)              ((x) & 0x3F)

/* Status Register bits */
#define REG_STATUS_BIT_NOT_RDY          (1 << 7)
#define REG_STATUS_BIT_ADC_ERR          (1 << 6)
#define REG_STATUS_BIT_CRC_ERR          (1 << 5)
#define REG_STATUS_BIT_REG_ERR          (1 << 4)
#define REG_STATUS_BIT_ERR_MASK         (0xf << 4)
#define REG_STATUS_BIT_CHAN_MASK        (0xf)

/* ADC Mode Register bits */
#define REG_ADCMODE_BIT_REF_EN          (1 << 15)
#define REG_ADCMODE_BIT_HIDEDELAY       (1 << 14)
#define REG_ADCMODE_SING_CYC            (1 << 13)
#define REG_ADCMODE_BIT_DELAY(x)        (((x) & 0x7) << 8)
#define REG_ADCMODE_BIT_MODE(x)         (((x) & 0x7) << 4)
#define REG_ADCMODE_BIT_CLKSEL(x)       (((x) & 0x3) << 2)

/* ADC Mode Register additional bits for AD7172-2 and AD7172-4 */
#define REG_ADCMODE_BIT_HIDE_DELAY      (1 << 14)

/* Interface Mode Register bits */
#define REG_IFMODE_BIT_ALT_SYNC         (1 << 12)
#define REG_IFMODE_BIT_IOSTRENGTH       (1 << 11)
#define REG_IFMODE_BIT_HIDE_DELAY       (1 << 10)
#define REG_IFMODE_BIT_DOUT_RESET       (1 << 8)
#define REG_IFMODE_BIT_CONT_READ        (1 << 7)
#define REG_IFMODE_BIT_DATA_STAT        (1 << 6)
#define REG_IFMODE_BIT_CHECK            (1 << 5)
#define REG_IFMODE_BIT_XOR_EN           (0x01 << 2)
#define REG_IFMODE_BIT_CRC_EN           (0x02 << 2)
#define REG_IFMODE_BIT_XOR_STAT(x)      (((x) & REG_IFMODE_BIT_XOR_EN) == REG_IFMODE_BIT_XOR_EN)
#define REG_IFMODE_BIT_CRC_STAT(x)      (((x) & REG_IFMODE_BIT_CRC_EN) == REG_IFMODE_BIT_CRC_EN)
#define REG_IFMODE_BIT_DATA_WL16        (1 << 0)

/* GPIO Configuration Register bits */
#define REG_GPIOCON_BIT_MUX_IO          (1 << 12)
#define REG_GPIOCON_BIT_SYNC_EN         (1 << 11)
#define REG_GPIOCON_BIT_ERR_EN(x)       (((x) & 0x3) << 9)
#define REG_GPIOCON_BIT_ERR_DAT         (1 << 8)
#define REG_GPIOCON_BIT_IP_EN1          (1 << 5)
#define REG_GPIOCON_BIT_IP_EN0          (1 << 4)
#define REG_GPIOCON_BIT_OP_EN1          (1 << 3)
#define REG_GPIOCON_BIT_OP_EN0          (1 << 2)
#define REG_GPIOCON_BIT_DATA1           (1 << 1)
#define REG_GPIOCON_BIT_DATA0           (1 << 0)

/* GPIO Configuration Register additional bits for AD7172-4, AD7173-8 */
#define REG_GPIOCON_BIT_GP_DATA3        (1 << 7)
#define REG_GPIOCON_BIT_GP_DATA2        (1 << 6)
#define REG_GPIOCON_BIT_GP_DATA1        (1 << 1)
#define REG_GPIOCON_BIT_GP_DATA0        (1 << 0)

/* GPIO Configuration Register additional bits for AD7173-8 */
#define REG_GPIOCON_BIT_PDSW            (1 << 14)
#define REG_GPIOCON_BIT_OP_EN2_3        (1 << 13)

/* Channel Map Register 0-3 bits */
#define REG_CHMAP_BIT_CH_EN             (1 << 15)
#define REG_CHMAP_BIT_SETUP_SEL(x)      (((x) & 0x7) << 12)
#define REG_CHMAP_BIT_AINPOS(x)         (((x) & 0x1F) << 5)
#define REG_CHMAP_BIT_AINNEG(x)         (((x) & 0x1F) << 0)

/* Default settings */

#define FILTER_DEFAULT_VALUE (AD7175_FILTER_NOTCH_DIS | \
                              AD7175_FILTER_ORDER_SINC5 |\
                              AD7175_FILTER_ODR_5 \
                              )

/**
 * bipolar code output,
 * reference buffer disabled,
 * analog input buffer enabled,
 * burnout current source disabled,
 * internal 2.5V reference or external reference based on configuration.
 */

#ifdef CONFIG_AD7175_EXTERNAL_REF
#define SETUP_DEFAULT_VALUE  (AD7175_SETUP_BIPOLAR | \
                              AD7175_SETUP_AINBUF_EN |\
                              AD7175_SETUP_REF_EXTERNAL)
#else
#define SETUP_DEFAULT_VALUE  (AD7175_SETUP_BIPOLAR | \
                              AD7175_SETUP_AINBUF_EN |\
                              AD7175_SETUP_REF_INTERNAL)
#endif

#ifdef CONFIG_AD7175_INTERNAL_CLOCK
# define CLOCK_SEL_DEFAULT AD7175_CLOCK_INT
#elif defined(AD7175_INTERNAL_CLOCK_OUTPUT)
# define CLOCK_SEL_DEFAULT AD7175_CLOCK_INT_OUTEN
#elif defined(CONFIG_AD7175_EXTERNAL_CLOCK)
# define CLOCK_SEL_DEFAULT AD7175_CLOCK_EXT
#elif defined(AD7175_EXTERNAL_CRYSTAL)
# define CLOCK_SEL_DEFAULT AD7175_CLOCK_XTAL
#endif

/****************************************************************************
 * Private Data Types
 ****************************************************************************/

enum ad7175_adcmode_e
{
  AD7175_ADCMODE_CONTINUOUS = 0,
  AD7175_ADCMODE_SINGLE,
  AD7175_ADCMODE_STANDBY,
  AD7175_ADCMODE_POWER_DOWN,
  AD7175_ADCMODE_INTERNAL_OFFSETCAL,
  AD7175_ADCMODE_RESERVED,
  AD7175_ADCMODE_SYSTEM_OFFSETCAL,
  AD7175_ADCMODE_SYSTEM_GAINCAL,
};

struct ad7175_dev_s
{
  struct adc_dev_s adc;       /* Must be in first place. */

  FAR struct spi_dev_s *spi;  /* Reference to SPI bus device */
  unsigned int devno;
  FAR const struct adc_callback_s *cb;

  CODE void (*early_cb)(ad7175_chan_t chan);

#ifndef CONFIG_AD7175_POLLING
  FAR struct ad7175_board_s *board; /* options provided by board */
#endif

  /* configurations. */

  uint16_t adcmode;           /* ADC operating mode */
  uint16_t ifmode;            /* interface mode register. */
  struct ad7175_chancfg_s chancfg[AD7175_CHAN_COUNT];

  struct work_s worker;

  /* data calculated when ADC starts and running */

#ifdef CONFIG_AD7175_POLLING
  /* Conversion intervals and the next deadline, all in system ticks. */

  clock_t conv_ticks[AD7175_CHAN_COUNT];
  clock_t ready_tick;
  struct wdog_s wdtimer;
#else
  bool irq_enable;      /* SPI bus is hold in order to receive RDY int */
#endif

  bool continuous;      /* continuous mode or one-shot */

  bool multi_chan;      /* multiple channel mode. */
  uint8_t first_chan;
  uint8_t last_chan;
  uint8_t curr_chan;    /* current converting channel in multi-channel mode */
};

/****************************************************************************
 * Private Function Prototypes
 ****************************************************************************/

/* ADC methods */

static int  adc_bind(FAR struct adc_dev_s *dev,
                     FAR const struct adc_callback_s *callback);
static void adc_reset(FAR struct adc_dev_s *dev);
static int  adc_setup(FAR struct adc_dev_s *dev);
static void adc_shutdown(FAR struct adc_dev_s *dev);
static void adc_rxint(FAR struct adc_dev_s *dev, bool enable);
static int  adc_ioctl(FAR struct adc_dev_s *dev, int cmd, unsigned long arg);

static void ad7175_worker(FAR void *arg);
static int ad7175_adc_stop(FAR struct ad7175_dev_s *priv);

#ifdef CONFIG_AD7175_POLLING
static void wdog_timer_cb(wdparm_t arg);
#define ad7175_irq_enable(a, b)
#else
static inline int ad7175_irq_enable(FAR struct ad7175_dev_s *priv,
                                    bool enable);
static int ad7175_irqhandler(int irq, FAR void *context, FAR void *arg);
#endif

/****************************************************************************
 * Private Data
 ****************************************************************************/

static const struct adc_ops_s g_adcops =
{
  adc_bind,      /* ao_bind */
  adc_reset,     /* ao_reset */
  adc_setup,     /* ao_setup */
  adc_shutdown,  /* ao_shutdown */
  adc_rxint,     /* ao_rxint */
  adc_ioctl      /* ao_read */
};

/****************************************************************************
 * Private Functions
 ****************************************************************************/

#ifdef CONFIG_AD7175_POLLING
static inline clock_t timestamp(void)
{
  return clock_systime_ticks();
}
#endif

/****************************************************************************
 * Name: ad7175_lock
 ****************************************************************************/

static void ad7175_lock(FAR struct ad7175_dev_s *priv)
{
  FAR struct spi_dev_s *spi = priv->spi;

  /* Lock the SPI bus because there are multiple devices competing for the
   * SPI bus
   */

  SPI_LOCK(spi, true);

  /* Reconfigure SPI in case of it's reconfigured for other device.
   */

  SPI_SETMODE(spi, SPIDEV_MODE3);
  SPI_SETBITS(spi, 8);
  SPI_HWFEATURES(spi, 0);
  SPI_SETFREQUENCY(spi, CONFIG_AD7175_SPIFREQ);
}

/****************************************************************************
 * Name: ad7175_unlock
 *
 * Description:
 *   Un-lock the SPI bus after each transfer, possibly losing the current
 *   configuration if we are sharing the SPI bus with other devices.
 *
 * Input Parameters:
 *   spi  - Reference to the SPI driver structure
 *
 * Returned Value:
 *   None
 *
 * Assumptions:
 *
 ****************************************************************************/

static void ad7175_unlock(FAR struct ad7175_dev_s *priv)
{
  /* Relinquish the SPI bus. */

  SPI_LOCK(priv->spi, false);
}

/****************************************************************************
 * Name: ad7175_select
 ****************************************************************************/

static inline void ad7175_select(FAR struct ad7175_dev_s *priv)
{
  SPI_SELECT(priv->spi, priv->devno, true);
}

/****************************************************************************
 * Name: ad7175_deselect
 ****************************************************************************/

static inline void ad7175_deselect(FAR struct ad7175_dev_s *priv)
{
  SPI_SELECT(priv->spi, priv->devno, false);
}

/****************************************************************************
 * Name: ad7175_reg_len
 ****************************************************************************/

static inline uint8_t ad7175_reg_len(FAR struct ad7175_dev_s *priv,
                                     uint8_t reg)
{
  uint8_t len = 2; /* most registers are 2byte */

  if (reg == REG_STATUS)
    {
      len = 1;
    }
  else if (reg >= REG_OFFSET0 && reg <= REG_GAIN7)
    {
      len = 3;
    }
  else if (reg == REG_DATA)
    {
      len = (priv->ifmode & REG_IFMODE_BIT_DATA_STAT) ? 4 : 3;
    }

  return len;
}

/****************************************************************************
 * Name: ad7175_reg_read
 ****************************************************************************/

static inline uint32_t ad7175_reg_read(FAR struct ad7175_dev_s *priv,
                                       uint8_t reg)
{
  union
    {
      uint8_t array[8];
      uint32_t data[2];
    } rx =
    {
      0
    };

  uint8_t tx[8];
  uint8_t len = ad7175_reg_len(priv, reg);

  ad7175_select(priv);
#ifdef CONFIG_SPI_EXCHANGE
  len++; /* one additional command byte */
  tx[0] = REG_COMM_BIT_RD | REG_COMM_BIT_RA(reg);
  SPI_EXCHANGE(priv->spi, tx, &rx.array[8 - len], len);
#else
  SPI_SEND(priv->spi, REG_COMM_BIT_RD | REG_COMM_BIT_RA(reg));
  SPI_RECVBLOCK(priv->spi, &rx.array[8 - len], len);
#endif
  rx.array[8 - len] = 0x00;
  ad7175_deselect(priv);

  return be32toh(rx.data[1]);
}

/****************************************************************************
 * Name: ad7175_reg_read
 ****************************************************************************/

static inline void ad7175_reg_write(FAR struct ad7175_dev_s *priv,
                                    uint8_t reg, uint32_t value)
{
  uint8_t data[8];
  uint8_t len = ad7175_reg_len(priv, reg);

  for (int i = 0; i < len; i++)
    {
      data[len - i] = value & 0xff;
      value >>= 8;
    }

  data[0] = REG_COMM_BIT_WR | REG_COMM_BIT_RA(reg);
  len++;

  ad7175_select(priv);
  SPI_SNDBLOCK(priv->spi, data, len);
  ad7175_deselect(priv);
}

static uint32_t ad7175_data_spi_read(FAR struct ad7175_dev_s *priv)
{
  union
    {
      uint8_t array[8];
      uint32_t data[2];
    } rx =
    {
      0
    };

  uint8_t tx[5];
  uint8_t len;

#ifdef CONFIG_SPI_EXCHANGE
  len = (priv->ifmode & REG_IFMODE_BIT_DATA_STAT) ? 5 : 4;
  tx[0] = REG_COMM_BIT_RD | REG_COMM_BIT_RA(REG_DATA);
  SPI_EXCHANGE(priv->spi, tx, &rx.array[8 - len], len);
#else
  len = (priv->ifmode & REG_IFMODE_BIT_DATA_STAT) ? 4 : 3;
  SPI_SEND(priv->spi, REG_COMM_BIT_RD | REG_COMM_BIT_RA(REG_DATA));
  SPI_RECVBLOCK(priv->spi, &rx.array[8 - len], len);
#endif

  return be32toh(rx.data[1]);
}

/****************************************************************************
 * Name: ad7175_read_id
 *
 * Description:
 *    Check AD7175 chip ID return if the ID matches.
 ****************************************************************************/

static bool ad7175_check_id(FAR struct ad7175_dev_s *priv)
{
  uint32_t id = ad7175_reg_read(priv, REG_ID);

  ainfo("id: 0x%04" PRIx32 "\n", id);

  return (id & 0x0ff0) == 0x0cd0;
}

#ifdef CONFIG_DEBUG_ANALOG_INFO

static void ad7175_reg_dump(FAR struct ad7175_dev_s *priv)
{
  struct ad7175_reg_s
    {
      uint8_t addr;
      const char *name;
    };

  static const struct ad7175_reg_s reg_list[] =
    {
    { REG_STATUS, "STATUS" },
    { REG_ADCMODE, "ADCMODE" },
    { REG_IFMODE, "IFMODE" },
    { REG_CHECK, "CHECK" },
    { REG_DATA, "DATA" },
    { REG_GPIOCON, "GPIOCON" },
    { REG_ID, "ID" },
    { REG_CHMAP0, "CHMAP0" },
    { REG_CHMAP1, "CHMAP1" },
    { REG_CHMAP2, "CHMAP2" },
    { REG_CHMAP3, "CHMAP3" },
    { REG_CHMAP4, "CHMAP4" },
    { REG_CHMAP5, "CHMAP5" },
    { REG_CHMAP6, "CHMAP6" },
    { REG_CHMAP7, "CHMAP7" },
    { REG_SETUPCON0, "SETUPCON0" },
    { REG_SETUPCON1, "SETUPCON1" },
    { REG_SETUPCON2, "SETUPCON2" },
    { REG_SETUPCON3, "SETUPCON3" },
    { REG_SETUPCON4, "SETUPCON4" },
    { REG_SETUPCON5, "SETUPCON5" },
    { REG_SETUPCON6, "SETUPCON6" },
    { REG_SETUPCON7, "SETUPCON7" },
    { REG_FILTCON0, "FILTCON0" },
    { REG_FILTCON1, "FILTCON1" },
    { REG_FILTCON2, "FILTCON2" },
    { REG_FILTCON3, "FILTCON3" },
    { REG_FILTCON4, "FILTCON4" },
    { REG_FILTCON5, "FILTCON5" },
    { REG_FILTCON6, "FILTCON6" },
    { REG_FILTCON7, "FILTCON7" },
    { REG_OFFSET0, "OFFSET0" },
    { REG_OFFSET1, "OFFSET1" },
    { REG_OFFSET2, "OFFSET2" },
    { REG_OFFSET3, "OFFSET3" },
    { REG_OFFSET4, "OFFSET4" },
    { REG_OFFSET5, "OFFSET5" },
    { REG_OFFSET6, "OFFSET6" },
    { REG_OFFSET7, "OFFSET7" },
    { REG_GAIN0, "GAIN0" },
    { REG_GAIN1, "GAIN1" },
    { REG_GAIN2, "GAIN2" },
    { REG_GAIN3, "GAIN3" },
    { REG_GAIN4, "GAIN4" },
    { REG_GAIN5, "GAIN5" },
    { REG_GAIN6, "GAIN6" },
    { REG_GAIN7, "GAIN7" },
    };

  uint32_t value;

  for (int i = 0; i < sizeof(reg_list) / sizeof(reg_list[0]); i++)
    {
      value = ad7175_reg_read(priv, reg_list[i].addr);
      ainfo("%s: 0x%" PRIx32 "\n", reg_list[i].name, value);
    }
}

#endif

/****************************************************************************
 * Name: ad7175_ifmode_reg_write
 *
 * Description:
 *    Update register ifmode and shadowed value.
 ****************************************************************************/

static inline void ad7175_ifmode_reg_write(FAR struct ad7175_dev_s *priv,
                                           uint16_t value)
{
  DEBUGASSERT(priv);

  priv->ifmode = value;

  ad7175_reg_write(priv, REG_IFMODE, value);
}

static void ad7175_software_reset(FAR struct ad7175_dev_s *priv)
{
  uint8_t data[8];

  memset(data, 0xff, sizeof(data));

  ad7175_select(priv);
  SPI_SNDBLOCK(priv->spi, data, sizeof(data));
  ad7175_deselect(priv);

  up_udelay(500); /* AD7175 needs 500us before SPI available. */
}

/****************************************************************************
 * Name: ad7175_adcmode_clock_sel
 *
 * Description:
 *    Set clock selection bit in adcmode shadow register.
 ****************************************************************************/

static void ad7175_adcmode_clock_sel(FAR struct ad7175_dev_s *priv,
                                     enum ad7175_clock_e clock)
{
  DEBUGASSERT(priv);
  priv->adcmode &= ~(0x3 << 2); /* clear clock selection. */
  priv->adcmode |= (uint16_t)clock << 2;
}

/****************************************************************************
 * Name: ad7175_adcmode_ref_enable
 *
 * Description:
 *    Set internal reference enable bit in adcmode shadow register.
 ****************************************************************************/

static void ad7175_adcmode_ref_enable(FAR struct ad7175_dev_s *priv,
                                      bool enable)
{
  DEBUGASSERT(priv);
  if (enable)
    {
      priv->adcmode |= REG_ADCMODE_BIT_REF_EN;
    }
  else
    {
      priv->adcmode &= ~REG_ADCMODE_BIT_REF_EN;
    }
}

/****************************************************************************
 * Name: ad7175_adcmode_reg_write
 *
 * Description:
 *    Update adc operating mode and write adcmode register.
 ****************************************************************************/

static void ad7175_adcmode_reg_write(FAR struct ad7175_dev_s *priv,
                                     enum ad7175_adcmode_e mode)
{
  DEBUGASSERT(priv);
  priv->adcmode &= ~(0x7 << 4); /* clear conversion mode. */
  priv->adcmode |= (uint16_t)mode << 4;

  ad7175_reg_write(priv, REG_ADCMODE, priv->adcmode);
}

/****************************************************************************
 * Name: ad7175_channel_reg_write
 *
 * Description:
 *  Configure specified channel including input pin, reference, filter etc.
 *  And update shadow register.
 *  The caller disables sample delivery before updating registers.
 *
 ****************************************************************************/

static int ad7175_channel_reg_write(FAR struct ad7175_dev_s *priv,
                                    FAR struct ad7175_chancfg_s *chancfg)
{
  DEBUGASSERT(priv && chancfg);

  ad7175_chan_t chan = chancfg->chan;

  if (chan >= AD7175_CHAN_COUNT)
    {
      aerr("channel ID out of range: %d\n", chan);
      return -EINVAL;
    }

  /* Check if filter meets requirement */

  uint16_t filter = chancfg->filter;

  if ((filter & AD7175_FILTER_NOTCH_EN) && \
      ((filter & AD7175_FILTER_ORDER_MASK) != AD7175_FILTER_ORDER_SINC5))
    {
      aerr("SINC5+SINC1 must be used when notch enabled: %x\n", filter);
      return -EINVAL;
    }

  /* Update register. */

  ad7175_reg_write(priv, REG_SETUPCON0 + chan, chancfg->setup);
  ad7175_reg_write(priv, REG_FILTCON0 + chan, chancfg->filter);
  ad7175_reg_write(priv, REG_OFFSET0 + chan, chancfg->offset);
  ad7175_reg_write(priv, REG_GAIN0 + chan, chancfg->gain);

  uint16_t ch = chancfg->enable ? 0x8000 : 0;

  ch |= (uint16_t)chan << 12;
  ch |= (uint16_t)chancfg->input_p << 5;
  ch |= (uint16_t)chancfg->input_n << 0;

  ad7175_reg_write(priv, REG_CHMAP0 + chan, ch);

  ad7175_deselect(priv);

  ainfo("chan[%d][%s] setup:0x%" PRIx16 ",filter:0x%" PRIx16 ",P:%d, N:%d, "
        "offset: 0x%"PRIx32", gain: 0x%"PRIx32" \n",
        chan, chancfg->enable ? "enabled" : "disabled",
        chancfg->setup,
        chancfg->filter,
        chancfg->input_p, chancfg->input_n,
        chancfg->offset, chancfg->gain);
  return OK;
}

/****************************************************************************
 * Name: ad7175_get_next_chan
 *
 * Description:
 *  Check which channel ad7175 is going to convert.
 ****************************************************************************/

static ad7175_chan_t ad7175_get_next_chan(FAR struct ad7175_dev_s *priv)
{
  DEBUGASSERT(priv);

  if (!priv->multi_chan)
    {
      return priv->curr_chan;
    }

  ad7175_chan_t next = priv->curr_chan;

  for (int i = 0; i < AD7175_CHAN_COUNT; i++)
    {
      next++;
      if (next >= AD7175_CHAN_COUNT)
        {
          next = AD7175_CHAN0;
        }

      if (priv->chancfg[next].enable)
        {
          return next;
        }
    }

  aerr("Find no next channel to convert.\n");
  return priv->curr_chan;
}

/****************************************************************************
 * Name: ad7175_get_conv_time
 *
 * Description:
 *  Calculate the conversion time for each sample in milli-second
 ****************************************************************************/

static float ad7175_get_conv_time(FAR struct ad7175_dev_s *priv,
                                  ad7175_chan_t chan, bool multi_chan)
{
  DEBUGASSERT(priv);

  if (!priv->chancfg[chan].enable)
    {
      return 0;
    }

  int filter = priv->chancfg[chan].filter;

  if (filter & AD7175_FILTER_NOTCH_EN)
    {
      /* AD7175-2 enhanced filter settling times in milliseconds. */

      switch (filter & AD7175_FILTER_NOTCH_MASK)
        {
          case AD7175_FILTER_NOTCH_27SPS:
            return 36.67f;

          case AD7175_FILTER_NOTCH_25SPS:
            return 40.0f;

          case AD7175_FILTER_NOTCH_20SPS:
            return 50.0f;

          case AD7175_FILTER_NOTCH_17SPS:
            return 60.0f;

          default:
            aerr("Invalid notch filter option: %d\n", filter);
            return 0;
        }
    }
  else
    {
      /* Consider filter option of sinc3 or sinc5+sinc1 */

      uint8_t sinc_option = filter & AD7175_FILTER_ORDER_MASK;

      if (sinc_option != AD7175_FILTER_ORDER_SINC5 &&
          sinc_option != AD7175_FILTER_ORDER_SINC3)
        {
          aerr("Invalid SINC filter option: %d\n", sinc_option >> 5);
          return 0;
        }

      uint8_t odr = filter & AD7175_FILTER_ODR_MASK;

      if (odr > AD7175_FILTER_ODR_5)
        {
          aerr("Invalid ODR option: %d\n", odr);
          return 0;
        }

      static const float t_odr[AD7175_FILTER_ODR_COUNT] =
        {
          0.004, 0.008, 0.016, 0.02, 0.032, 0.04, 0.064, 0.1, 0.2, 0.4,
          1, 2, 2.5, 5, 10, 100 / 6, 20, 50, 60, 100, 200,
        };

      static const float t_ms_sinc5[AD7175_FILTER_ODR_COUNT] =
        {
          0.02, 0.024, 0.032, 0.036, 0.048, 0.056, 0.08, 0.1, 0.2, 0.4,
          1, 2, 1 / 0.3975, 5, 10, 1000 / 59.92, 1000 / 49.96, 50, 60.02,
          100, 200
        };

      static const float t_ms_sinc3[AD7175_FILTER_ODR_COUNT] =
        {
          0.012, 0.024, 0.048, 0.06, 0.096, 0.12, 0.192, 0.3, 0.6, 1.2,
          3, 6, 7.5, 15, 30, 50.02, 60, 150, 180, 300, 600
        };

      if ((!multi_chan) && (!(priv->adcmode & REG_ADCMODE_SING_CYC)))
        {
          /* if multi-chan enabled, it's single cycle ready. */

          return t_odr[odr];
        }

      if (sinc_option == AD7175_FILTER_ORDER_SINC5)
        {
          return t_ms_sinc5[odr];
        }
      else
        {
          /* Must be SINC3 filter. */

          return t_ms_sinc3[odr];
        }
    }

  return 0;
}

static void ad7175_worker(FAR void *arg)
{
  FAR struct ad7175_dev_s *priv = (FAR void *)arg;
  uint32_t code;
  int32_t data;
  uint8_t status;
  uint8_t chan;

#ifdef CONFIG_AD7175_POLLING
  ad7175_lock(priv);
  ad7175_select(priv);
#else
  /* The interrupt masked DRDY but left the ADC selected.  The bus
   * reservation now belongs to this read, until we deselect below.
   */

  priv->irq_enable = false;
#endif

  code = ad7175_data_spi_read(priv);
  ad7175_deselect(priv);
  ad7175_unlock(priv);

  status = code & 0xff;
  chan = status & REG_STATUS_BIT_CHAN_MASK;

  data = code << 24; /* return the status code by default. */

  if (status & REG_STATUS_BIT_ERR_MASK)
    {
      /* ignore error and continue the sample... */

      ainfo("result error: 0x%08" PRIx32 "\n", code);
    }
  else if (chan == priv->curr_chan)
    {
      data = code >> 8;
    }
  else
    {
      awarn("channel expect:%d got:%d\n", priv->curr_chan, chan);
      priv->curr_chan = chan; /* this the actual channel converted. */
    }

  if (priv->cb != NULL)
    {
      /* Push data */

      priv->cb->au_receive(&priv->adc, priv->curr_chan, data);
    }

  priv->curr_chan = ad7175_get_next_chan(priv);

  if (!priv->continuous && priv->curr_chan == priv->first_chan)
    {
      /* Put ADC into standby mode. */

      ad7175_irq_enable(priv, false);

      ad7175_lock(priv);
      ad7175_adc_stop(priv);
      ad7175_unlock(priv);

      ainfo("conversion done.\n");
    }
  else
    {
#ifdef CONFIG_AD7175_POLLING
      clock_t delay;

      priv->ready_tick += priv->conv_ticks[priv->curr_chan];
      delay = priv->ready_tick - timestamp();
      if (delay <= 0)
        {
          delay = 1; /* Minimal delay. */
        }

      int ret = wd_start(&priv->wdtimer, delay, wdog_timer_cb,
                         (wdparm_t)priv);

      if (ret != OK)
        {
          aerr("timer start failed: %d\n", ret);
        }

#endif
      ad7175_irq_enable(priv, true);
    }
}

static int ad7175_adc_start(FAR struct ad7175_dev_s *priv, bool continuous)
{
  DEBUGASSERT(priv);
  bool multi_chan;
  int first_chan = -1;
  int last_chan = -1;

  for (int chan = 0; chan < AD7175_CHAN_COUNT; chan++)
    {
      if (priv->chancfg[chan].enable)
        {
          if (first_chan < 0)
            {
              first_chan = chan;
            }

          last_chan = chan;
          ainfo("chan[%d] enabled\n", chan);
        }
    }

  if (first_chan < 0)
    {
      aerr("No channel enabled.\n");
      return -EINVAL;
    }

  multi_chan = first_chan != last_chan;
  priv->first_chan = first_chan;
  priv->last_chan = last_chan;
  priv->curr_chan = first_chan;
  priv->multi_chan = multi_chan;
  priv->continuous = continuous;

#ifdef CONFIG_DEBUG_ANALOG_INFO
  ad7175_reg_dump(priv);
#endif

  ainfo("start conversion from channel: %d\n", priv->curr_chan);

  if (priv->continuous)
    {
      ainfo("continuous mode.\n");
      ad7175_adcmode_reg_write(priv, AD7175_ADCMODE_CONTINUOUS);
    }
  else
    {
      ainfo("single mode.\n");
      ad7175_adcmode_reg_write(priv, AD7175_ADCMODE_SINGLE);
    }

#ifdef CONFIG_AD7175_POLLING
  clock_t delay;
  int ret;

  priv->ready_tick = timestamp();

  for (int chan = 0; chan < AD7175_CHAN_COUNT; chan++)
    {
      if (priv->chancfg[chan].enable)
        {
          clock_t ticks = MSEC2TICK(ad7175_get_conv_time(priv, chan,
                                                       multi_chan));

          priv->conv_ticks[chan] = ticks > 0 ? ticks : 1;
        }
      else
        {
          priv->conv_ticks[chan] = 0;
        }
    }

  delay = priv->conv_ticks[priv->curr_chan];
  priv->ready_tick += delay;
  ret = wd_start(&priv->wdtimer, delay, wdog_timer_cb, (wdparm_t)priv);
  if (ret != OK)
    {
      aerr("timer start failed: %d\n", ret);
      return ret;
    }

#endif
  return OK;
}

static int ad7175_adc_stop(FAR struct ad7175_dev_s *priv)
{
  ad7175_adcmode_reg_write(priv, AD7175_ADCMODE_STANDBY);

#ifdef CONFIG_AD7175_POLLING
  wd_cancel(&priv->wdtimer);
#endif

  return OK;
}

#ifdef CONFIG_AD7175_POLLING

static void wdog_timer_cb(wdparm_t arg)
{
  FAR struct ad7175_dev_s *priv = (FAR void *)arg;

  if (priv->early_cb)
    {
      priv->early_cb(priv->curr_chan);
    }

  work_queue(HPWORK, &priv->worker, ad7175_worker, priv, 0);
}

#else

/****************************************************************************
 * Name: ad7175_irqhandler
 ****************************************************************************/

static int ad7175_irqhandler(int irq, FAR void *context, FAR void *arg)
{
  FAR struct ad7175_dev_s *priv = (FAR struct ad7175_dev_s *)arg;

  if (priv->early_cb)
    {
      priv->early_cb(priv->curr_chan);
    }

  /* DOUT also carries DRDY.  Mask its edges before clocking the data,
   * keeping the bus reserved for the worker.  A stop can still cancel
   * the queued read and release the bus via ad7175_quiesce().
   */

  priv->board->irqattach(NULL, priv);
  if (work_queue(HPWORK, &priv->worker, ad7175_worker, priv, 0) < 0)
    {
      ad7175_irq_enable(priv, false);
    }

  return OK;
}

/****************************************************************************
 * Name: ad7175_irq_enable
 *
 * Description:
 *   Configure IRQ pin (falling edge), only used when polling is disabled.
 *
 ****************************************************************************/

static inline int ad7175_irq_enable(FAR struct ad7175_dev_s *priv,
                                    bool enable)
{
  if (enable == priv->irq_enable)
    {
      return OK;
    }

  if (enable)
    {
      ad7175_lock(priv);
      ad7175_select(priv);
    }
  else
    {
      ad7175_deselect(priv);
      ad7175_unlock(priv);
    }

  priv->irq_enable = enable;
  if (priv->board && priv->board->irqattach)
    {
      return priv->board->irqattach(enable ? ad7175_irqhandler : NULL, priv);
    }

  return ERROR;
}

#endif

static void ad7175_quiesce(FAR struct ad7175_dev_s *priv)
{
  irqstate_t flags = enter_critical_section();

#ifdef CONFIG_AD7175_POLLING
  wd_cancel(&priv->wdtimer);
#else
  ad7175_irq_enable(priv, false);
#endif
  work_cancel(HPWORK, &priv->worker);
  leave_critical_section(flags);
}

static int ad7175_calibration(FAR struct ad7175_dev_s *priv,
                              FAR struct ad7175_cal_s *cal)
{
  DEBUGASSERT(priv != NULL && cal != NULL);

  uint32_t data;
  float conv_time;
  int chan = -1;

  /* Make sure only one channel is enabled as required by data sheet. */

  for (int i = 0; i < AD7175_CHAN_COUNT; i++)
    {
      if (priv->chancfg[i].enable)
        {
          if (chan < 0)
            {
              chan = i;
            }
          else
            {
              aerr("multiple channel enabled.\n");
              return -EINVAL;
            }
        }
    }

  ad7175_irq_enable(priv, false);

  ad7175_lock(priv);

  /* Start ADC and poll result. */

  ad7175_adcmode_reg_write(priv,
                           AD7175_ADCMODE_INTERNAL_OFFSETCAL + cal->type);

  conv_time = ad7175_get_conv_time(priv, chan, false);

  usleep((useconds_t)(conv_time * 1000));

  do
    {
      usleep(10);
      data = ad7175_reg_read(priv, REG_STATUS);
    }
  while (data & REG_STATUS_BIT_NOT_RDY);

  if (cal->type == AD7175_CAL_TYPE_SYS_GAIN)
    {
      data = ad7175_reg_read(priv, REG_GAIN0 + chan);
      priv->chancfg[chan].gain = data;
      ainfo("gain: 0x%" PRIx32 "\n", data);
    }
  else
    {
      data = ad7175_reg_read(priv, REG_OFFSET0 + chan);
      priv->chancfg[chan].offset = data;
      ainfo("offset: 0x%" PRIx32 "\n", data);
    }

  ad7175_unlock(priv);

  cal->result = data;
  return OK;
}

/****************************************************************************
 * Name: adc_bind
 *
 * Description:
 *   Bind the upper-half driver callbacks to the lower-half implementation.
 *   This must be called early in order to receive ADC event notifications.
 *
 ****************************************************************************/

static int adc_bind(FAR struct adc_dev_s *dev,
                    FAR const struct adc_callback_s *callback)
{
  FAR struct ad7175_dev_s *priv = (FAR struct ad7175_dev_s *)dev->ad_priv;

  DEBUGASSERT(priv != NULL);
  priv->cb = callback;
  return OK;
}

/****************************************************************************
 * Name: adc_reset
 *
 * Description:
 *   Reset the ADC device.  Called early to initialize the hardware. This
 *   is called, before ao_setup() and on error conditions.
 *
 ****************************************************************************/

static void adc_reset(FAR struct adc_dev_s *dev)
{
  DEBUGASSERT(dev);

  FAR struct ad7175_dev_s *priv = (FAR struct ad7175_dev_s *)dev->ad_priv;

  ad7175_software_reset(priv);

  /* Use default setup, note adcmode updates when adc starts */

  ad7175_adcmode_clock_sel(priv, CLOCK_SEL_DEFAULT);

#ifdef CONFIG_AD7175_EXTERNAL_REF
  ad7175_adcmode_ref_enable(priv, false);
#else
  ad7175_adcmode_ref_enable(priv, true);
#endif

  ad7175_adcmode_reg_write(priv, AD7175_ADCMODE_STANDBY);

  /* Enable the status byte in data */

  ad7175_ifmode_reg_write(priv, REG_IFMODE_BIT_DATA_STAT);

  for (int i = 0; i < AD7175_CHAN_COUNT; i++)
    {
      struct ad7175_chancfg_s *chancfg = &priv->chancfg[i];

      chancfg->enable = i == 0; /* enable first chan by default. */
      chancfg->chan = i + AD7175_CHAN0;
      chancfg->input_p = AD7175_INPUT_AIN0;
      chancfg->input_n = AD7175_INPUT_AIN1;
      chancfg->filter = FILTER_DEFAULT_VALUE;
      chancfg->setup = SETUP_DEFAULT_VALUE;

      /* read gain and offset calibration value. */

      chancfg->gain = ad7175_reg_read(priv, REG_GAIN0 + i);
      chancfg->offset = ad7175_reg_read(priv, REG_OFFSET0 + i);

      ainfo("chan[%d], gain: 0x%08" PRIx32 ", offset: 0x%08" PRIx32 "\n",
            i, chancfg->gain, chancfg->offset);

      ad7175_channel_reg_write(priv, chancfg);
    }

  ad7175_unlock(priv);
}

/****************************************************************************
 * Name: adc_setup
 *
 * Description:
 *   Configure the ADC. This method is called the first time that the ADC
 *   device is opened.  This will occur when the port is first opened.
 *   This setup includes configuring and attaching ADC interrupts. Interrupts
 *   are all disabled upon return.
 *
 ****************************************************************************/

static int adc_setup(FAR struct adc_dev_s *dev)
{
  FAR struct ad7175_dev_s *priv = (FAR struct ad7175_dev_s *)dev->ad_priv;

  ainfo("setup.\n");

  ad7175_irq_enable(priv, false);

  ad7175_lock(priv);

  ad7175_adcmode_reg_write(priv, AD7175_ADCMODE_STANDBY);

  /* Default to single conversion mode */

  priv->continuous = false;

#ifndef CONFIG_AD7175_NO_STARTUP_CONV
  ad7175_adc_start(priv, false);

  ad7175_unlock(priv);

  ad7175_irq_enable(priv, true);
#else
  ad7175_unlock(priv);
#endif

  return OK;
}

/****************************************************************************
 * Name: adc_shutdown
 *
 * Description:
 *   Disable the ADC.  This method is called when the ADC device is closed.
 *   This method reverses the operation the setup method.
 *
 ****************************************************************************/

static void adc_shutdown(FAR struct adc_dev_s *dev)
{
  FAR struct ad7175_dev_s *priv = (FAR struct ad7175_dev_s *)dev->ad_priv;

  ainfo("shutdown.\n");

  ad7175_irq_enable(priv, false);

  ad7175_lock(priv);

  /**
   * Put ad7175 to shutdown mode will loose all register info and only
   * reset sequence could restore from power down mode. Use standby mode
   * for now.
   */

  ad7175_adcmode_reg_write(priv, AD7175_ADCMODE_STANDBY);

  ad7175_unlock(priv);
}

/****************************************************************************
 * Name: adc_rxint
 *
 * Description:
 *   Call to enable or disable RX interrupts
 *
 ****************************************************************************/

static void adc_rxint(FAR struct adc_dev_s *dev, bool enable)
{
  /* Interrupt is only enabled when ADC starts. */
}

/****************************************************************************
 * Name: adc_ioctl
 *
 * Description:
 *   All ioctl calls will be routed through this method
 *
 ****************************************************************************/

static int adc_ioctl(FAR struct adc_dev_s *dev, int cmd, unsigned long arg)
{
  FAR struct ad7175_dev_s *priv = (FAR struct ad7175_dev_s *)dev->ad_priv;

  ainfo("cmd: 0x%x, arg: 0x%lx\n", cmd, arg);

  switch (cmd)
    {
      case ANIOC_TRIGGER:
        {
          /* Start ADC to sample enabled channel, stop after done */

#ifndef CONFIG_AD7175_POLLING
          if (priv->irq_enable)
            {
              return 0;
            }
#endif

          if (!priv->continuous)
            {
              ad7175_lock(priv);
              ad7175_adcmode_reg_write(priv, AD7175_ADCMODE_SINGLE);
              ad7175_unlock(priv);
            }

          /* Enable IRQ requires SPI locked the whole time. */

          ad7175_irq_enable(priv, true);
          break;
        }

      case ANIOC_AD7175_CHAN_CONFIG:
        {
          FAR struct ad7175_chancfg_s *chancfg;

          chancfg = (FAR struct ad7175_chancfg_s *)arg;

          DEBUGASSERT(chancfg != NULL);

          if (chancfg->chan >= AD7175_CHAN_COUNT)
            {
              aerr("invalid channel: %d\n", chancfg->chan);
              return -EINVAL;
            }

          ad7175_quiesce(priv);

          /* Copy configuration to shadow register. */

          priv->chancfg[chancfg->chan] = *chancfg;

          ad7175_lock(priv);
          int ret = ad7175_channel_reg_write(priv, chancfg);

          ad7175_unlock(priv);

          return ret;
        }

      case ANIOC_AD7175_GET_CONFIG:
        {
          FAR struct ad7175_chancfg_s *chancfg;

          chancfg = (FAR struct ad7175_chancfg_s *)arg;

          DEBUGASSERT(chancfg != NULL);

          if (chancfg->chan > AD7175_CHAN_COUNT)
            {
              aerr("invalid channel: %d\n", chancfg->chan);
              return -EINVAL;
            }

          /* Copy shadow register out */

          *chancfg = priv->chancfg[chancfg->chan];
          break;
        }

      case ANIOC_AD7175_START:
        {
          int ret;
#ifndef CONFIG_AD7175_POLLING
          irqstate_t flags;
#endif

          ad7175_quiesce(priv);

          ad7175_lock(priv);
#ifndef CONFIG_AD7175_POLLING
          /* Do not allow a reschedule between restarting the conversion
           * and arming DRDY. The worker releases the SPI lock.
           */

          flags = enter_critical_section();
#endif
          ret = ad7175_adc_start(priv, arg);
#ifndef CONFIG_AD7175_POLLING
          if (ret == OK && priv->board && priv->board->irqattach)
            {
              ad7175_select(priv);
              ret = priv->board->irqattach(ad7175_irqhandler, priv);
              if (ret == OK)
                {
                  priv->irq_enable = true;
                }
              else
                {
                  ad7175_deselect(priv);
                }
            }

          if (!priv->irq_enable)
            {
              ad7175_unlock(priv);
            }

          leave_critical_section(flags);
#else
          ad7175_unlock(priv);
#endif
          return ret;
        }

      case ANIOC_AD7175_STOP:
        {
          ad7175_quiesce(priv);
          ad7175_lock(priv);
          ad7175_adc_stop(priv);
          ad7175_unlock(priv);
          break;
        }

      case ANIOC_AD7175_CONFIG:
        {
          FAR ad7175_config_t *cfg = (FAR ad7175_config_t *)arg;

          DEBUGASSERT(cfg != NULL);

          /* Stage ADCMODE bits. START applies them after the caller has
           * finished updating the channel registers and analog front end.
           */

          ad7175_quiesce(priv);

          priv->adcmode = 0;
          priv->adcmode |= cfg->ref_en ? REG_ADCMODE_BIT_REF_EN : 0;
          priv->adcmode |= cfg->hide_delay ? REG_ADCMODE_BIT_HIDEDELAY : 0;
          priv->adcmode |= cfg->single_cycle ? REG_ADCMODE_SING_CYC : 0;
          priv->adcmode |= REG_ADCMODE_BIT_DELAY(cfg->delay);
          priv->adcmode |= REG_ADCMODE_BIT_CLKSEL(cfg->clock_sel);

          priv->early_cb = cfg->early_cb;
          break;
        }

      case ANIOC_AD7175_CALIBRATION:
        {
          FAR struct ad7175_cal_s *cal = (FAR struct ad7175_cal_s *)arg;

          DEBUGASSERT(cal != NULL);

          if (cal->type > AD7175_CAL_TYPE_SYS_GAIN || cal->type == 1)
            {
              aerr("invalid cal type: %d\n", cal->type);
              return -EINVAL;
            }

#ifdef CONFIG_DEBUG_ANALOG_INFO
          static const char *cal_types[] =
            {
              "INTOffset",
              "Unknown",
              "SYSOffset",
              "SYSGain",
            };

          ainfo("do %s calibration\n", cal_types[cal->type]);
#endif
          return ad7175_calibration(priv, cal);
        }

      default:
        {
          break;
        }
    }

  return OK;
}

/****************************************************************************
 * Public Functions
 ****************************************************************************/

int ad7175_register(FAR const char *devpath, FAR struct spi_dev_s *spi,
                    FAR struct ad7175_board_s *cfg, unsigned int devno)
{
  int ret;
  FAR struct ad7175_dev_s *priv;

  if (spi == NULL)
    {
      return ERROR;
    }

  priv = kmm_zalloc(sizeof(*priv));
  if (!priv)
    {
      aerr("Failed to allocate instance: %d.\n", -ENOMEM);
      return -ENOMEM;
    }

  priv->devno = devno;
  priv->spi = spi;

#ifndef CONFIG_AD7175_POLLING
  priv->board = cfg;
#endif

  ad7175_lock(priv);

  ad7175_software_reset(priv);

  if (ad7175_check_id(priv) == false)
    {
      ad7175_unlock(priv);
      kmm_free(priv);
      return ERROR;
    }

  ad7175_unlock(priv);

  priv->adc.ad_ops = &g_adcops;
  priv->adc.ad_priv = priv;

  ret = adc_register(devpath, &priv->adc);
  if (ret < 0)
    {
      aerr("ERROR: Failed to register adc driver: %d\n", ret);
      kmm_free(priv);
    }

  return OK;
}

#endif /* CONFIG_ADC_AD7175 */
