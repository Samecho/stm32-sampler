#include "stm32f4xx_hal.h"
#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"
#include "frame.h"

_Static_assert(SAMPLE_HZ > 0 && SAMPLE_HZ <= 10000 && 1000000 % SAMPLE_HZ == 0, "invalid timer rate");
_Static_assert(!POLLING || (SAMPLE_HZ <= 1000 && 1000 % SAMPLE_HZ == 0), "polling rate must fit an RTOS tick");

static ADC_HandleTypeDef adc;
static DMA_HandleTypeDef dma;
static UART_HandleTypeDef uart;
static IWDG_HandleTypeDef watchdog;
static TIM_HandleTypeDef timer;
static QueueHandle_t frames;
static Producer producer;
static volatile uint32_t sampled_blocks;
static volatile uint32_t serviced_blocks;
static volatile uint16_t samples[2 * BLOCK_SAMPLES] __attribute__((aligned(4)));
static bool watchdog_reset;

void sampler_panic(void) {
    __disable_irq();
    while (1) {
        __NOP();
    }
}

static void require(HAL_StatusTypeDef status) {
    if (status != HAL_OK) {
        sampler_panic();
    }
}

static void pins(void) {
    __HAL_RCC_GPIOA_CLK_ENABLE();
    GPIO_InitTypeDef init = {.Pin = GPIO_PIN_0, .Mode = GPIO_MODE_ANALOG, .Pull = GPIO_NOPULL};
    HAL_GPIO_Init(GPIOA, &init);
    init.Pin = GPIO_PIN_2 | GPIO_PIN_3;
    init.Mode = GPIO_MODE_AF_PP;
    init.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    init.Alternate = GPIO_AF7_USART2;
    HAL_GPIO_Init(GPIOA, &init);
    init.Pin = GPIO_PIN_5;
    init.Mode = POLLING ? GPIO_MODE_OUTPUT_PP : GPIO_MODE_AF_PP;
    init.Alternate = GPIO_AF1_TIM2;
    HAL_GPIO_Init(GPIOA, &init);
}

static void setup_uart(void) {
    __HAL_RCC_USART2_CLK_ENABLE();
    uart.Instance = USART2;
    uart.Init = (UART_InitTypeDef){
        .BaudRate = UART_BAUD, .WordLength = UART_WORDLENGTH_8B, .StopBits = UART_STOPBITS_1,
        .Parity = UART_PARITY_NONE, .Mode = UART_MODE_TX, .HwFlowCtl = UART_HWCONTROL_NONE,
        .OverSampling = UART_OVERSAMPLING_16,
    };
    require(HAL_UART_Init(&uart));
}

static void setup_adc(void) {
    __HAL_RCC_ADC1_CLK_ENABLE();
    adc.Instance = ADC1;
    adc.Init = (ADC_InitTypeDef){
        .ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV4, .Resolution = ADC_RESOLUTION_12B,
        .ScanConvMode = DISABLE, .ContinuousConvMode = DISABLE, .DiscontinuousConvMode = DISABLE,
        .ExternalTrigConvEdge = POLLING ? ADC_EXTERNALTRIGCONVEDGE_NONE : ADC_EXTERNALTRIGCONVEDGE_RISING,
        .ExternalTrigConv = POLLING ? ADC_SOFTWARE_START : ADC_EXTERNALTRIGCONV_T2_TRGO,
        .DataAlign = ADC_DATAALIGN_RIGHT, .NbrOfConversion = 1, .DMAContinuousRequests = !POLLING,
        .EOCSelection = ADC_EOC_SINGLE_CONV,
    };
    require(HAL_ADC_Init(&adc));
    ADC_ChannelConfTypeDef channel = {.Channel = ADC_CHANNEL_0, .Rank = 1, .SamplingTime = ADC_SAMPLETIME_56CYCLES};
    require(HAL_ADC_ConfigChannel(&adc, &channel));
}

static void setup_dma(void) {
    __HAL_RCC_DMA2_CLK_ENABLE();
    dma.Instance = DMA2_Stream0;
    dma.Init = (DMA_InitTypeDef){
        .Channel = DMA_CHANNEL_0, .Direction = DMA_PERIPH_TO_MEMORY,
        .PeriphInc = DMA_PINC_DISABLE, .MemInc = DMA_MINC_ENABLE,
        .PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD, .MemDataAlignment = DMA_MDATAALIGN_HALFWORD,
        .Mode = DMA_CIRCULAR, .Priority = DMA_PRIORITY_HIGH, .FIFOMode = DMA_FIFOMODE_DISABLE,
    };
    require(HAL_DMA_Init(&dma));
    __HAL_LINKDMA(&adc, DMA_Handle, dma);
    HAL_NVIC_SetPriority(DMA2_Stream0_IRQn, 6, 0);
    HAL_NVIC_EnableIRQ(DMA2_Stream0_IRQn);
    HAL_NVIC_SetPriority(ADC_IRQn, 6, 0);
    HAL_NVIC_EnableIRQ(ADC_IRQn);
}

static void start_timer(void) {
    __HAL_RCC_TIM2_CLK_ENABLE();
    timer.Instance = TIM2;
    timer.Init = (TIM_Base_InitTypeDef){
        .Prescaler = 15, .CounterMode = TIM_COUNTERMODE_UP, .Period = 1000000 / SAMPLE_HZ - 1,
        .ClockDivision = TIM_CLOCKDIVISION_DIV1, .AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE,
    };
    require(HAL_TIM_PWM_Init(&timer));
    TIM_MasterConfigTypeDef trigger = {.MasterOutputTrigger = TIM_TRGO_UPDATE, .MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE};
    require(HAL_TIMEx_MasterConfigSynchronization(&timer, &trigger));
    TIM_OC_InitTypeDef marker = {.OCMode = TIM_OCMODE_PWM1, .Pulse = 500000 / SAMPLE_HZ, .OCPolarity = TIM_OCPOLARITY_HIGH};
    require(HAL_TIM_PWM_ConfigChannel(&timer, &marker, TIM_CHANNEL_1));
    require(HAL_ADC_Start_DMA(&adc, (uint32_t *)samples, 2 * BLOCK_SAMPLES));
    require(HAL_TIM_PWM_Start(&timer, TIM_CHANNEL_1));
}

static void produce_from_irq(const volatile uint16_t *half) {
    SampleBlock block = collect(&producer, half);
    BaseType_t wake = pdFALSE;
    queue_result(&producer, xQueueSendFromISR(frames, &block, &wake) == pdPASS);
    sampled_blocks++;
    portYIELD_FROM_ISR(wake);
}

void HAL_ADC_ConvHalfCpltCallback(ADC_HandleTypeDef *instance) {
    if (instance == &adc) {
        produce_from_irq(samples);
    }
}

void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *instance) {
    if (instance == &adc && !POLLING) {
        produce_from_irq(samples + BLOCK_SAMPLES);
    }
}

void HAL_ADC_ErrorCallback(ADC_HandleTypeDef *instance) {
    if (instance == &adc) {
        sampler_panic();
    }
}

void DMA2_Stream0_IRQHandler(void) {
    HAL_DMA_IRQHandler(&dma);
}

void ADC_IRQHandler(void) {
    HAL_ADC_IRQHandler(&adc);
}

extern void xPortSysTickHandler(void);

void SysTick_Handler(void) {
    HAL_IncTick();
    if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED) {
        xPortSysTickHandler();
    }
}

static void sample_task(void *ignored) {
    (void)ignored;
    if (!POLLING) {
        start_timer();
        vTaskDelete(NULL);
    }
    TickType_t wake = xTaskGetTickCount();
    uint16_t block[BLOCK_SAMPLES];
    for (;;) {
        for (size_t i = 0; i < BLOCK_SAMPLES; ++i) {
            HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, GPIO_PIN_SET);
            require(HAL_ADC_Start(&adc));
            require(HAL_ADC_PollForConversion(&adc, 5));
            block[i] = (uint16_t)HAL_ADC_GetValue(&adc);
            require(HAL_ADC_Stop(&adc));
            HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, GPIO_PIN_RESET);
            xTaskDelayUntil(&wake, pdMS_TO_TICKS(1000 / SAMPLE_HZ));
        }
        SampleBlock frame = collect(&producer, block);
        queue_result(&producer, xQueueSend(frames, &frame, 0) == pdPASS);
        sampled_blocks++;
    }
}

static void output_task(void *ignored) {
    (void)ignored;
    SampleBlock block;
    uint8_t wire[FRAME_BYTES];
    uint32_t uart_drops = 0;
    const uint8_t flags = (watchdog_reset ? FLAG_WATCHDOG : 0) | (POLLING ? FLAG_POLLING : 0);
    for (;;) {
        if (xQueueReceive(frames, &block, portMAX_DELAY) == pdPASS) {
            encode_frame(wire, &block, uart_drops, SAMPLE_HZ, flags);
            if (HAL_UART_Transmit(&uart, wire, sizeof(wire), 400) != HAL_OK) {
                uart_drops++;
            }
            serviced_blocks++;
#if STALL_AFTER_FRAMES > 0
            if (!watchdog_reset && serviced_blocks == STALL_AFTER_FRAMES) {
                vTaskSuspend(NULL);
            }
#endif
        }
    }
}

static void health_task(void *ignored) {
    (void)ignored;
    watchdog.Instance = IWDG;
    watchdog.Init = (IWDG_InitTypeDef){.Prescaler = IWDG_PRESCALER_64, .Reload = 1000};
    require(HAL_IWDG_Init(&watchdog));
    uint32_t previous_samples = 0, previous_output = 0;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(200));
        uint32_t now_samples = sampled_blocks, now_output = serviced_blocks;
        if (now_samples != previous_samples && now_output != previous_output) {
            require(HAL_IWDG_Refresh(&watchdog));
            previous_samples = now_samples;
            previous_output = now_output;
        }
    }
}

int main(void) {
    HAL_Init();
    watchdog_reset = __HAL_RCC_GET_FLAG(RCC_FLAG_IWDGRST);
    __HAL_RCC_CLEAR_RESET_FLAGS();
    pins();
    setup_uart();
    setup_adc();
    frames = xQueueCreate(8, sizeof(SampleBlock));
    if (!frames) {
        sampler_panic();
    }
    if (!POLLING) {
        setup_dma();
    }
    if (xTaskCreate(sample_task, "sampling", 384, NULL, 3, NULL) != pdPASS
            || xTaskCreate(output_task, "uart", 384, NULL, 1, NULL) != pdPASS
            || xTaskCreate(health_task, "watchdog", 256, NULL, 4, NULL) != pdPASS) {
        sampler_panic();
    }
    vTaskStartScheduler();
    sampler_panic();
}
