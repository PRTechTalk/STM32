# STM32 projects | PR TechTalk

[PR TechTalk](https://prtechtalk.com) · [YouTube](https://www.youtube.com/@PRTechTalk) · [GitHub profile](https://github.com/PRTechTalk)

Choose a project below to open its source code or follow the matching video. For a first ThreadX project, start with the LED and work down to queues.

## Displays and graphics

| Source code | What you’ll build | Guide |
| --- | --- | --- |
| [GC9A01_Eyes_Library](./GC9A01_Eyes_Library/) | Add synchronized animated eyes to an existing CubeMX2 STM32 project using GC9A01 displays, SPI TX DMA and flash-resident Eye Studio assets. | [Library setup and API](./GC9A01_Eyes_Library/README.md) |

## Boards and peripherals

| Source code | What you’ll build | YouTube |
| --- | --- | --- |
| [UART_Printf](./UART_Printf/) | Send `printf` output over USART2 on the NUCLEO-C562RE. | [Blinky to printf](https://youtu.be/3SWMCl9l7Vs) |
| [DTS_Sensor](./DTS_Sensor/) | Read the digital temperature sensor on the STM32H563. | [Digital temperature sensor](https://youtu.be/Xm2t1_fpfiw) |
| [G071_LCD_RTC](./G071_LCD_RTC/) | Display the STM32G071 real-time clock on an LCD. | [RTC setup](https://youtu.be/Nm-16YhCYl8) |
| [HW264_C031](./HW264_C031/) | Show ADC values on the HW-262 shield’s four-digit display with a NUCLEO-C031C6. | [HW-262 connections](https://youtu.be/paYze69lQgA) |
| [SD_Card_SPI_FatFs](./SD_Card_SPI_FatFs/) | Access an SD card over SPI with FatFs. | [SD card and FatFs](https://youtu.be/PBIm8BCnbyQ) |

## Networking and NFC

| Source code | What you’ll build | Guide |
| --- | --- | --- |
| [MG_H563_AI](./MG_H563_AI/) | Control LEDs and read the user button from a browser using Ethernet and Mongoose on the NUCLEO-H563ZI. | [YouTube · Codex and Mongoose](https://youtu.be/Bh1sm-AfFyg) |
| [ST67_U545_MG](./ST67_U545_MG/) | Add Wi-Fi to the NUCLEO-U545RE-Q with the ST67W611 and Mongoose. | [YouTube · Wi-Fi setup](https://youtu.be/CF4dNsSFIoA) |
| [C562_NFC_cmake](./C562_NFC_cmake/) | Connect a PN532 NFC reader to the NUCLEO-C562RE over I²C. | [Wiring and build instructions](./C562_NFC_cmake/README.md) · [PN532 library](https://github.com/PRTechTalk/PN532) |

## ThreadX in three steps

| Source code | What you’ll learn | YouTube |
| --- | --- | --- |
| [1_ThreadX_Blinky](./1_ThreadX_Blinky/) | Run an LED blink task. | [Getting started](https://youtu.be/qHW6DUNluUg) |
| [2_ThreadX_Semaphore](./2_ThreadX_Semaphore/) | Synchronize tasks with a semaphore. | [Semaphores](https://youtu.be/4i1ivZT68y0) |
| [3_ThreadX_Mailbox](./3_ThreadX_Mailbox/) | Pass temperature readings between tasks with a queue. | [Queues](https://youtu.be/gnScZ1C3_u0) |

## Development Tools

Newer examples use VS Code, CMake and STM32CubeMX or CubeMX2. Older examples use STM32CubeIDE and STM32CubeMX.

The projects may use some or all of the following tools:

- Visual Studio Code
- STM32 VS Code Extension
- STM32CubeMX & STM32CubeMX2
- STM32CubeCLT
- CMake
- STM32 HAL
- Azure RTOS ThreadX
- FatFs
- Mongoose.ws

## Getting Started

1. Clone this repository from GitHub.
2. Open the folder for the project you want to use in Visual Studio Code.
3. Check the project-specific files and documentation for hardware and build requirements.
4. Configure and build the project using the tools required by that project.

Different projects may require different STM32 boards, toolchain versions, or STM32Cube firmware packages.

For [UART_Printf](./UART_Printf/), open `UART_Printf/UART_Printf_cmake/` to build and debug. The CubeMX2 configuration, `UART_Printf.ioc2`, is kept alongside that folder so its relative CMake export path remains valid. See the [project README](./UART_Printf/README.md) for build instructions.

## Repository Structure

```text
STM32/
├── README.md
├── .gitignore
├── 1_ThreadX_Blinky/
├── 2_ThreadX_Semaphore/
├── 3_ThreadX_Mailbox/
├── C562_NFC_cmake/
├── DTS_Sensor/
├── G071_LCD_RTC/
├── HW264_C031/
├── MG_H563_AI/
├── SD_Card_SPI_FatFs/
├── ST67_U545_MG/
├── STL_Files/
└── UART_Printf/
    ├── README.md
    ├── UART_Printf.ioc2
    └── UART_Printf_cmake/
```

Build output and IDE-generated files are excluded using `.gitignore`.

## YouTube Channel

Tutorials and project demonstrations are published on [PR TechTalk on YouTube](https://www.youtube.com/@PRTechTalk).

## Disclaimer

These projects are provided for educational and experimental purposes. Always verify pin assignments, voltage levels, and hardware connections before connecting external hardware to an STM32 board.

## License

This repository is licensed under the MIT License unless otherwise stated inside an individual project directory.
