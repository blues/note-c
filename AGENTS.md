# AGENTS.md

Guidance for AI coding agents writing C or C++ firmware that uses note-c to
talk to a Blues Notecard. To change the library itself, see
[Working on this repository](#working-on-this-repository).

- Library: note-c, included with `#include <note.h>`. Vendor it in your
  project (git submodule or copy, for example `lib/note-c`). With CMake, call
  `add_subdirectory(lib/note-c)` and link your target to `note_c_lib`, which
  sets the include path and definitions note-c needs. Otherwise compile its
  `*.c` files; where `string.h` already has `strlcpy` and `strlcat` (macOS,
  BSD), define `HAVE_STRLCPY` and `HAVE_STRLCAT` and leave out `n_str.c`. The
  Arduino, ESP-IDF and Zephyr libraries already include note-c: use their
  AGENTS.md instead, [note-arduino](https://github.com/blues/note-arduino/blob/master/AGENTS.md),
  [note-espidf](https://github.com/blues/note-espidf/blob/main/AGENTS.md) or
  [note-zephyr](https://github.com/blues/note-zephyr/blob/main/AGENTS.md).
- Prefer retrieval to memory. Take every request, argument and response field
  name from the Notecard API reference or the Blues Expert MCP below, never
  from training data.

## Initialize

note-c cannot talk to hardware itself. Before any request, your firmware sets
hooks once at startup: memory and timing with `NoteSetFn()`, then one
transport with `NoteSetFnI2C()` or `NoteSetFnSerial()`. Each call replaces
earlier hooks of its kind; `...Default()` variants fill only unset hooks.
Implement the hooks with the typedefs in `note.h`:

```c
#include <note.h>

// Your platform's implementations
void *platformMalloc(size_t size);
void platformFree(void *mem);
void platformDelayMs(uint32_t ms);
uint32_t platformMillis(void);
bool i2cReset(uint16_t address);
const char *i2cTransmit(uint16_t address, uint8_t *txBuf, uint16_t txBufSize);
const char *i2cReceive(uint16_t address, uint8_t *rxBuf, uint16_t rxBufSize,
                       uint32_t *available);
bool serialReset(void);
void serialTransmit(uint8_t *txBuf, size_t txBufSize, bool flush);
bool serialAvailable(void);
char serialReceive(void);
size_t debugOutput(const char *text);

void notecardSetup(void) {
    NoteSetFn(platformMalloc, platformFree, platformDelayMs, platformMillis);
    NoteSetFnDebugOutput(debugOutput); // optional: log JSON traffic

    // I2C, address 0x17
    NoteSetFnI2C(NOTE_I2C_ADDR_DEFAULT, NOTE_I2C_MTU_DEFAULT,
                 i2cReset, i2cTransmit, i2cReceive);
    // Serial: Notecard's main UART, fixed at 9600 (use instead of I2C)
    // NoteSetFnSerial(serialReset, serialTransmit, serialAvailable, serialReceive);
}
```

The I2C hooks must implement Notecard's
[serial-over-I2C protocol](https://dev.blues.io/guides-and-tutorials/notecard-guides/serial-over-i2c-protocol.md).

## Requests and commands

- `NoteNewRequest("name")` builds a `req`. Notecard always answers it. Send it
  with `NoteRequestResponse(req)` to read the reply, or `NoteRequest(req)`
  when success or failure is all you need.
- `NoteNewCommand("name")` builds a `cmd`. Notecard sends no reply, by design,
  so nothing reports whether it took effect, and `NoteRequest(cmd)` can return
  `true` even when sending failed. Use a `cmd` only when no one needs the result.
- Add arguments with `JAddStringToObject()`, `JAddNumberToObject()`,
  `JAddBoolToObject()` and `JAddObjectToObject()`.
- `NoteRequest()` and `NoteRequestResponse()` free the request, even on
  failure. Never use or free it afterwards. `NoteTransaction()` doesn't: free
  the request yourself with `JDelete()`. Both `New` calls return `NULL` when out
  of memory, and both send calls accept `NULL`.
- Check every reply with `NoteResponseError(rsp)`, which is also `true` for
  `NULL`, then free it with `NoteDeleteResponse(rsp)`.

## Common calls

Point Notecard at a Notehub project and set how often it syncs (`hub.set`):

```c
#define PRODUCT_UID "" // ask the user for their Notehub project's ProductUID

J *req = NoteNewRequest("hub.set");
JAddStringToObject(req, "product", PRODUCT_UID);
JAddStringToObject(req, "mode", "periodic");
JAddNumberToObject(req, "outbound", 60); // minutes between uploads
NoteRequest(req);
```

Data sent to/from Notecard and Notehub are sent in the form of Notes (JSON
events queued in a Notefile and synced between Notecard and Notehub). First
define the Notefile with a template (`note.template`), once at startup. Its body
gives each field's type with a constant from `note.h`, such as `TFLOAT32`,
`TINT32`, `TBOOL` or `TSTRINGV`; see
[Working with Note Templates](https://dev.blues.io/notecard/notecard-walkthrough/low-bandwidth-design.md#working-with-note-templates).
Templated Notes take less memory and data, and a Notefile without a template
holds at most 100 unsynced Notes.

```c
J *tpl = NoteNewRequest("note.template");
if (tpl != NULL) {
    JAddStringToObject(tpl, "file", "sensors.qo");
    J *body = JAddObjectToObject(tpl, "body");
    if (body != NULL) {
        JAddNumberToObject(body, "temp", TFLOAT32);
        NoteRequest(tpl);
    } else {
        JDelete(tpl); // without a body, note.template clears the template
    }
}
```

Then add each Note (`note.add`), with a body that matches the template:

```c
J *req = NoteNewRequest("note.add");
if (req != NULL) {
    JAddStringToObject(req, "file", "sensors.qo");
    J *body = JAddObjectToObject(req, "body");
    if (body != NULL) {
        JAddNumberToObject(body, "temp", 21.5);
    }
    NoteRequest(req);
}
```

Read a value from a reply (`card.temp`):

```c
J *rsp = NoteRequestResponse(NoteNewRequest("card.temp"));
if (!NoteResponseError(rsp)) {
    JNUMBER celsius = JGetNumber(rsp, "value");
}
NoteDeleteResponse(rsp);
```

## Don't

- Don't invent requests, arguments or response fields. If `api_docs` or the
  Notecard API reference doesn't list a name, it doesn't exist.
- Don't make up a ProductUID or repeat one through the code. Define
  `PRODUCT_UID` once and ask the user for the value.
- Don't call `NoteTurboIO()`, `NoteSuspendTransactionDebug()` or
  `NoteResumeTransactionDebug()`. They are deprecated.
- Don't send requests before the hooks are set.
- Don't add `"sync": true` to every Note outside a demo. Each one requests an
  immediate sync; let `hub.set` set the upload interval.
- Don't use `env.set`; it is deprecated. Set environment variables in Notehub,
  or use `env.default` for a default value.

## Notecard API

Notecard requests change with Notecard firmware. Look up each one you use:

- Blues Expert MCP, `https://mcp.blues.io/expert/mcp` (no sign-in): read a
  request's arguments with `api_docs`, and check every request you write with
  `api_validate` before you put it in code.
- [Notecard API reference](https://dev.blues.io/api-reference/notecard-api.md),
  with one page per category, such as `card`, `hub` and `note`.

## Docs and tools

- Library guide: <https://dev.blues.io/tools-and-sdks/firmware-libraries/c-library.md>.
  Any dev.blues.io page has a markdown twin: append `.md` to its URL.
- Where sources disagree, `note.h` decides this library's C API and the
  Notecard API reference decides request names and arguments.

## Working on this repository

Only when changing this library's own source, tests or CI:

- Before a non-trivial change, read `ARCHITECTURE.md` and
  [docs/agents/contributing.md](https://github.com/blues/note-c/blob/master/docs/agents/contributing.md).
  After one, update the architecture docs and `source-research/` in the same
  change, or say explicitly that they are unaffected.
- Follow [CONTRIBUTING.md](https://github.com/blues/note-c/blob/master/CONTRIBUTING.md)
  and run `./scripts/run_unit_tests.sh` before opening a pull request.
