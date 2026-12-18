# Miniature Landing Gear Controller

This repository is for my ASEN 5067 (Microavionics) Final Project on the development of a miniature aircraft landing gear controller using the PIC18F87K22 microcontroller.

The project implements a servo-driven landing gear system that responds to pilot commands based on simulated aircraft operating conditions. The system incorporates safety interlocks, interrupt-driven servo actuation, fault detection, persistent fault logging and real-time system monitoring.

# Dependencies
- MPLAB X IDE
- MPLAB XC8 C Compiler
- SerialTool (or an equivalent serial terminal for fault history retrieval)

The supporting C source files, header files and MPLAB project configuration files are included within the repository.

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

The main source file containing the final project implementation is `Hari_Project_Orig.c`.

The entire repository must be downloaded as a single project directory, preserving the existing file and folder structure for MPLAB X IDE.

1. Clone the repository or download and extract it using the Download ZIP option.
2. Open MPLAB X IDE.
3. Navigate to File → Open Project and select the downloaded project directory containing the `nbproject` folder and `Makefile`.
4. Open `Hari_Project_Orig.c` to access the main project code.
5. Ensure that the PIC18F87K22 microcontroller and XC8 compiler are selected.
6. Connect the hardware according to the pin configuration provided above.
7. Clean and build the project, and program the microcontroller.
8. Power-cycle the development board after programming if required.

The build and debug output files are not included in the repository and are generated locally by MPLAB X IDE.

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
   - Connect to the development board using SerialTool or an equivalent serial terminal.
   - Configure serial communication at 19200 baud (8N1).
   - Send the `LOG` command followed by a newline character.

# Folder Structure

- `nbproject/`:

  Contains the MPLAB X project configuration files and build settings required to open and compile the project.

All source files, header files and the Makefile are located in the root directory of the repository.

# Major Files of Relevance

- `Hari_Project_Orig.c`

  Contains the main project implementation, including hardware initialization, data acquisition, interrupt service routines, servo actuation, fault detection, EEPROM logging and communication protocols.

- `GLCDroutinesEasyPic.c` and `GLCDroutinesEasyPic.h`

  Contain the supporting functions and definitions used to interface with the graphical LCD.

- `LCDroutinesEasyPic.c` and `LCDroutinesEasyPic.h`

  Contain the supporting functions and definitions for the character LCD. These are retained from the initial display implementation.

- `FontTable.h`

  Contains the 5 × 7 character font table used to display text on the GLCD.

- `GLCD_Test.c` and `GLCD_Test1.c`

  Contain preliminary GLCD testing implementations. These are not part of the final landing gear controller implementation.

- `Makefile`

  Contains the build instructions used by MPLAB X IDE.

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
| 400–600 | Neutral (No New Command) | — |
| Below 400 | Retract | 2 ms |

A neutral PWM pulse width of 1.5 ms is used to stop actuation when a fault prohibiting all gear operations occurs during movement.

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

These operating limits are intended for demonstrating the controller and are not intended for operational aircraft applications.

# EEPROM Fault Logging

Each fault record occupies three bytes in EEPROM.

| Byte | Contents |
|---|---|
| Byte 1, Bits 7:5 | Unused |
| Byte 1, Bit 4 | Last Initiated Gear Command |
| Byte 1, Bits 3:0 | Internal Error Code |
| Byte 2 | Timestamp (MSB) |
| Byte 3 | Timestamp (LSB) |

The timestamp represents the elapsed time in seconds since system startup.

The 128-byte EEPROM accommodates up to 42 fault records using circular storage. Memory location 126 is used to store the next available write address, allowing fault logging to resume following a power cycle.

During fault history retrieval, one record is read and transmitted per main loop iteration instead of transmitting all records in a single function call. This avoids an approximately 800 ms continuous transmission and reduces disruption to other system operations.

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

The following functions are implemented within `Hari_Project_Orig.c`:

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
