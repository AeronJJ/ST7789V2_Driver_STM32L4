#include "ST7789V2_Driver.h"

static void gpio_enable_clock(GPIO_TypeDef* port);
static void gpio_set_mode(GPIO_Pin_t pin, uint32_t mode);
static void gpio_set_otype(GPIO_Pin_t pin, uint32_t type);
static void gpio_set_ospeed(GPIO_Pin_t pin, uint32_t speed);
static void gpio_set_pupd(GPIO_Pin_t pin, uint32_t mode);
static void gpio_set_af(GPIO_Pin_t pin, uint32_t af);

void delay_ms_approx(uint16_t ms) {
  // Crude ms delay function, use hal for more accurate timing functions
  for (int i = 0; i < 5714*ms; i++) {
    __asm("nop"); // do nothing in a way that stops the compiler optimising out the loop
  }
}

void gpio_write(GPIO_Pin_t gpio, uint8_t val) {
  gpio.port->BSRR = gpio.pin << (val ? GPIO_SET_LSB : GPIO_RESET_LSB);
}

void ST7789V2_Init(ST7789V2_cfg_t* cfg) {
  gpio_init(cfg);
  spi_init(cfg);
  dma_init(cfg);

  cfg->setup_done = 1;
  ST7789V2_Reset(cfg);

  ST7789V2_BL_On(cfg);

  ST7789V2_Send_Command(cfg, ST7789_SLPOUT);

  // Wait for sleep out to propagate
  delay_ms_approx(50);

  ST7789V2_Send_Command(cfg, ST7789_COLMOD);
  ST7789V2_Send_Data(cfg, 0x55);

  delay_ms_approx(10);

  ST7789V2_Send_Command(cfg, ST7789_MADCTL);
  ST7789V2_Send_Data(cfg, 0x00);

  ST7789V2_Send_Command(cfg, ST7789_INVON);
  delay_ms_approx(10);

  ST7789V2_Send_Command(cfg, ST7789_NORON);
  delay_ms_approx(10);

  ST7789V2_Set_Address_Window(cfg, 0, 20, 239, 299); 

  ST7789V2_Send_Command(cfg, 0x29);
  delay_ms_approx(10);
}

void ST7789V2_Reset(ST7789V2_cfg_t* cfg) {
  if (cfg->setup_done) {    
    // Set reset low and wait
    gpio_write(cfg->RST, 0);
    delay_ms_approx(50);

    // Set reset high
    gpio_write(cfg->RST, 1);

    // Software reset
    ST7789V2_Send_Command(cfg, ST7789_SWRESET);

    // Wait 120ms after resetting before sleep out
    delay_ms_approx(150);  
  }
}

void ST7789V2_Send_Command(ST7789V2_cfg_t* cfg, uint8_t command) {
  if (cfg->setup_done) {    
    // Deassert CS
    gpio_write(cfg->CS, 1);

    // Set DC 0
    gpio_write(cfg->DC, 0);

    // Send command
    spi_transmit_byte(cfg, command);
  }
}

void ST7789V2_Send_Data(ST7789V2_cfg_t* cfg, uint8_t data) {
  if (cfg->setup_done) {
    // Set DC 1
    gpio_write(cfg->DC, 1);

    // Send command
    spi_transmit_byte(cfg, data);
  }
}

void ST7789V2_Send_Data_Block(ST7789V2_cfg_t* cfg, uint8_t* data, uint32_t length) {
  if (cfg->setup_done) {
    // CS control is done in dma transmit function

    // Set DC 1
    gpio_write(cfg->DC, 1);

    // Wait for any previous transmissions to finish
    while(cfg->spi->SR & SPI_SR_BSY) {
      ;
    }

    // Send data
    spi_transmit_dma_8bit(cfg, data, length);
  }
}

void ST7789V2_Set_Address_Window(ST7789V2_cfg_t* cfg, uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
  while (cfg->spi->SR & SPI_SR_BSY);
  ST7789V2_Send_Command(cfg, ST7789_CASET);
  ST7789V2_Send_Data(cfg, x0 >> 8);
  ST7789V2_Send_Data(cfg, x0 & 0xFF);
  ST7789V2_Send_Data(cfg, x1 >> 8);
  ST7789V2_Send_Data(cfg, x1 & 0xFF);

  ST7789V2_Send_Command(cfg, ST7789_RASET);
  ST7789V2_Send_Data(cfg, y0 >> 8);
  ST7789V2_Send_Data(cfg, y0 & 0xFF);
  ST7789V2_Send_Data(cfg, y1 >> 8);
  ST7789V2_Send_Data(cfg, y1 & 0xFF);
}

void ST7789V2_Clear_RAM(ST7789V2_cfg_t* cfg);

void ST7789V2_BL_On(ST7789V2_cfg_t* cfg) {
  gpio_write(cfg->BL, 1);
}

void ST7789V2_BL_Off(ST7789V2_cfg_t* cfg) {
  gpio_write(cfg->BL, 0);
}

void ST7789V2_Fill(ST7789V2_cfg_t* cfg, uint16_t* colour, uint32_t len) {
  ST7789V2_Send_Command(cfg, ST7789_RAMWR);
  if (len & 0xFFFF0000) {
    spi_transmit_dma_16bit_noinc(cfg, colour, 65535);
    while (cfg->spi->SR & SPI_SR_BSY);
    spi_transmit_dma_16bit_noinc(cfg, colour, len - 65535);
  }
  else {
    spi_transmit_dma_16bit_noinc(cfg, colour, len);
  }
}

void gpio_init(ST7789V2_cfg_t *cfg) {
  // Enable clocks for all pins (technically MOSI, CS, and SCLK are all on same port so separate enables are redundant)
  gpio_enable_clock(cfg->RST.port);
  gpio_enable_clock(cfg->BL.port);
  gpio_enable_clock(cfg->DC.port);
  gpio_enable_clock(cfg->CS.port);
  gpio_enable_clock(cfg->MOSI.port);
  gpio_enable_clock(cfg->SCLK.port);

  // Set RST, BL, DC, CS to output
  gpio_set_mode(cfg->RST, GPIO_MODER_OUTPUT);
  gpio_set_mode(cfg->BL,  GPIO_MODER_OUTPUT);
  gpio_set_mode(cfg->DC,  GPIO_MODER_OUTPUT);
  gpio_set_mode(cfg->CS,  GPIO_MODER_OUTPUT);

  // Set MOSI and SCLK to Alternate Function
  gpio_set_mode(cfg->MOSI, GPIO_MODER_AF);
  gpio_set_mode(cfg->SCLK, GPIO_MODER_AF);

  // Set all pins to push pull
  gpio_set_otype(cfg->RST,  GPIO_OTYPER_PP);
  gpio_set_otype(cfg->BL,   GPIO_OTYPER_PP);
  gpio_set_otype(cfg->DC,   GPIO_OTYPER_PP);
  gpio_set_otype(cfg->CS,   GPIO_OTYPER_PP);
  gpio_set_otype(cfg->MOSI, GPIO_OTYPER_PP);
  gpio_set_otype(cfg->SCLK, GPIO_OTYPER_PP);

  // Set MOSI, SCLK, CS to high speed
  gpio_set_ospeed(cfg->MOSI, GPIO_OSPEEDR_VHIGH);
  gpio_set_ospeed(cfg->SCLK, GPIO_OSPEEDR_VHIGH);
  gpio_set_ospeed(cfg->CS,   GPIO_OSPEEDR_VHIGH);

  // Set Pull Up on RST:
  gpio_set_pupd(cfg->RST, GPIO_PUPDR_PU);

  // Set alternate function multiplexer for SCK, MOSI
  if (cfg->spi == SPI3) { // SPI3 is 0x6
    gpio_set_af(cfg->MOSI, GPIO_AFR_SPI3);
    gpio_set_af(cfg->SCLK, GPIO_AFR_SPI3);
  }
  else { // SPI1 and SPI2 are 0x5
    gpio_set_af(cfg->MOSI, GPIO_AFR_SPI1_2);
    gpio_set_af(cfg->SCLK, GPIO_AFR_SPI1_2);
  }
}

static void gpio_enable_clock(GPIO_TypeDef* port) {
  // SPI can only be on ports A, B or C
  if (port == GPIOA) RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN;
  else if (port == GPIOB) RCC->AHB2ENR |= RCC_AHB2ENR_GPIOBEN;
  else if (port == GPIOC) RCC->AHB2ENR |= RCC_AHB2ENR_GPIOCEN;
}

static void gpio_set_mode(GPIO_Pin_t pin, uint32_t mode) {
  uint32_t shift = __builtin_ctz(pin.pin) * 2U; 
  uint32_t mask = 0x3U << shift; 

  pin.port->MODER = (pin.port->MODER & ~mask) | (mode << shift);
}

static void gpio_set_otype(GPIO_Pin_t pin, uint32_t type) {
  uint32_t shift = __builtin_ctz(pin.pin); 
  uint32_t mask = 0x1U << shift; 

  pin.port->OTYPER = (pin.port->OTYPER & ~mask) | (type << shift);
}

static void gpio_set_ospeed(GPIO_Pin_t pin, uint32_t speed) {
  uint32_t shift = __builtin_ctz(pin.pin) * 2U; 
  uint32_t mask = 0x3U << shift; 

  pin.port->OSPEEDR = (pin.port->OSPEEDR & ~mask) | (speed << shift);
}

static void gpio_set_pupd(GPIO_Pin_t pin, uint32_t mode) {
  uint32_t shift = __builtin_ctz(pin.pin) * 2U; 
  uint32_t mask = 0x3U << shift; 

  pin.port->PUPDR = (pin.port->PUPDR & ~mask) | (mode << shift);
}

static void gpio_set_af(GPIO_Pin_t pin, uint32_t af) {
  uint32_t shift = __builtin_ctz(pin.pin) * 4U; 

  if (shift > 31) {
    shift = shift - 32;
    uint32_t mask = 0xFU << shift; 
    pin.port->AFR[1] = (pin.port->AFR[1] & ~mask) | (af << shift);
  }
  else {
    uint32_t mask = 0xFU << shift; 
    pin.port->AFR[0] = (pin.port->AFR[0] & ~mask) | (af << shift);
  }
}

void spi_init(ST7789V2_cfg_t* cfg) {
  // Enable SPI clock
  if (cfg->spi == SPI1) {
    RCC->APB2ENR |= RCC_APB2ENR_SPI1EN;
  }
  else if (cfg->spi == SPI2) {
    RCC->APB1ENR1 |= RCC_APB1ENR1_SPI2EN;
  }
  else if (cfg->spi == SPI3) {
    RCC->APB1ENR1 |= RCC_APB1ENR1_SPI3EN;
  }
  
  // Disable SPI
  cfg->spi->CR1 &= ~SPI_CR1_SPE;

  // Set CR1
  cfg->spi->CR1 = SPI_CR1_BIDIMODE |
                  SPI_CR1_BIDIOE   |
                  SPI_CR1_SSM      |
                  SPI_CR1_SSI      |
                  SPI_CR1_MSTR;
                  // | SPI_CR1_BR_1;

  // Set CR2
  cfg->spi->CR2 = SPI_CR2_FRXTH    |
                  SPI_CR2_DS_0     |
                  SPI_CR2_DS_1     |
                  SPI_CR2_DS_2     |
                  SPI_CR2_NSSP;

  // Enable SPI
  cfg->spi->CR1 |= SPI_CR1_SPE;
}

void dma_init(ST7789V2_cfg_t* cfg) {
  // Enable DMA1 clock
  RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN;

  // Set DMA CCR
  cfg->dma.channel->CCR = DMA_CCR_PL_0 |
                          DMA_CCR_PL_1 |
                          DMA_CCR_MINC |
                          DMA_CCR_DIR;

  // Set DMA CSELR
  if (cfg->dma.channel == DMA1_Channel3) {
    DMA1_CSELR->CSELR |= 0x1 << DMA_CSELR_C3S_Pos;
  }
  else if (cfg->dma.channel == DMA1_Channel5) {
    DMA1_CSELR->CSELR |= 0x1 << DMA_CSELR_C5S_Pos;
  }
  else if (cfg->dma.channel == DMA2_Channel2) {
    DMA2_CSELR->CSELR |= 0x3 << DMA_CSELR_C2S_Pos;
  }
}

void spi_transmit_byte(ST7789V2_cfg_t* cfg, uint8_t data) {
  SPI_TypeDef* spi_inst = cfg->spi;

  // Wait for not busy
  while (spi_inst->SR & SPI_SR_BSY);
  
  // Check for 16 bit data or DMA enabled
  if (spi_inst->CR2 & (SPI_CR2_DS_3 | SPI_CR2_TXDMAEN)) {
    // Disable SPI and clear DS and DMA en
    spi_inst->CR1 &= ~SPI_CR1_SPE;
    spi_inst->CR2 &= ~(SPI_CR2_DS_Msk | SPI_CR2_TXDMAEN);

    // Set 8-bit mode
    spi_inst->CR2 |= SPI_CR2_DS_0 | SPI_CR2_DS_1 | SPI_CR2_DS_2;

    // Enable SPI
    spi_inst->CR1 |= SPI_CR1_SPE;
  }

  // Assert CS
  gpio_write(cfg->CS, 0);

  // Write data
  *((__IO uint8_t*)&spi_inst->DR) = data;

  // Wait for not busy
  while (spi_inst->SR & SPI_SR_BSY);

  // Deassert CS
  gpio_write(cfg->CS, 1);
}

void spi_transmit_dma_8bit(ST7789V2_cfg_t* cfg, uint8_t* data, uint16_t len) {  
  // Deassert CS
  gpio_write(cfg->CS, 1);
  
  // Set DC
  gpio_write(cfg->DC, 1);

  // Clear interrupts
  uint32_t isr = DMA1->ISR;
  DMA1->IFCR = isr;

  SPI_TypeDef* spi_inst = cfg->spi;

  // Disable SPI and clear data size
  spi_inst->CR1 &= ~SPI_CR1_SPE;  
  spi_inst->CR2 &= ~SPI_CR2_DS_Msk;

  // Set 8 bit data and enable DMA
  spi_inst->CR2 |= SPI_CR2_DS_0 | SPI_CR2_DS_1 | SPI_CR2_DS_2; // 8-bit data 
  spi_inst->CR2 |= SPI_CR2_TXDMAEN;

  // Clear DMA CCR
  cfg->dma.channel->CCR = 0;

  // Peripheral = SPI2 data register
  cfg->dma.channel->CPAR = (uint32_t)&cfg->spi->DR;
  // Memory = pixel buffer
  cfg->dma.channel->CMAR = (uint32_t)data; 
  // Size of data
  cfg->dma.channel->CNDTR = len; 

  // Set CCR register
  cfg->dma.channel->CCR = DMA_CCR_PL_0 |
                          DMA_CCR_PL_1 |
                          DMA_CCR_MINC |
                          DMA_CCR_DIR;
  
  // Enable SPI
  spi_inst->CR1 |= SPI_CR1_SPE;

  // Assert CS
  gpio_write(cfg->CS, 0);

  // Enable DMA channel (starts transfer)
  cfg->dma.channel->CCR |= DMA_CCR_EN;
}

void spi_transmit_dma_16bit(ST7789V2_cfg_t* cfg, uint16_t* data, uint16_t len) {
  // Deassert CS
  gpio_write(cfg->CS, 1);
  
  // Set DC
  gpio_write(cfg->DC, 1);

  // Clear interrupts
  uint32_t isr = DMA1->ISR;
  DMA1->IFCR = isr;

  SPI_TypeDef* spi_inst = cfg->spi;

  // Disable SPI and clear data size
  spi_inst->CR1 &= ~SPI_CR1_SPE;  
  spi_inst->CR2 &= ~SPI_CR2_DS_Msk;

  // Set 8 bit data and enable DMA
  spi_inst->CR2 |= SPI_CR2_DS_0 | SPI_CR2_DS_1 | SPI_CR2_DS_2 | SPI_CR2_DS_3; // 16-bit data 
  spi_inst->CR2 |= SPI_CR2_TXDMAEN;

  // Clear DMA CCR
  cfg->dma.channel->CCR = 0;

  // Peripheral = SPI2 data register
  cfg->dma.channel->CPAR = (uint32_t)&cfg->spi->DR;
  // Memory = pixel buffer
  cfg->dma.channel->CMAR = (uint32_t)data; 
  // Size of data
  cfg->dma.channel->CNDTR = len; 

  // Set CCR register
  cfg->dma.channel->CCR = DMA_CCR_PL_0    |
                          DMA_CCR_PL_1    |
                          DMA_CCR_MSIZE_0 |
                          DMA_CCR_PSIZE_0 |
                          DMA_CCR_MINC    |
                          DMA_CCR_DIR;
  
  // Enable SPI
  spi_inst->CR1 |= SPI_CR1_SPE;

  // Assert CS
  gpio_write(cfg->CS, 0);

  // Enable DMA channel (starts transfer)
  cfg->dma.channel->CCR |= DMA_CCR_EN;
}

void spi_transmit_dma_16bit_noinc(ST7789V2_cfg_t* cfg, uint16_t* data, uint16_t len) {
  // Deassert CS
  gpio_write(cfg->CS, 1);
  
  // Set DC
  gpio_write(cfg->DC, 1);

  // Clear interrupts
  uint32_t isr = DMA1->ISR;
  DMA1->IFCR = isr;

  SPI_TypeDef* spi_inst = cfg->spi;

  // Disable SPI and clear data size
  spi_inst->CR1 &= ~SPI_CR1_SPE;  
  spi_inst->CR2 &= ~SPI_CR2_DS_Msk;

  // Set 8 bit data and enable DMA
  spi_inst->CR2 |= SPI_CR2_DS_0 | SPI_CR2_DS_1 | SPI_CR2_DS_2 | SPI_CR2_DS_3; // 16-bit data 
  spi_inst->CR2 |= SPI_CR2_TXDMAEN;

  // Clear DMA CCR
  cfg->dma.channel->CCR = 0;

  // Peripheral = SPI2 data register
  cfg->dma.channel->CPAR = (uint32_t)&cfg->spi->DR;
  // Memory = pixel buffer
  cfg->dma.channel->CMAR = (uint32_t)data; 
  // Size of data
  cfg->dma.channel->CNDTR = len; 

  // Set CCR register
  cfg->dma.channel->CCR = DMA_CCR_PL_0    |
                          DMA_CCR_PL_1    |
                          DMA_CCR_MSIZE_0 |
                          DMA_CCR_PSIZE_0 |
                          DMA_CCR_DIR;
  
  // Enable SPI
  spi_inst->CR1 |= SPI_CR1_SPE;

  // Assert CS
  gpio_write(cfg->CS, 0);

  // Enable DMA channel (starts transfer)
  cfg->dma.channel->CCR |= DMA_CCR_EN;
}