# Miniature Landing Gear Controller

This repository is for my ASEN 5067 (Microavionics) Final Project on the development of a miniature aircraft landing gear controller using the PIC18F87K22 microcontroller.

The project implements a servo-driven landing gear system that responds to pilot commands based on simulated aircraft operating conditions. The system incorporates safety interlocks, interrupt-driven servo actuation, fault detection, persistent fault logging and real-time system monitoring.

# Dependencies
- MPLAB X IDE
- MPLAB XC8 C Compiler
- GLCDroutinesEasyPic.h
- LCDroutinesEasyPic.h
- FontTable.h
- SerialTool (or an equivalent serial terminal for fault history retrieval)

# Hardware Requirements
- PIC18F87K22 Microcontroller (16 MHz)
- EasyPIC PRO v7 Development Board
- DF9GMS Servo Motor
- SparkFun Qwiic I²C Joystick
- Two Potentiometers (Airspeed and Altitude Simulation)
- Rotary Pulse Generator (Mechanical Load Simulation)
- 128 × 64 Graphical LCD (GLCD)
- 24AA01 I²C EEPROM
- Miniature Landing Gear Assembly

# Pin Configuration

| Peripheral | Microcontroller Pins |
|---|---|
| Airspeed Potentiometer (AN0) | RA0 |
| Altitude Potentiometer (AN6) | RF1 |
| Rotary Pulse Generator | RE0, RE1 |
| Servo PWM | RC2 |
| I²C (SCL, SDA) | RC3, RC4 |
| USART (TX, RX) | RC6, RC7 |
| GLCD Data | RD0–RD7 |
| GLCD Control | RB0–RB5 |
| Alive LED | RE4 |
| Startup LEDs | RE5–RE7 |

# How to Execute Code
1. Open the project in MPLAB X IDE.
2. Select the PIC18F87K22 microcontroller and XC8 compiler.
3. Ensure that the required header files and supporting library implementations are included in the project.
4. Connect the hardware according to the pin configuration provided above.
5. Build the project and program the microcontroller.
6. Power-cycle the development board if required after programming.

The system performs the following different tasks:
1. To control the landing gear:
   - Move the joystick horizontally to command extension or retraction.
   - Gear movement is permitted based on the simulated operating conditions.
2. To simulate aircraft operating conditions:
   - Adjust the first potentiometer to vary the airspeed (0–350 knots).
   - Adjust the second potentiometer to vary the altitude (0–35,000 ft).
   - Rotate the RPG to increase or decrease the mechanical load (0–100%) in increments of 10%.
3. To test fault detection and safety interlocks:
   - Adjust the simulated operating conditions beyond the predefined safety limits.
   - The system inhibits the corresponding landing gear operations.
   - Newly detected faults are displayed on the GLCD and logged in EEPROM.
4. To retrieve the fault history:
   - Connect to the development board using SerialTool.
   - Configure serial communication at 19200 baud (8N1).
   - Send the `LOG` command followed by a newline character.

# Software Architecture

The software follows a modular architecture consisting of a continuously running main loop and interrupt-driven timing operations.

The main loop performs the following operations:
1. ADC and RPG data acquisition.
2. Joystick position polling through I²C.
3. Fault detection and safety checks.
4. Landing gear command execution.
5. EEPROM fault logging.
6. GLCD dashboard updates.
7. USART command processing and fault history retrieval.

Timing-critical operations such as PWM generation, periodic timing and USART reception are handled using interrupts.

# Timer Utilization

| Timer | Interval | Application |
|---|---|---|
| Timer0 | 100 ms | Alive LED, GLCD refresh, gear movement timing and fault timestamps |
| Timer1 & CCP1 | 20 ms | Servo PWM generation |
| Timer2 | 5 ms | RPG debouncing using timer flag polling |

# Landing Gear Actuation

The horizontal position of the joystick is obtained as a 10-bit value ranging from 0 to 1023. Timer1 and CCP1 are used to generate a PWM signal with a period of 20 ms (50 Hz).

| Joystick Reading | Requested Operation | PWM Pulse Width |
|---|---|---|
| Above 600 | Extend | 1 ms |
| 400–600 | Neutral (no new movement command) | — |
| Below 400 | Retract | 2 ms |

A neutral PWM pulse width of 1.5 ms is available to stop actuation when an all-command-inhibited fault occurs during gear movement.

An experimentally determined one-second timing interval is used to estimate the completion of landing gear movement.

# Fault Detection and Safety Interlocks

A centralized error handler continuously checks the simulated aircraft operating conditions against predefined safety limits.

| Error Code | Fault Condition | Permitted Operation |
|---|---|---|
| 271 | Mechanical Load ≥ 85% | Neither |
| 272 | Airspeed > 250 knots | Neither |
| 273 | Altitude < 100 ft or Airspeed < 100 knots | Extend Only |
| 274 | Airspeed > 220 knots | Extend Only |
| 275 | Altitude > 25,000 ft | Retract Only |

The faults listed above are in decreasing order of priority. If multiple fault conditions exist simultaneously, the highest-priority fault governs the permitted landing gear operations.

These operating limits are selected for the purpose of demonstrating the controller and are not intended for operational aircraft applications.

# EEPROM Fault Logging

Each fault record occupies three bytes in EEPROM.

| Byte | Contents |
|---|---|
| Byte 1, Bits 3:0 | Internal Error Code |
| Byte 1, Bit 4 | Last Initiated Gear Command |
| Byte 2 | Timestamp (MSB) |
| Byte 3 | Timestamp (LSB) |

The timestamp represents the elapsed time in seconds since system startup.

The 128-byte EEPROM accommodates up to 42 fault records using circular storage. Memory location 126 is used to store the next available write address, allowing the logging process to resume following a power cycle.

During fault history retrieval, one record is read and transmitted per main loop iteration instead of transmitting all records in a single function call. This reduces disruption to other system operations.

# Communication Protocols

- I²C:
  - Operates at 100 kHz.
  - Used for joystick communication and EEPROM read/write operations.
  - Implements ACK/NACK checks and repeated START conditions.

- USART:
  - Operates at 19200 baud (8N1).
  - Uses interrupt-driven command reception.
  - Retrieves stored fault records upon receiving the `LOG` command.

# GLCD Display

The GLCD dashboard displays the following information:
- Simulated Airspeed
- Simulated Altitude
- Simulated Mechanical Load
- Estimated Landing Gear Position
- Current System Status and Fault Warnings

The dashboard is refreshed at 5 Hz. Fixed-width string formatting and conditional fault message updates are used to minimize display flickering.

# Major Functions of Relevance

- `Initial()`

  Initializes the microcontroller registers, peripherals, timers and interrupts.

- `getADC()`

  Acquires 12-bit ADC readings for airspeed and altitude simulation.

- `Check_RPG()`

  Implements RPG polling, debouncing, quadrature decoding and rejection of invalid two-bit transitions.

- `Joystick_Comm()`

  Retrieves the 10-bit joystick position using I²C communication.

- `Error_Handler()`

  Implements centralized fault detection and determines permissible landing gear operations.

- `Gear_Mode()`

  Determines the landing gear command based on joystick position and active safety interlocks.

- `Gear_Command()`

  Executes landing gear commands and estimates the achieved gear position.

- `Servo_SetPosition()`

  Determines the PWM pulse width required for servo actuation.

- `CCP1_Handler()`

  Generates the servo PWM signal using Timer1 compare interrupts.

- `Fault_Logger()`

  Identifies newly detected faults and initiates EEPROM logging.

- `EEPROM_Comm()`

  Encodes fault records and implements circular EEPROM storage.

- `EEPROM_Read()` and `EEPROM_Write()`

  Implement EEPROM read/write operations using I²C.

- `USART_Rx_Check()` and `USART_Rx_Exec()`

  Handle serial command reception and processing.

- `USART_FaultLog()`

  Retrieves and transmits stored fault records through USART.

- `GLCD_RefRate()`

  Refreshes the landing gear dashboard.

- `GLCD_ErrorLog()`

  Updates the system status and fault warnings displayed on the GLCD.

- `TMR0handler()`

  Handles periodic timing operations through Timer0 interrupts.

# Current Limitations and Future Improvements

- Physical landing gear position feedback using limit switches was attempted but was not implemented in the final system due to mechanical integration issues.
- Landing gear movement completion is currently estimated using a timing-based approach rather than direct position feedback.
- Mechanical loads and aircraft operating conditions are simulated rather than measured directly.
- Future improvements could include physical position feedback, motor current-based mechanical jam detection and communication timeout handling.
