
/****** ASEN 5067 FINAL PROJECT ************************************************
 * Project : Miniature Landing Gear Controller
 * Author  : Surya Shashank Sekhar Hari
 * Date    : Dec 9, 2026
 *
 * Microcontroller : PIC18F87K22
 * Development Board : EasyPIC PRO v7
 * Compiler : XC8
 * Clock Frequency : 16 MHz
 *
 * Description
 *
 * This project simulates the operation of an aircraft landing gear system
 * using a servo-driven miniature landing gear assembly.
 * 
 * On power up, the following sequence is executed:
 *      GLCD displays "HELLO PILOT!"
 *      RE5, RE6 and RE7 are sequentially turned ON for 500ms each.
 *      The next EEPROM write address is retrieved.
 *      The landing gear dashboard is initialized on the GLCD.
 *
 * The following operations are performed continuously:
 *      RE4 blinks with a period of 1 second and a duty cycle of 10%.
 *      Airspeed, altitude, mechanical load and joystick position are polled.
 *      Flight conditions are checked against predefined safety limits.
 *      Permissible landing gear commands are executed.
 *      Newly detected faults are logged in EEPROM.
 *      GLCD dashboard is refreshed at 5Hz.
 *      Fault history is retrieved upon receiving the LOG command via USART.
 *
 * Timer Utilization:
 *      Timer0        : Periodic timing operations (100ms)
 *      Timer1 + CCP1 : Servo PWM generation (20ms period)
 *      Timer2        : RPG debouncing (5ms)
 *
 * Communication:
 *      I2C   : Joystick and EEPROM communication at 100kHz
 *      USART : Fault history retrieval at 19200 baud (8N1)
 *
 *
 *******************************************************************************
 *
 * Program Hierarchy
 *
 * Mainline
 *   Initial
 *     InitGLCD
 *     Stoplight Implementation
 *     ClearGLCD
 *     GLCD_PrintString
 *       GLCD_PrintChar
 *     EEPROM_Read
 *       I2C_Write
 *       I2C_Stop
 *     SetCursor
 *     WriteData
 *
 *   getADC
 *
 *   Check_RPG
 *     RPG_StateChanged
 *     RPG_CWRot
 *     RPG_CCWRot
 *
 *   Joystick_Comm
 *     I2C_Write
 *     I2C_Stop
 *
 *   Error_Handler
 *
 *   Gear_Mode
 *     Gear_Command
 *       Servo_SetPosition
 *
 *   Fault_Logger
 *     EEPROM_Comm
 *       EEPROM_Write
 *         I2C_Write
 *         I2C_Stop
 *
 *   GLCD_RefRate
 *     GLCD_PrintString
 *       GLCD_PrintChar
 *     GLCD_ErrorLog
 *       ClearLine
 *       GLCD_PrintString
 *         GLCD_PrintChar
 *
 *   USART_Rx_Exec
 *
 *   USART_FaultLog
 *     EEPROM_Read
 *       I2C_Write
 *       I2C_Stop
 *     USART_SendString
 *       USART_SendChar
 *     USART_SendChar
 *
 * HiPriISR (Included for completeness; unused)
 *
 * LoPriISR
 *   TMR0handler
 *   CCP1_Handler
 *   USART_Rx_Check
 *
 * Character-LCD (CLCD) Implementation (Inactive)
 *   LCD_RefRate
 *     LCD_Display
 *     DisplayV
 *
 ******************************************************************************/

#include <xc.h>
#include "LCDroutinesEasyPic.h"
#include "GLCDroutinesEasyPic.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "FontTable.h"


#define _XTAL_FREQ 16000000   //Required in XC8 for delays. 16 Mhz oscillator clock
#pragma config FOSC=HS1, PWRTEN=ON, BOREN=ON, BORV=2, PLLCFG=OFF
#pragma config WDTEN=OFF, CCP2MX=PORTC, XINST=OFF

/******************************************************************************
 * Global Variables
 ******************************************************************************/

/******************************************************************************
 * Global Variables
 ******************************************************************************/

// ADC - Airspeed & Altitude
unsigned char Airspeed = 0b0000; // ADC Channel AN0 (RA0) for Airspeed
unsigned char Altitude = 0b0110; // ADC Channel AN6 (RF1) for Altitude
float potAirspeed = 0;           // Simulated Airspeed in knots
float potAltitude = 0;           // Simulated Altitude in feet

// RPG - Mechanical Load
unsigned char RPG_OldState;       // Stores the previous valid RPG state
unsigned char RPG_NewState;       // Stores the candidate RPG state
unsigned char RPG_Debouncing = 0; // Flag indicates whether debouncing is in progress
unsigned int Mechanical_Load = 0; // Simulated Mechanical Load (0-100%)

// Error Handling
unsigned char Error_Flag = 0; // Flag that determines permissible landing gear operations
unsigned char Error_Code = 0; // Identifies the currently detected fault
unsigned char Log_Flag = 0;   // Flag that indicates that a detected fault requires logging

// Servo PWM Generation
unsigned int CCP_Value = 4000;         // Stores the next CCP1 compare value
volatile unsigned int Servo_HIGH = 4000; // PWM HIGH duration in Timer1
volatile unsigned int Servo_LOW = 36000; // PWM LOW duration in Timer1

// I2C Communication & Joystick
const unsigned int Joystick_Address = 0x20; // 7-bit I2C address of Joystick (from hookup guide)
unsigned char ACK_flag = 0;                 // Stores ACK (0) or NACK (1)
unsigned int Joy_MSB;                       // Stores MSB of Joystick Horizontal Pos reading (Address - 0x03)
unsigned int Joy_LSB;                       // Stores LSB of Joystick Horizontal Pos reading (Address - 0x04))
unsigned int Joy_Pos;                       // Stores 10-bit Joystick position

// Landing Gear Operation
volatile unsigned char Gear_Op = 0;    // Indicates completion of the gear motion timer
volatile unsigned char Gear_Delay = 0; // Counter for the 1-second gear motion
char Achieved_Gear_Position[10] = "Unknown"; // Estimated position of the landing gear
unsigned char Gear_in_Motion;          // Indicates whether gear movement is in progress
unsigned char current_commanded_pos;   // Last initiated gear command (1: Extend, 2: Retract)

// EEPROM Fault Logging
const unsigned int EEPROM_Address = 0x50; // 7-bit I2C address of EEPROM (from EasyPic Manual)
unsigned char EEPROM_Write_Add = 0;       // Stores the next available EEPROM write address
unsigned char Time_Pulse = 0;             // Counts Timer0 interrupts to determine elapsed seconds
volatile unsigned int Elapsed_Time = 0;  // Elapsed time in seconds since startup

// CLCD Implementation
const char LCDRow1[] = {0x80,'H','E','L','L','O',
                       'P','I','L','O','T','!',0x00}; // CLCD startup message
char LCD_Str[16]; // Stores formatted Airspeed and Altitude readings for CLCD

// Display Refresh Control (CLCD & GLCD)
unsigned int LCD_RefRate_Count;        // Counts Timer0 interrupts for 5Hz display refresh
volatile unsigned char LCD_Update = 0; // Indicates that a display update is due

// USART Communication
volatile char RxString[5];             // Buffer for received USART command
volatile unsigned char Rx_Pos = 0;    // Tracks the current position in receive buffer
volatile unsigned int USART_RxFlag;   // Indicates reception of a complete USART command
unsigned char USART_LogFlag = 0;       // Indicates that fault history retrieval is active

// Alive LED
unsigned int Alive_count = 0; // Counts Timer0 interrupts for Alive LED blinking


/******************************************************************************
 * Function prototypes
 ******************************************************************************/
void Initial(void);         // Function to initialize hardware and interrupts

unsigned int getADC(char); // Function to Read the Analog Values from AN0 or AN6

void Check_RPG(void); // Function to Poll RPG Rotation
void RPG_StateChanged(void); // Helper Function to start the timer for RPG Debouncing
void RPG_CWRot(void); // Helper Function to implement a change when RPG is rotated CW
void RPG_CCWRot(void); // Helper Function to implement a change when RPG is rotated CCW

void Error_Handler(void); // Function that handles all errors centrally

void CCP1_Handler(void); // Function to handle when Timer1 CCP Flag is set
void Servo_SetPosition(unsigned int); // Function to change between Gear Positions

void Joystick_Comm(void); // Function to communicate with Joystick using I2C
char I2C_Write(unsigned char); // Helper Function to write to I2C
void I2C_Stop(void); // Helper Function to stop I2C

void Gear_Mode(unsigned int); // Function to configure the landing gear mode
void Gear_Command(const char *); // Function Handles the actual movement of Servo

void Fault_Logger(void); // Function that logs the Faults in EEPROM
void EEPROM_Comm(unsigned char); // Function that decides what is to be written in EEPROM
unsigned char EEPROM_Write(unsigned char, unsigned char); // Function helps write Data into EEPROM
unsigned char EEPROM_Read(unsigned char, unsigned char *); // Function helps read Data from EEPROM

void LCD_Display(unsigned int, char); // Function to Convert Speed or Altitude Values into LCD Format
void LCD_RefRate(float, float); // Function to Refresh LCD once every 200ms

void GLCD_PrintChar(unsigned char, unsigned char, unsigned char); // Helper Function to Print chars on GLCD
void GLCD_PrintString(unsigned char, unsigned char, const char *); // Helper Function to Print Strings on GLCD
void GLCD_RefRate(unsigned int, unsigned int, unsigned int, const char *); // Function to Refresh & Update LCD once every 200ms
void GLCD_ErrorLog(void); // Function that governs the Error Message shown on GLCD

void USART_Rx_Check(void); // Function to Handle the incoming Rx Signal
void USART_Rx_Exec(void); // Function to receive comms to serial port
void USART_SendChar(char); // Function to Send Characters to TXREG for display on Serial Port
void USART_SendString(const char *); // Helper Function to Transmit Strings over USART
void USART_FaultLog(void); // Function that logs on Serial Port

void TMR0handler(void);     // Interrupt handler for TMR0, typo in main


/******************************************************************************
 * main()
 ******************************************************************************/
void main() {
     Initial();                 // Initialize everything
      while(1) {
        // Put mainline code here
        unsigned int speedVal = getADC(Airspeed);
        float speedScale = (350.00 / 4096); // Max Airspeed is 350 knots. Hence the scale = (AN0/4096)*350
        potAirspeed = speedVal * speedScale;
        
        unsigned int altVal = getADC(Altitude);
        float altScale = (35000.0 / 4096); // Max Airspeed is 35000 ft. Hence the scale = (AN6/4096)*35000
        potAltitude = ((altVal * altScale) - 93)*35000/(34500 - 93);
        
        // LCD_RefRate(potAirspeed, potAltitude); // Legacy CLCD display call retained for reference.
        
        
        Check_RPG();
        
        Joystick_Comm();
        Error_Handler();
        Gear_Mode(Joy_Pos);
        
        Fault_Logger();
        GLCD_RefRate(potAirspeed, potAltitude, Mechanical_Load, Achieved_Gear_Position);
        
        USART_Rx_Exec();
        USART_FaultLog();
         
     }
}

/******************************************************************************
 * Initial()
 *
 * This subroutine performs all initializations of variables and registers.
 * 
 ******************************************************************************/
void Initial() {
    // Configure the IO ports
    TRISC   = 0b11011011; // Configure RC2 as Servo PWM output; RC3 & RC4 for I2C; RC6 & RC7 for USART; RC5 as output
    LATC    = 0;
    
    TRISA   = 0b11111111; // Configure RA0 as input for Potentiometer ; Others as Inputs for Safety
    LATA    = 0;
    TRISF   = 0b11111111; // Configure RF1 as input for Potentiometer ; Others as Inputs for Safety
    LATF    = 0;
    TRISE = 0b00001111; // Configure RE0 & RE1 as inputs by RPG for mechanical loads; RE4 as Alive LED; RE5-RE7 as startup LEDs
    LATE = 0;
    
    ANCON0 = 0b01000001; // Configure AN0 & AN6 (corresponding to Potentiometers) as Analog inputs for A/D Converter
    
    ADCON0  = 0b00000001; // Configure ADCON for AN0 and Switch it ON
    ADCON1  = 0b00000000; // Configure ADCON Voltage Settings & Trigger Select
    ADCON2  = 0b10010101; // Configure ADCON Acquisition Times and Conversion Clocks & Right Justification for higher accuracy
    
    /*************************************************************************/
    // Configure the LCD pins for output. Defined in LCDRoutinesEasyPic.h
    // Legacy CLCD Initialization
//    LCD_RS_TRIS   = 0;              // Register Select Control line
//    LCD_E_TRIS    = 0;              // Enable control line 
//    LCD_DATA_TRIS = 0b11000000;     // Note the LCD data is only on the upper nibble RB0:3
//                                    // Redundant to line above RB 4:5 for control
//                                    // RB 6:7 set as inputs for other use, not used by LCD
//    LCD_DATA_LAT = 0;           // Initialize LCD data LAT to zero
//
//
//    // Initialize the LCD and print to it
//    InitLCD();
//        DisplayC(LCDRow1);
    
    /*************************************************************************/
    // Configure the GLCD pins for output. Defined in GLCDRoutinesEasyPic.h
    TRISD  = 0;     // RD0-RD7 as GLCD data outputs
    LATD = 0;
    TRISB  = 0b11000000;     // RB0-RB5 as GLCD control outputs; RB6 & RB7 as unused inputs
    LATB = 0;
    InitGLCD();
    ClearGLCD();
    
    GLCD_PrintString(49, 2, "HELLO");
    GLCD_PrintString(46, 4, "PILOT!");
    
    /*************************************************************************/
    // Initializing Timer0
    T0CON = 0b00000010;            // 16-bit timer; Fosc/4; 1:8 prescaler; initially OFF
    TMR0H = 15536 >> 8;
    TMR0L = 15536 & 0xFF;          // Setting TMR0 registers; corresponds to 100ms
    
    /*************************************************************************/
    // Configuring Interrupts
    RCONbits.IPEN = 1;              // Enable priority levels
    INTCON2bits.TMR0IP = 0;         // Assign low priority to TMR0 interrupt

    INTCONbits.TMR0IE = 1;          // Enable TMR0 interrupts
    INTCONbits.GIEL = 1;            // Enable low-priority interrupts to CPU
    INTCONbits.GIEH = 1;            // Enable all interrupts
    INTCONbits.TMR0IF = 0;          // Clear flag
    
        // Stoplight Initialization
        LATEbits.LATE5 = 1;
        __delay_ms(500);
        LATEbits.LATE5 = 0;

        LATEbits.LATE6 = 1;
        __delay_ms(500);
        LATEbits.LATE6 = 0;

        LATEbits.LATE7 = 1;
        __delay_ms(500);
        LATEbits.LATE7 = 0;
    
    T0CONbits.TMR0ON = 1;           // Turning on TMR0
    
    /*************************************************************************/
    // Initializing RPG Variable
    RPG_OldState = PORTE & 0b00000011;
    RPG_NewState = PORTE & 0b00000011;
    T2CON = 0b01001010; // Timer2 is used for the 5ms debouncing of RPG; 1:16 prescaler; 1:10 postscaler; initially OFF
    PIR1bits.TMR2IF = 0; // Clear Timer2 interrupt flag
    PIE1bits.TMR2IE = 0; // Disable interrupt; Timer2 flag is polled
    IPR1bits.TMR2IP = 0; // Assign Timer2 low interrupt priority
    TMR2 = 0; // Initialize Timer2 count
    PR2 = 124; // Timer2 Period Register: 125 counts x 4us x 10 = 5ms debounce interval
    
    /*************************************************************************/
    // Initializing Servo Variables
    T1CON = 0b00010010; // Timer1 set up with 1:2 prescaler (<5:6>), and enabled 16-bit mode (<1>)
    CCP1CON = 0b00001010; // CCP1 set up in Compare mode with software interrupt only (<3:0>)
    CCPTMRS0 = 0; // ECCP1 is based off timer1
    CCPR1L = CCP_Value & 0xFF; // Sets value into CCP1
    CCPR1H = CCP_Value >> 8;
    IPR3bits.CCP1IP = 0; // Sets Interrupt Priority for CCP as Low (0))
    PIE3bits.CCP1IE = 1; // Enables CCP1 Interrupt
    PIR3bits.CCP1IF = 0; // Clears CCP1 Interrupt Flag
    TMR1 = 0; // Resets timer1
       
    LATCbits.LATC2 = 1;
    T1CONbits.TMR1ON = 1; // Turn timer1 ON
    
    /*************************************************************************/
    // Initializing I2C Communication
    SSP1ADD = 39; // To Set I2C Clock Speed at Standard Mode 100 kHz; Fosc/[4*(39+1)] = 100kHz I2C clock
    SSP1CON1 = 0b00101000; // Configures I2C as Master (<3:0>) and Enables the Peripheral (5)
    
    /*************************************************************************/
    // Reading the Available Address on EEPROM
    if (!EEPROM_Read(126, &EEPROM_Write_Add) || EEPROM_Write_Add >= 126 
            ||EEPROM_Write_Add % 3 != 0) {
        EEPROM_Write_Add = 0;
    }
    
    /*************************************************************************/
    ClearGLCD();
    
    // Display Setup for GLCD
    unsigned char i = 0;
    GLCD_PrintString(7, 0, "LANDING GEAR SYSTEM");
    SetCursor(0,1);
    for(i=0;i<=127;i++) {
        if (i == 64) {
            SetCursor(i, 1);
        }
        WriteData(0x08);
    }
    GLCD_PrintString(0, 2, "SPD:   kt");
    GLCD_PrintString(60, 2, "ALT:     ft");
    GLCD_PrintString(0, 3, "MECHANICAL LOAD:   %");
    
    GLCD_PrintString(0, 5, "GEAR POSITION:");
    SetCursor(0,6);
    for(i=0;i<=127;i++) {
        if (i == 64) {
            SetCursor(i, 6);
        }
        WriteData(0x08);
    }
    
    /*************************************************************************/
    // INITIALISING the USART
    TXSTA1 = 0b00100100; // Enable 8-bit asynchronous transmission; BRGH = 1
    RCSTA1 = 0b10010000; // Enable serial port and continuous 8-bit reception
    BAUDCON1 = 0b00000000; // Select 8-bit baud rate generator; normal polarity
    SPBRG1 = 51; // Fosc/[16*(51+1)] = 19230.77 baud (~19200)
    IPR1bits.RC1IP = 0; // Set Rx Interurpt Low
    PIE1bits.RC1IE = 1; // Enable Rx Interrupt
    
}

/******************************************************************************
 * HiPriISR interrupt service routine
 *
 * Included to show form, does nothing
 ******************************************************************************/
void __interrupt() HiPriISR(void) {
    
}	// Supports retfie FAST automatically

/******************************************************************************
 * LoPriISR interrupt service routine
 *
 * Calls the individual interrupt routines. It sits in a loop calling the required
 * handler functions until TMR0IF is clear.
 ******************************************************************************/
void __interrupt(low_priority) LoPriISR(void) {
    // Save temp copies of WREG, STATUS and BSR if needed.
    while(1) {
        if( INTCONbits.TMR0IF ) {
            TMR0handler();
            continue;
        }
        
        if (PIR3bits.CCP1IF) {
            CCP1_Handler();
            continue;
        }
        
        if (PIR1bits.RC1IF) {
            USART_Rx_Check();
            continue;
        }
        
        // Save temp copies of WREG, STATUS and BSR if needed.
        break;      // Supports RETFIE automatically
    }
}

/******************************************************************************
 * getADC : ADC CONVERSION HANDLER
 *
 * This function selects the requested ADC channel and performs two
 * consecutive conversions and then the 12-bit digital result is returned.
 ******************************************************************************/
unsigned int getADC(char channel) {
    ADCON0bits.CHS = channel;
    ADCON0bits.GO = 1;
    while(ADCON0bits.GO == 1) {  
    }
    ADCON0bits.GO = 1;
    while(ADCON0bits.GO == 1) {  
    }
    return ADRES;
}

/******************************************************************************
 * Check_RPG : RPG POLLING AND DEBOUNCING
 *
 * This subroutine detects RPG rotation and updates the mechanical load.
 *
 * Polls RE0 and RE1 and uses Timer2 to debounce state changes for 5 ms.
 * The XOR operation identifies changed bits and rejects invalid transitions
 * where both bits change simultaneously.
 * Compares the old and new states to determine the direction of rotation
 * and calls RPG_CWRot() or RPG_CCWRot() accordingly.
 ******************************************************************************/
void Check_RPG() {
    unsigned char RPG_TempState = PORTE & 0b00000011;
    
    if (RPG_TempState == RPG_NewState) {
        if (RPG_Debouncing == 1 && PIR1bits.TMR2IF == 1) {
            T2CONbits.TMR2ON = 0;
            PIR1bits.TMR2IF = 0;
            RPG_Debouncing = 0;
            
            if ((RPG_NewState ^ RPG_OldState) != 0) {
                if ((RPG_NewState ^ RPG_OldState) == 0b11) {
                    RPG_OldState = RPG_NewState;
                    return;
                }
                else {
                    if ((RPG_OldState & 0b01) == (RPG_NewState >> 1)) {
                        RPG_OldState = RPG_NewState;
                        RPG_CWRot();
                    }
                    else {
                        RPG_OldState = RPG_NewState;
                        RPG_CCWRot();
                    }
                }
             }
            else {return;}
        }
    }
    else {
        RPG_StateChanged();
    }
    
}

/******************************************************************************
 * Error_Handler : CENTRAL ERROR HANDLER
 *
 * This subroutine detects unsafe operating conditions of the landing gear.
 *
 * Monitors the mechanical load, airspeed and altitude against predefined
 * operating limits. 
 * Assigns Error_Code based on the detected condition and sets Error_Flag to 
 * determine the permitted gear operations.
 * Sets Log_Flag to trigger EEPROM fault logging when an error is detected.
 * Resets Error_Code and Error_Flag when operating conditions are normal.
 * 
 * Error Flag denotation:
 * Error_Flag = 0 >> All Commands are Safe
 * Error_Flag = 1 >> No Command is Safe
 * Error_Flag = 2 >> EXTEND is Safe
 * Error_Flag = 3 >> RETRACT is Safe
 ******************************************************************************/
void Error_Handler(void) {

    if (Mechanical_Load >= 85) {
        Error_Flag = 1;
        Error_Code = 1;
        Log_Flag = 1;
    }
    else if (potAirspeed > 250) {
        Error_Flag = 1;  
        Error_Code = 2;
        Log_Flag = 1;
    }
    else if (potAltitude < 100 || potAirspeed < 100) {
        Error_Flag = 2;
        Error_Code = 3;
        Log_Flag = 1;
    }
    else if (potAirspeed > 220) {
        Error_Flag = 2;  
        Error_Code = 4;
        Log_Flag = 1;
    }
    else if (potAltitude > 25000) {
        Error_Flag = 3;
        Error_Code = 5;
        Log_Flag = 1;
    }
    else {
        Error_Flag = 0;
        Error_Code = 0;
    }
}

/******************************************************************************
 * CCP1_Handler : SERVO PWM INTERRUPT HANDLER
 *
 * This subroutine generates the PWM signal required to control the servo.
 *
 * Toggles RC2 whenever a Timer1 compare match occurs.
 * Increments CCP_Value by Servo_HIGH or Servo_LOW (determined by Servo_SetPosition)
 * to schedule the next compare match, maintaining a PWM period of 20 ms.
 * Updates the CCPR1H and CCPR1L registers with the next compare value
 * and clears the CCP1 interrupt flag.
 ******************************************************************************/
void CCP1_Handler() {
    if (LATCbits.LATC2 == 0) {
        LATCbits.LATC2 = 1;
        CCP_Value+=Servo_HIGH;
    }
    else if (LATCbits.LATC2 == 1) {
        LATCbits.LATC2 = 0;
        CCP_Value+=Servo_LOW;
    }
    
    CCPR1L = CCP_Value & 0xFF;
    CCPR1H = CCP_Value >> 8;
    
    PIR3bits.CCP1IF = 0;
}

/******************************************************************************
 * Servo_SetPosition : SERVO POSITION CONTROL
 *
 * This subroutine sets the PWM pulse width based on the gear command.
 *
 * Sets Servo_HIGH to 2000, 4000 or 3000 Timer1 counts, corresponding
 * to pulse widths of 1 ms (EXTEND), 2 ms (RETRACT) and 1.5 ms (NEUTRAL).
 * Total PWM Period is maintained at 20ms.
 * These values are used by CCP1_Handler() to generate the PWM signal.
 ******************************************************************************/
void Servo_SetPosition(unsigned int GearCommand) {
    if (GearCommand == 1) {
        Servo_HIGH = 4000;
        Servo_LOW = 40000 - Servo_HIGH;
    }
    else if (GearCommand == 0) {
        Servo_HIGH = 2000;
        Servo_LOW = 40000 - Servo_HIGH;
    }
    else {
        Servo_HIGH = 3000;
        Servo_LOW = 40000 - Servo_HIGH;
    }
}

/******************************************************************************
 * Joystick_Comm : I2C JOYSTICK COMMUNICATION
 *
 * This subroutine reads the joystick position through I2C communication.
 *
 * START -> Device Address (W) -> ACK -> Register 0x03 -> ACK
 *       -> Repeated START -> Device Address (R) -> ACK
 *       -> Receive MSB -> Send ACK -> Receive LSB -> Send NACK -> STOP
 * 
 * The MSB and LSB of the joystick position form the 10-bit joystick position, 
 * which is used by Gear_Mode(). 
 * Terminates communication if a NACK is received during transmission.
 ******************************************************************************/
void Joystick_Comm() {
    SSP1CON2bits.SEN = 1;
    while (SSP1CON2bits.SEN == 1) {}
    
    unsigned char Data = (Joystick_Address << 1) | 0b00;
    ACK_flag = I2C_Write(Data);
    
    if (ACK_flag == 0) {
        ACK_flag = I2C_Write(0x03);
    } else {
        I2C_Stop();
        return;
    }
       
    if (ACK_flag == 0) {
        SSP1CON2bits.RSEN = 1;
        while (SSP1CON2bits.RSEN == 1) {}
    } else {
        I2C_Stop();
        return;
    }
    
    Data = (Joystick_Address << 1) | 0b01;
    ACK_flag = I2C_Write(Data);
    
    if (ACK_flag == 0) {
        SSP1CON2bits.RCEN = 1;
        while (SSP1STATbits.BF == 0) {}
        Joy_MSB = SSP1BUF;
        
        SSP1CON2bits.ACKDT = 0;
        SSP1CON2bits.ACKEN = 1;
        while (SSP1CON2bits.ACKEN == 1) {}
        
        SSP1CON2bits.RCEN = 1;
        while (SSP1STATbits.BF == 0) {}
        Joy_LSB = SSP1BUF;
        
        SSP1CON2bits.ACKDT = 1;
        SSP1CON2bits.ACKEN = 1;
        while (SSP1CON2bits.ACKEN == 1) {}
    } else {
        I2C_Stop();
        return;
    }
    
    I2C_Stop();
    
    Joy_Pos = ((Joy_MSB << 8) | Joy_LSB) >> 6;
}

/******************************************************************************
 * Gear_Mode : LANDING GEAR MODE SELECTION
 *
 * This subroutine determines the permissible landing gear command.
 *
 * Interprets joystick positions above 600 as EXTEND, below 400 as
 * RETRACT and intermediate values as NEUTRAL.
 * Checks Error_Flag to determine whether the requested operation is
 * permitted under the current operating conditions.
 * Passes the resulting command to Gear_Command() for execution.
 ******************************************************************************/
void Gear_Mode(unsigned int Joy_Pos) {
    char Commanded_Gear_Position[10] = "NEUTRAL";
    if (Joy_Pos > 600) {
        if (Error_Flag == 0 || Error_Flag == 2) {
            strcpy(Commanded_Gear_Position, "EXTEND");
        }
    }
    else if (Joy_Pos < 400) {
        if (Error_Flag == 0 || Error_Flag == 3) {
            strcpy(Commanded_Gear_Position, "RETRACT");
        }
    }
    else {strcpy(Commanded_Gear_Position, "NEUTRAL");}
    Gear_Command(Commanded_Gear_Position);
}

/******************************************************************************
 * Gear_Command : LANDING GEAR ACTUATION
 *
 * This subroutine controls the movement of the landing gear.
 *
 * Calls Servo_SetPosition() to initiate movement and uses Gear_Op,
 * set by Timer0, to determine completion after a 1-second interval.
 * Interrupts ongoing movement if Error_Flag becomes 1.
 * Updates Achieved_Gear_Position upon completion of the timed movement.
 ******************************************************************************/
void Gear_Command(const char *Commanded_Gear_Position) {
    char Current_Gear_Pos[10];
    strcpy(Current_Gear_Pos, Commanded_Gear_Position);
    if (Gear_in_Motion == 1) {
        if (Error_Flag == 1) {
            Servo_SetPosition(2);
            Gear_in_Motion = 0;
            return;
        }
        if (Gear_Op == 1) {
            if (current_commanded_pos == 1) {
                strcpy(Achieved_Gear_Position, "EXTEND");
                Gear_in_Motion = 0;
            }
            else if (current_commanded_pos == 2) {
                strcpy(Achieved_Gear_Position, "RETRACT");
                Gear_in_Motion = 0;
            }
        }
    }
    else {
        if (!(strcmp(Current_Gear_Pos, "NEUTRAL"))) {return;}
        if (strcmp(Achieved_Gear_Position, Current_Gear_Pos)) {
            if (!(strcmp(Current_Gear_Pos, "EXTEND"))) {
                Servo_SetPosition(0);
                Gear_Op = 0;
                Gear_Delay = 0;
                Gear_in_Motion = 1;
                current_commanded_pos = 1;
            }
            else if (!(strcmp(Current_Gear_Pos, "RETRACT"))) {
                Servo_SetPosition(1);
                Gear_Op = 0;
                Gear_Delay = 0;
                Gear_in_Motion = 1;
                current_commanded_pos = 2;
            }
        }
    }
}

/******************************************************************************
 * Fault_Logger : EEPROM FAULT LOGGING HANDLER
 *
 * This subroutine initiates EEPROM logging whenever a new fault is detected.
 *
 * Checks Log_Flag set by Error_Handler() and Calls EEPROM_Comm() to store 
 * the fault information.
 * Resets the previously logged error code when normal operating
 * conditions are restored, allowing subsequent occurrences to be logged.
 ******************************************************************************/
void Fault_Logger() {
    static unsigned char current_Error_Code = 0;
    if (Error_Code == 0) {
                current_Error_Code = Error_Code;
            }
    else if (Log_Flag == 1) {
        if (Error_Code != current_Error_Code) {
            EEPROM_Comm(current_commanded_pos);
            Log_Flag = 0;
            current_Error_Code = Error_Code;
        }
        
    }
}

/******************************************************************************
 * EEPROM_Comm : EEPROM FAULT RECORD STORAGE
 *
 * This subroutine stores the fault information in the EEPROM.
 *
 * Each fault record occupies 3 bytes, organized as follows:
 * Byte 1   <7:5>       Unused
 *          <4>         Last initiated gear command (0: EXTEND, 1: RETRACT)
 *          <3:0>       Error Code
 * Byte 2   <7:0>       Elapsed Time - MSB
 * Byte 3   <7:0>       Elapsed Time - LSB
 *
 * Calls EEPROM_Write() to store each byte.
 * Skips the remaining bytes of a record if a write operation fails.
 * Allows a maximum of 42 fault records to be stored in a circular manner.
 ******************************************************************************/
void EEPROM_Comm(unsigned char gear_oper) {
    char Status = 1;
    unsigned int Current_Timestamp = Elapsed_Time;
    
    Status = EEPROM_Write(((gear_oper - 1) << 4) | Error_Code, EEPROM_Write_Add);
    
    if (Status) {   
    Status = EEPROM_Write((Current_Timestamp >> 8), EEPROM_Write_Add+1);
    }
    
    if (Status) {
    Status = EEPROM_Write((Current_Timestamp & 0xFF), EEPROM_Write_Add+2);
    }
    
    EEPROM_Write_Add += 3;
    if (EEPROM_Write_Add >= 126) {EEPROM_Write_Add = 0;}
    EEPROM_Write(EEPROM_Write_Add, 126);

}

/******************************************************************************
 * EEPROM_Write : EEPROM BYTE WRITE HANDLER
 *
 * This subroutine writes a byte to a specified EEPROM memory address.
 *
 * START -> Device Address (EEPROM_Add = 0x50) -> ACK Check -> Memory Address -> 
 *       ACK Check -> Data Byte -> ACK Check -> STOP -> 5 ms Write Cycle Delay
 *
 * Terminates communication if a NACK is received.
 * Returns 1 for successful transmission and 0 for failure.
 ******************************************************************************/
unsigned char EEPROM_Write(unsigned char Data, unsigned char Mem_Add) {
    SSP1CON2bits.SEN = 1;
    while (SSP1CON2bits.SEN == 1) {}
    
    ACK_flag = I2C_Write((unsigned char)((EEPROM_Address << 1) | 0b00));
    
    if (ACK_flag == 0) {
        ACK_flag = I2C_Write(Mem_Add);
    } else {
        I2C_Stop();
        return 0;
    }
    
    if (ACK_flag == 0) {
        ACK_flag = I2C_Write(Data);
    } else {
        I2C_Stop();
        return 0;
    }
    
    if (ACK_flag == 0) {
        I2C_Stop();
    } else {
        I2C_Stop();
        return 0;
    }
    __delay_ms(5);
    return 1;
}

/******************************************************************************
 * EEPROM_Read : EEPROM RANDOM READ HANDLER
 *
 * This subroutine reads a byte from a specified EEPROM memory address.
 *
 * START -> Device Address (W) -> ACK Check -> Memory Address -> ACK Check 
 *       -> Repeated START -> Device Address (R) -> ACK Check 
 *       -> Receive Data Byte -> Send NACK -> STOP
 *
 * Stores the received byte through the Data pointer.
 * Returns 1 for successful communication and 0 for failure.
 ******************************************************************************/
unsigned char EEPROM_Read(unsigned char Mem_Add, unsigned char *Data) {

    if (Mem_Add >= 128) {
        return 0;
    }

    SSP1CON2bits.SEN = 1;
    while (SSP1CON2bits.SEN == 1) {}

    if (I2C_Write(EEPROM_Address << 1) != 0) {
        I2C_Stop();
        return 0;
    }

    if (I2C_Write(Mem_Add) != 0) {
        I2C_Stop();
        return 0;
    }

    SSP1CON2bits.RSEN = 1;
    while (SSP1CON2bits.RSEN == 1) {}

    if (I2C_Write((EEPROM_Address << 1) | 0x01) != 0) {
        I2C_Stop();
        return 0;
    }

    SSP1CON2bits.RCEN = 1;
    while (SSP1STATbits.BF == 0) {}
    *Data = SSP1BUF;

    SSP1CON2bits.ACKDT = 1;
    SSP1CON2bits.ACKEN = 1;
    while (SSP1CON2bits.ACKEN == 1) {}

    I2C_Stop();

    return 1;
}

/******************************************************************************
 * LCD_Display : LCD DISPLAY DATA FORMATTING
 *
 * This function converts the ADC measurement into individual ASCII digits.
 * Depending on the selected mode, it formats and displays either the
 * altitude or airspeed on the corresponding LCD row.
 * The Mode is 0 for Potentiometer AirSpeed and 1 for Potentiometer Altitude
 ******************************************************************************/
void LCD_Display(unsigned int Value, char mode) {

    if (mode == 0) {
        // executes if mode is for Airspeed
        char dig_1 = Value/100;
        char dig_2 = (Value % 100) / 10;
        char dig_3 = Value % 10;
        
        LCD_Str[0] = 0x80;
        LCD_Str[1] = dig_1 + '0';
        LCD_Str[2] = dig_2 + '0';
        LCD_Str[3] = dig_3 + '0';
        LCD_Str[4] = 'k';
        LCD_Str[5] = 't';
        LCD_Str[6] = ',';
        LCD_Str[7] = ' ';
    } 
    
    else if (mode == 1) {
        // executes if mode is for Altitude
        char dig_1 = Value/10000;
        char dig_2 = (Value % 10000) / 1000;
        char dig_3 = (Value % 1000) / 100;
        char dig_4 = (Value % 100) / 10;
        char dig_5 = Value % 10;
        LCD_Str[8] = dig_1 + '0';
        LCD_Str[9] = dig_2 + '0';
        LCD_Str[10] = dig_3 + '0';
        LCD_Str[11] = dig_4 + '0';
        LCD_Str[12] = dig_5 + '0';
        LCD_Str[13] = 'f';
        LCD_Str[14] = 't';
        LCD_Str[15] = '\0';
    }
}

/******************************************************************************
 * LCD_RefRate : LCD REFRESH RATE HANDLER
 *
 * This function checks the LCD_Update flag generated by Timer0.
 * When the flag is set, it refreshes the Altitude and Airspeed readings
 * on the LCD and clears the update flag.
 ******************************************************************************/
void LCD_RefRate(float potAirspeed, float potAltitude) {
    if (LCD_Update == 1)  {
        LCD_Display((unsigned int)(potAirspeed), 0);  
        LCD_Display((unsigned int)(potAltitude), 1);
        DisplayV(LCD_Str);
        LCD_Update = 0;
    }
}

/******************************************************************************
 * GLCD_RefRate : GLCD REFRESH RATE HANDLER
 *
 * This subroutine refreshes & updates the landing gear dashboard.
 *
 * Updates the airspeed, altitude, mechanical load and gear position when
 * the LCD_Update flag is set by Timer0.
 * Fixed-width string formatting overwrites previously displayed values
 * without clearing the screen, thereby minimizing flickering.
 * Calls GLCD_ErrorLog() to update the system status message and clears
 * the LCD_Update flag after completing the display update.
 ******************************************************************************/
void GLCD_RefRate(unsigned int potAirspeed, unsigned int potAltitude, 
        unsigned int MechLoad, const char *Gear_Position) {
    if (LCD_Update == 1)  {
        char Display_Buffer[10];
        
        sprintf(Display_Buffer, "%3u", potAirspeed);
        GLCD_PrintString(24,2,Display_Buffer);
        
        sprintf(Display_Buffer, "%5u", potAltitude);
        GLCD_PrintString(84,2,Display_Buffer);
        
        sprintf(Display_Buffer, "%3u", MechLoad);
        GLCD_PrintString(96,3,Display_Buffer);
        
        sprintf(Display_Buffer, "%-7s", Gear_Position);
        GLCD_PrintString(84,5,Display_Buffer);
        
        GLCD_ErrorLog();
        LCD_Update = 0;
    }
}

/******************************************************************************
 * GLCD_ErrorLog : SYSTEM STATUS DISPLAY
 *
 * This subroutine displays the system status/error messages on the GLCD.
 *
 * A static local variable retains the previously displayed error code.
 * Updates the message only when Error_Code changes to avoid flickering.
 * Clears both controller halves of page 7 and centers the new message
 * using the message length and character width of 6 pixels.
 ******************************************************************************/
void GLCD_ErrorLog() {
    char Error_Display_Buffer[25];
    static unsigned char current_Error_Code = 255;
    if (Error_Code == current_Error_Code) {
                return;
            }
    else {
        switch(Error_Code) {
        case 0: sprintf(Error_Display_Buffer, "%s", "SYSTEM NORMAL"); break;
        case 1: sprintf(Error_Display_Buffer, "%s", "MECHANICAL OVERLOAD"); break;
        case 2: sprintf(Error_Display_Buffer, "%s", "OVERSPEED WARNING"); break;
        case 3: sprintf(Error_Display_Buffer, "%s", "RETRACT INHIBITED"); break;
        case 4: sprintf(Error_Display_Buffer, "%s", "RETRACT INHIBITED"); break;
        case 5: sprintf(Error_Display_Buffer, "%s", "ALTITUDE WARNING"); break;
        default: sprintf(Error_Display_Buffer, "%s", "UNEXPECTED ISSUE");
        }
        current_Error_Code = Error_Code;
            
        unsigned int Start_Pos = (128 - (6*strlen(Error_Display_Buffer)))/2;
        ClearLine(7,0);
        ClearLine(7,1);
        GLCD_PrintString(Start_Pos,7,Error_Display_Buffer);
    }
    
}

/******************************************************************************
 * USART_Rx_Check : USART RECEIVING COMMAND CHECKER
 * 
 * This function only checks whether a command is received from USART.
 * The received command is then stored in a variable that is passed on to the
 * handler for further operation.
******************************************************************************/
void USART_Rx_Check() {
    char RxTemp = RCREG1;
    
    if (USART_RxFlag == 0) {
        RxString[Rx_Pos] = RxTemp;
        Rx_Pos++;

        if (RxString[Rx_Pos-1] == '\n') {
            USART_RxFlag = 1;
            RxString[Rx_Pos] = '\0';
        }

        if (Rx_Pos == 4 || (RxString[Rx_Pos-1] == '\n')) {
            Rx_Pos = 0;
        }    
    }   
}

/******************************************************************************
 * USART_Rx_Exec : USART RECEIVING COMMAND HANDLER & EXECUTER
 * 
 * This Function is the core handler of all USART Receiving Commands
 * It compares the array received from the Checker with predetermined commands
 * and transmits/displays corresponding values. It also handles whether the 
 * transmission should be continuous or not depending on the input command.
******************************************************************************/
void USART_Rx_Exec() {
    if (USART_RxFlag == 1)  {
        char RxCopy[5];
            for (int i = 0; i < 5; i++) {
                RxCopy[i] = RxString[i];
            }
        if (strcmp(RxCopy, "LOG\n") == 0) {
            USART_LogFlag = 1;
        }
        
        
        USART_RxFlag = 0;
    }
}

/******************************************************************************
 * USART_FaultLog : EEPROM FAULT LOG RETRIEVAL
 *
 * This subroutine retrieves and transmits stored fault records over USART.
 *
 * Reads, validates and transmits one 3-byte record per main loop iteration.
 * Skips invalid records and unsuccessful read operations.
 * Clears USART_LogFlag after scanning all 42 record locations.
 ******************************************************************************/
void USART_FaultLog() {
    if (USART_LogFlag == 1) {
        static unsigned char EEPROM_Mem_Add = 0;
        unsigned char EEPROM_Byte1;
        unsigned char EEPROM_Byte2;
        unsigned char EEPROM_Byte3;
        char Display_Buffer[10];
        
        unsigned char Status = EEPROM_Read(EEPROM_Mem_Add, &EEPROM_Byte1);

        if (Status)
            Status = EEPROM_Read(EEPROM_Mem_Add+1, &EEPROM_Byte2);

        if (Status)
            Status = EEPROM_Read(EEPROM_Mem_Add+2, &EEPROM_Byte3);

        EEPROM_Mem_Add += 3;
        
        if (Status == 1) {
        unsigned int Error_Code = (EEPROM_Byte1 & 0x0F) + 270;
        unsigned char Gear_Command = (EEPROM_Byte1 >> 4) & 0x01;
        unsigned int TimeStamp =((unsigned int)EEPROM_Byte2 << 8) | EEPROM_Byte3;
        
            if (Error_Code >= 271 && Error_Code <= 275) {
                USART_SendString("Error Code = ");
                sprintf(Display_Buffer, "%u", Error_Code);
                USART_SendString(Display_Buffer);
                USART_SendChar('\n');
                USART_SendString("Last Initiated Gear Command = ");
                sprintf(Display_Buffer, "%u", Gear_Command);
                USART_SendString(Display_Buffer);
                USART_SendChar('\n');
                USART_SendString("Time Stamp = ");
                sprintf(Display_Buffer, "%u", TimeStamp);
                USART_SendString(Display_Buffer);
                USART_SendChar('\n');
            }
        }
        
        if (EEPROM_Mem_Add >= 126) {
            EEPROM_Mem_Add = 0;
            USART_LogFlag = 0;
        }
    }
}

/******************************************************************************
 * TMR0handler : TIMER0 INTERRUPT SERVICE ROUTINE
 *
 * This subroutine handles all the functions that need Timer0 to be used.
 *
 * Handles Alive LED blinking via a counter.
 * Maintains the GLCD refresh rate at 5 Hz.
 * Maintains the 1-second buffer time for landing gear movement.
 * Tracks the elapsed time for EEPROM fault logging.
 * Reloads the Timer0 registers and clears the interrupt flag.
 ******************************************************************************/
void TMR0handler() {
    
    /***************************************************************************
    * This part is for Alive LED Blinking. 
    ***************************************************************************/
    int TMR_val;
    if (LATEbits.LATE4 == 1){
        TMR_val = 0;
    } else if (LATEbits.LATE4 == 0) {
        TMR_val = 8;
    }
    
    if( Alive_count < TMR_val) { Alive_count++; }
    else {
        LATEbits.LATE4 = ~LATEbits.LATE4;
        Alive_count = 0; 
    }
    
    /***************************************************************************
    * This part handles the LCD Refresh Rate.
     * LCD has to update 5 times in a second, i.e. once every 200ms
     * Timer0 has 100ms. So LCD updates every alternate timer interrupt
    ***************************************************************************/
    
    if (LCD_RefRate_Count == 1) {
        LCD_Update = 1;
        LCD_RefRate_Count = 0;
    } else {LCD_RefRate_Count++;}
    
    /***************************************************************************
    * This part handles the 1-sec buffer time for Gear Movement
    ***************************************************************************/
    if (Gear_Delay == 9) {
        Gear_Op = 1;
        Gear_Delay = 0;
    } else {Gear_Delay++;}
    
    if (Time_Pulse == 9) {
        Elapsed_Time++;
        Time_Pulse = 0;
    } else {Time_Pulse++;}
    
    
    /***************************************************************************
    * Resetting Timer0 Values & Clearing Timer Flag
    ***************************************************************************/
    TMR0H = 15536 >> 8;
    TMR0L = 15536 & 0xFF;          // Setting TMR0 registers
    
    INTCONbits.TMR0IF = 0;      //Clear flag and return to polling routine
}


/******************************************************************************
 * HELPER FUNCTIONS
 ******************************************************************************/

/******************************************************************************
 * RPG_StateChanged : RPG DEBOUNCE TIMER HANDLER
 *
 * This function is called when a change in RPG input is detected.
 * It stores the new candidate state and restarts Timer2 to begin a 5ms
 * debounce interval. The debouncing flag is set until the interval expires.
 ******************************************************************************/
void RPG_StateChanged() {
    RPG_NewState = PORTE & 0b00000011;
    T2CONbits.TMR2ON = 0;
    TMR2 = 0;
    PIR1bits.TMR2IF = 0;
    RPG_Debouncing = 1;
    T2CONbits.TMR2ON = 1;
}

/******************************************************************************
 * RPG_CWRot : CLOCKWISE ROTATION HANDLER
 *
 * This function increases the simulated mechanical load by 10% for each
 * valid clockwise RPG transition. The load is limited to a maximum of 100%.
 ******************************************************************************/
void RPG_CWRot() {
    if (Mechanical_Load < 100) {
        Mechanical_Load = Mechanical_Load + 10;
    }
    else {Mechanical_Load = 100;}
}

/******************************************************************************
 * RPG_CCWRot : COUNTERCLOCKWISE ROTATION HANDLER
 *
 * This function decreases the simulated mechanical load by 10% for each
 * valid counterclockwise RPG transition. The load is limited to a minimum
 * of 0%.
 ******************************************************************************/
void RPG_CCWRot() {
    if (Mechanical_Load > 0) {
        Mechanical_Load = Mechanical_Load - 10;
    }
    else {Mechanical_Load = 0;}
}

/******************************************************************************
 * I2C_Write : I2C DATA TRANSMISSION
 *
 * This subroutine transmits a byte over the I2C bus.
 * Waits for transmission to complete and returns 0 for ACK or 1 for NACK.
 ******************************************************************************/
char I2C_Write(unsigned char Data) {
    PIR1bits.SSP1IF = 0;
    SSP1BUF = Data;
    while (PIR1bits.SSP1IF == 0) {}
    if (SSP1CON2bits.ACKSTAT == 1) {
        return 1;
    }
    else {return 0;}
}

/******************************************************************************
 * I2C_Stop : I2C STOP CONDITION
 *
 * This subroutine generates a STOP condition to terminate I2C communication.
 * Waits for the STOP condition to complete before returning.
 ******************************************************************************/
void I2C_Stop() {
    SSP1CON2bits.PEN = 1;
    while (SSP1CON2bits.PEN == 1) {}
}

/******************************************************************************
 * GLCD_PrintChar : GLCD CHARACTER DISPLAY
 *
 * This subroutine displays a character at the specified column and page.
 * Retrieves the corresponding 5 bytes from the font table and handles
 * transitions between the two GLCD controllers at column 64.
 * Adds a blank column after the character for spacing.
 ******************************************************************************/
void GLCD_PrintChar(unsigned char Column, unsigned char Page, 
        unsigned char A_Char) {
    if (Column + 5 > 127 || Page >= 8) {
        return;
    }
    unsigned int Font_Index = A_Char*5;
    unsigned char i = 0;
    SetCursor(Column, Page);
    while(i<5) {
        WriteData(font[Font_Index]);
        i++;
        Font_Index++;
        if (Column + i == 64) {
            SetCursor(Column+i, Page);
        }
    }
    WriteData(0);
}

/******************************************************************************
 * GLCD_PrintString : GLCD STRING DISPLAY
 *
 * This subroutine displays a string at the specified column and page.
 * Calls GLCD_PrintChar() for each character until the null terminator
 * is encountered, advancing the column by 6 pixels after each character.
 ******************************************************************************/
void GLCD_PrintString(unsigned char Column, unsigned char Page, 
        const char *String) {
    unsigned char i = 0;
    while (String[i] != '\0') {
        GLCD_PrintChar(Column, Page, String[i]);
        Column+=6;
        i++;
    }
}

/******************************************************************************
 * USART_SendChar : USART TX HELPER
 * 
 * This subroutine is used to send a character and Transmit on Serial Port
******************************************************************************/
void USART_SendChar(char value){
    while (TX1IF == 0){  
    }
    TXREG1 = value;
}

/******************************************************************************
 * USART_SendString : USART TX String Trasmitter
 * 
 * This subroutine is used to send string and Transmit on Serial Port
******************************************************************************/
void USART_SendString(const char *String) {
    unsigned char i = 0;
    while (String[i] != '\0') {
        USART_SendChar(String[i]);
        i++;
    }
}
