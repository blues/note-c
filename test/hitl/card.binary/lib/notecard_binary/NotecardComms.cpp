
#include "NotecardComms.h"
#include <Arduino.h>
#include "utils.h"  // for XSTR

size_t aux_serial_baudrate = NOTECARD_IF_AUX_SERIAL_BAUDRATE;

#ifndef FEATHER_AUX_EN_PIN
#define FEATHER_AUX_EN_PIN D5
#endif

// While note-c waits for a reply, it sleeps 10 ms between polls of the port.
// At 115200 baud, up to about 115 bytes arrive in that time, and Serial1 drops
// the bytes that do not fit in its receive buffer. platformio.ini sets this.
#if SERIAL_RX_BUFFER_SIZE < 256
#error "SERIAL_RX_BUFFER_SIZE must be at least 256 for AUX serial at 115200 baud."
#endif

bool set_aux_serial_baudrate(size_t baudrate, NotecardInterface nif)
{
    pinMode(FEATHER_AUX_EN_PIN, OUTPUT);
    digitalWrite(FEATHER_AUX_EN_PIN, HIGH);

    if (nif==NOTECARD_IF_AUX_SERIAL) {
        dbgSerial.println("WARNING: trying to change aux serial baudrate over aux serial.");
    }
    initialize_notecard_interface(nif);

    J* req = NoteNewRequest("card.aux.serial");
    JAddStringToObject(req, "mode", "req");
    JAddNumberToObject(req, "rate", baudrate);
    // The Notecard sends at most "max" bytes, then waits "ms" before it sends
    // more, so one burst fits in the Serial1 receive buffer.
    JAddNumberToObject(req, "max", SERIAL_RX_BUFFER_SIZE-1);
    JAddNumberToObject(req, "ms", 1);
    J* rsp = NoteRequestResponseWithRetry(req, 10);
    bool success = false;
    if (rsp==nullptr) {
        dbgSerial.println("No response to `card.aux.serial`.");
    } else if (!JIsNullString(rsp, "err")) {
        dbgSerial.println("Error response to `card.aux.serial`.");
    }

    const char* mode = JGetString(rsp, "mode");
    size_t rate = JGetNumber(rsp, "rate");
    if (strcmp(mode, "req")) {
        dbgSerial.print("expected 'mode':'req', got ");
        dbgSerial.println(mode);
    } else if (rate != baudrate) {
        dbgSerial.print("expected 'rate':");
        dbgSerial.print(baudrate);
        dbgSerial.print(", got ");
        dbgSerial.println(rate);
    } else {
        aux_serial_baudrate = baudrate;
        success = true;
    }
    JDelete(rsp);
    return success;
}

static uint32_t serial_bytes_received;

// note-arduino's serial driver for one port. It also counts the bytes that
// the Notecard sends, so a test can check that the replies came on that port.
template <typename T>
class CountingNoteSerial final : public NoteSerial
{
public:
    CountingNoteSerial(T& port, size_t baudRate) : _driver(port, baudRate) {}

    size_t available(void) override
    {
        return _driver.available();
    }

    char receive(void) override
    {
        serial_bytes_received++;
        return _driver.receive();
    }

    bool reset(void) override
    {
        return _driver.reset();
    }

    size_t transmit(uint8_t* buffer, size_t size, bool flush) override
    {
        return _driver.transmit(buffer, size, flush);
    }

private:
    NoteSerial_Arduino<T> _driver;
};

// note-arduino builds NoteSerial_Arduino only for these two port types.
static NoteSerial* make_counting_serial(HardwareSerial& port, size_t baudRate)
{
    return new CountingNoteSerial<HardwareSerial>(port, baudRate);
}

static NoteSerial* make_counting_serial(SoftwareSerial& port, size_t baudRate)
{
    return new CountingNoteSerial<SoftwareSerial>(port, baudRate);
}

// The driver of the selected serial port, or nullptr when I2C is selected.
static NoteSerial* serial_driver;

bool initialize_notecard_interface(NotecardInterface iface)
{
    // notecard.begin() alone does not switch interfaces. note-arduino keeps
    // the first serial port that it gets, and note-c changes the active
    // interface only when none is set. So end the current interface, begin
    // the new one, and select it in note-c. The driver destructor ends its
    // port, so SoftwareSerial runs only while the main UART is selected.
    notecard.end();
    delete serial_driver;
    serial_driver = nullptr;
    serial_bytes_received = 0;

    switch (iface) {
    case NOTECARD_IF_I2C:
        notecard.begin(NOTECARD_IF_I2C_ADDRESS);
        NoteSetActiveInterface(NOTE_C_INTERFACE_I2C);
        return true;

    case NOTECARD_IF_SERIAL:
        serial_driver = make_counting_serial(NOTECARD_IF_SERIAL_PORT, NOTECARD_IF_SERIAL_BAUDRATE);
        break;

    case NOTECARD_IF_AUX_SERIAL:
        serial_driver = make_counting_serial(NOTECARD_IF_AUX_SERIAL_PORT, aux_serial_baudrate);
        break;

    default:
        dbgSerial.println("Unknown Notecard interface given.");
        return false;
    }

    notecard.begin(serial_driver);
    NoteSetActiveInterface(NOTE_C_INTERFACE_SERIAL);
    return true;
}

int note_c_interface(NotecardInterface iface)
{
    return (iface == NOTECARD_IF_I2C) ? NOTE_C_INTERFACE_I2C : NOTE_C_INTERFACE_SERIAL;
}

const char* notecard_interface_description(NotecardInterface iface)
{
    static char description[80];
    switch (iface) {
    case NOTECARD_IF_I2C:
        snprintf(description, sizeof(description), "I2C, address 0x%02X", (unsigned)NOTECARD_IF_I2C_ADDRESS);
        break;
    case NOTECARD_IF_SERIAL:
        snprintf(description, sizeof(description), "main UART, port " XSTR(NOTECARD_IF_SERIAL_PORT) " at %u baud", (unsigned)NOTECARD_IF_SERIAL_BAUDRATE);
        break;
    case NOTECARD_IF_AUX_SERIAL:
        snprintf(description, sizeof(description), "AUX serial, port " XSTR(NOTECARD_IF_AUX_SERIAL_PORT) " at %u baud", (unsigned)aux_serial_baudrate);
        break;
    default:
        snprintf(description, sizeof(description), "unknown interface %d", (int)iface);
        break;
    }
    return description;
}

uint32_t notecard_serial_bytes_received()
{
    return serial_bytes_received;
}

extern "C" {
    uint32_t _cobsEncode(uint8_t *ptr, uint32_t length, uint8_t eop, uint8_t *dst);
}

size_t readDataUntilTimeout(Stream& serial, size_t timeout, uint8_t* buf, size_t bufLen, size_t dataLen, size_t& duration)
{

    // encode the data to match what's on the wire
    const size_t dataShift = (bufLen - dataLen);
    memmove(buf + dataShift, buf, dataLen);
    size_t encLen = _cobsEncode(buf + dataShift, dataLen, '\n', buf);
    buf[encLen] = '\n';



    size_t count = 0;
    size_t begin = millis();
    size_t matchIndex = 0;  // current index being matched in the input buffer
    for (;;) {

        size_t start = millis();
        while (!serial.available()) {
            if ((millis()-start)>timeout) {
                duration = millis()-begin;
                return count;
            }
        }

        while (serial.available()) {
            uint8_t ch = serial.read();
            if (buf[matchIndex]==ch) {
                matchIndex++;
                if (matchIndex>=bufLen) {
                    dbgSerial.print("matched the complete image at offset ");
                    dbgSerial.println(count, DEC);
                }
            } else {
                if (matchIndex>10) {
                    dbgSerial.print("matched ");
                    dbgSerial.print(matchIndex, DEC);
                    dbgSerial.print(" bytes at offset ");
                    dbgSerial.println(count, DEC);
                }
                matchIndex = 0;
            }
            count++;
        }
    }
}


SoftwareSerial notecardSerial(A5,A4); // A5 is RX, A4 is TX


