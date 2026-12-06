
#pragma once

#include <Notecard.h>

enum NotecardInterface {
    NOTECARD_IF_I2C=1,
    NOTECARD_IF_SERIAL,
    NOTECARD_IF_AUX_SERIAL
};

#ifndef NOTECARD_IF_SERIAL_PORT
#define NOTECARD_IF_SERIAL_PORT notecardSerial
#endif

#ifndef NOTECARD_IF_SERIAL_BAUDRATE
#define NOTECARD_IF_SERIAL_BAUDRATE (9600)
#endif

#ifndef NOTECARD_IF_AUX_SERIAL_PORT
#define NOTECARD_IF_AUX_SERIAL_PORT Serial1
#endif

#ifndef NOTECARD_IF_AUX_SERIAL_BAUDRATE
#define NOTECARD_IF_AUX_SERIAL_BAUDRATE 115200
#endif

#ifndef NOTECARD_IF_I2C_ADDRESS
#define NOTECARD_IF_I2C_ADDRESS NOTE_I2C_ADDR_DEFAULT
#endif

#if defined(NOTECARD_DEBUG_STLINK)
HardwareSerial stlinkSerial(PIN_VCP_RX, PIN_VCP_TX);
#define dbgSerial stlinkSerial
#else
#define dbgSerial Serial
#endif

// The Notecard main UART is wired to the Feather A5 (RX) and A4 (TX) pins. On
// the Cygnet (STM32L433) no hardware UART can use those pins, so the tests use
// SoftwareSerial. note-arduino's NoteDefines.h turns on its SoftwareSerial
// support for STM32.
#include <SoftwareSerial.h>
extern SoftwareSerial notecardSerial;

/**
 * @brief Ends the current Notecard interface and makes `iface` the one that
 * note-c uses.
 */
bool initialize_notecard_interface(NotecardInterface iface);

/**
 * @brief The note-c interface (`NOTE_C_INTERFACE_*`) that carries `iface`.
 */
int note_c_interface(NotecardInterface iface);

/**
 * @brief A description of `iface` for the test log: the bus, and for serial,
 * the port and the baud rate.
 */
const char* notecard_interface_description(NotecardInterface iface);

/**
 * @brief The number of bytes received from the Notecard on the selected serial
 * port since the last initialize_notecard_interface(). Always 0 for I2C.
 */
uint32_t notecard_serial_bytes_received();

size_t readDataUntilTimeout(Stream& serial, size_t timeout, uint8_t* buf, size_t bufLen, size_t dataLen, size_t& duration);

/**
 * @brief Sets the baudrate of the aux serial interface and the mode to "req".
 *
 * @param baudrate The desired baudrate to set
 * @param nif The notecard interface to use to send the request.
 * @return true The baudrate was set
 * @return false An error occurred. See the Notecard debug stream for details.
 */
bool set_aux_serial_baudrate(size_t baudrate=NOTECARD_IF_AUX_SERIAL_BAUDRATE, NotecardInterface nif=NOTECARD_IF_I2C);


extern Notecard notecard;


