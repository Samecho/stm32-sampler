# stm32-sampler

An STM32 ADC sampler that keeps its sampling clock independent of UART throughput. TIM2 triggers ADC1, circular DMA fills two buffers, and a FreeRTOS task sends completed sample blocks to the ST-LINK serial port.

The four firmware variants cross-compile. In the host queue model, **115,200 baud** sent all **312** blocks in 10 seconds. At **9,600 baud**, **108** got through, **195** were dropped and **9** were still in the queue or on the wire. Every gap between received blocks matched the loss counter. The board and logic-analyzer measurements still need hardware.

![Host model showing queue drops when UART cannot keep up](results/queue-model.png)

~~~sh
docker compose run --build --rm build
~~~

The command runs the frame and loss-accounting tests, the host queue model, and the Arm GCC build. Its outputs are the four ELF files and `queue-model.csv` under `out/`. [Host model counts](results/queue-model.csv).

## Sampling and backpressure

PA0 is the ADC1 input. TIM2 runs from the 16 MHz HSI clock. Its update event starts a conversion, and PA5 exposes its PWM edges for timing measurements. USART2 sends 88-byte frames with a block sequence, two loss counters and a CRC. At 1,000 samples/s, a new 32-sample block arrives every 32 ms. Sending a full frame takes about 7.6 ms at 115,200 baud and 91.7 ms at 9,600 baud.

The interrupt copies a completed DMA half into an eight-block FIFO. If it is full, the new block is dropped and the sequence advances anyway. A blocked UART task cannot wait inside the producer. The receiver compares the sequence gap to the changes in the queue and UART loss counters. It sees an overflow once a later frame arrives. The watchdog checks both sampling and UART progress.

## Board test

Connect the ST-LINK USB port and use PA0 for a signal within the board's ADC range. Connect the logic analyzer to PA5, PA2 and ground. Flash one variant at a time.

| ELF | Test |
| --- | --- |
| `dma.elf` | 1 kHz timer-triggered sampling at 115,200 baud |
| `polling.elf` | 1 kHz task polling baseline at 115,200 baud |
| `overload.elf` | Same hardware trigger at 9,600 baud |
| `watchdog.elf` | UART task suspends after 32 frames, then the watchdog can reset the chip |

~~~sh
STM32_Programmer_CLI -c port=SWD -w out/overload.elf -v -rst
uv run --with pyserial==3.5 python tools/serial_check.py COM3 --baud 9600 --expect-overload --out out/serial.json
python tools/timing.py capture.csv
~~~

Replace `COM3` with the ST-LINK serial port. Export the logic analyzer marker as `Time [s]` and `PA5` columns. Record the polling, DMA and overload builds at the same 1 kHz setting. For the watchdog test, start the capture with `--expect-watchdog` and then reset the board so it records both the stall and the restart.

Built for NUCLEO-F446RE with STM32Cube HAL and FreeRTOS. [Board pinout and documentation](https://www.st.com/en/evaluation-tools/nucleo-f446re.html).
