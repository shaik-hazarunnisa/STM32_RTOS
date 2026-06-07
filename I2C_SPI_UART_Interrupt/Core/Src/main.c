#include "FreeRTOS.h"
#include<stdio.h>
#include<string.h>
#include<stdint.h>
#include "semphr.h"
#include "task.h"
#include "main.h"
#include "cmsis_os.h"


I2C_HandleTypeDef hi2c2;

SPI_HandleTypeDef hspi2;

UART_HandleTypeDef huart2;



osThreadId defaultTaskHandle;

uint8_t data[8];
uint8_t buffer1[30];
//char readLux[30];
char buffer2[30];
char buffer3[30];
int INT_FLAG = 0;

#define W25Q_WRITE_ENABLE      0x06
#define W25Q_WRITE_DISABLE     0x04
#define W25Q_READ_STATUS       0x05
#define W25Q_PAGE_PROGRAM      0x02
#define W25Q_READ_DATA         0x03
#define W25Q_SECTOR_ERASE      0x20
#define W25Q_CHIP_ERASE        0xC7
#define W25Q_JEDEC_ID          0x9F

/* CS Pin */
#define W25Q_CS_PORT      GPIOA
#define W25Q_CS_PIN       GPIO_PIN_4

#define  FLASH_CS_LOW() \
HAL_GPIO_WritePin(W25Q_CS_PORT, \
                  W25Q_CS_PIN, \
                  GPIO_PIN_RESET)

#define  FLASH_CS_HIGH() \
HAL_GPIO_WritePin(W25Q_CS_PORT, \
                  W25Q_CS_PIN, \
                  GPIO_PIN_SET)

#define OPT3001_ADDR         (0x47 << 1)

#define OPT3001_RESULT_REG       0x00
#define OPT3001_CONFIG_REG       0x01
#define OPT3001_LOWLIMIT_REG     0x02
#define OPT3001_HIGHLIMIT_REG    0x03
#define OPT3001_MANFID_REG       0x7E
#define OPT3001_DEVICEID_REG     0x7F
#define OPT3001_CONFIG_CONTINUOUS    0xC410
#define OPT3001_CONFIG_SINGLE        0xCC10
#define OPT3001_CONFIG_SHUTDOWN      0x0000
SemaphoreHandle_t  xMutex;
SemaphoreHandle_t xBinarySemaphore;
SemaphoreHandle_t xCountingSemaphore;

void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_USART2_UART_Init(void);
static void MX_I2C2_Init(void);
static void MX_SPI2_Init(void);
void StartDefaultTask(void const * argument);

void SensorRead(void *params);
void FlashWrite(void *params);
//void FlashRead(void *params);


void print(char *msg)
{
    HAL_UART_Transmit(
        &huart2,(uint8_t *)msg,strlen(msg), HAL_MAX_DELAY);
}

void OPT3001_Init(void)
{
    uint8_t config[2];

    config[0] = (OPT3001_CONFIG_CONTINUOUS >> 8) & 0xFF;
    config[1] = OPT3001_CONFIG_CONTINUOUS & 0xFF;

    HAL_I2C_Mem_Write(&hi2c2,
                      OPT3001_ADDR,
                      OPT3001_CONFIG_REG,
                      I2C_MEMADD_SIZE_8BIT,
                      config,
                      2,
                      HAL_MAX_DELAY);
}
float OPT3001_ReadLux(void)
{
    uint8_t data[2];
    uint16_t raw;
    uint16_t exponent;
    uint16_t mantissa;
    float lux;

    HAL_I2C_Mem_Read(&hi2c2,
                     OPT3001_ADDR,
                     OPT3001_RESULT_REG,
                     I2C_MEMADD_SIZE_8BIT,
                     data,
                     2,
                     HAL_MAX_DELAY);

    raw = (data[0] << 8) | data[1];

    exponent = (raw >> 12) & 0x0F;
    mantissa = raw & 0x0FFF;

    lux = (0.01 * (1 << exponent)) * mantissa;
  //  sprintf((char *)buffer1,"Raw = %u",lux);
 //   print((char *)buffer1);

    return lux;
}

void W25Q_Init(void)
{
    FLASH_CS_HIGH();
}
void W25Q_WriteEnable(void)
{
    uint8_t cmd = W25Q_WRITE_ENABLE;

    FLASH_CS_LOW();

    HAL_SPI_Transmit(&hspi2, &cmd, 1, HAL_MAX_DELAY);

    FLASH_CS_HIGH();
}

uint8_t W25Q_ReadStatus(void)
{
    uint8_t cmd = W25Q_READ_STATUS;
    uint8_t status;

    FLASH_CS_LOW();

    HAL_SPI_Transmit(&hspi2, &cmd, 1, HAL_MAX_DELAY);

    HAL_SPI_Receive(&hspi2, &status, 1, HAL_MAX_DELAY);

    FLASH_CS_HIGH();

    return status;
}

void W25Q_WaitBusy(SPI_HandleTypeDef *hspi)
{
	while(W25Q_ReadStatus() & 0x01);
}

void W25Q_ReadID(SPI_HandleTypeDef *hspi,
                 uint8_t *id)
{
    uint8_t cmd = W25Q_JEDEC_ID ;

    FLASH_CS_LOW();

    HAL_SPI_Transmit(hspi,
                     &cmd,
                     1,
                     HAL_MAX_DELAY);

    HAL_SPI_Receive(hspi,
                    id,
                    3,
                    HAL_MAX_DELAY);

    FLASH_CS_HIGH();
}

void W25Q_Read(uint32_t addr, uint8_t *buffer, uint16_t len)
{
    uint8_t cmd[4];

    cmd[0] = W25Q_READ_DATA;
    cmd[1] = (addr >> 16) & 0xFF;
    cmd[2] = (addr >> 8) & 0xFF;
    cmd[3] = addr & 0xFF;

    FLASH_CS_LOW();

    HAL_SPI_Transmit(&hspi2, cmd, 4, HAL_MAX_DELAY);

    HAL_SPI_Receive(&hspi2, buffer, len, HAL_MAX_DELAY);

    FLASH_CS_HIGH();
}

void W25Q_Write(uint32_t addr, uint8_t *data, uint16_t len)
{
    uint8_t cmd[4];

    W25Q_WriteEnable();

    cmd[0] = W25Q_PAGE_PROGRAM;
    cmd[1] = (addr >> 16) & 0xFF;
    cmd[2] = (addr >> 8) & 0xFF;
    cmd[3] = addr & 0xFF;

    FLASH_CS_LOW();

    HAL_SPI_Transmit(&hspi2, cmd, 4, HAL_MAX_DELAY);

    HAL_SPI_Transmit(&hspi2, data, len, HAL_MAX_DELAY);

    FLASH_CS_HIGH();

    while(W25Q_ReadStatus() & 0x01);
}
void W25Q_EraseSector(uint32_t addr)
{
    uint8_t cmd[4];

    W25Q_WriteEnable();

    cmd[0] = W25Q_SECTOR_ERASE;
    cmd[1] = (addr >> 16) & 0xFF;
    cmd[2] = (addr >> 8) & 0xFF;
    cmd[3] = addr & 0xFF;

    FLASH_CS_LOW();

    HAL_SPI_Transmit(&hspi2, cmd, 4, HAL_MAX_DELAY);

    FLASH_CS_HIGH();

    while(W25Q_ReadStatus() & 0x01);
}

uint32_t lux;
float readLux;
int main(void)
{


  HAL_Init();


  SystemClock_Config();


  MX_GPIO_Init();
  MX_USART2_UART_Init();
  MX_I2C2_Init();
  MX_SPI2_Init();
  if(HAL_I2C_IsDeviceReady(&hi2c2,
                           OPT3001_ADDR,
                           5,
                           1000) == HAL_OK)
  {
      print("OPT3001 FOUND\r\n");
  }
  else
  {
      print("OPT3001 NOT FOUND\r\n");
  }
  OPT3001_Init();
  W25Q_Init();
  W25Q_EraseSector(0);
//  osThreadDef(defaultTask, StartDefaultTask, osPriorityNormal, 0, 128);
//  defaultTaskHandle = osThreadCreate(osThread(defaultTask), NULL);


 // osKernelStart();

  xCountingSemaphore = xSemaphoreCreateCounting(3, 0 );
  xMutex = xSemaphoreCreateMutex();
  xBinarySemaphore = xSemaphoreCreateBinary();
 xTaskCreate(SensorRead,"Light",300,NULL,2,NULL);
 xTaskCreate(FlashWrite,"Write",300,NULL,1,NULL);
 // xTaskCreate(FlashRead,"Read",250,NULL,1,NULL);

  vTaskStartScheduler();

  while (1)
  {

  }
  //HAL_I2C_MspInit()

}
void SensorRead(void *params)
{
    while(1)
    {
    	 xSemaphoreTake(xMutex, portMAX_DELAY);
         readLux = OPT3001_ReadLux();
    	lux = (uint32_t)readLux;

    	sprintf(buffer1,
    	        "Lux = %lu\r\n",
    	        lux);

        print((char *)buffer1);
        xSemaphoreGive(xMutex);

     //   xSemaphoreGive(xCountingSemaphore);

        vTaskDelay(pdMS_TO_TICKS(600));
    }
}

void FlashWrite(void *params)
{
    while(1)
    {
        uint8_t msg[50];

        if(xSemaphoreTake(xBinarySemaphore,
                          portMAX_DELAY) == pdTRUE)
        {
            sprintf((char *)msg,"Stored Lux = %lu\r\n",lux);
            W25Q_EraseSector(0);

            W25Q_Write(0,
                       msg,
                       strlen((char *)msg));

            print("Write in flash\r\n");

            memset(buffer2,0,sizeof(buffer2));
            for(volatile int i=0;i<1000000;i++);

            W25Q_Read(0,
                      (uint8_t *)buffer2,
                      strlen((char *)msg));

            print((char *)buffer2);
        }

        vTaskDelay(pdMS_TO_TICKS(500));
    }
}
/*
void FlashRead(void *params)
{
	while(1)
	{
		xSemaphoreTake(xMutex,portMAX_DELAY);
		W25Q_Read(&hspi2,0,buffer1,4);
		print("Stored Temp is - ");
		HAL_UART_Transmit(&huart2, (uint8_t *)buffer1,4,1000);
		for(volatile int i=0; i<100000; i++);
		xSemaphoreGive(xMutex);
		vTaskDelay(pdMS_TO_TICKS(200));
	}

}*/

void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};


  if (HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE1) != HAL_OK)
  {
    Error_Handler();
  }


  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = 1;
  RCC_OscInitStruct.PLL.PLLN = 10;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV7;
  RCC_OscInitStruct.PLL.PLLQ = RCC_PLLQ_DIV2;
  RCC_OscInitStruct.PLL.PLLR = RCC_PLLR_DIV2;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }


  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_4) != HAL_OK)
  {
    Error_Handler();
  }
}


static void MX_I2C2_Init(void)
{


  hi2c2.Instance = I2C2;
  hi2c2.Init.Timing = 0x10D19CE4;
  hi2c2.Init.OwnAddress1 = 0;
  hi2c2.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c2.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
  hi2c2.Init.OwnAddress2 = 0;
  hi2c2.Init.OwnAddress2Masks = I2C_OA2_NOMASK;
  hi2c2.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  hi2c2.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  if (HAL_I2C_Init(&hi2c2) != HAL_OK)
  {
    Error_Handler();
  }


  if (HAL_I2CEx_ConfigAnalogFilter(&hi2c2, I2C_ANALOGFILTER_ENABLE) != HAL_OK)
  {
    Error_Handler();
  }

  if (HAL_I2CEx_ConfigDigitalFilter(&hi2c2, 0) != HAL_OK)
  {
    Error_Handler();
  }


}


static void MX_SPI2_Init(void)
{


  hspi2.Instance = SPI2;
  hspi2.Init.Mode = SPI_MODE_MASTER;
  hspi2.Init.Direction = SPI_DIRECTION_2LINES;
  hspi2.Init.DataSize = SPI_DATASIZE_8BIT;
  hspi2.Init.CLKPolarity = SPI_POLARITY_LOW;
  hspi2.Init.CLKPhase = SPI_PHASE_1EDGE;
  hspi2.Init.NSS = SPI_NSS_SOFT;
  hspi2.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_2;
  hspi2.Init.FirstBit = SPI_FIRSTBIT_MSB;
  hspi2.Init.TIMode = SPI_TIMODE_DISABLE;
  hspi2.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  hspi2.Init.CRCPolynomial = 7;
  hspi2.Init.CRCLength = SPI_CRC_LENGTH_DATASIZE;
  hspi2.Init.NSSPMode = SPI_NSS_PULSE_ENABLE;
  if (HAL_SPI_Init(&hspi2) != HAL_OK)
  {
    Error_Handler();
  }


}


static void MX_USART2_UART_Init(void)
{


  huart2.Instance = USART2;
  huart2.Init.BaudRate = 115200;
  huart2.Init.WordLength = UART_WORDLENGTH_8B;
  huart2.Init.StopBits = UART_STOPBITS_1;
  huart2.Init.Parity = UART_PARITY_NONE;
  huart2.Init.Mode = UART_MODE_TX_RX;
  huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart2.Init.OverSampling = UART_OVERSAMPLING_16;
  huart2.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE;
  huart2.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;
  if (HAL_UART_Init(&huart2) != HAL_OK)
  {
    Error_Handler();
  }


}


static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};

  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();


  HAL_GPIO_WritePin(LD2_GPIO_Port, LD2_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin : B1_Pin */
  GPIO_InitStruct.Pin = B1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_FALLING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(B1_GPIO_Port, &GPIO_InitStruct);

  HAL_NVIC_SetPriority(EXTI15_10_IRQn, 5, 0);

  HAL_NVIC_EnableIRQ(EXTI15_10_IRQn);

  /*Configure GPIO pin : LD2_Pin */
  GPIO_InitStruct.Pin = LD2_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(LD2_GPIO_Port, &GPIO_InitStruct);

 // GPIO_InitTypeDef GPIO_InitStruct = {0};

  /* GPIOB clock */
 // __HAL_RCC_GPIOB_CLK_ENABLE();

  /* I2C2 GPIO Configuration
     PB10 ------> I2C2_SCL
     PB11 ------> I2C2_SDA


  GPIO_InitStruct.Pin = GPIO_PIN_10 | GPIO_PIN_11;
  GPIO_InitStruct.Mode = GPIO_MODE_AF_OD;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  GPIO_InitStruct.Alternate = GPIO_AF4_I2C2;

  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  GPIO_InitStruct.Pin = GPIO_PIN_13;
  GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  GPIO_InitStruct.Alternate = GPIO_AF5_SPI2;

  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);*/

  /* MISO + MOSI
  GPIO_InitStruct.Pin = GPIO_PIN_2 | GPIO_PIN_3;
  GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  GPIO_InitStruct.Alternate = GPIO_AF5_SPI2;

  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);*/

  GPIO_InitStruct.Pin = GPIO_PIN_4;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;

  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /* CS HIGH initially */
  HAL_GPIO_WritePin(GPIOA,
                    GPIO_PIN_4,
                    GPIO_PIN_SET);

}

void EXTI15_10_IRQHandler(void)
{
    HAL_GPIO_EXTI_IRQHandler(B1_Pin);
}

void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;

    if(GPIO_Pin == B1_Pin)
    {
        xSemaphoreGiveFromISR(
                xBinarySemaphore,
                &xHigherPriorityTaskWoken);

        portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
    }
}

void StartDefaultTask(void const * argument)
{
  /* USER CODE BEGIN 5 */
  /* Infinite loop */
  for(;;)
  {
    osDelay(1);
  }
  /* USER CODE END 5 */
}



void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
