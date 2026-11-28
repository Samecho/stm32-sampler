# stm32-sampler

The NUCLEO-F446RE uses TIM2 to trigger ADC1. DMA fills two 32-sample halves and the interrupt copies the finished half into an eight-block FreeRTOS queue. The UART task sends the blocks on the ST-LINK virtual serial port.

~~~sh
docker compose run --build --rm build
~~~

This builds the DMA, polling, slow-UART and watchdog test images and runs the host test for frame encoding and loss counters. The firmware needs an actual NUCLEO-F446RE for measurements of sampling jitter or reset recovery.

The queue drops a newly completed block when it is full. The block sequence still advances, so the receiver can account for the gap once the next successful block comes through. UART failures have their own counter. The watchdog only gets refreshed when sampling and transmission have both made progress.
