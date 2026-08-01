# coreloop

A lightweight, bare-metal C++ framework designed for microcontrollers and real-time embedded applications. It features zero dynamic memory allocation, a Hardware Abstraction Layer (HAL), a lock-free fixed-capacity event queue, and a non-preemptive task scheduler.

## Overview

This framework is built for resource-constrained environments like ARM Cortex-M, ESP32, and STM32 microcontrollers. It isolates application logic from physical hardware via abstract C++ interfaces, enabling developers to run and test embedded software natively on desktop systems before flashing to physical hardware.

## Key Features

* **Zero Dynamic Allocation:** Uses fixed-size data structures (`std::array`) to prevent heap fragmentation in mission-critical real-time systems.
* **Hardware Abstraction Layer (HAL):** Abstract interfaces (`IGPIO`, `IADC`) allow seamless swapping between physical hardware registers and software mock drivers.
* **Lock-Free Event Queue:** Fixed-capacity ring buffer for passing inter-task messages and ISR triggers without mutex overhead.
* **Cooperative Task Scheduler:** Non-preemptive cyclic executive for driving tasks with controlled execution intervals.

## Technical Architecture

* **Language Standard:** C++17
* **Core Modules:**
  * `IGPIO` / `IADC`: Virtual base classes for digital and analog peripherals.
  * `EmbeddedQueue<T, Capacity>`: Template-based ring buffer event bus.
  * `TaskScheduler<MaxTasks>`: Cyclic task manager based on monotonic time checks.

## Prerequisites

A C++17 compatible compiler (GCC or Clang) is required.

## Run

```bash
g++ -std=c++17 -O2 embedded_system.cpp -o embedded_system  ./embedded_system
```