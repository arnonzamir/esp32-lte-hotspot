#pragma once
// Pin map from the Matrion schematic (12.13.2022).

// A7670C modem (through RS0108 level shifter)
#define CELL_TX 26      // ESP -> modem RXD
#define CELL_RX 27      // modem TXD -> ESP
#define CELL_PWRKEY 2   // HIGH = PWRKEY pressed (NPN inverts)
#define CELL_NRESET 5   // HIGH = modem held in reset (NPN inverts)
#define CELL_DTR 25     // LOW = keep modem awake
#define CELL_RI 33

// W5500 Ethernet (SPI)
#define ETH_SCK 14
#define ETH_MISO 12
#define ETH_MOSI 13
#define ETH_CS 15
#define ETH_IRQ 4
#define ETH_RST 17

// Goodies
#define PIN_RGB 32        // WS2812B
#define PIN_LED1 19       // red, active LOW
#define PIN_LED2 21       // red, active LOW
#define PIN_BUZZ 23       // active HIGH
#define PIN_VIB 22        // active HIGH
#define PIN_RELAY 16      // active HIGH
#define PIN_POWER_HOLD 18 // HIGH keeps power on when running from battery
#define PIN_STRIP_DET 34
