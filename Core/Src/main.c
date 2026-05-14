/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Closed-loop encoder motor speed control, USART2 polling version
  ******************************************************************************
  */
/* USER CODE END Header */

#include "main.h"
#include "tim.h"
#include "usart.h"
#include "gpio.h"

/* USER CODE BEGIN Includes */
#include <stdio.h>
#include <stdint.h>
/* USER CODE END Includes */

/* USER CODE BEGIN PD */

#define ENCODER_CPR          1560.0f
#define SAMPLE_TIME          0.01f
#define PWM_MAX              999.0f

#define TARGET_RPM_LOW       500.0f
#define TARGET_RPM_HIGH      600.0f

#define KP_SPEED             1.5f
#define KI_SPEED             8.0f

#define ENCODER_DIR          1.0f

/* USER CODE END PD */

/* USER CODE BEGIN PV */

uint8_t uart_rx_byte = 0;

volatile float target_rpm = 0.0f;
volatile float actual_rpm = 0.0f;
volatile float speed_error = 0.0f;
volatile float speed_integral = 0.0f;
volatile float pwm_output = 0.0f;

volatile int32_t encoder_total = 0;
volatile int32_t encoder_delta = 0;

volatile uint8_t cmd_flag = 0;
volatile char current_cmd = '0';

volatile uint8_t rx_debug_flag = 0;
volatile uint8_t rx_debug_byte = 0;

volatile uint8_t closed_loop_enable = 1;

/* USER CODE END PV */

void SystemClock_Config(void);

/* USER CODE BEGIN PFP */
static void Motor_SetPWM(float pwm);
static void Process_Command(uint8_t ch);
/* USER CODE END PFP */

int main(void)
{
  HAL_Init();

  SystemClock_Config();

  MX_GPIO_Init();
  MX_TIM2_Init();
  MX_TIM3_Init();
  MX_TIM4_Init();
  MX_USART2_UART_Init();

  /* USER CODE BEGIN 2 */

  HAL_TIM_Encoder_Start(&htim2, TIM_CHANNEL_ALL);
  __HAL_TIM_SET_COUNTER(&htim2, 0);

  encoder_total = 0;
  encoder_delta = 0;

  HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_1);
  __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, 0);

  /*
   * TB6612 STBY 高电平，使能驱动芯片
   * PB2 -> STBY
   */
  HAL_GPIO_WritePin(GPIOB, GPIO_PIN_2, GPIO_PIN_SET);

  Motor_SetPWM(0.0f);
  target_rpm = 0.0f;
  actual_rpm = 0.0f;
  speed_error = 0.0f;
  speed_integral = 0.0f;
  current_cmd = '0';

  char start_msg[] =
      "Closed loop motor ready. Send 1:+100rpm, 2:-100rpm, 3:+200rpm, 4:-200rpm, 0 stop, +/- adjust.\r\n";
  HAL_UART_Transmit(&huart2, (uint8_t *)start_msg, sizeof(start_msg) - 1, 100);

  HAL_TIM_Base_Start_IT(&htim4);

  /* USER CODE END 2 */

  while (1)
  {
    /* USER CODE BEGIN 3 */

    if (HAL_UART_Receive(&huart2, &uart_rx_byte, 1, 0) == HAL_OK)
    {
        rx_debug_byte = uart_rx_byte;
        rx_debug_flag = 1;

        Process_Command(uart_rx_byte);
    }

    static uint32_t last_print_tick = 0;

    if (rx_debug_flag)
    {
        rx_debug_flag = 0;

        char msg[64];
        int len = snprintf(msg, sizeof(msg),
                           "RX:%c HEX:0x%02X\r\n",
                           (rx_debug_byte >= 32 && rx_debug_byte <= 126) ? rx_debug_byte : '.',
                           rx_debug_byte);

        HAL_UART_Transmit(&huart2, (uint8_t *)msg, len, 100);
    }

    if (cmd_flag)
    {
        cmd_flag = 0;

        char msg[96];
        int len = snprintf(msg, sizeof(msg),
                           "CMD:%c T:%ld PWM:%ld\r\n",
                           current_cmd,
                           (long)target_rpm,
                           (long)pwm_output);

        HAL_UART_Transmit(&huart2, (uint8_t *)msg, len, 100);
    }

    if (HAL_GetTick() - last_print_tick >= 500)
    {
        last_print_tick = HAL_GetTick();

        char msg[160];
        int len = snprintf(msg, sizeof(msg),
                           "CMD:%c T:%ld A:%ld E:%ld PWM:%ld D:%ld CNT:%ld\r\n",
                           current_cmd,
                           (long)target_rpm,
                           (long)actual_rpm,
                           (long)speed_error,
                           (long)pwm_output,
                           (long)encoder_delta,
                           (long)encoder_total);

        HAL_UART_Transmit(&huart2, (uint8_t *)msg, len, 100);
    }

    /* USER CODE END 3 */
  }
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = 8;
  RCC_OscInitStruct.PLL.PLLN = 168;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 4;

  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK |
                                RCC_CLOCKTYPE_SYSCLK |
                                RCC_CLOCKTYPE_PCLK1 |
                                RCC_CLOCKTYPE_PCLK2;

  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_5) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */

static void Motor_SetPWM(float pwm)
{
    if (pwm > PWM_MAX)
    {
        pwm = PWM_MAX;
    }

    if (pwm < -PWM_MAX)
    {
        pwm = -PWM_MAX;
    }

    pwm_output = pwm;

    if (pwm > 0.0f)
    {
        /*
         * 正转：
         * PB0 -> AIN1 = 1
         * PB1 -> AIN2 = 0
         * TIM3_CH1 -> PWMA 输出 PWM
         */
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_0, GPIO_PIN_SET);
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_1, GPIO_PIN_RESET);

        __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, (uint32_t)pwm);
    }
    else if (pwm < 0.0f)
    {
        /*
         * 反转：
         * PB0 -> AIN1 = 0
         * PB1 -> AIN2 = 1
         * TIM3_CH1 -> PWMA 输出 PWM
         */
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_0, GPIO_PIN_RESET);
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_1, GPIO_PIN_SET);

        __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, (uint32_t)(-pwm));
    }
    else
    {
        /*
         * 停止：
         * AIN1 = 0
         * AIN2 = 0
         * PWM = 0
         */
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_0, GPIO_PIN_RESET);
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_1, GPIO_PIN_RESET);

        __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, 0);
    }
}

static void Process_Command(uint8_t ch)
{
    if (ch == '\r' || ch == '\n')
    {
        return;
    }

    if (ch == '0')
    {
        target_rpm = 0.0f;
        speed_error = 0.0f;
        speed_integral = 0.0f;

        Motor_SetPWM(0.0f);

        current_cmd = '0';
        cmd_flag = 1;
    }
    else if (ch == '1')
    {
        target_rpm = TARGET_RPM_LOW;
        speed_integral = 0.0f;

        current_cmd = '1';
        cmd_flag = 1;
    }
    else if (ch == '2')
    {
        target_rpm = -TARGET_RPM_LOW;
        speed_integral = 0.0f;

        current_cmd = '2';
        cmd_flag = 1;
    }
    else if (ch == '3')
    {
        target_rpm = TARGET_RPM_HIGH;
        speed_integral = 0.0f;

        current_cmd = '3';
        cmd_flag = 1;
    }
    else if (ch == '4')
    {
        target_rpm = -TARGET_RPM_HIGH;
        speed_integral = 0.0f;

        current_cmd = '4';
        cmd_flag = 1;
    }
    else if (ch == '+')
    {
        target_rpm += 20.0f;
        speed_integral = 0.0f;

        current_cmd = '+';
        cmd_flag = 1;
    }
    else if (ch == '-')
    {
        target_rpm -= 20.0f;
        speed_integral = 0.0f;

        current_cmd = '-';
        cmd_flag = 1;
    }
    else
    {
        current_cmd = '?';
        cmd_flag = 1;
    }
}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == TIM4)
    {
        uint32_t raw_count = __HAL_TIM_GET_COUNTER(&htim2);

        /*
         * 由于每 10ms 清零一次 TIM2 计数器，
         * 所以这里用 int16_t 可以把反向计数的回绕值转成负数。
         */
        int32_t delta_count = (int16_t)raw_count;

        __HAL_TIM_SET_COUNTER(&htim2, 0);

        encoder_delta = delta_count;
        encoder_total += delta_count;

        actual_rpm = ENCODER_DIR *
                     ((float)delta_count / ENCODER_CPR) /
                     SAMPLE_TIME *
                     60.0f;

        if (closed_loop_enable)
        {
            if (target_rpm > -0.1f && target_rpm < 0.1f)
            {
                speed_error = 0.0f;
                speed_integral = 0.0f;
                Motor_SetPWM(0.0f);
                return;
            }

            speed_error = target_rpm - actual_rpm;

            /*
             * 积分项：
             * integral(k) = integral(k-1) + Ki * error * Ts
             */
            speed_integral += KI_SPEED * speed_error * SAMPLE_TIME;

            if (speed_integral > PWM_MAX)
            {
                speed_integral = PWM_MAX;
            }
            else if (speed_integral < -PWM_MAX)
            {
                speed_integral = -PWM_MAX;
            }

            /*
             * PI 输出：
             * pwm = Kp * error + integral
             */
            float pwm_cmd = KP_SPEED * speed_error + speed_integral;

            if (pwm_cmd > PWM_MAX)
            {
                pwm_cmd = PWM_MAX;
            }
            else if (pwm_cmd < -PWM_MAX)
            {
                pwm_cmd = -PWM_MAX;
            }

            Motor_SetPWM(pwm_cmd);
        }
    }
}

/* USER CODE END 4 */

void Error_Handler(void)
{
  __disable_irq();

  while (1)
  {
  }
}

#ifdef USE_FULL_ASSERT

void assert_failed(uint8_t *file, uint32_t line)
{
}

#endif